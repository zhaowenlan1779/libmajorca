// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Call.h"
#include "Core/CommonMahjong.h"

std::optional<FTranscriptEvent> MahjongCall::GetEventToCall() const {
    if (Parent.Transcript.empty()) {
        return {};
    }
    int32 Idx = Parent.Transcript.size() - 1;
    while (Parent.Transcript[Idx].Type == TranscriptEventType::CallDelayedExecution) {
        --Idx;
    }
    if (Parent.Transcript[Idx].Type != TranscriptEventType::Discard) {
        return {};
    }
    return Parent.Transcript[Idx];
}

bool MahjongCall::HasInHand(int32 Player, std::vector<FTile> AdditionalTiles,
                            const std::vector<FTile>& OrigTiles) const {
    auto Tiles = Parent.GameInfo.PlayerStates[Player].Hand.PureHand;
    for (const auto& Tile : OrigTiles) {
        if (!EraseSingle(AdditionalTiles, Tile) && !EraseSingle(Tiles, Tile)) {
            return false;
        }
    }
    return AdditionalTiles.empty();
}

void MahjongCall::ApplyEvent(CommonMahjong& Game, FTranscriptEvent ActualEvent,
                             const std::optional<FTranscriptEvent>& FilteredEvent,
                             bool bApplyScore) const {
    Game.ApplyEvent(std::move(ActualEvent), FilteredEvent, bApplyScore);
}

void MahjongCall::SetNextPick(int32 Player, int32 NumTiles, bool bFromBack) {
    Parent.NextPickPlayer = Player;
    Parent.NextDiscardPlayer = -1;
    Parent.NextPickNumTiles = NumTiles;
    Parent.bNextPickFromBack = bFromBack;
}

void MahjongCall::AddPendingWin(CommonMahjong& Game, const FTranscriptEvent& Event) const {
    Game.AddPendingWin(Event);
}
