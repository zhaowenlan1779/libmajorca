// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <spdlog/spdlog.h>
#include "Core/Calls/Call.h"
#include "Core/CommonMahjongPlayer.h"

CommonMahjongPlayer::CommonMahjongPlayer(MahjongClientSystem& InSystem,
                                         CommonMahjongOptions InOptions)
    : CommonMahjongCommon(std::move(InOptions)), System(InSystem) {
    GameInfo.PlayerPersistentStates.resize(Options.NumPlayers);
    for (std::size_t i = 0; i < GameInfo.PlayerPersistentStates.size(); ++i) {
        GameInfo.PlayerPersistentStates[i].Score = Options.StartScore[i];
    }
}

CommonMahjongPlayer::~CommonMahjongPlayer() = default;

void CommonMahjongPlayer::ProcessEvent(FTranscriptEvent Event) {
    SPDLOG_INFO("Player {} processing event type={}", System.SelfPlayerIdx,
                static_cast<int32>(Event.Type));

    switch (Event.Type) {
    case TranscriptEventType::MatchEnd: {
        State = GameState::MatchEnd;
        CurrentAllowedCalls.clear();
        System.Frontend->ProcessCommand(MahjongFrontend::Command::CancelReady);
        System.Frontend->ProcessEvent(Event);
        return;
    }
    case TranscriptEventType::GameStart: {
        HandleGameStart(Event);
        break;
    }
    case TranscriptEventType::Pick: {
        HandlePick(Event);
        break;
    }
    case TranscriptEventType::Discard: {
        HandleDiscard(Event);
        break;
    }
    case TranscriptEventType::CallFirstPhase:
    case TranscriptEventType::Call: {
        HandleCall(Event);
        break;
    }
    case TranscriptEventType::Win: {
        HandleWin(Event);
        break;
    }
    case TranscriptEventType::Chonbo: {
        HandleChonbo(Event);
        break;
    }
    case TranscriptEventType::WallGame: {
        HandleWallGame(Event);
        break;
    }
    case TranscriptEventType::GameEnd: {
        HandleGameEnd(Event);
        break;
    }
    case TranscriptEventType::WallGameDeclaration: {
        HandleWallGameDeclaration(Event);
        break;
    }
    case TranscriptEventType::RevealDora: {
        HandleRevealDora(Event);
        break;
    }
    case TranscriptEventType::RevealUraDora: {
        HandleRevealUraDora(Event);
        break;
    }
    case TranscriptEventType::RevealWinSnapshot: {
        HandleRevealWinSnapshot(Event);
        break;
    }
    default: {
        assert(false);
        break;
    }
    }

    if (!ShouldEventBeInFullTranscript(Event)) {
        System.Frontend->ProcessEvent(Event);
        return;
    }
    RecordEventAndScore(std::move(Event));
    System.Frontend->ProcessEvent(FullTranscript.back());

    if (State == GameState::InitialDeal) {
        if (NextDiscardPlayer == GetStartingPlayer()) {
            State = GameState::Charleston;
            OnCharlestonEnd();
        }
        return;
    }
    if (State == GameState::WallGameDeclarations) {
        if (NextPickPlayer == System.SelfPlayerIdx && NeedWallGameDeclaration()) {
            System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForWallGameDeclaration);
        }
        return;
    }
    if (State == GameState::GameEnd) {
        MatchTranscript.emplace_back(FGameTranscript{
            .CommonData = GameInfo.CommonData,
            .Transcript = Transcript,
            .FullTranscript = FullTranscript,
        });
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForGameEnd);
        return;
    }

    const auto& Last = FullTranscript.back();
    if (Last.Type == TranscriptEventType::RevealDora) {
        return; // No change in turn ownership or available actions.
    }
    if (Last.Type == TranscriptEventType::Win || Last.Type == TranscriptEventType::Chonbo ||
        (Last.Type == TranscriptEventType::Call &&
         (Last.Data[0] == static_cast<int32>(CallType::Ron) ||
          Last.Data[0] == static_cast<int32>(CallType::Tsumo)))) {
        CurrentAllowedCalls.clear();
        System.Frontend->ProcessCommand(MahjongFrontend::Command::CancelReady);
        return;
    }
    UpdateAllowedCalls();
    if (NextDiscardPlayer == System.SelfPlayerIdx) {
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForDiscard);
    } else if (!CurrentAllowedCalls.empty()) {
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForCall);
    } else {
        System.Frontend->ProcessCommand(MahjongFrontend::Command::CancelReady);
    }
}

void CommonMahjongPlayer::OnCharlestonEnd() {
    State = GameState::Playing;
    NextPickNumTiles = GetPickNumTiles();
    NextDiscardPlayer = GetStartingPlayer();
    NextPickPlayer = -1;

    UpdateAllowedCalls();
    if (NextDiscardPlayer == System.SelfPlayerIdx) {
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForDiscard);
    }
}

void CommonMahjongPlayer::HandleGameStart(const FTranscriptEvent& Event) {
    GameInfo = FGameInfo{
        .CommonData = std::move(GameInfo.CommonData),
        .TotalNumTiles = static_cast<int32>(Options.WallTiles.size()),
        .PlayerPersistentStates = std::move(GameInfo.PlayerPersistentStates),
    };
    GameInfo.PlayerStates.resize(GameInfo.PlayerPersistentStates.size());

    GameInfo.CommonData.SetIndex = Event.Data[0];
    GameInfo.CommonData.GameIndex = Event.Data[1];
    GameInfo.CommonData.GameRepeatIndex = Event.Data[2];
    GameInfo.CommonData.TotalGameIndex = static_cast<int32>(MatchTranscript.size()) + 1;

    GameInfo.CommonData.PlayerSeats.assign(Event.Data.begin() + 3, Event.Data.end());

    State = GameState::InitialDeal;
    Transcript.clear();
    FullTranscript.clear();
    WinSnapshot.clear();
    NextDiscardPlayer = -1;
    NextPickPlayer = GetNextPlayer(GetStartingPlayer());
    bNextPickFromBack = false;
    CurrentAllowedCalls.clear();
    bHasPendingDelayedCall = false;
}

void CommonMahjongPlayer::HandleDiscard(const FTranscriptEvent& Event) {
    std::vector<TileOrientation> TileOrientations(Event.Data.size());
    std::transform(Event.Data.begin(), Event.Data.end(), TileOrientations.begin(),
                   [](int32 Value) { return static_cast<TileOrientation>(Value); });

    for (const auto& Tile : Event.Tiles) {
        RemoveTileFromUnknownPureHand(System.SelfPlayerIdx, Event.Player, Tile);
    }

    auto& Tiles = GameInfo.PlayerStates[Event.Player].Discards.Tiles;
    Tiles.insert(Tiles.end(), Event.Tiles.begin(), Event.Tiles.end());

    auto& OutOrientations = GameInfo.PlayerStates[Event.Player].Discards.TileOrientations;
    OutOrientations.insert(OutOrientations.end(), TileOrientations.begin(), TileOrientations.end());

    if (Event.bDisqualifiesPlayer) {
        GameInfo.PlayerStates[Event.Player].bDisqualified = true;
    }

    NextDiscardPlayer = -1;
    NextPickPlayer = GetNextPlayer(Event.Player);
    bNextPickFromBack = false;
}

void CommonMahjongPlayer::HandlePick(const FTranscriptEvent& Event) {
    for (std::size_t i = 0; i < Event.Tiles.size(); ++i) {
        if (bNextPickFromBack) {
            ++GameInfo.WallIndexBack;
        } else {
            ++GameInfo.WallIndex;
        }
    }

    auto& PureHand = GameInfo.PlayerStates[Event.Player].Hand.PureHand;
    PureHand.insert(PureHand.end(), Event.Tiles.begin(), Event.Tiles.end());

    NextDiscardPlayer = Event.Player;
    NextPickPlayer = -1;
}

void CommonMahjongPlayer::HandleCall(const FTranscriptEvent& Event) {
    for (auto& [Type, _, Call] : Rules.Calls) {
        if (Type == static_cast<CallType>(Event.Data[0])) {
            if (Call->ShouldDelayExecution()) {
                // Two-phase call
                if (Event.Type == TranscriptEventType::Call) {
                    // Second phase
                    bHasPendingDelayedCall = false;
                    Call->OnEventSecondPhase(System.SelfPlayerIdx, Event);
                } else {
                    // First phase
                    bHasPendingDelayedCall = true;
                    bPendingDelayedCallCancelIfRon = Call->IsCancelIfRon();
                    Call->OnEvent(System.SelfPlayerIdx, Event);
                }
                return;
            }
            // One-phase call
            if (bHasPendingDelayedCall && bPendingDelayedCallCancelIfRon) {
                bHasPendingDelayedCall = false;
            }
            Call->OnEvent(System.SelfPlayerIdx, Event);
            return;
        }
    }
}

void CommonMahjongPlayer::HandleWin(const FTranscriptEvent& Event) {
    WinSnapshot.emplace_back(GameInfo, Transcript.size());
    if (Options.bSkipWinners) {
        GameInfo.PlayerStates[Event.Player].bSkipped = true;
    }
}

void CommonMahjongPlayer::HandleChonbo(const FTranscriptEvent& Event) {
    GameInfo.PlayerPersistentStates[Event.Player].Chonbo += 1;
    if (Options.bChonboResultsInDisqualification) {
        GameInfo.PlayerStates[Event.Player].bDisqualified = true;
    }
}

void CommonMahjongPlayer::HandleWallGame(const FTranscriptEvent& Event) {
    State = GameState::WallGameDeclarations;
    int32 FirstPlayer = GetStartingPlayer();
    while (GameInfo.PlayerStates[FirstPlayer].bSkipped) {
        FirstPlayer = GetNextPlayer(FirstPlayer);
    }
    NextPickPlayer = FirstPlayer;
}

void CommonMahjongPlayer::HandleWallGameDeclaration(const FTranscriptEvent& Event) {
    NextPickPlayer = GetNextPlayer(NextPickPlayer);
}

bool CommonMahjongPlayer::NeedWallGameDeclaration() const {
    if (Options.bDisqualifiedForceNoTen &&
        GameInfo.PlayerStates[System.SelfPlayerIdx].bDisqualified) {
        return false;
    }
    if (Options.bAutoDetermineTenPai ||
        (Options.bRiichiForceTenPai && GameInfo.PlayerStates[System.SelfPlayerIdx].bRiichi)) {
        return false;
    }
    return true;
}

void CommonMahjongPlayer::HandleGameEnd(const FTranscriptEvent& Event) {
    // For simplicity of handling in frontend, a snapshot is added for game end
    WinSnapshot.emplace_back(GameInfo, Transcript.size());
    State = GameState::GameEnd;
}

void CommonMahjongPlayer::HandleRevealDora(const FTranscriptEvent& Event) {
    GameInfo.DoraIndicators.insert(GameInfo.DoraIndicators.end(), Event.Tiles.begin(),
                                   Event.Tiles.end());
    for (int32 i = 0; i < Event.Data[0]; ++i) {
        GameInfo.UraDoraIndicators.emplace_back();
    }
}

void CommonMahjongPlayer::HandleRevealUraDora(const FTranscriptEvent& Event) {
    GameInfo.UraDoraIndicators = Event.Tiles;
    for (auto& [SnapshotGameInfo, _] : WinSnapshot) {
        SnapshotGameInfo.UraDoraIndicators.assign(
            Event.Tiles.begin(), Event.Tiles.begin() + SnapshotGameInfo.UraDoraIndicators.size());
    }
}

void CommonMahjongPlayer::HandleRevealWinSnapshot(const FTranscriptEvent& Event) {
    const int32 WinSnapshotIdx = Event.Data[0];
    auto& Snapshot = WinSnapshot[WinSnapshotIdx].first;
    Snapshot.PlayerStates[Event.Player].Hand.PureHand = Event.Tiles;
}

static bool IsCallPermitted(const MahjongGameView& GameView, CallOrdering Ordering,
                            int32 PlayerNum) {
    if (Ordering == CallOrdering::BeforeDiscard) {
        return GameView.NextDiscardPlayer == PlayerNum;
    }
    if (Ordering == CallOrdering::NextSeatOnly) {
        return GameView.NextPickPlayer == PlayerNum;
    }
    return true;
}

void CommonMahjongPlayer::UpdateAllowedCalls() {
    if (bHasPendingDelayedCall && NextDiscardPlayer != -1) {
        CurrentAllowedCalls.clear();
        return;
    }

    auto SortedHand = GameInfo.PlayerStates[System.SelfPlayerIdx].Hand;
    SortHand(SortedHand);

    CurrentAllowedCalls.clear();
    for (const auto& [Type, Ordering, Call] : Rules.Calls) {
        if (bHasPendingDelayedCall && !Call->HasPriorityOverDelayExecution()) {
            continue;
        }
        if (IsCallPermitted(*this, Ordering, System.SelfPlayerIdx)) {
            if (auto Events = Call->GetAllowedEvents(System.SelfPlayerIdx, SortedHand);
                !Events.Calls.empty()) {
                CurrentAllowedCalls.emplace_back(Type, std::move(Events));
            }
        }
    }
}

std::vector<std::pair<CallType, AllowedEvents>> CommonMahjongPlayer::GetAllowedCalls() const {
    return CurrentAllowedCalls;
}

const MahjongCall& CommonMahjongPlayer::GetCall(CallType Type) const {
    for (const auto& [ItType, Ordering, Call] : Rules.Calls) {
        if (Type == ItType) {
            return *Call;
        }
    }
    assert(false);
    return *Rules.Calls.front().Handler;
}
