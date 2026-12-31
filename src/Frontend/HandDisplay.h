#pragma once

#include "Core/CommonMahjongCommon.h"

// A concealed kong normally has two backs, even when we know its tiles.
// A settlement that publishes the kongs turns all four faces up.
inline bool ShowAllKongTiles(const MahjongGameView& View) {
    return !View.Transcript.empty() && View.Transcript.back().Type == TranscriptEventType::GameEnd &&
           !View.Transcript.back().Tiles.empty();
}
