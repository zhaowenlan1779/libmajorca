// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <utility>
#include "Core/Calls/Riichi.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/WinMatcher/WinMatcher.h"

Riichi::Riichi(CommonMahjongCommon& Parent, WinMatcher& InWinMatcher,
               const RiichiOptions& InOptions)
    : MahjongCall(Parent), Game(Parent), WinMatch(InWinMatcher), Options(InOptions) {}
Riichi::~Riichi() = default;

AllowedEvents Riichi::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    FTranscriptEvent CandidateEvent{.Type = TranscriptEventType::Call,
                                    .Player = Player,
                                    .Data = {static_cast<int32>(CallType::Riichi)}};
    if (ValidateCall(CandidateEvent)) {
        return {{{.Event = std::move(CandidateEvent)}}};
    } else {
        return {};
    }
}

bool Riichi::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Data.size() != 1 || Event.Data.front() != static_cast<int32>(CallType::Riichi) ||
        !Event.Tiles.empty()) {
        return false;
    }
    if (Event.Player != Game.NextDiscardPlayer) {
        return false;
    }

    if (!Game.Transcript.empty() && Game.Transcript.back().Type == TranscriptEventType::Call &&
        (!Options.bAllowRiichiImmediatelyAfterExposure || !Game.GetDiscardExposure(Event.Player))) {
        return false;
    }

    const auto& PlayerPersistent = Game.GameInfo.PlayerPersistentStates[Event.Player];
    const auto& PlayerState = Game.GameInfo.PlayerStates[Event.Player];
    if (PlayerState.bRiichi) {
        return false;
    }
    if (PlayerPersistent.Score < Options.Price && !Options.bAllowNegative) {
        return false;
    }
    if (Game.GetNumRemainingTiles() < Options.MinRemainingTiles) {
        return false;
    }
    if (!Options.bAllowRiichiAfterExposure && !WinMatch.IsHandConcealed(Event.Player)) {
        return false;
    }

    for (const auto& Discard : Game.GetValidDiscards(Event.Player)) {
        if (Options.bAllowHuriTenRiichiChonbo && Options.bAllowNoTenRiichiChonbo) {
            return true;
        }
        auto NewHand = PlayerState.Hand;
        EraseSingle(NewHand.PureHand, Discard.Event.Tiles.front());
        SortHand(NewHand);

        const auto WaitingTiles = WinMatch.GetWaitingTilesInForm(NewHand);
        if (!Options.bAllowNoTenRiichiChonbo && WaitingTiles.empty()) {
            continue;
        }
        if (!Options.bAllowHuriTenRiichiChonbo &&
            !WinMatch.CanDeclareRiichi(Event.Player, NewHand, WaitingTiles, Discard.Event.Tiles)) {
            continue;
        }
        return true;
    }

    return false;
}

void Riichi::ResolveCall(FTranscriptEvent& Event) const {
    if (Event.Type == TranscriptEventType::Call) {
        Event.ScoreChanges.assign(Parent.GameInfo.PlayerStates.size(), 0);
        Event.ScoreChanges[Event.Player] = -Options.Price;
    }
}

void Riichi::ApplyCallSecondPhase(TileVisibility Visibility, const FTranscriptEvent& Event) {
    auto& PlayerStates = Parent.GameInfo.PlayerStates;
    PlayerStates[Event.Player].bRiichi = true;
}
