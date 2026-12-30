// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Call.h"
#include "Core/CommonMahjongCommon.h"

std::optional<FTranscriptEvent> MahjongCall::GetEventToCall() const {
    if (Parent.Transcript.empty()) {
        return {};
    }
    const auto& LastEvent = Parent.Transcript.back();
    if (LastEvent.Type == TranscriptEventType::Call) {
        // This works if the call is the result of a delayed call made before a discard
        if (Parent.Transcript.size() < 3) {
            return {};
        }
        const auto& SecondLastEvent = Parent.Transcript[Parent.Transcript.size() - 2];
        const auto& ThirdLastEvent = Parent.Transcript[Parent.Transcript.size() - 3];
        if (SecondLastEvent.Type == TranscriptEventType::Discard &&
            ThirdLastEvent.Type == TranscriptEventType::CallFirstPhase) {
            return SecondLastEvent;
        }
    }
    if (LastEvent.Type == TranscriptEventType::Discard) {
        return LastEvent;
    }
    return {};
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

void MahjongCall::SetNextPick(int32 Player, int32 NumTiles, bool bFromBack) {
    Parent.NextPickPlayer = Player;
    Parent.NextDiscardPlayer = -1;
    Parent.NextPickNumTiles = NumTiles;
    // Once the replacement stack is exhausted, leave the indicators untouched.
    Parent.bNextPickFromBack =
        bFromBack && Parent.GameInfo.WallIndexBack + NumTiles <= Parent.MaxBackDraws;
}
