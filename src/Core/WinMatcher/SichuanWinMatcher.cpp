#include <algorithm>
#include <bitset>
#include "Core/WinMatcher/SichuanWinMatcher.h"

namespace {
using Event = TranscriptEventType;
using Pattern = SichuanPattern;
using Rules = SichuanMahjongOptions;
using Log = std::span<const FTranscriptEvent>;
using Scores = std::vector<int32>;
using C = CombinationType;
const CombinationPattern Standard{C::ChowPungKong, C::ChowPungKong, C::ChowPungKong,
                                  C::ChowPungKong, C::Pair};
const CombinationPattern Pairs(7, C::Pair);

struct Tiles {
    unsigned Suits = 0;
    std::array<int32, 27> Copies{};
    explicit Tiles(const FHand& Hand) {
        auto Count = [&](FTile T) {
            if (!IsNumberedSuit(T.Suit) || T.Rank < 1 || T.Rank > 9) {
                Suits = 7; // A concealed opponent hand cannot be evaluated.
                return;
            }
            const auto Suit = static_cast<int32>(T.Suit);
            Suits |= 1u << Suit;
            ++Copies[Suit * 9 + T.Rank - 1];
        };
        for (auto T : Hand.PureHand)
            Count(T);
        for (const auto& Exposure : Hand.Exposures)
            for (auto T : Exposure.Tiles)
                Count(T);
    }
    bool Forbidden(int32 Excluded) const {
        return Suits == 7 || (Excluded >= 0 && (Suits & (1u << Excluded)));
    }
};

bool Kong(const FTranscriptEvent& E) {
    return E.Type == Event::Call && IsKongCall(static_cast<CallType>(E.Data[0]));
}

bool RonSource(const FTranscriptEvent& E) {
    return E.Type == Event::Discard || (E.Type == Event::CallFirstPhase &&
                                        E.Data[0] == static_cast<int32>(CallType::SemiOpenKong));
}

} // namespace

int32 SichuanWinMatcher::Partner(int32 Player) const {
    return Config.Partner(GameInfo().CommonData, Player);
}

void SichuanWinMatcher::Pay(Scores& Delta, int32 From, int32 To, int32 Amount) const {
    const auto Ally = Partner(From);
    if (Ally == To)
        return;
    Delta[From] -= Amount;
    Delta[To] += Amount;
    // Both seats display the team's balance. Refunds reverse this event
    // verbatim, even if a payer or their partner has since won.
    if (Ally >= 0) {
        Delta[Ally] -= Amount;
        Delta[Partner(To)] += Amount;
    }
}

SichuanWinMatcher::SichuanWinMatcher(MahjongGameView& Parent, const Rules& InConfig)
    : CombinationWinMatcher(Parent, InConfig.WaitOptions,
                            {.Combinations = {Pairs, Standard}, .LimitNumAssignedTiles = 4}),
      View(Parent), Config(InConfig),
      HandPatterns(SortPatternsTopologically(CreateSichuanHandPatterns(*this, Config),
                                             GetSichuanPatternRelations())),
      WinPatterns(CreateSichuanWinPatterns(*this, Config)) {
    Missed.fill(-1);
}

int32 SichuanWinMatcher::Points(int32 Han) const {
    return 1 << std::clamp(Han, 0, Config.MaxHan);
}

bool SichuanWinMatcher::IsWinningInForm(const FHand& Hand) const {
    return !Tiles(Hand).Forbidden(-1) && CombinationWinMatcher::IsWinningInForm(Hand);
}

std::optional<WinningCombination> SichuanWinMatcher::ScoreCombinations(
    int32 Player, const CombinationSearchResult& Result) const {
    WinningCombination Win;
    std::bitset<ToPatternID(Pattern::Count)> Suppressed;
    for (const auto& [Id, Matcher, Children] : HandPatterns) {
        const auto Han = Matcher->GetBaseScore(Player);
        if (!Han || Suppressed[Id] || RunPatternMatcher(Player, *Matcher, Result).empty())
            continue;
        Win.Patterns.push_back({.PatternId = Id, .BaseScore = Han});
        Win.Han += Han;
        for (auto Child : Children)
            Suppressed.set(Child);
    }
    return Win;
}

std::optional<WinningCombination> SichuanWinMatcher::ScoreHand(int32 Player, const FHand& Hand,
                                                               int32 Excluded) const {
    const Tiles Counts(Hand);
    if (Counts.Forbidden(Excluded))
        return {};

    // No Sichuan pattern depends on which set received the last tile.
    auto Win = FindBestCombination(Player, Hand, {}, false);
    if (!Win)
        return {};

    // Roots are repeatable bonuses independent of the chosen decomposition.
    // A hypothetical fifth copy at the wall still leaves one Root.
    for (auto Count : Counts.Copies) {
        if (Count >= 4) {
            Win->Patterns.push_back({.PatternId = ToPatternID(Pattern::Root), .BaseScore = 1});
            ++Win->Han;
        }
    }
    return Win;
}

std::optional<WinningCombination> SichuanWinMatcher::ScoreWin(
    int32 Player, const FHand& Hand, const std::optional<FTile>&, bool,
    const std::pair<FGameInfo, std::size_t>* Snapshot) const {
    const auto* Previous = WinSnapshot;
    WinSnapshot = Snapshot;
    SCOPE_EXIT({ WinSnapshot = Previous; });

    auto Win = ScoreHand(Player, Hand, GameInfo().PlayerStates[Player].ExcludeSuit);
    if (!Win)
        return {};
    return ScoreWithWinBonuses(Player, std::move(*Win), Snapshot);
}

WinningCombination SichuanWinMatcher::ScoreWithWinBonuses(
    int32 Player, WinningCombination Win, const std::pair<FGameInfo, std::size_t>* Snapshot) const {
    const auto* Previous = WinSnapshot;
    WinSnapshot = Snapshot;
    SCOPE_EXIT({ WinSnapshot = Previous; });
    for (const auto& [Id, Matcher] : WinPatterns) {
        const auto Han = Matcher->GetBaseScore(Player);
        if (Han && Matcher->FindPattern(Player, {}, -1)) {
            Win.Patterns.push_back({.PatternId = Id, .BaseScore = Han});
            Win.Han += Han;
        }
    }
    Win.BaseScore = Points(Win.Han);
    if (Config.SelfDraw == Rules::Tsumo::ExtraPoint && !Transcript().empty() && IsTsumo())
        ++Win.BaseScore;
    return Win;
}

bool SichuanWinMatcher::IsTsumoAllowed(int32 P) const {
    return !View.Transcript.empty() && View.Transcript.back().Type == Event::Pick &&
           View.Transcript.back().Player == P && !GameInfo().PlayerStates[P].bSkipped;
}

bool SichuanWinMatcher::IsRonAllowed(int32 P) const {
    const auto& Events = View.Transcript;
    if (Events.empty() || !RonSource(Events.back()) || Events.back().Player == P ||
        GameInfo().PlayerStates[P].bSkipped)
        return false;
    if (Missed[P] < 0)
        return true;
    if (Config.HuriTen == Rules::RecentRound::AllWins)
        return false;
    const auto Win = WinMatcher::ScoreWin(P);
    return Win && Win->Han > Missed[P];
}

void SichuanWinMatcher::BeforeEvent(const FTranscriptEvent& E, std::optional<int32> Observer) {
    if (E.Type == Event::GameStart) {
        Missed.fill(-1);
        return;
    }
    if (Config.HuriTen == Rules::RecentRound::Disabled)
        return;
    // Evaluate the old hand before a response changes it. Announcements are
    // provisional and must not close a Ron window.
    if (!View.Transcript.empty() && RonSource(View.Transcript.back()) &&
        (E.Type == Event::Pick || E.Type == Event::Call)) {
        for (int32 P = 0; P < 4; ++P) {
            if ((Observer && P != *Observer) || P == View.Transcript.back().Player ||
                GameInfo().PlayerStates[P].bSkipped || (E.Type == Event::Pick && P == E.Player))
                continue;
            if (auto Win = WinMatcher::ScoreWin(P))
                Missed[P] = std::max(Missed[P], Win->Han);
        }
    }
    if (E.Type == Event::Pick)
        Missed[E.Player] = -1;
}

int32 SichuanWinMatcher::BestWait(int32 P) const {
    const auto& State = GameInfo().PlayerStates[P];
    if (Tiles(State.Hand).Forbidden(State.ExcludeSuit))
        return -1;
    int32 Best = -1;
    for (auto T : GetWaitingTilesInForm(State.Hand)) {
        auto Hand = State.Hand;
        Hand.PureHand.push_back(TileForFormCheck(T));
        SortHand(Hand);
        if (auto Win = ScoreHand(P, Hand, State.ExcludeSuit))
            Best = std::max(Best, Win->Han);
    }
    return Best;
}

bool SichuanWinMatcher::IsTenPaiAtWallGame(int32 Player) const {
    return BestWait(Player) >= 0;
}

namespace {
// Completed Call events are the ledger. Keep original debits so that refunds
// still reach the correct players if one has subsequently gone out.
struct KongChain {
    Scores Income = Scores(4);
    int32 Declarer;

    KongChain(Log Events, int32 Source, bool Whole) : Declarer(Events[Source].Player) {
        if (Events[Source].Type != Event::Discard)
            return;
        int32 I = Source;
        while (I >= 2 && Events[I - 1].Type == Event::Pick && Kong(Events[I - 2]) &&
               Events[I - 2].Player == Declarer) {
            I -= 2;
            const auto& Delta = Events[I].ScoreChanges;
            for (int32 P = 0; P < 4; ++P)
                Income[P] += Delta[P];
            if (!Whole)
                break;
            if (I && Events[I - 1].Type == Event::CallFirstPhase)
                --I;
        }
    }

    Scores Adjustment(const Rules& Config, int32 Winner, std::span<const int32> Winners) const {
        if (!Income[Declarer] || Config.AfterKong() == Rules::DealIn::Keep)
            return {};
        Scores Change(4);
        if (Config.AfterKong() == Rules::DealIn::Refund) {
            if (Winner == Winners.front())
                for (int32 P = 0; P < 4; ++P)
                    Change[P] = -Income[P];
        } else {
            int32 Amount = Income[Declarer];
            if (Config.TransferRecipients == Rules::MultipleRon::Nearest &&
                Winner != Winners.front())
                return Change;
            if (Config.TransferRecipients == Rules::MultipleRon::Split) {
                const int32 N = static_cast<int32>(Winners.size());
                Amount = (Amount + N - 1) / N;
            }
            Change[Declarer] -= Amount;
            Change[Winner] += Amount;
        }
        return Change;
    }
};
} // namespace

void SichuanWinMatcher::ScoreCall(FTranscriptEvent& E, std::span<const int32> Winners) const {
    // A kong adjustment is public even when the hand payment is deferred.
    if (!Winners.empty() && E.Data[0] == static_cast<int32>(CallType::Ron)) {
        const KongChain Chain(View.Transcript, E.WinSourceIndex, Config.bWholeKongChain);
        E.ScoreChanges = Chain.Adjustment(Config, E.Player, Winners);
        return;
    }
    if (!Kong(E))
        return;
    E.ScoreChanges.assign(4, 0);
    const auto Type = static_cast<CallType>(E.Data[0]);
    if (Type == CallType::OpenKong) {
        Pay(E.ScoreChanges, View.Transcript.back().Player, E.Player, Config.OpenKong);
        return;
    }
    const auto Amount = Type == CallType::ConcealedKong ? Config.ConcealedKong
                        : E.bIsLastPickedTile           ? Config.AddedKong
                                                        : Config.DelayedAddedKong;
    for (int32 P = 0; P < 4; ++P)
        if (P != E.Player && !GameInfo().PlayerStates[P].bSkipped)
            Pay(E.ScoreChanges, P, E.Player, Amount);
}

std::vector<int32> SichuanWinMatcher::CalculateScoreChanges(const FTranscriptEvent& E,
                                                            const WinningCombination& Win) const {
    Scores Delta(4);
    if (E.Data[0] == static_cast<int32>(CallType::Tsumo)) {
        for (int32 P = 0; P < 4; ++P)
            if (P != E.Player && !GameInfo().PlayerStates[P].bSkipped)
                Pay(Delta, P, E.Player, Win.BaseScore);
    } else {
        Pay(Delta, View.Transcript[E.WinSourceIndex].Player, E.Player, Win.BaseScore);
    }
    return Delta;
}

bool SichuanWinMatcher::IsFlowerPig(int32 P) const {
    const auto& State = GameInfo().PlayerStates[P];
    if (State.bSkipped || !Tiles(State.Hand).Forbidden(State.ExcludeSuit))
        return false;
    if (!Config.bExemptUnavoidable)
        return true;
    const auto& River = State.Discards.Tiles;
    if (River.empty())
        return false;
    // Without a declaration, discarding only one suit also counts as unavoidable.
    const auto Missing = State.ExcludeSuit < 0 ? static_cast<int32>(River.front().Suit)
                                               : State.ExcludeSuit;
    return std::any_of(River.begin(), River.end(),
                       [&](auto T) { return static_cast<int32>(T.Suit) != Missing; });
}

std::vector<int32> SichuanWinMatcher::GetWallGameScoreChanges(std::vector<int32> TenPai) const {
    const auto& States = GameInfo().PlayerStates;
    std::array<int32, 4> Han{};
    std::array<bool, 4> Ready{}, Pig{};
    for (int32 P = 0; P < 4; ++P) {
        const auto& State = States[P];
        if (State.bSkipped)
            continue;
        Ready[P] = std::find(TenPai.begin(), TenPai.end(), P) != TenPai.end();
        if (Ready[P]) {
            Han[P] = BestWait(P);
            continue;
        }
        Pig[P] = IsFlowerPig(P);
    }

    Scores Delta(4);
    for (const auto& E : View.Transcript) {
        if (E.Type == Event::Win && Config.bPayWinners) {
            auto Hand = States[E.Player].Hand;
            const auto& Source = View.Transcript[E.WinSourceIndex];
            if (Source.Type != Event::Pick)
                Hand.PureHand.push_back(Source.Tiles.back());
            SortHand(Hand);
            if (auto Win = ScoreHand(E.Player, Hand, -1))
                Han[E.Player] = Win->Han;
        }
        if (!Config.bRefundNoTenKongs)
            continue;
        if (Kong(E) && !States[E.Player].bSkipped && !Ready[E.Player]) {
            for (int32 P = 0; P < 4; ++P)
                Delta[P] -= E.ScoreChanges[P];
        }
        if (E.Type != Event::Call || E.Data.front() != static_cast<int32>(CallType::Ron) ||
            E.ScoreChanges.empty())
            continue;
        const auto Source = E.WinSourceIndex;
        const int32 Declarer = View.Transcript[Source].Player;
        if (States[Declarer].bSkipped || Ready[Declarer])
            continue;
        // Reverse each recorded adjustment along with the original kong. For a
        // permanent transfer, cancel the original refund once per discard.
        if (Config.AfterKong() == Rules::DealIn::Transfer && !Config.bReverseTransfersOnRefund) {
            if (E.Player == View.Transcript[Source + 1].Player) {
                const KongChain Chain(View.Transcript, Source, Config.bWholeKongChain);
                for (int32 P = 0; P < 4; ++P)
                    Delta[P] += Chain.Income[P];
            }
        } else {
            for (int32 P = 0; P < 4; ++P)
                Delta[P] -= E.ScoreChanges[P];
        }
    }

    for (int32 From = 0; From < 4; ++From) {
        if (Ready[From] || States[From].bSkipped)
            continue;
        for (int32 To = 0; To < 4; ++To) {
            if (From == To || Pig[To])
                continue;
            if (Pig[From]) {
                if (States[To].bSkipped ? !Config.bPayWinners : !Ready[To] && !Config.bPayNoTen)
                    continue;
                const auto H = Config.Penalty == Rules::FlowerPig::Double
                                   ? Han[To] + 1
                                   : std::max(Han[To], Config.MinimumHan.value_or(Config.MaxHan));
                Pay(Delta, From, To, Points(H));
            } else if (Ready[To]) {
                Pay(Delta, From, To, Points(Han[To]));
            }
        }
    }
    return Delta;
}
