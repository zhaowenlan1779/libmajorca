// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/MahjongRule.h"

TEST_CASE("Full, suited and ranked wilds have distinct targets", "[MahjongRule]") {
    const FTile Full{TileSuit::Wild, -1};
    for (const auto& Tile : ParseTilesSpec("123456789m123456789s123456789p1234567z12345678f")) {
        CHECK(CanRepresent(Full, Tile));
        CHECK(CanRepresent(FTile{TileSuit::Symbols, -1}, Tile) == (Tile.Suit == TileSuit::Symbols));
        CHECK(CanRepresent(FTile{TileSuit::Wild, 7}, Tile) ==
              (IsNumberedSuit(Tile.Suit) && Tile.Rank == 7));
    }
}

TEST_CASE("ParseTilesSpec", "[MahjongRule]") {
    SECTION("parse uniform tiles") {
        const auto Tiles = ParseTilesSpec("1234567890m");
        REQUIRE(Tiles.size() == 10);
        for (int32 i = 0; i < 9; ++i) {
            CHECK(Tiles[i].Suit == TileSuit::Characters);
            CHECK(Tiles[i].Rank == i + 1);
            CHECK(Tiles[i].Type == TileType::Normal);
        }
        CHECK(Tiles[9].Suit == TileSuit::Characters);
        CHECK(Tiles[9].Rank == 5);
        CHECK(Tiles[9].Type == TileType::Aka);
    }

    SECTION("parse tiles with mulitple suits") {
        const auto Tiles = ParseTilesSpec("123m456s789p123z");
        REQUIRE(Tiles.size() == 12);
        int32 Idx = 0;
        for (const auto Suit :
             {TileSuit::Characters, TileSuit::Bamboos, TileSuit::Dots, TileSuit::Symbols}) {
            for (int32 i = 0; i < 3; ++i, ++Idx) {
                CHECK(Tiles[Idx].Suit == Suit);
                CHECK(Tiles[Idx].Rank == (i + static_cast<int32>(Suit) * 3) % 9 + 1);
                CHECK(Tiles[Idx].Type == TileType::Normal);
            }
        }
    }

    SECTION("parse wild tiles") {
        const auto Tiles = ParseTilesSpec("WWmWWw123w");
        REQUIRE(Tiles.size() == 7);
        for (int32 i = 0; i < 2; ++i) {
            CHECK(Tiles[i].Suit == TileSuit::Characters);
            CHECK(Tiles[i].Rank == -1);
            CHECK(Tiles[i].Type == TileType::Normal);
        }
        for (int32 i = 3; i < 4; ++i) {
            CHECK(Tiles[i].Suit == TileSuit::Wild);
            CHECK(Tiles[i].Rank == -1);
            CHECK(Tiles[i].Type == TileType::Normal);
        }
        for (int32 i = 4; i < 7; ++i) {
            CHECK(Tiles[i].Suit == TileSuit::Wild);
            CHECK(Tiles[i].Rank == i - 3);
            CHECK(Tiles[i].Type == TileType::Normal);
        }
    }
}
