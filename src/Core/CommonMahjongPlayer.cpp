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

void CommonMahjongPlayer::ProcessEvent(const FTranscriptEvent& Event) {
    SPDLOG_INFO("Player {} processing event type={}", System.SelfPlayerIdx,
                static_cast<int32>(Event.Type));
    if (Event.Type == TranscriptEventType::GameStart) {
        HandleGameStart(Event);
    }

    switch (Event.Type) {
    case TranscriptEventType::GameStart: {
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
    case TranscriptEventType::Call:
    case TranscriptEventType::CallDelayedExecution: {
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
    default: {
        assert(false);
        break;
    }
    }

    RecordEventAndScore(Event);
    System.Frontend->ProcessEvent(Event);

    if (State == GameState::InitialDeal) {
        if (NextDiscardPlayer != -1 && GetNextPlayer(NextDiscardPlayer) == GetStartingPlayer()) {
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
    ++GameInfo.CommonData.TotalGameIndex;

    GameInfo.CommonData.PlayerSeats.assign(Event.Data.begin() + 3, Event.Data.end());

    State = GameState::InitialDeal;
    NextDiscardPlayer = -1;
    NextPickPlayer = GetStartingPlayer();
    bNextPickFromBack = false;
    CurrentAllowedCalls.clear();
    bHasPendingDelayedCall = false;
}

void CommonMahjongPlayer::HandleDiscard(const FTranscriptEvent& Event) {
    for (const auto& Tile : Event.Tiles) {
        RemoveTileFromUnknownPureHand(System.SelfPlayerIdx, Event.Player, Tile);
    }

    std::vector<TileOrientation> TileOrientations(Event.Data.size());
    std::transform(Event.Data.begin(), Event.Data.end(), TileOrientations.begin(),
                   [](int32 Value) { return static_cast<TileOrientation>(Value); });

    auto& Tiles = GameInfo.PlayerStates[Event.Player].Discards.Tiles;
    Tiles.insert(Tiles.end(), Event.Tiles.begin(), Event.Tiles.end());

    auto& OutOrientations = GameInfo.PlayerStates[Event.Player].Discards.TileOrientations;
    OutOrientations.insert(OutOrientations.end(), TileOrientations.begin(), TileOrientations.end());

    const auto Penal =
        ValidateDiscards(Event.Player, Event.Tiles, TileOrientations, Event.bIsLastPickedTile);
    if (Penal == Penalty{PenaltyType::ImmediateDisqualification}) {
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
    for (auto& [Type, _, Call] : Calls) {
        if (Type == static_cast<CallType>(Event.Data[0])) {
            if (Event.Type == TranscriptEventType::CallDelayedExecution) {
                bHasPendingDelayedCall = false;
                Call->OnEventSecondPhase(System.SelfPlayerIdx, Event);
            } else {
                if (Call->ShouldDelayExecution()) {
                    bHasPendingDelayedCall = true;
                    bPendingDelayedCallCancelIfRon = Call->IsCancelIfRon();
                } else if (bHasPendingDelayedCall && bPendingDelayedCallCancelIfRon) {
                    bHasPendingDelayedCall = false;
                }
                Call->OnEvent(System.SelfPlayerIdx, Event);
            }
            return;
        }
    }
}

void CommonMahjongPlayer::HandleWin(const FTranscriptEvent& Event) {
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
    MatchTranscript.emplace_back(FGameTranscript{
        .CommonData = GameInfo.CommonData,
        .Transcript = std::move(Transcript),
    });
    System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForGameEnd);
    // if (GameInfo.CommonData.PlayerSeats[System.SelfPlayerIdx] == 0 && Event.Data[1] != 0) {

    // }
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
    for (const auto& [Type, Ordering, Call] : Calls) {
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
    for (const auto& [ItType, Ordering, Call] : Calls) {
        if (Type == ItType) {
            return *Call;
        }
    }
    assert(false);
    return *std::get<2>(Calls[0]);
}
