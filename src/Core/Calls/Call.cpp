// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Call.h"
#include "Core/CommonMahjong.h"

std::vector<FTile> MahjongCall::GetTilesToCall() const {
    if (Parent.Transcript.empty()) {
        return {};
    }
    const auto& Event = Parent.Transcript.back();
    if (Event.Type != TranscriptEventType::Discard) {
        return {};
    }
    return Event.Tiles;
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
                             bool bAddRemainderToRiichi) const {
    Game.ApplyEvent(std::move(ActualEvent), FilteredEvent, bAddRemainderToRiichi);
}

void MahjongCall::SetNextPick(int32 Player, int32 NumTiles, bool bFromBack) {
    Parent.NextPickPlayer = Player;
    Parent.NextDiscardPlayer = -1;
    Parent.NextPickNumTiles = NumTiles;
    Parent.bNextPickFromBack = bFromBack;
}

void MahjongCall::RemoveTileFromUnknownPureHand(int32 Player, const FTile& Tile) const {
    auto& Hand = Parent.GameInfo.PlayerStates[Player].Hand;
    if (IsTransparent(Tile.Type)) {
        EraseSingle(Hand.PureHand, Tile);
    } else {
        // Remove one single unknown tile
        for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
            if (Hand.PureHand[i].Rank == 0) {
                Hand.PureHand.erase(Hand.PureHand.begin() + i);
                break;
            }
        }
    }
}

void MahjongCall::OnChonbo(CommonMahjong& Game, int32 Player,
                           std::vector<int32> ScoreChanges) const {
    Game.OnChonbo(Player, std::move(ScoreChanges));
}

void MahjongCall::OnWinningHand(CommonMahjong& Game, int32 Player,
                                std::vector<int32> ScoreChanges) const {
    Game.OnWinningHand(Player, std::move(ScoreChanges));
}
