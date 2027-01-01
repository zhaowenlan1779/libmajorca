#include <algorithm>
#include <bit>
#include "Core/Rules/TwoHandMCR.h"

namespace {
using E = TranscriptEventType;
using C = CallType;
constexpr int Ron = static_cast<int>(C::Ron);
constexpr int Tsumo = static_cast<int>(C::Tsumo);
bool HasBit(int32 Mask, std::size_t I) {
    return (Mask & (1 << I)) != 0;
}
int SetCount(const FHand& H) {
    return static_cast<int>(std::ranges::count_if(H.Exposures, [](const auto& A) {
        return A.Type != ExposureType::Flowers;
    }));
}
} // namespace

int TwoHandMatcher::Wins(int32 Player) const {
    return static_cast<int>(std::ranges::count_if(History, [&](const auto& H) {
        return H.Player == Player && H.Number;
    }));
}

bool TwoHandMatcher::AllowsCall(int32 Player, C Type) const {
    if (View.Transcript.empty())
        return true;
    const auto& Last = View.Transcript.back();
    if (Last.Type == E::Call && Type == C::Flower && !View.IsOpeningFlowers())
        return false;
    if (Last.Type == E::Chonbo)
        return false;
    if (Last.Type == E::Win) {
        if (Wins(Player) == 2 || Player != Last.Player)
            return false;
        if (Type != C::Tsumo && Last.Data.front() == Ron)
            return false;
    }
    if (Type == C::Chow || Type == C::Pung || Type == C::OpenKong || Type == C::ConcealedKong)
        return SetCount(View.GameInfo.PlayerStates[Player].Hand) < (Wins(Player) ? 4 : 8);
    return true;
}

bool TwoHandMatcher::IsTsumo() const {
    return SelfDraw ? *SelfDraw : WinMatcher::IsTsumo();
}

int32 TwoHandMatcher::Source(int32 Player, C Type) const {
    if (View.Transcript.empty() || !AllowsCall(Player, Type))
        return -1;
    const auto& Last = View.Transcript.back();
    const int32 Index = static_cast<int32>(View.Transcript.size()) - 1;
    if (Type == C::Ron)
        return IsRonAllowed(Player) ? Index : -1;
    if (Type != C::Tsumo || View.NextDiscardPlayer != Player || Last.Player != Player)
        return -1;
    if (Last.Type == E::Pick)
        return Index;
    if (Last.Type != E::Win)
        return -1; // In particular, never allow Tsumo after Chow or Pung.
    return View.HasDrawnTile(Player) ? Last.WinSourceIndex : Index;
}

std::optional<MCRClaim> TwoHandMatcher::Select(const FTranscriptEvent& Call) const {
    if (Call.Data.size() != 3 || !Call.Tiles.empty() || Call.bIsLastPickedTile ||
        (Call.Data[0] != Ron && Call.Data[0] != Tsumo) || Call.Player < 0 ||
        static_cast<std::size_t>(Call.Player) >= View.GameInfo.PlayerStates.size())
        return {};
    const auto Index = Source(Call.Player, static_cast<C>(Call.Data.front()));
    if (Index < 0 || (Call.WinSourceIndex >= 0 && Call.WinSourceIndex != Index))
        return {};
    const auto& Event = View.Transcript[Index];
    const auto& Pool = View.GameInfo.PlayerStates[Call.Player].Hand;
    const auto Loose = Call.Data[1], Exposed = Call.Data[2];
    if (Pool.PureHand.size() > 28 || Pool.Exposures.size() > 9 ||
        Loose < 0 || Exposed < 0 || Loose >> Pool.PureHand.size() ||
        Exposed >> Pool.Exposures.size())
        return {};
    MCRClaim Claim{.Ron = Call.Data[0] == Ron};
    for (std::size_t I = 0; I < Pool.PureHand.size(); ++I) {
        if (!HasBit(Loose, I))
            continue;
        if (Pool.PureHand[I].Suit == TileSuit::Flower)
            return {};
        Claim.Hand.PureHand.push_back(Pool.PureHand[I]);
        if (!Claim.Ron && Event.Type == E::Pick && I + 1 == Pool.PureHand.size())
            Claim.Last = Pool.PureHand[I];
    }
    for (std::size_t I = 0; I < Pool.Exposures.size(); ++I) {
        const auto& A = Pool.Exposures[I];
        if (A.Type == ExposureType::Flowers && HasBit(Exposed, I))
            return {};
        if (A.Type == ExposureType::Flowers || HasBit(Exposed, I))
            Claim.Hand.Exposures.push_back(A);
    }
    if (Claim.Ron) {
        Claim.Last = Event.Tiles.back();
        Claim.Hand.PureHand.push_back(*Claim.Last);
    }
    if (Claim.Hand.PureHand.size() + 3 * SetCount(Claim.Hand) != 14)
        return {};
    return Claim;
}

bool TwoHandMatcher::Valid(const FTranscriptEvent& Call) const {
    auto Claim = Select(Call);
    if (!Claim)
        return false;
    SortHand(Claim->Hand);
    return IsWinningInForm(Claim->Hand);
}

int TwoHandMatcher::VisibleCopies(const FTile& Tile) const {
    int Count = MCRWinMatcher::VisibleCopies(View.GameInfo, Tile);
    for (const auto& Result : History) {
        if (!Result.Number)
            continue;
        Count += VisibleSets(Result.Hand, Tile);
        // The first hand's loose tiles were private when the retained draw was taken.
        if (View.Transcript.back().Type == E::Win && &Result == &History.back())
            continue;
        for (const auto& T : Result.Hand.PureHand)
            Count += IsSameSuitRank(Tile, T);
    }
    return Count;
}

std::optional<WinningCombination> TwoHandMatcher::Evaluate(
    const FTranscriptEvent& Call, std::optional<std::span<const int32>> Names) const {
    auto Claim = Select(Call);
    if (!Claim)
        return {};
    const auto Index = Source(Call.Player, static_cast<C>(Call.Data[0]));
    auto Snapshot = std::pair{View.GameInfo, static_cast<std::size_t>(Index + 1)};
    auto& P = Snapshot.first.PlayerStates[Call.Player];
    // Concealment is local to the selected hand, visibility is table-wide.
    SortHand(Claim->Hand);
    P.Hand = Claim->Hand;
    SelfDraw = !Claim->Ron;
    SCOPE_EXIT({ SelfDraw.reset(); });
    if (Names) {
        WinSnapshot = &Snapshot;
        SCOPE_EXIT({ WinSnapshot = nullptr; });
        return MatchDeclaration(Call.Player, P.Hand, Claim->Last, *Names);
    }
    return ScoreWin(Call.Player, P.Hand, Claim->Last, false, &Snapshot);
}

std::optional<WinningCombination> TwoHandMatcher::ScoreDeclaration(std::span<const int32> Names) const {
    return Locked ? Evaluate(*Locked, Names) : std::nullopt;
}

std::vector<int32> TwoHandMatcher::BestDeclaration() const {
    if (Locked)
        if (auto Win = Evaluate(*Locked))
            return DeclarationNames(*Win);
    return {};
}

void TwoHandMatcher::VisitCandidates(int32 Player, C Type,
    const std::function<bool(const FTranscriptEvent&)>& Visit) const {
    const int32 Index = Source(Player, Type);
    if (Index < 0)
        return;
    const auto& Event = View.Transcript[Index];
    const auto& Pool = View.GameInfo.PlayerStates[Player].Hand;
    Search(Pool, Type == C::Ron ? std::optional{Event.Tiles.back()} : std::nullopt,
           Event.Type == E::Pick, [&](MCRSelection S) {
        return Visit({.Type = E::Call, .Player = Player,
                      .Data = {static_cast<int32>(Type), S.Loose, S.Exposed}});
    });
}

std::optional<FTranscriptEvent> TwoHandMatcher::Find(int32 Player, C Type) const {
    std::optional<FTranscriptEvent> Found;
    VisitCandidates(Player, Type, [&](const FTranscriptEvent& Call) {
        if (!Valid(Call))
            return false;
        Found = Call;
        return true;
    });
    return Found;
}

AllowedEvents TwoHandWinCall::GetAllowedEvents(int32 Player, const FHand& H) const {
    if (!CheckCall(Player, H))
        return {};
    return {{{.Event = {.Type = E::Call, .Player = Player, .Data = {static_cast<int32>(Type)}}}}};
}

bool TwoHandWinCall::ValidateCall(const FTranscriptEvent& Call) const {
    return Call.Type == E::Call && !Call.Data.empty() && Call.Data[0] == static_cast<int32>(Type) &&
           Matcher.Valid(Call);
}

std::vector<int32> TwoHandMatcher::CalculateScoreChanges(const FTranscriptEvent& Call,
                                                        const WinningCombination& Score) const {
    std::vector<int32> Changes(Config.Seats);
    Changes[Call.Player] = (1 + Wins(Call.Player)) * (Config.BasePayment + Score.BaseScore);
    return Changes;
}

FTranscriptEvent TwoHandMatcher::Settlement(const FTranscriptEvent& Call,
                                            const WinningCombination& Score) const {
    const auto Claim = Select(Call).value();
    const bool Won = MeetsMinimum(Score);
    // Publish the loose faces (winning tile last), selected exposure mask
    // and concealed kong identities. Never publish private pool positions.
    FTranscriptEvent Out{.Type = Won ? E::Win : E::Chonbo,
                         .Player = Call.Player, .Tiles = Claim.Hand.PureHand,
                         .Data = {Call.Data[0], Call.Data[2],
                                  static_cast<int32>(Claim.Hand.PureHand.size())},
                         .ScoreChanges = Won ? CalculateScoreChanges(Call, Score)
                                             : GetChonboScoreChanges(Call.Player),
                         .bIsLastPickedTile = Won && !Claim.Ron && Claim.Last.has_value(),
                         .WinSourceIndex = Call.WinSourceIndex};
    for (const auto& A : Claim.Hand.Exposures)
        if (A.Type == ExposureType::ConcealedKong)
            Out.Tiles.push_back(A.Tiles.front());
    for (const auto& Fan : Score.Patterns) {
        Out.Data.push_back(Fan.PatternId);
        Out.Data.push_back(Fan.BaseScore);
    }
    return Out;
}

void TwoHandMatcher::BeforeEvent(const FTranscriptEvent& Event, std::optional<int32>) {
    if (Event.Type == E::GameStart) {
        History.clear();
        Locked.reset();
    }
}

bool TwoHandMatcher::ApplySettlement(const FTranscriptEvent& Event, std::optional<int32> Observer) {
    if (Event.Type == E::Call && IsWinDeclaration(static_cast<C>(Event.Data.front()))) {
        if (!Observer || *Observer == Event.Player)
            Locked = Event;
        return true;
    }
    if (Event.Type != E::Win && Event.Type != E::Chonbo)
        return false;
    Locked.reset();
    const auto& Source = View.Transcript[Event.CheckedWinSourceIndex(View.Transcript.size())];
    const bool Won = Event.Type == E::Win;
    const bool Take = Event.Data.front() == Ron;
    const auto Count = Event.Data[2];
    MCRSettlement Entry{.Player = Event.Player, .From = Take ? Source.Player : -1,
                        .Award = Event.ScoreChanges[Event.Player],
                        .Number = Won ? Wins(Event.Player) + 1 : 0,
                        .HasWinningTile = Take || Event.bIsLastPickedTile};
    for (std::size_t I = 3; I + 1 < Event.Data.size(); I += 2) {
        Entry.Score.Patterns.push_back({Event.Data[I], Event.Data[I + 1]});
        Entry.Score.BaseScore += Event.Data[I + 1];
    }
    auto& Pool = View.GameInfo.PlayerStates[Event.Player].Hand;
    Entry.Hand.PureHand.assign(Event.Tiles.begin(), Event.Tiles.begin() + Count);
    auto Hidden = Event.Tiles.begin() + Count;
    for (std::size_t I = 0; I < Pool.Exposures.size(); ++I) {
        auto A = Pool.Exposures[I];
        if (A.Type != ExposureType::Flowers && !HasBit(Event.Data[1], I))
            continue;
        if (A.Type == ExposureType::ConcealedKong) {
            A.Tiles.assign(4, *Hidden++);
            A.OriginalTiles = A.Tiles;
        }
        Entry.Hand.Exposures.push_back(std::move(A));
    }
    History.emplace_back(std::move(Entry));
    if (!Won) {
        ++View.GameInfo.PlayerPersistentStates[Event.Player].Chonbo;
        return true;
    }
    if (Take && Source.Type == E::Discard)
        View.GameInfo.PlayerStates[Source.Player].Discards.TileOrientations.back() = TileOrientation::Taken;
    if (Event.bIsLastPickedTile)
        Pool.PureHand.pop_back();
    for (int I = 0; I < Count - Take - Event.bIsLastPickedTile; ++I)
        TileVisibility{Observer}.RemoveFromHand(Pool, Event.Player, Event.Tiles[I]);
    for (int I = static_cast<int>(Pool.Exposures.size()) - 1; I >= 0; --I)
        if (HasBit(Event.Data[1], I))
            Pool.Exposures.erase(Pool.Exposures.begin() + I);
    View.NextDiscardPlayer = History.back().Number == 1 ? Event.Player : -1;
    View.NextPickPlayer = -1;
    View.bNextPickFromBack = false;
    return true;
}

const TwoHandMatcher& TwoHandGame::Matcher() const {
    return static_cast<const TwoHandMatcher&>(GetWinMatcher());
}

int32 TwoHandGame::GetStartingHandSize(int32 Player) const {
    return Player == GetStartingPlayer() ? 28 : 27;
}

void TwoHandGame::ResolvePendingCalls() {
    if (!PendingWins.empty() || PendingCalls.empty())
        return;
    auto& First = PendingCalls.front();
    if (First.Responses.empty() || First.Responses.front().Data[0] != Ron)
        return CommonMahjong::ResolvePendingCalls();
    if (!First.Calls.empty())
        return;
    // Keep the lower groups until a claim actually qualifies. On a false
    // Ron another player can still claim the original discard.
    PendingWins = std::move(First.Responses);
    PendingCalls.erase(PendingCalls.begin());
}

void TwoHandGame::ProcessPendingWins() {
    while (!PendingWins.empty()) {
        if (PendingWins.front().WinSourceIndex < 0) {
            if (PendingWins.size() > 1)
                std::ranges::sort(PendingWins, [&](const auto& A, const auto& B) {
                    return WinPrecedes(A.Player, B.Player);
                });
            for (auto& Call : PendingWins)
                Call.WinSourceIndex = Matcher().Source(Call.Player, static_cast<C>(Call.Data[0]));
        }
        const auto& Call = PendingWins.front();
        auto Public = Call;
        Public.Data.resize(1);
        PublishEvent(Call, Public);
        if (Matcher().RequiresDeclaration())
            return;
        Resolve(Matcher().Evaluate(Call).value());
    }
}

void TwoHandGame::Resolve(const WinningCombination& Score) {
    auto Result = Matcher().Settlement(PendingWins.front(), Score);
    PendingWins.erase(PendingWins.begin());
    if (Result.Type == E::Chonbo) {
        PublishEvent(Result);
        ResolvePendingCalls();
        return;
    }
    if (Options.ShouldDiscloseAfterResolution()) {
        for (auto& Call : PendingWins)
            PreemptedCalls.push_back(std::move(Call));
        for (auto& Group : PendingCalls)
            for (auto& Response : Group.Responses)
                PreemptedCalls.push_back(std::move(Response));
    }
    PendingWins.clear();
    PendingCalls.clear();
    PublishPreemptedCalls();
    PublishEvent(Result);
    if (Matcher().Wins(Result.Player) == 2)
        Parent.OnGameEnd({.Type = E::GameEnd, .Data = {static_cast<int32>(GameEndReason::Normal)}});
}

bool TwoHandGame::ProcessInput(int32 Player, FTranscriptEvent Event) {
    if (PendingWins.empty())
        return CommonMahjong::ProcessInput(Player, std::move(Event));
    if (Event.Player != Player || Player < 0 || static_cast<std::size_t>(Player) >= Options.NumPlayers)
        return false;
    if (Player != PendingWins.front().Player) {
        // A lower-priority response may race the manual scoring prompt.
        if (Event.Type == E::Pass && Event.Data.empty() && Event.Tiles.empty())
            return HandlePass(Player);
        if (Event.Type != E::Call || NextDiscardPlayer >= 0)
            return false;
        Event.ScoreChanges.clear();
        Event.WinSourceIndex = -1;
        Event.bDisqualifiesPlayer = false;
        return HandleCall(Player, std::move(Event));
    }
    if (Event.Type != E::DeclarePatterns || !Event.Tiles.empty() || Event.bIsLastPickedTile)
        return false;
    const auto Win = Matcher().ScoreDeclaration(Event.Data);
    if (!Win)
        return false;
    Resolve(*Win);
    if (!PendingWins.empty())
        ProcessPendingWins();
    if (PendingWins.empty() && State == GameState::Playing)
        ContinueTurn();
    return true;
}
