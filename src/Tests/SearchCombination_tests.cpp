// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/SearchCombination.h"

TEST_CASE("SearchCombination", "[SearchCombination]") {
    SECTION("should parse simple combination") {
        const CombinationPattern Pattern{CombinationType::Pung};
        const FHand Hand{.PureHand = ParseTilesSpec("111m"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 1);

        REQUIRE(Results[0].Combinations.size() == 1);

        CHECK(Results[0].Combinations[0].Exposure == ExposureType::None);
        CHECK(Results[0].Combinations[0].Type == CombinationType::Pung);
        CHECK(Results[0].Combinations[0].Tiles == Results[0].Combinations[0].Tiles);
    }
    SECTION("should fail to parse partial combination") {
        const CombinationPattern Pattern{CombinationType::Pair};
        const FHand Hand{.PureHand = ParseTilesSpec("111m"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 0);
    }
    SECTION("should parse a complex combination") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow,
                                         CombinationType::Pair};
        const FHand Hand{.PureHand = ParseTilesSpec("11234567m"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 1);
        REQUIRE(Results[0].Combinations.size() == 3);
    }
    SECTION("should parse combinations with multiple possibilities") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow,
                                         CombinationType::Pung, CombinationType::Pair};
        const FHand Hand{.PureHand = ParseTilesSpec("11123456777m"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 2);
        REQUIRE(Results[0].Combinations.size() == 4);
        REQUIRE(Results[1].Combinations.size() == 4);
    }
    SECTION("should parse combinations with wilds") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow,
                                         CombinationType::Pung, CombinationType::Pair};
        const FHand Hand{.PureHand = ParseTilesSpec("1112346777Wm"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 3);

        for (std::size_t i = 0; i < Results.size(); ++i) {
            CHECK(Results[i].Combinations.size() == 4);
        }
    }
    SECTION("should parse a real pattern") {
        const CombinationPattern Pattern{CombinationType::Pung, CombinationType::Chow,
                                         CombinationType::Chow, CombinationType::Chow,
                                         CombinationType::Pair};
        const FHand Hand{.PureHand = ParseTilesSpec("1112345678999Ws"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 6);

        for (std::size_t i = 0; i < Results.size(); ++i) {
            CHECK(Results[i].Combinations.size() == 5);
        }
    }
    SECTION("should parse multiple types of wild tiles") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow};
        const FHand Hand{.PureHand = ParseTilesSpec("1256WwWs"), .Exposures = {}};
        std::vector<FTile> AllTiles;
        for (const auto Suit : {TileSuit::Characters, TileSuit::Bamboos, TileSuit::Dots}) {
            for (int32 Rank = 1; Rank <= 9; ++Rank) {
                AllTiles.emplace_back(FTile{.Suit = Suit, .Rank = Rank});
            }
        }
        const auto Results = SearchCombinations(Hand, Pattern, AllTiles);
        REQUIRE(Results.size() == 10);

        for (std::size_t i = 0; i < Results.size(); ++i) {
            CHECK(Results[i].Combinations.size() == 2);
        }
    }
    SECTION("should take exposures as necessary") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow,
                                         CombinationType::PungKong, CombinationType::PungKong,
                                         CombinationType::Pair};
        const FHand Hand{
            .PureHand = ParseTilesSpec("11234567m"),
            .Exposures = {FExposure{
                              .Type = ExposureType::Pung,
                              .Tiles = ParseTilesSpec("333m"),
                          },
                          FExposure{
                              .Type = ExposureType::OpenKong,
                              .Tiles = ParseTilesSpec("444Wm"),
                          }},
        };
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 1);
        REQUIRE(Results[0].Combinations.size() == 5);
    }
    SECTION("should handle i-pei-ko") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow};
        const FHand Hand{.PureHand = ParseTilesSpec("112233s"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        CHECK(Results.size() == 1);
    }

    SECTION("should handle the last tile correctly") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow};
        const FHand Hand{.PureHand = ParseTilesSpec("112233s"), .Exposures = {}};
        const auto Results =
            SearchCombinations(Hand, Pattern, {}, FTile{.Suit = TileSuit::Bamboos, .Rank = 1});
        REQUIRE(Results.size() == 1);
        CHECK(Results[0].LastTileIndexInCombination == 0);
        CHECK(Results[0].Combinations[1].Exposure == ExposureType::Win);
    }
    SECTION("should handle more complicated cases of last tile") {
        const CombinationPattern Pattern{CombinationType::PungKong, CombinationType::Chow};
        const FHand Hand{.PureHand = ParseTilesSpec("333345m"), .Exposures = {}};
        const auto Results =
            SearchCombinations(Hand, Pattern, {}, FTile{.Suit = TileSuit::Characters, .Rank = 3});
        REQUIRE(Results.size() == 2);

        bool Has0 = false;
        bool Has1 = false;
        for (std::size_t i = 0; i < Results.size(); ++i) {
            if (Results[i].Combinations[0].Exposure == ExposureType::Win) {
                CHECK(Results[i].LastTileIndexInCombination == 0);
                Has0 = true;
            } else if (Results[i].Combinations[1].Exposure == ExposureType::Win) {
                CHECK(Results[i].LastTileIndexInCombination == 0);
                Has1 = true;
            } else {
                FAIL("Unexpected: neither has exposure");
            }
        }
        CHECK((Has0 && Has1));
    }
    SECTION("should handle last tile assignments with wilds") {
        const CombinationPattern Pattern{CombinationType::Pung, CombinationType::Chow,
                                         CombinationType::Chow, CombinationType::Chow,
                                         CombinationType::Pair};
        const FHand Hand{.PureHand = ParseTilesSpec("1112345678999Ws"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {},
                                                FTile{
                                                    .Suit = TileSuit::Bamboos,
                                                    .Rank = -1,
                                                });
        REQUIRE(Results.size() == 12);
    }
    SECTION("should parse multiple types of wild tiles with last tile assignment") {
        const CombinationPattern Pattern{CombinationType::Chow, CombinationType::Chow,
                                         CombinationType::Chow};
        const FHand Hand{.PureHand = ParseTilesSpec("46m46s34p5wWmWw"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {},
                                                FTile{
                                                    .Suit = TileSuit::Wild,
                                                    .Rank = -1,
                                                });
        REQUIRE(Results.size() == 3);
    }

    SECTION("should allow for specifying ChowPungKong") {
        const CombinationPattern Pattern{
            CombinationType::ChowPungKong, CombinationType::ChowPungKong,
            CombinationType::ChowPungKong, CombinationType::ChowPungKong, CombinationType::Pair};
        const FHand Hand{.PureHand = ParseTilesSpec("1112345678999Ws"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 9);

        for (std::size_t i = 0; i < Results.size(); ++i) {
            CHECK(Results[i].Combinations.size() == 5);
        }
    }
}

TEST_CASE("SearchFourteenCardinals", "[SearchCombination]") {
    SECTION("should parse regular fourteen cardinals") {
        {
            const FHand Hand{.PureHand = ParseTilesSpec("19m19s129p1234567z"), .Exposures = {}};
            const auto Result = SearchFourteenCardinals(Hand, {});
            CHECK(Result == FourteenCardinalResults::None);
        }

        {
            const FHand Hand{.PureHand = ParseTilesSpec("556677m23466p567s")};
            const auto Result =
                SearchFourteenCardinals(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 6});
            CHECK(Result == FourteenCardinalResults::None);
        }

        {
            const FHand Hand{.PureHand = ParseTilesSpec("19m199s19p1234567z"), .Exposures = {}};
            const auto Result = SearchFourteenCardinals(Hand, {});
            CHECK(Result == FourteenCardinalResults::Regular);
        }
    }

    SECTION("should prefer thirteen waits") {
        const FHand Hand{.PureHand = ParseTilesSpec("19m1s19p1234567zWWw"), .Exposures = {}};
        const auto Result =
            SearchFourteenCardinals(Hand, FTile{.Suit = TileSuit::Wild, .Rank = -1});
        CHECK(Result == FourteenCardinalResults::Pure);
    }
}
TEST_CASE("FindCalls", "[SearchCombination]") {
    SECTION("should find simple pung") {
        const FHand Hand{.PureHand = ParseTilesSpec("112345m"), .Exposures = {}};
        const auto Calls =
            FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 1}, ExposureType::Pung, {});
        REQUIRE(Calls.size() == 1);
        REQUIRE(Calls[0].Tiles.size() == 3);
        CHECK(Calls[0].FirstTile.Suit == TileSuit::Characters);
        CHECK(Calls[0].FirstTile.Rank == 1);
    }
    SECTION("should find simple chow") {
        const FHand Hand{.PureHand = ParseTilesSpec("112345m"), .Exposures = {}};
        const auto Calls =
            FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 3}, ExposureType::Chow, {});
        REQUIRE(Calls.size() == 3);
        for (std::size_t i = 0; i < Calls.size(); ++i) {
            CHECK(Calls[i].Tiles.size() == 3);
        }
    }
    SECTION("should find complex chow with wilds") {
        const FHand Hand{.PureHand = ParseTilesSpec("112345WWm"), .Exposures = {}};
        const auto Calls =
            FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 7}, ExposureType::Chow, {});
        REQUIRE(Calls.size() == 4);
    }
    SECTION("should properly try all tiles") {
        const FHand Hand{.PureHand = ParseTilesSpec("112345WWm"), .Exposures = {}};
        // 34, 3W, 4W (456), 4W (345), WW (345), WW (456), WW (567)
        const auto Calls =
            FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 5}, ExposureType::Chow, {});
        REQUIRE(Calls.size() == 7);
    }
    SECTION("should find complex pung with wilds") {
        const FHand Hand{.PureHand = ParseTilesSpec("3Wm4w"), .Exposures = {}};
        const auto Calls =
            FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 3}, ExposureType::Pung, {});
        REQUIRE(Calls.size() == 1);

        const auto Calls2 =
            FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 4}, ExposureType::Pung, {});
        REQUIRE(Calls2.size() == 1);
    }

    std::vector<FTile> AllTiles;
    for (const auto Suit : {TileSuit::Characters, TileSuit::Bamboos, TileSuit::Dots}) {
        for (int32 Rank = 1; Rank <= 9; ++Rank) {
            AllTiles.emplace_back(FTile{.Suit = Suit, .Rank = Rank});
        }
    }
    SECTION("should support calling wilds on chow") {
        const FHand Hand{.PureHand = ParseTilesSpec("123456789m123s"), .Exposures = {}};
        const auto Calls = FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = -1},
                                     ExposureType::Chow, AllTiles);
        REQUIRE(Calls.size() == 21);
    }
    SECTION("should support calling wilds on pung") {
        const FHand Hand{.PureHand = ParseTilesSpec("11m99m334s24Wp"), .Exposures = {}};
        const auto Calls = FindCalls(Hand, FTile{.Suit = TileSuit::Wild, .Rank = -1},
                                     ExposureType::Pung, AllTiles);
        REQUIRE(Calls.size() == 5);
    }
    SECTION("should support extended concealed kong possibilities") {
        const FHand Hand{.PureHand = ParseTilesSpec("1111WWWWm1111WWWWw"), .Exposures = {}};
        const auto Calls = FindCalls(Hand, FTile{.Suit = TileSuit::Characters, .Rank = 1},
                                     ExposureType::ConcealedKong, AllTiles);
        REQUIRE(Calls.size() == 35);

        for (const auto& Call : Calls) {
            CHECK(Call.Tiles.size() == 4);
            const FTile ExpectedTile{.Suit = TileSuit::Characters, .Rank = 1};
            CHECK(Call.FirstTile == ExpectedTile);
        }
    }
}
