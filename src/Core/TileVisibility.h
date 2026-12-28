#pragma once

#include <optional>
#include "Core/MahjongRule.h"

// No observer means the server's complete view.
struct TileVisibility {
    std::optional<int32> Observer;

    static FTile ForOpponent(const FTile& Tile) {
        return IsTransparent(Tile.Type) ? Tile : FTile{.Suit = TileSuit::Flower, .Rank = 0};
    }

    FTile InHand(int32 Player, const FTile& Tile) const {
        return Observer && *Observer != Player ? ForOpponent(Tile) : Tile;
    }

    void RemoveFromHand(FHand& Hand, int32 Player, const FTile& Tile) const {
        const auto Visible = InHand(Player, Tile);
        if (Visible.Rank != 0) {
            EraseSingle(Hand.PureHand, Visible);
            return;
        }
        // Unknown tiles need only have rank zero, regardless of suit.
        auto It = std::find_if(Hand.PureHand.begin(), Hand.PureHand.end(),
                               [](const FTile& T) { return T.Rank == 0; });
        if (It != Hand.PureHand.end()) {
            Hand.PureHand.erase(It);
        }
    }
};
