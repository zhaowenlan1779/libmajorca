// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include "Core/Calls/Riichi.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/WinMatcher/WinMatcher.h"

Riichi::Riichi(MahjongGameView& Parent, WinMatcher& InWinMatcher, const RiichiOptions& InOptions)
    : MahjongCall(Parent), WinMatch(InWinMatcher), Options(InOptions) {}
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
    if (Event.Player != Parent.NextDiscardPlayer) {
        return false;
    }

    const auto& PlayerPersistent = Parent.GameInfo.PlayerPersistentStates[Event.Player];
    const auto& PlayerState = Parent.GameInfo.PlayerStates[Event.Player];
    if (PlayerState.bRiichi) {
        return false;
    }
    if (PlayerPersistent.Score < Options.Price && !Options.bAllowNegative) {
        return false;
    }
    if (Parent.GetNumRemainingTiles() < Options.MinRemainingTiles) {
        return false;
    }
    const auto& Hand = PlayerState.Hand;
    if (!Options.bAllowRiichiAfterExposure) {
        if (std::find_if(Hand.Exposures.begin(), Hand.Exposures.end(),
                         [](const FExposure& Exposure) {
                             return Exposure.Type != ExposureType::Flowers &&
                                    Exposure.Type != ExposureType::ConcealedKong;
                         }) != Hand.Exposures.end()) {
            return false;
        }
    }

    if (Options.bAllowHuriTenRiichiChonbo && Options.bAllowNoTenRiichiChonbo) {
        return true;
    }

    bool bExistsValidDiscard = false;
    auto SortedHand = Hand;
    SortHand(SortedHand);

    for (std::size_t i = 0; i < SortedHand.PureHand.size(); ++i) {
        if (i != 0 && IsSameSuitRank(SortedHand.PureHand[i], SortedHand.PureHand[i - 1])) {
            continue;
        }
        auto NewHand = SortedHand;
        EraseSingle(NewHand.PureHand, SortedHand.PureHand[i]);

        const auto WaitingTiles = WinMatch.GetWaitingTilesInForm(NewHand);
        if (!Options.bAllowNoTenRiichiChonbo && WaitingTiles.empty()) {
            continue;
        }
        if (!Options.bAllowHuriTenRiichiChonbo &&
            !WinMatch.CanDeclareRiichi(Event.Player, NewHand, WaitingTiles,
                                       std::span{SortedHand.PureHand}.subspan(i, 1))) {
            continue;
        }
        bExistsValidDiscard = true;
        break;
    }

    return bExistsValidDiscard;
}

void Riichi::ExecuteCall(CommonMahjong& Game, FTranscriptEvent Event) {
    ApplyEvent(Game, std::move(Event));
}

void Riichi::ExecuteCallSecondPhase(CommonMahjong& Game, FTranscriptEvent Event) {
    auto& PlayerStates = Parent.GameInfo.PlayerStates;
    PlayerStates[Event.Player].bRiichi = true;

    Event.ScoreChanges.clear();
    Event.ScoreChanges.resize(PlayerStates.size());
    Event.ScoreChanges[Event.Player] = -Options.Price;
    ApplyEvent(Game, std::move(Event), {}, true);
}

void Riichi::OnEventSecondPhase(int32 SelfPlayerIdx, const FTranscriptEvent& Event) {
    auto& PlayerStates = Parent.GameInfo.PlayerStates;
    PlayerStates[Event.Player].bRiichi = true;
}
