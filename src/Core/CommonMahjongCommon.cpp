// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <stdexcept>
#include "Core/Calls/Call.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/WinMatcher/WinMatcher.h"

MahjongGameView::~MahjongGameView() = default;

// A Charleston leaves the opening Pick in the play transcript for Tsumo,
// but the exchanged hand no longer has a distinguished last draw.
static bool LastPickWasExchange(const MahjongGameView& View) {
    for (auto It = View.FullTranscript.rbegin(); It != View.FullTranscript.rend(); ++It) {
        if (It->Type == TranscriptEventType::Pick)
            return false;
        if (It->Type == TranscriptEventType::CharlestonPick)
            return true;
    }
    return false;
}

std::vector<FTile> MahjongGameView::GetLastPickedTiles(CallType SkipCallType) const {
    for (auto It = Transcript.rbegin(); It != Transcript.rend(); ++It) {
        if (It->Type == TranscriptEventType::Pick)
            return LastPickWasExchange(*this) ? std::vector<FTile>{} : It->Tiles;
        if (It->Type == TranscriptEventType::Call &&
            It->Data.front() != static_cast<int32>(SkipCallType))
            break;
    }
    return {};
}

const FTranscriptEvent* MahjongGameView::GetDiscardSource(int32 Player) const {
    auto It = Transcript.rbegin();
    if (It != Transcript.rend() && It->Player == Player &&
        It->Type == TranscriptEventType::CallFirstPhase && !It->Data.empty() &&
        It->Data.front() == static_cast<int32>(CallType::Riichi)) {
        ++It;
    }
    // A partial win can leave the original draw for the next decision.
    if (It != Transcript.rend() && It->Player == Player && NextDiscardPlayer == Player &&
        (It->Type == TranscriptEventType::Win || It->Type == TranscriptEventType::Chonbo) &&
        !It->bIsLastPickedTile && It->WinSourceIndex >= 0) {
        const auto& Source = Transcript[It->CheckedWinSourceIndex(Transcript.size() - 1)];
        if (Source.Type == TranscriptEventType::Pick)
            return &Source;
    }
    if (It == Transcript.rend() || It->Player != Player ||
        (It->Type == TranscriptEventType::Pick && LastPickWasExchange(*this)))
        return nullptr;
    return &*It;
}

bool MahjongGameView::HasHandRevealSinceLastPick(int32 Player) const {
    for (auto It = FullTranscript.rbegin(); It != FullTranscript.rend(); ++It) {
        if (It->Player != Player)
            continue;
        if (It->Type == TranscriptEventType::RevealHand)
            return true;
        if (It->Type == TranscriptEventType::Pick)
            break;
    }
    return false;
}

bool MahjongGameView::ShouldEventBeInTranscript(const FTranscriptEvent& Event) const {
    // Other players' preparations belong in the full replay. East's final
    // pick must remain the source for an opening win or discard.
    if (IsOpeningFlowers() && Event.Player != GetStartingPlayer())
        return false;
    return Event.Type == TranscriptEventType::Pick || Event.Type == TranscriptEventType::Discard ||
           Event.Type == TranscriptEventType::Call ||
           Event.Type == TranscriptEventType::CallFirstPhase ||
           Event.Type == TranscriptEventType::GameEnd || Event.Type == TranscriptEventType::Win ||
           Event.Type == TranscriptEventType::Chonbo;
}

bool MahjongGameView::ShouldEventBeInFullTranscript(const FTranscriptEvent& Event) const {
    return Event.Type != TranscriptEventType::RevealUraDora &&
           Event.Type != TranscriptEventType::RevealWinSnapshot;
}

static void ApplyScoreChanges(FGameInfo& Info, const std::vector<int32>& Changes,
                              bool Deposits = true) {
    if (Changes.empty())
        return;
    if (Changes.size() != Info.PlayerPersistentStates.size())
        throw std::invalid_argument("Expected one score change per player");
    int32 Total = 0;
    for (std::size_t P = 0; P < Changes.size(); ++P) {
        Info.PlayerPersistentStates[P].Score += Changes[P];
        Total += Changes[P];
    }
    if (Deposits)
        Info.CommonData.RiichiAmount -= Total;
}

void MahjongGameView::RecordEventAndScore(FTranscriptEvent ActualEvent, bool Deposits) {
    // Non-zero-sum penalties leave the table. They are not riichi deposits.
    ApplyScoreChanges(GameInfo, ActualEvent.ScoreChanges,
                      Deposits && ActualEvent.Type != TranscriptEventType::Chonbo);

    if (ShouldEventBeInTranscript(ActualEvent)) {
        Transcript.emplace_back(ActualEvent);
    }
    if (ShouldEventBeInFullTranscript(ActualEvent)) {
        FullTranscript.emplace_back(std::move(ActualEvent));
    }
}

int32 MahjongGameView::GetStartingPlayer() const {
    for (int32 i = 0; i < static_cast<int32>(GameInfo.CommonData.PlayerSeats.size()); ++i) {
        if (GameInfo.CommonData.PlayerSeats[i] == 0) {
            return i;
        }
    }
    assert(false);
    return -1;
}

int32 MahjongGameView::GetNextPlayer(int32 Player) const {
    assert(Player >= 0 && Player < static_cast<int32>(GameInfo.PlayerStates.size()));

    [[maybe_unused]] bool bHasNonSkippedPlayer = false;
    for (const auto& PlayerState : GameInfo.PlayerStates) {
        if (!PlayerState.bSkipped) {
            bHasNonSkippedPlayer = true;
        }
    }
    assert(bHasNonSkippedPlayer);

    do {
        const int32 NextPickSeat =
            (GameInfo.CommonData.PlayerSeats[Player] + 1) % GameInfo.PlayerStates.size();
        Player = std::find(GameInfo.CommonData.PlayerSeats.begin(),
                           GameInfo.CommonData.PlayerSeats.end(), NextPickSeat) -
                 GameInfo.CommonData.PlayerSeats.begin();
    } while (GameInfo.PlayerStates[Player].bSkipped);
    return Player;
}

MahjongCall* MahjongRules::FindCall(CallType Type) const {
    for (const auto& Entry : Calls) {
        if (Entry.Type == Type) {
            return Entry.Handler.get();
        }
    }
    return nullptr;
}

const FExposure* CommonMahjongCommon::GetDiscardExposure(int32 Player) const {
    const auto* Source = GetDiscardSource(Player);
    if (!Source || Source->Type != TranscriptEventType::Call || Source->Data.empty())
        return nullptr;
    const auto* Call = Rules.FindCall(static_cast<CallType>(Source->Data.front()));
    const auto& Exposures = GameInfo.PlayerStates[Player].Hand.Exposures;
    return Call && Call->RequiresDiscardAfterExposure() && !Exposures.empty() ? &Exposures.back() : nullptr;
}

std::vector<ValidDiscard> CommonMahjongCommon::GetValidDiscards(int32 Player) const {
    if (IsOpeningFlowers() || Player < 0 || Player != NextDiscardPlayer || !CanDiscardNumTiles(1))
        return {};

    const auto& Tiles = GameInfo.PlayerStates[Player].Hand.PureHand;
    const auto HeldBegin =
        HasDrawnTile(Player) && !Tiles.empty() ? Tiles.rbegin() + 1 : Tiles.rbegin();
    std::vector<ValidDiscard> Out;
    Out.reserve(Tiles.size());
    // The draw is appended to the hand. Keep it distinct from an identical
    // tile already held, since only the draw can be discarded after Riichi.
    for (auto It = Tiles.rbegin(); It != Tiles.rend(); ++It) {
        const bool Drawn = It < HeldBegin;
        if (!Drawn && std::find(HeldBegin, It, *It) != It)
            continue;
        FTranscriptEvent Event{.Type = TranscriptEventType::Discard,
                               .Player = Player,
                               .Tiles = {*It},
                               .bIsLastPickedTile = Drawn};
        for (auto Orientation : {TileOrientation::Normal, TileOrientation::Sideways}) {
            const auto Result = ValidateDiscards(Player, Event.Tiles, {Orientation}, Drawn);
            if (Result != Penalty{PenaltyType::Disallowed}) {
                Event.Data = {static_cast<int32>(Orientation)};
                Out.push_back({std::move(Event), Result});
                break;
            }
        }
    }
    return Out;
}

CommonMahjongCommon::CommonMahjongCommon(CommonMahjongOptions InOptions)
    : Options(std::move(InOptions)) {}
CommonMahjongCommon::~CommonMahjongCommon() = default;

const std::vector<FTile>& CommonMahjongCommon::AllTiles() const {
    return Options.AllTiles;
}

const std::vector<FTile>& CommonMahjongCommon::WallTiles() const {
    return Options.WallTiles;
}

void CommonMahjongCommon::BeginCharleston() {
    State = GameState::Charleston;
    NextPickPlayer = NextDiscardPlayer = -1;
    if (Rules.Opening)
        Rules.Opening->StartCharleston(GameInfo.PlayerStates.size());
}

std::optional<CharlestonRoundOptions> CommonMahjongCommon::GetExchangeOptions(int32 Player) const {
    if (State != GameState::Charleston || !Rules.Opening)
        return {};
    return Rules.Opening->GetExchangeOptions(Player);
}

std::vector<FTranscriptEvent> CommonMahjongCommon::GetCharlestonChoices(int32 Player) const {
    if (State != GameState::Charleston || !Rules.Opening)
        return {};
    return Rules.Opening->GetChoices(Player);
}

void CommonMahjongCommon::BeginPlay() {
    State = Options.bOfferOpeningFlowers ? GameState::OpeningFlowers : GameState::Playing;
    NextPickNumTiles = GetPickNumTiles();
    NextDiscardPlayer = GetStartingPlayer();
    NextPickPlayer = -1;
}

CommonMahjongCommon::WallGameDeclaration CommonMahjongCommon::GetWallGameDeclaration(int32 Player) const {
    const auto& PlayerState = GameInfo.PlayerStates[Player];
    if (Options.bDisqualifiedForceNoTen && PlayerState.bDisqualified) {
        return WallGameDeclaration::ForceNoTen;
    }
    if (Options.bAutoDetermineTenPai || (Options.bRiichiForceTenPai && PlayerState.bRiichi)) {
        return WallGameDeclaration::DetermineTenPai;
    }
    return WallGameDeclaration::Manual;
}

void CommonMahjongCommon::ApplyPick(const FTranscriptEvent& Event) {
    auto& Index = bNextPickFromBack ? GameInfo.WallIndexBack : GameInfo.WallIndex;
    Index += static_cast<int32>(Event.Tiles.size());
    auto& Hand = GameInfo.PlayerStates[Event.Player].Hand.PureHand;
    Hand.insert(Hand.end(), Event.Tiles.begin(), Event.Tiles.end());
    NextDiscardPlayer = Event.Player;
    NextPickPlayer = -1;
}

void CommonMahjongCommon::ApplyDiscard(const FTranscriptEvent& Event, TileVisibility Visibility) {
    auto& Player = GameInfo.PlayerStates[Event.Player];
    if (Visibility.Observer && HasHandRevealSinceLastPick(Event.Player))
        Visibility = {};
    for (const auto& Tile : Event.Tiles) {
        Visibility.RemoveFromHand(Player.Hand, Event.Player, Tile);
        Player.Discards.Tiles.push_back(Tile);
    }
    for (const auto Value : Event.Data) {
        Player.Discards.TileOrientations.push_back(static_cast<TileOrientation>(Value));
    }
    if (Event.bDisqualifiesPlayer) {
        Player.bDisqualified = true;
    }
    NextDiscardPlayer = -1;
    NextPickPlayer = GetNextPlayer(Event.Player);
    NextPickNumTiles = GetPickNumTiles();
    bNextPickFromBack = false;
}

bool CommonMahjongCommon::CanOfferCall(CallType Type, const MahjongCall& Call) const {
    if (IsOpeningFlowers() && Type != CallType::Flower)
        return false;
    if (PendingDelayedCall && !Call.HasPriorityOverDelayExecution()) {
        return false;
    }
    return !Rules.NoGame || Rules.NoGame->CanOfferCall(*this, Type, PendingNoGame.has_value());
}

void CommonMahjongCommon::ApplyCall(const FTranscriptEvent& Event, TileVisibility Visibility) {
    auto* Call = Rules.FindCall(static_cast<CallType>(Event.Data.front()));
    assert(Call);
    if (Event.Type == TranscriptEventType::CallFirstPhase) {
        PendingDelayedCall = Event;
        PendingDelayedCall->Type = TranscriptEventType::Call;
    } else if (Call->ShouldDelayExecution()) {
        PendingDelayedCall.reset();
        Call->ApplyCallSecondPhase(Visibility, Event);
        return;
    } else if (PendingDelayedCall) {
        const auto Type = static_cast<CallType>(PendingDelayedCall->Data.front());
        if (Rules.FindCall(Type)->IsCancelIfRon()) {
            PendingDelayedCall.reset();
        }
    }
    Call->ApplyCall(Visibility, Event);
}

static void RevealKong(FExposure& Kong, const FTile& Tile) {
    if (!Kong.Tiles.empty() && Kong.Tiles.front().Rank == 0) {
        Kong.Tiles.assign(4, Tile);
        Kong.OriginalTiles = Kong.Tiles;
    }
}

static void RevealTiles(FHand& Hand, const FTranscriptEvent& Event, std::size_t Offset) {
    Hand.PureHand = Event.Tiles;
    for (auto& E : Hand.Exposures) {
        if (E.Type != ExposureType::ConcealedKong || Offset + 1 >= Event.Data.size())
            continue;
        RevealKong(E, {.Suit = static_cast<TileSuit>(Event.Data[Offset]),
                       .Rank = Event.Data[Offset + 1]});
        Offset += 2;
    }
}

// A deal can continue after a win. Update only the kongs that already
// existed in each snapshot, using their positions in the final hand.
static void RevealEndKongs(MahjongGameView& View, const std::vector<FTile>& Tiles) {
    std::size_t Index = 0;
    for (std::size_t P = 0; P < View.GameInfo.PlayerStates.size(); ++P) {
        auto& Exposures = View.GameInfo.PlayerStates[P].Hand.Exposures;
        for (std::size_t I = 0; I < Exposures.size(); ++I) {
            auto& Kong = Exposures[I];
            if (Kong.Type != ExposureType::ConcealedKong)
                continue;
            RevealKong(Kong, Tiles.at(Index++));
            for (auto& [Snapshot, _] : View.WinSnapshot) {
                auto& Earlier = Snapshot.PlayerStates[P].Hand.Exposures;
                if (I < Earlier.size() && Earlier[I].Type == ExposureType::ConcealedKong)
                    Earlier[I] = Kong;
            }
        }
    }
}

void CommonMahjongCommon::ApplyEvent(const FTranscriptEvent& Event, TileVisibility Visibility) {
    if (Rules.Matcher)
        Rules.Matcher->BeforeEvent(Event, Visibility.Observer);
    if (State == GameState::Charleston) {
        Rules.Opening->ApplyEvent(*this, Event, Visibility);
        RecordEventAndScore(Event);
        return;
    }
    if (Rules.Matcher && Rules.Matcher->ApplySettlement(Event, Visibility.Observer)) {
        if (Event.Type == TranscriptEventType::Win)
            PendingDelayedCall.reset();
        // A provisional claim or unsuccessful Ron leaves the discard/added kong
        // as the play source. The full replay still includes the declaration.
        if (Event.Type == TranscriptEventType::Call ||
            (Event.Type == TranscriptEventType::Chonbo && Event.Player != NextDiscardPlayer)) {
            ApplyScoreChanges(GameInfo, Event.ScoreChanges, false);
            FullTranscript.push_back(Event);
        } else {
            RecordEventAndScore(Event, false);
        }
        return;
    }
    switch (Event.Type) {
    case TranscriptEventType::Pass:
        assert(IsOpeningFlowers() && Event.Player == NextDiscardPlayer);
        NextDiscardPlayer = GetNextPlayer(Event.Player);
        if (NextDiscardPlayer == GetStartingPlayer())
            State = GameState::Playing;
        bNextPickFromBack = false;
        break;
    case TranscriptEventType::CallAnnouncement:
        // Visible in the replay, never part of play or a trigger for rules.
        FullTranscript.push_back(Event);
        return;
    case TranscriptEventType::GameStart:
        State = GameState::InitialDeal;
        Transcript.clear();
        FullTranscript.clear();
        WinSnapshot.clear();
        PendingDelayedCall.reset();
        PendingNoGame.reset();
        NextDiscardPlayer = -1;
        NextPickPlayer = GetNextPlayer(GetStartingPlayer());
        NextPickNumTiles = GetPickNumTiles();
        bNextPickFromBack = false;
        break;
    case TranscriptEventType::Pick:
        // A Chonbo exposes the hand at declaration, not subsequent private draws.
        if (Visibility.Observer && HasHandRevealSinceLastPick(Event.Player)) {
            for (auto& Tile : GameInfo.PlayerStates[Event.Player].Hand.PureHand)
                Tile = Visibility.InHand(Event.Player, Tile);
        }
        ApplyPick(Event);
        break;
    case TranscriptEventType::Discard:
        ApplyDiscard(Event, Visibility);
        break;
    case TranscriptEventType::CallFirstPhase:
    case TranscriptEventType::Call:
        ApplyCall(Event, Visibility);
        break;
    case TranscriptEventType::Win:
        PendingNoGame.reset();
        WinSnapshot.emplace_back(GameInfo, Transcript.size());
        if (Options.bSkipWinners) {
            GameInfo.PlayerStates[Event.Player].bSkipped = true;
            if (Options.NumSkippedPlayersToEndGame > 1) {
                // Multiple winners arrive in seat order. The final one sets the next draw.
                NextDiscardPlayer = -1;
                NextPickPlayer = GetNextPlayer(Event.Player);
                NextPickNumTiles = GetPickNumTiles();
                bNextPickFromBack = false;
            }
        }
        break;
    case TranscriptEventType::Chonbo:
        ++GameInfo.PlayerPersistentStates[Event.Player].Chonbo;
        if (Options.bChonboResultsInDisqualification) {
            GameInfo.PlayerStates[Event.Player].bDisqualified = true;
        }
        break;
    case TranscriptEventType::WallGame:
        State = GameState::WallGameDeclarations;
        NextPickPlayer = GetStartingPlayer();
        if (GameInfo.PlayerStates[NextPickPlayer].bSkipped) {
            NextPickPlayer = GetNextPlayer(NextPickPlayer);
        }
        break;
    case TranscriptEventType::RevealHand:
        RevealTiles(GameInfo.PlayerStates[Event.Player].Hand, Event, 0);
        break;
    case TranscriptEventType::WallGameDeclaration:
        GameInfo.PlayerStates[Event.Player].DeclaredTenPai = Event.Data.front() != 0;
        NextPickPlayer = GetNextPlayer(Event.Player);
        break;
    case TranscriptEventType::GameEnd:
        State = GameState::GameEnd;
        if (!Event.Tiles.empty())
            RevealEndKongs(*this, Event.Tiles);
        PendingDelayedCall.reset();
        PendingNoGame.reset();
        if (Visibility.Observer) {
            // The frontend also displays a final snapshot for the end of the hand.
            WinSnapshot.emplace_back(GameInfo, Transcript.size());
        }
        break;
    case TranscriptEventType::RevealDora:
        GameInfo.DoraIndicators.insert(GameInfo.DoraIndicators.end(), Event.Tiles.begin(),
                                       Event.Tiles.end());
        if (Visibility.Observer) {
            GameInfo.UraDoraIndicators.resize(GameInfo.UraDoraIndicators.size() + Event.Data[0]);
        }
        break;
    case TranscriptEventType::RevealUraDora:
        GameInfo.UraDoraIndicators = Event.Tiles;
        for (auto& [Snapshot, _] : WinSnapshot) {
            Snapshot.UraDoraIndicators.assign(
                Event.Tiles.begin(), Event.Tiles.begin() + Snapshot.UraDoraIndicators.size());
        }
        break;
    case TranscriptEventType::RevealWinSnapshot: {
        const std::size_t I = Event.Data.front();
        auto& [Snapshot, Index] = WinSnapshot[I];
        RevealTiles(Snapshot.PlayerStates[Event.Player].Hand, Event, 1);
        if (!Event.ScoreChanges.empty()) {
            // Reveals aren't recorded. Restore the payment on the original
            // win in both logs, and in the pre-win scores of later winners.
            auto& Win = Transcript[Index];
            const auto Matches = [&](const FTranscriptEvent& E) {
                return E.Type == TranscriptEventType::Win && E.Player == Win.Player &&
                       E.WinSourceIndex == Win.WinSourceIndex;
            };
            const auto FullWin = std::find_if(FullTranscript.begin(), FullTranscript.end(), Matches);
            if (FullWin == FullTranscript.end() || !Win.ScoreChanges.empty())
                throw std::invalid_argument("Unexpected win payment reveal");
            Win.ScoreChanges = FullWin->ScoreChanges = Event.ScoreChanges;
            for (std::size_t J = I + 1; J < WinSnapshot.size(); ++J)
                ApplyScoreChanges(WinSnapshot[J].first, Event.ScoreChanges);
        }
        break;
    }
    default:
        assert(false);
        return;
    }

    RecordEventAndScore(Event);
    if (Rules.NoGame && !PendingNoGame) {
        PendingNoGame = Rules.NoGame->CheckEvent(*this, Event);
    }
}
