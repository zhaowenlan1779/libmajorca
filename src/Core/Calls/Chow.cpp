// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Chow.h"

Chow::Chow(MahjongGameView& Parent) : ExposureCall(Parent) {}

Chow::~Chow() = default;

ExposureType Chow::GetExposureType() const {
    return ExposureType::Chow;
}

std::vector<FTile> Chow::GetExpectedTiles(const FTile& FirstTile) const {
    std::vector<FTile> Tiles;
    auto CurTile = FirstTile;
    for (int32 i = 0; i < 3; ++i) {
        Tiles.emplace_back(CurTile);
        ++CurTile.Rank;
    }
    return Tiles;
}

bool Chow::CheckCall(int32 Player, const FHand& SortedHand) const {
    if (Player != Parent.NextPickPlayer) {
        return false;
    }
    return ExposureCall::CheckCall(Player, SortedHand);
}

bool Chow::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Data.size() < 3) {
        return false;
    }
    const FTile FirstTile{
        .Suit = static_cast<TileSuit>(Event.Data[1]),
        .Rank = Event.Data[2],
    };

    if (FirstTile.Suit != TileSuit::Characters && FirstTile.Suit != TileSuit::Bamboos &&
        FirstTile.Suit != TileSuit::Dots) {
        return false;
    }
    return ExposureCall::ValidateCall(Event);
}
