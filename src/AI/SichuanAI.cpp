#include "AI/SichuanAI.h"

#include <algorithm>
#include <limits>
#include <numeric>
#include "Core/Rules/SichuanMahjong.h"
#include "Core/WinMatcher/RiichiShanten.h"
#include "Core/WinMatcher/SichuanWinMatcher.h"

namespace SichuanAI {

double EstimatedTeamScore(const CommonMahjongPlayer& View, int32 P,
                          const SichuanMahjongOptions& Config) {
    using Event = TranscriptEventType;
    const auto& Info = View.GameInfo;
    double Score = Info.PlayerPersistentStates[P].Score;
    if (!Config.bTeams || !Config.bDeferWinScoreDisclosure)
        return Score;

    const auto& Matcher = static_cast<const SichuanWinMatcher&>(View.GetWinMatcher());
    const int Partner = Config.Partner(Info.CommonData, P);
    for (const auto& Snapshot : View.WinSnapshot) {
        const auto& [Before, Index] = Snapshot;
        const auto& Win = View.Transcript[Index];
        if (Win.Type != Event::Win || !Win.ScoreChanges.empty())
            continue;
        const auto& Source = View.Transcript[Win.WinSourceIndex];
        const bool Draw = Source.Type == Event::Pick;
        const int Ally = Config.Partner(Before.CommonData, Win.Player);
        if (!Draw && Source.Player == Ally)
            continue;
        int Payers = 1;
        if (Draw) {
            Payers = 0;
            for (int I = 0; I < 4; ++I)
                if (I != Win.Player && I != Ally && !Before.PlayerStates[I].bSkipped)
                    ++Payers;
        }

        // Only public sets and the winning discard inform the hand estimate.
        // Three pungs suggest All Pungs. Four guarantee Golden Hook.
        const auto& Hand = Before.PlayerStates[Win.Player].Hand;
        const auto Sets = Hand.Exposures.size();
        const int Big = Config.BigHans != SichuanMahjongOptions::BigHan::Disabled;
        int Han = Hand.CountKongs();
        if (Sets >= 3) {
            Han += (Sets == 4 ? 2 : 1) + Big;
            const auto Suit = Hand.Exposures.front().Tiles.front().Suit;
            if ((Draw || Source.Tiles.front().Suit == Suit) &&
                std::ranges::all_of(Hand.Exposures,
                                    [Suit](const auto& A) { return A.Tiles.front().Suit == Suit; }))
                Han += 2 + Big;
        }
        if (Config.ConcealedHand && std::ranges::all_of(Hand.Exposures, [](const auto& A) {
                return A.Type == ExposureType::ConcealedKong;
            }))
            Han += Config.ConcealedHand + Big;
        const auto Payment = Matcher.ScoreWithWinBonuses(Win.Player, {.Han = Han}, &Snapshot);
        Score += (Win.Player == P || Win.Player == Partner ? 1. : -1.) * Payers * Payment.BaseScore;
    }
    return Score;
}

namespace {
using namespace RiichiHand;
using Rules = SichuanMahjongOptions;
using Event = TranscriptEventType;
using Suits = std::array<int, 3>;

// A player with two suits locked in sets cannot use the third. Otherwise
// an early run of discards is evidence for an abandoned suit, with less
// weight once the player starts discarding other suits too.
std::array<double, 3> SuitInterest(const FPlayerInfo& State) {
    Suits Locked{}, Early{};
    for (const auto& Set : State.Hand.Exposures)
        ++Locked[static_cast<int>(Set.Tiles.front().Suit)];
    const int SuitsUsed = std::ranges::count_if(Locked, [](int N) { return N > 0; });
    const auto& River = State.Discards.Tiles;
    const auto N = std::min<std::size_t>(6, River.size());
    for (std::size_t I = 0; I < N; ++I)
        ++Early[static_cast<int>(River[I].Suit)];
    std::array<double, 3> Result{};
    for (int S = 0; S < 3; ++S) {
        if (State.ExcludeSuit == S || (!Locked[S] && SuitsUsed == 2))
            continue;
        if (Locked[S])
            Result[S] = SuitsUsed == 1 && Locked[S] >= 2 ? 1.4 : 1;
        else if (State.ExcludeSuit >= 0)
            Result[S] = 1;
        else {
            const int Evidence = 2 * Early[S] - static_cast<int>(N);
            Result[S] = std::clamp(.8 - .18 * Evidence, .08, 1.);
        }
    }
    return Result;
}

struct Table {
    const Weights& Tuning;
    const Rules& Config;
    const CommonMahjongPlayer& View;
    int Player;
    Counts Unseen{};
    Suits Excluded{};
    Suits Exposed{};
    int Opponents = 0;
    int Active = 0;
    int Partner;
    int Remaining;
    std::array<double, 3> Threat{}, Help{};
    int MostSets = 0;
    bool Final = false, PartnerOut = false;
    double Balance = 0;
    bool Chase = false;
    bool Race = false;

    Table(const CommonMahjongPlayer& View, int P, const Counts& Held, const Weights& Tuning,
          const Rules& Config)
        : Tuning(Tuning), Config(Config), View(View), Player(P),
          Partner(Config.Partner(View.GameInfo.CommonData, P)),
          Remaining(View.GetNumRemainingTiles()) {
        for (int I = 0; I < 27; ++I)
            Unseen[I] = 4 - Held[I];
        const auto& Players = View.GameInfo.PlayerStates;
        if (Partner >= 0) {
            PartnerOut = Players[Partner].bSkipped;
            Final = View.GameInfo.CommonData.TotalGameIndex >= Config.Deals;
            if (Final)
                Balance = EstimatedTeamScore(View, P, Config);
        }
        for (int Other = 0; Other < static_cast<int>(Players.size()); ++Other) {
            const auto& State = Players[Other];
            if (!State.bSkipped)
                ++Active;
            if (Other != P && Other != Partner && !State.bSkipped) {
                ++Opponents;
                if (State.ExcludeSuit >= 0)
                    ++Excluded[State.ExcludeSuit];
            }
            if (Partner >= 0 && Other != P && !State.bSkipped) {
                const auto Interest = SuitInterest(State);
                const int Sets = ExposureCount(State.Hand);
                if (Other == Partner) {
                    if (Sets < 4)
                        Help = Interest;
                } else {
                    MostSets = std::max(MostSets, Sets);
                    for (int S = 0; S < 3; ++S)
                        Threat[S] += Interest[S] * (1 + .12 * Sets);
                }
            }
            // A claimed discard is already counted in the exposure.
            const auto& River = State.Discards;
            for (std::size_t I = 0; I < River.Tiles.size(); ++I)
                if (River.TileOrientations[I] != TileOrientation::Taken)
                    --Unseen[Index(River.Tiles[I])];
            for (const auto& Set : State.Hand.Exposures) {
                if (Other == P)
                    ++Exposed[static_cast<int>(Set.Tiles.front().Suit)];
                for (auto Tile : Set.Tiles)
                    if (const int I = Index(Tile); I >= 0)
                        --Unseen[I];
            }
        }
        // Each side displays the same balance on both seats. One point
        // received closes one point of our deficit to zero.
        Chase = Final && Balance < -(PartnerOut ? 1 : 2) && Config.MaxHan > 0;
        Race = Final && !Chase;
    }

    // Compare ordinary wins against the deficit, without assuming a future
    // last-tile or kong bonus. A draw charges each active opponent.
    double Recovery(const Counts& Complete, const FTranscriptEvent* Call) const {
        auto Hand = View.GameInfo.PlayerStates[Player].Hand;
        Hand.PureHand.clear();
        for (int I = 0; I < 27; ++I)
            Hand.PureHand.insert(Hand.PureHand.end(), Complete[I], TileAt(I));
        if (Call) {
            const auto Type = static_cast<CallType>(Call->Data.front());
            if (Type == CallType::SemiOpenKong) {
                auto& Set = Hand.Exposures.at(Call->Data[1]);
                Set.Type = ExposureType::SemiOpenKong;
                Set.Tiles.push_back(Call->Tiles.front());
                Set.OriginalTiles = Set.Tiles;
            } else {
                const auto Kind = Type == CallType::Pung       ? ExposureType::Pung
                                  : Type == CallType::OpenKong ? ExposureType::OpenKong
                                                               : ExposureType::ConcealedKong;
                Hand.Exposures.push_back(
                    {.Type = Kind, .Tiles = Call->Tiles, .OriginalTiles = Call->Tiles});
            }
        }
        const auto& Matcher = static_cast<const SichuanWinMatcher&>(View.GetWinMatcher());
        const auto Win = Matcher.ScoreHand(Player, Hand, -1);
        if (!Win)
            return 0;
        const int Ron = 1 << std::min(Win->Han, Config.MaxHan);
        const int Draw = Config.SelfDraw == Rules::Tsumo::ExtraPoint
                             ? Ron + 1
                             : 1 << std::min(Win->Han + 1, Config.MaxHan);
        const auto Utility = [&](int Gain) {
            return std::min(1., Gain / -Balance) + (Gain + Balance > 0 ? .5 : 0.);
        };
        return (Utility(Ron) + Utility(Draw * Opponents)) / 2;
    }

    double Support(int I) const {
        if (Partner < 0 || PartnerOut || Unseen[I] < 2 || !Remaining)
            return 0;
        // Feed potential pungs and kongs only when opponents are unlikely
        // to use the tile. Do not break a whole group just to help.
        const double Edge = Help[I / 9] - Threat[I / 9];
        return std::max(0., Edge) * (Unseen[I] == 3 ? 10 : 5);
    }

    double Danger(int I) const {
        const int Threats = Opponents - Excluded[I / 9];
        // Three other copies still unaccounted for can be a concealed pung.
        // Even a fourth visible copy can still complete a sequence.
        const int Risk = 1 + Unseen[I] + (Unseen[I] == 3 && Remaining > 0 ? 3 : 0);
        if (Partner >= 0)
            return Threat[I / 9] * Risk * (Remaining <= 12 ? 1.5 : Remaining <= 24 ? 1. : .5);
        return Threats * Risk * (Remaining <= 12 ? 3 : Remaining <= 24 ? 2 : 1) / 2;
    }
};

int Distance(const Counts& Hand, int Exposed) {
    int Best = Shanten(Hand, Exposed);
    if (!Exposed) {
        // Sichuan allows a quad to supply two pairs.
        int Pairs = 0;
        for (int N : Hand)
            Pairs += N / 2;
        Best = std::min(Best, 6 - Pairs);
    }
    return Best;
}

double Value(Counts Hand, const Suits& Exposed, int Void, const Table& Board,
             const FTranscriptEvent* Call = nullptr) {
    int ToClear = 0;
    if (Void >= 0) {
        const auto First = Hand.begin() + 9 * Void;
        ToClear = std::accumulate(First, First + 9, 0);
        std::fill_n(First, 9, 0);
    }
    const int Sets = std::accumulate(Exposed.begin(), Exposed.end(), 0);
    const int Steps = std::max(Distance(Hand, Sets), ToClear);
    // Retain tenpai even when a different discard looks considerably safer.
    double Score = -100 * Steps + (Steps == 0 ? 200 : 0);
    // A flower pig pays even with a safe discard. Budget two spare turns
    // for skipped draws and drawing back into the suit we need to clear.
    if (ToClear && Board.Tuning.Clear > 0) {
        const int Turns = Board.Remaining / Board.Active;
        const int Shortfall = std::max(0, ToClear + 2 - Turns);
        Score -= Board.Tuning.Clear * (8 * ToClear + 400 * Shortfall);
    }
    int PairValue = 0;
    int Pairs = 0, Pungs = Sets, BestSuit = 0;
    for (int S = 0; S < 3; ++S) {
        int Total = 3 * Exposed[S];
        const int Supply = Board.Excluded[S];
        for (int I = 9 * S; I < 9 * S + 9; ++I) {
            const int N = Hand[I];
            if (!N)
                continue;
            Total += N;
            Pairs += N / 2;
            Pungs += N >= 3;
            if (N >= 2)
                PairValue += 6 + std::min(Board.Unseen[I], 2) * (2 + Supply);
            if (N >= 3)
                PairValue += 7 + (Board.Unseen[I] ? 5 + Supply : 0);
            if (N == 4)
                PairValue += 6;
            if (I % 9 < 8 && Hand[I + 1])
                Score += 4;
            if (I % 9 < 7 && Hand[I + 2])
                Score += 2;
        }
        if (Exposed[S] == Sets)
            BestSuit = std::max(BestSuit, Total);
        // As we approach tenpai, require a correspondingly closer flush.
        // A mixed hand already in tenpai cannot win as a flush on this wait.
        if (Exposed[S] == Sets && Total >= std::max(7, 13 - 2 * Steps))
            Score += Board.Tuning.Flush * (Total - 6) * (2 + 3 * Supply);
    }
    if (Board.Chase) {
        // A large deficit makes it worth spending an extra turn to keep
        // a flush, seven pairs or an all-pung route. Ease off near the wall.
        const double Urgency =
            std::min(1., -Board.Balance / 5.) * std::min(1., Board.Remaining / 16.);
        const int Flush = 43 * std::max(0, BestSuit - 8);
        const int Seven = Sets ? 0 : 46 * std::max(0, Pairs - 2);
        const int Triplets = 28 * std::max(0, 2 * Pungs + Pairs - 5);
        Score += Urgency * std::max({Flush, Seven, Triplets});
    }
    // When racing, prefer shapes with many ways to advance. This also
    // distinguishes two otherwise equivalent pungs before tenpai.
    const bool CompareImprovements = Board.Partner >= 0 && !Board.Chase && !ToClear && Steps > 0 &&
                                     Steps <= 2 && Board.Remaining >= 6;
    const bool CompareWaits = Steps == 0 && Board.Tuning.Wait > 0;
    if ((CompareImprovements || CompareWaits) &&
        std::accumulate(Hand.begin(), Hand.end(), 3 * Sets) == 13) {
        int Outs = 0;
        double Recovery = 0;
        for (int I = 0; I < 27; ++I) {
            if (I / 9 == Void || Board.Unseen[I] <= 0)
                continue;
            ++Hand[I];
            if (Distance(Hand, Sets) < Steps) {
                Outs += Board.Unseen[I];
                if (Board.Chase && CompareWaits)
                    Recovery += Board.Unseen[I] * Board.Recovery(Hand, Call);
            }
            --Hand[I];
        }
        if (CompareImprovements) {
            Score += (Board.Race ? 1.8 : 1.1) * std::min(Outs, 36);
        } else {
            if (Board.Chase && Outs)
                Score += 95 * (Recovery / Outs - 1.);
            const double Width = Board.Race ? 2.5 : Board.Partner >= 0 ? 1.7 : 1.;
            Score += Board.Tuning.Wait * Width * std::min(Outs, 12) *
                     std::min(1.0, Board.Remaining / 12.0);
        }
        if (CompareWaits && Board.Partner >= 0 && !Outs && Board.Remaining >= 12)
            Score -= 230;
    }
    return Score + Board.Tuning.Pairs * PairValue;
}

// Greedily remove the least useful tile, recomputing connections after
// each removal. Compare just one proposed exchange per eligible suit.
std::optional<FTranscriptEvent> Exchange(const FHand& Hand, int P, const Counts& Held,
                                         const CharlestonRoundOptions& Options,
                                         const Table& Board) {
    std::optional<FTranscriptEvent> Best;
    double BestValue = std::numeric_limits<double>::lowest();
    for (int S = 0; S < (Options.bSameSuit ? 3 : 1); ++S) {
        auto After = Held;
        FTranscriptEvent E{.Type = Event::CharlestonDiscard, .Player = P};
        for (int N = 0; N < Options.ExchangeCount; ++N) {
            int Lowest = 100, Drop = -1;
            for (int I = 0; I < 27; ++I) {
                if (!After[I] || (Options.bSameSuit && I / 9 != S))
                    continue;
                int Keep = 7 * (After[I] - 1);
                for (int D : {-2, -1, 1, 2})
                    if (I % 9 + D >= 0 && I % 9 + D < 9 && After[I + D])
                        Keep += std::abs(D) == 1 ? 3 : 1;
                if (Keep < Lowest) {
                    Lowest = Keep;
                    Drop = I;
                }
            }
            if (Drop < 0)
                break;
            --After[Drop];
        }
        auto Keep = After;
        for (auto Tile : Hand.PureHand) {
            const int I = Index(Tile);
            if (Keep[I] > 0)
                --Keep[I];
            else
                E.Tiles.push_back(Tile);
        }
        if (static_cast<int>(E.Tiles.size()) != Options.ExchangeCount)
            continue;
        const double Score = Value(After, {}, -1, Board);
        if (Score > BestValue) {
            BestValue = Score;
            Best = std::move(E);
        }
    }
    return Best;
}

// Estimate the chance of seeing at least one out in a limited number of draws.
double Chance(int Outs, int Unknown, int Draws) {
    double Miss = 1;
    for (int I = 0; I < Draws && Unknown > 0; ++I, --Unknown)
        Miss *= std::max(0, Unknown - Outs) / double(Unknown);
    return 1 - Miss;
}

int KongRefund(const CommonMahjongPlayer& View, int P) {
    FTranscriptEvent Call{.Type = Event::Call,
                          .Player = P,
                          .Data = {static_cast<int32>(CallType::Ron)},
                          .WinSourceIndex = static_cast<int32>(View.Transcript.size()) - 1};
    // In doubles a refund is the same for one or several winners.
    View.GetWinMatcher().ScoreCall(Call, std::array{P});
    return Call.ScoreChanges.empty() ? 0 : Call.ScoreChanges[P];
}

bool PassPartnerRon(const CommonMahjongPlayer& View, int P, const Table& Board) {
    const auto& Log = View.Transcript;
    // Do not rob our partner or undo their kong income for a zero-point Ron.
    // On the final discard staying tenpai can earn wall payments.
    if (Log.back().Type != Event::Discard || !Board.Remaining)
        return true;
    if (KongRefund(View, P) < 0)
        return true;
    if (Board.Final && Board.Balance < 0)
        return true;

    const auto& State = View.GameInfo.PlayerStates[P];
    int Outs = 0;
    for (auto Tile : View.GetWinMatcher().GetWaitingTilesInForm(State.Hand))
        if (static_cast<int>(Tile.Suit) != State.ExcludeSuit)
            Outs += std::max(0, Board.Unseen[Index(Tile)]);
    // Going out saves one payment on each subsequent enemy self-draw.
    // With a live wait we usually prefer another chance to score.
    const bool Threat = Board.MostSets >= 3 || Board.Remaining <= 18;
    const bool Protect = Board.Final && Board.Balance > 0;
    if (!Threat && !Protect)
        return true;
    const int Limit = 1 + (Board.MostSets >= 3) + Protect;
    return Outs > Limit;
}

bool PassRon(const CommonMahjongPlayer& View, int P, const Counts& Held, const Table& Board,
             const Rules& Config) {
    if (Board.Partner >= 0) {
        if (View.Transcript.back().Player == Board.Partner)
            return PassPartnerRon(View, P, Board);
        if (Board.Final) {
            const auto Win = View.GetWinMatcher().ScoreWin(P);
            if (Win && Board.Balance + Win->BaseScore + KongRefund(View, P) >= 0)
                return false;
            // Closing the deal here would lock in a loss. Try for a
            // higher self-draw payment or a kong while there is time.
            if (Board.PartnerOut)
                return Board.Remaining >= Board.Active;
        }
        if (Board.PartnerOut)
            return false; // Finish the deal before another opponent can score.
    }
    if (!Board.Tuning.PassRon || Board.Remaining < 18 || Board.Opponents < 2 ||
        View.Transcript.back().Type != Event::Discard)
        return false;
    const auto& Matcher = View.GetWinMatcher();
    const auto Ron = Matcher.ScoreWin(P);
    if (!Ron)
        return false;
    for (const auto& Pattern : Ron->Patterns)
        if (Pattern.PatternId == ToPatternID(SichuanPattern::KongDealIn) ||
            Pattern.PatternId == ToPatternID(SichuanPattern::EarthlyWin))
            return false; // The immediate bonus and any kong transfer can expire.

    const auto& State = View.GameInfo.PlayerStates[P];
    int Outs = 0;
    Counts Winning{};
    double DrawPoints = 0;
    for (auto Tile : Matcher.GetWaitingTilesInForm(State.Hand)) {
        const int Left = Board.Unseen[Index(Tile)];
        if (Left <= 0 || static_cast<int>(Tile.Suit) == State.ExcludeSuit)
            continue;
        auto Hand = State.Hand;
        Hand.PureHand.push_back(Tile);
        SortHand(Hand);
        const auto Win = Matcher.ScoreWin(P, Hand, Tile);
        if (!Win)
            continue;
        const bool ExtraHan = Config.SelfDraw == Rules::Tsumo::ExtraHan;
        const int Payment =
            ExtraHan ? 1 << std::min(Config.MaxHan, Win->Han + 1) : Win->BaseScore + 1;
        Winning[Index(Tile)] = 1;
        Outs += Left;
        DrawPoints += Left * double(Payment) * Board.Opponents;
    }
    if (Outs < 4)
        return false;

    // Discount later opportunities as rivals go out. A missed-Ron restriction
    // also removes opportunities before our next draw.
    const int Unknown = std::accumulate(Board.Unseen.begin(), Board.Unseen.end(), 0);
    const int Draws = std::min(9, Board.Remaining / Board.Active);
    const double Self = Chance(Outs, Unknown, Draws);
    int Offers = Draws * Board.Opponents / 3;
    if (Config.HuriTen != Rules::RecentRound::Disabled)
        Offers = std::max(0, Offers - 1);
    const double LaterRon = (1 - Self) * Chance(Outs, Unknown, Offers);
    double Continuation = Self * DrawPoints / Outs + LaterRon * Ron->BaseScore;
    for (int I = 0; I < 27; ++I)
        if (Held[I] == 3 && Board.Unseen[I] == 1 && !Winning[I])
            Continuation += Chance(1, Unknown, Draws) * Config.ConcealedKong * Board.Opponents;
    // Require a margin for deal-in risk and losing payers to earlier wins.
    const double Margin = Board.Partner < 0 ? 1.55 : Board.Chase ? .75 : 1.;
    return Board.Tuning.PassRon * Continuation > Margin * Ron->BaseScore + .5;
}
} // namespace

std::optional<FTranscriptEvent> Choose(const CommonMahjongPlayer& View, int32 P,
                                       MahjongFrontend::Command Cmd, const Rules& Config,
                                       const Weights& Tuning) {
    using Command = MahjongFrontend::Command;
    if (Cmd == Command::None || Cmd == Command::CancelReady)
        return {};
    if (Cmd == Command::ReadyForGameEnd)
        return FTranscriptEvent{.Type = Event::GameEndOk, .Player = P};
    const auto& State = View.GameInfo.PlayerStates[P];
    const auto& Hand = State.Hand;
    const auto Held = CountTiles(Hand.PureHand);
    const Table Board(View, P, Held, Tuning, Config);
    if (Cmd == Command::ReadyForExchange) {
        const auto Options = View.GetExchangeOptions(P);
        return Options ? Exchange(Hand, P, Held, *Options, Board) : std::nullopt;
    }

    double Best = std::numeric_limits<double>::lowest();
    std::optional<FTranscriptEvent> Action;
    auto Consider = [&](const FTranscriptEvent& E, double Score) {
        if (Score > Best) {
            Best = Score;
            Action = E;
        }
    };
    if (Cmd == Command::ReadyForSuit) {
        for (const auto& E : View.GetCharlestonChoices(P))
            Consider(E, Value(Held, {}, E.Data.front(), Board));
        return Action;
    }
    const auto Calls = View.GetAllowedCalls();
    for (const auto& [Type, Choices] : Calls) {
        if (Type == CallType::Ron && PassRon(View, P, Held, Board, Config))
            return FTranscriptEvent{.Type = Event::Pass, .Player = P};
        if (Type == CallType::Tsumo && Board.Final && Board.PartnerOut &&
            Board.Remaining >= Board.Active) {
            const auto Win = View.GetWinMatcher().ScoreWin(P);
            if (Win && Board.Balance + Board.Opponents * Win->BaseScore < 0)
                continue;
        }
        if (IsWinDeclaration(Type))
            return Choices.Calls.front().Event;
    }

    int Void = State.ExcludeSuit;
    if (Void < 0) {
        double Highest = std::numeric_limits<double>::lowest();
        for (int S = 0; S < 3; ++S) {
            if (Board.Exposed[S])
                continue;
            const double Score = Value(Held, Board.Exposed, S, Board);
            if (Score > Highest) {
                Highest = Score;
                Void = S;
            }
        }
    }
    const auto DiscardValue = [&](Counts After, const Suits& Sets, int I,
                                  const FTranscriptEvent* Call = nullptr) {
        --After[I];
        const double Caution = Board.Partner < 0 ? 1. : Board.Final && Board.Balance > 0 ? 1.8 : .6;
        // In doubles the missing suit is usually a plan. If either discard
        // clears a suit, compare both resulting hands on equal terms.
        int Missing = Void;
        if (Board.Partner >= 0 && State.ExcludeSuit < 0 && !Sets[I / 9]) {
            const auto First = After.begin() + 9 * (I / 9);
            if (std::all_of(First, First + 9, [](int N) { return !N; }))
                Missing = I / 9;
        }
        return Value(After, Sets, Missing, Board, Call) + (I / 9 == Missing ? 2 : 0) +
               Board.Support(I) - Caution * Tuning.Caution * Board.Danger(I);
    };
    if (Cmd == Command::ReadyForCall) {
        Consider({.Type = Event::Pass, .Player = P}, Value(Held, Board.Exposed, Void, Board));
    } else {
        for (const auto& D : View.GetValidDiscards(P))
            Consider(D.Event, DiscardValue(Held, Board.Exposed, Index(D.Event.Tiles.front())));
    }

    for (const auto& [Type, Choices] : Calls) {
        if (IsWinDeclaration(Type))
            continue;
        for (const auto& Choice : Choices.Calls) {
            const auto& E = Choice.Event;
            const int I = Index(E.Tiles.front());
            if (I / 9 == Void)
                continue;
            auto After = Held;
            auto Sets = Board.Exposed;
            if (Type == CallType::Pung) {
                After[I] -= 2;
                ++Sets[I / 9];
                for (int J = 0; J < 27; ++J) {
                    if (!After[J])
                        continue;
                    if (Config.bRequireExcludedSuitFirst && State.ExcludeSuit >= 0 &&
                        J / 9 != Void &&
                        std::any_of(After.begin() + 9 * Void, After.begin() + 9 * Void + 9,
                                    [](int N) { return N > 0; }))
                        continue;
                    const int Upgrade = Board.Unseen[I] > 0 && Config.AddedKong > 0 ? 5 : 0;
                    Consider(E, DiscardValue(After, Sets, J, &E) +
                                    Tuning.Pung * (8 + Upgrade + (Board.Race ? 5 : 0)));
                }
            } else if (IsKongCall(Type)) {
                const bool Added = Type == CallType::SemiOpenKong;
                After[I] -= Added ? 1 : Type == CallType::OpenKong ? 3 : 4;
                if (!Added)
                    ++Sets[I / 9];
                int Points = Config.OpenKong;
                if (Added) {
                    const auto Draw = View.GetLastPickedTiles();
                    const bool Immediate =
                        std::find(Draw.begin(), Draw.end(), E.Tiles[0]) != Draw.end();
                    Points =
                        (Immediate ? Config.AddedKong : Config.DelayedAddedKong) * Board.Opponents;
                } else if (Type == CallType::ConcealedKong) {
                    Points = Config.ConcealedKong * Board.Opponents;
                } else if (Board.Partner >= 0 && View.Transcript.back().Player == Board.Partner) {
                    Points = 0;
                }
                Consider(E, Value(After, Sets, Void, Board, &E) + 23 +
                                (Board.Chase ? 12 : 4) * std::min(Points, 8));
            }
        }
    }
    return Action;
}
} // namespace SichuanAI
