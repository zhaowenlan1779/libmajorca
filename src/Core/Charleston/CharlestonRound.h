// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/TileVisibility.h"

class CommonMahjong;
struct MahjongGameView;

struct CharlestonRoundOptions {
    int32 ExchangeCount = 3;
    bool bSameSuit = false;
    // Number of seats forward. Zero chooses one random direction for the round.
    int32 SeatOffset = 0;
};

// A single simultaneous exchange. Its owner decides what follows the last pick.
class CharlestonRound {
public:
    CharlestonRound(std::size_t Players, CharlestonRoundOptions Options);
    std::optional<CharlestonRoundOptions> GetOptions(int32 Player) const;
    bool ProcessInput(CommonMahjong& Game, FTranscriptEvent Event);
    void ApplyEvent(MahjongGameView& View, const FTranscriptEvent& Event, TileVisibility Visibility);
    bool IsComplete() const { return RemainingPicks == 0; }

private:
    void Exchange(CommonMahjong& Game) const;
    CharlestonRoundOptions Options;
    std::vector<std::optional<FTranscriptEvent>> Choices;
    std::size_t RemainingPicks;
};
