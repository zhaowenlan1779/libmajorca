// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <spdlog/spdlog.h>
#include "Core/Calls/Call.h"
#include "Core/CommonMahjongPlayer.h"
#include "Core/WinMatcher/WinMatcher.h"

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

    if (Event.Type == TranscriptEventType::MatchEnd) {
        RecordEventAndScore(Event);
        State = GameState::MatchEnd;
        CurrentAllowedCalls.clear();
        System.Frontend->ProcessCommand(MahjongFrontend::Command::CancelReady);
        System.Frontend->ProcessEvent(Event);
        return;
    }
    if (Event.Type == TranscriptEventType::GameStart) {
        HandleGameStart(Event);
    }
    ApplyEvent(Event, TileVisibility{System.SelfPlayerIdx});
    System.Frontend->ProcessEvent(Event);
    if (Event.Type == TranscriptEventType::CallAnnouncement || !ShouldEventBeInFullTranscript(Event)) {
        return;
    }

    if (State == GameState::InitialDeal) {
        if (NextDiscardPlayer != GetStartingPlayer())
            return;
        BeginCharleston();
    }
    if (State == GameState::Charleston) {
        if (Rules.Opening && !Rules.Opening->IsComplete()) {
            if (const auto Prompt = Rules.Opening->GetPrompt(); Prompt != MahjongFrontend::Command::None)
                System.Frontend->ProcessCommand(Prompt);
            return;
        }
        BeginPlay();
    }
    if (Event.Type == TranscriptEventType::RevealHand) {
        CurrentAllowedCalls.clear();
        System.Frontend->ProcessCommand(MahjongFrontend::Command::CancelReady);
        return;
    }
    if (State == GameState::WallGameDeclarations) {
        CurrentAllowedCalls.clear();
        if ((Event.Type == TranscriptEventType::WallGame ||
             Event.Type == TranscriptEventType::WallGameDeclaration) &&
            NextPickPlayer == System.SelfPlayerIdx &&
            !GameInfo.PlayerStates[NextPickPlayer].DeclaredTenPai.has_value() &&
            GetWallGameDeclaration(NextPickPlayer) == WallGameDeclaration::Manual) {
            System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForWallGameDeclaration);
        }
        return;
    }
    if (State == GameState::GameEnd) {
        CurrentAllowedCalls.clear();
        MatchTranscript.emplace_back(FGameTranscript{
            .CommonData = GameInfo.CommonData,
            .Transcript = Transcript,
            .FullTranscript = FullTranscript,
        });
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForGameEnd);
        return;
    }

    if (Event.Type == TranscriptEventType::RevealDora) {
        return; // No change in turn ownership or available actions.
    }
    if ((PendingNoGame && NextDiscardPlayer != -1) ||
        (Event.Type == TranscriptEventType::Win &&
         (Options.bSkipWinners || NextDiscardPlayer != System.SelfPlayerIdx)) ||
        (Event.Type == TranscriptEventType::Chonbo &&
         (NextDiscardPlayer != Event.Player || Options.NumDisqualifiedPlayersToEndGame == 1)) ||
        (Event.Type == TranscriptEventType::Call &&
         IsWinDeclaration(static_cast<CallType>(Event.Data[0])))) {
        CurrentAllowedCalls.clear();
        System.Frontend->ProcessCommand(MahjongFrontend::Command::CancelReady);
        return;
    }
    UpdateAllowedCalls();
    if (!IsOpeningFlowers() && NextDiscardPlayer == System.SelfPlayerIdx) {
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForDiscard);
    } else if (!CurrentAllowedCalls.empty()) {
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForCall);
    } else {
        System.Frontend->ProcessCommand(MahjongFrontend::Command::CancelReady);
    }
}

void CommonMahjongPlayer::HandleGameStart(const FTranscriptEvent& Event) {
    GameInfo = FGameInfo{
        .CommonData = std::move(GameInfo.CommonData),
        .TotalNumTiles = static_cast<int32>(Options.WallTiles.size()),
        .TotalRetainTiles = Options.RetainTiles,
        .PlayerPersistentStates = std::move(GameInfo.PlayerPersistentStates),
    };
    GameInfo.PlayerStates.resize(GameInfo.PlayerPersistentStates.size());

    GameInfo.CommonData.SetIndex = Event.Data[0];
    GameInfo.CommonData.GameIndex = Event.Data[1];
    GameInfo.CommonData.GameRepeatIndex = Event.Data[2];
    GameInfo.CommonData.TotalGameIndex = static_cast<int32>(MatchTranscript.size()) + 1;

    GameInfo.CommonData.PlayerSeats.assign(Event.Data.begin() + 3, Event.Data.end());

    CurrentAllowedCalls.clear();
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
    if (GameInfo.PlayerStates[System.SelfPlayerIdx].bSkipped ||
        GameInfo.PlayerStates[System.SelfPlayerIdx].bDisqualified ||
        (PendingDelayedCall && NextDiscardPlayer != -1)) {
        CurrentAllowedCalls.clear();
        return;
    }

    auto SortedHand = GameInfo.PlayerStates[System.SelfPlayerIdx].Hand;
    SortHand(SortedHand);

    CurrentAllowedCalls.clear();
    for (const auto& Entry : Rules.Calls) {
        if (!CanOfferCall(Entry.Type, *Entry.Handler) ||
            (Rules.Matcher && !Rules.Matcher->AllowsCall(System.SelfPlayerIdx, Entry.Type)) ||
            !IsCallPermitted(*this, Entry.Ordering, System.SelfPlayerIdx)) {
            continue;
        }
        auto Events = Entry.Handler->GetAllowedEvents(System.SelfPlayerIdx, SortedHand);
        if (!Events.Calls.empty()) {
            CurrentAllowedCalls.emplace_back(Entry.Type, std::move(Events));
        }
    }
}

std::vector<std::pair<CallType, AllowedEvents>> CommonMahjongPlayer::GetAllowedCalls() const {
    return CurrentAllowedCalls;
}

const MahjongCall& CommonMahjongPlayer::GetCall(CallType Type) const {
    const auto* Call = Rules.FindCall(Type);
    assert(Call);
    return *Call;
}
