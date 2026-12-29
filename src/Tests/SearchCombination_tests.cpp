// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <map>
#include <set>
#include <tuple>
#include <catch2/catch_test_macros.hpp>
#include "Core/SearchCombination.h"

TEST_CASE("Small hands agree with independent chow, pung and pair enumeration",
          "[SearchCombination]") {
    // Work backwards from each legal target, replacing up to two tiles with
    // wilds. Keep all winning positions for the last physical tile in the hand.
    using C = CombinationType;
    using Tiles = std::vector<FTile>;
    using Shape = std::tuple<C, FTile, FTile, int>; // set, start, pair, winning position (3 = pair)
    const auto Targets = ParseTilesSpec("123456789m123456789s123456789p1z");
    const auto Alphabet = ParseTilesSpec("1234m12s1z2wWmWw");
    std::map<Tiles, std::set<Shape>> Expected;
    for (auto A : Targets) {
        for (auto B : Targets) {
            for (auto Type : {C::Chow, C::Pung}) {
                if (Type == C::Chow && (A.Suit == TileSuit::Symbols || A.Rank > 7))
                    continue;
                if (Type == C::Pung && A == B)
                    continue; // five identical tiles
                Tiles Target{A, A, A, B, B};
                if (Type == C::Chow) {
                    ++Target[1].Rank;
                    Target[2].Rank += 2;
                }
                Tiles Physical;
                auto Replace = [&](auto&& Recurse, int Wilds) -> void {
                    if (Physical.size() == Target.size()) {
                        auto Key = Physical;
                        std::sort(Key.begin(), Key.end());
                        for (int i = 0; i < 5; ++i) {
                            if (Physical[i] == Key.back())
                                Expected[Key].emplace(Type, A, B,
                                                      i >= 3            ? 3
                                                      : Type == C::Pung ? 0
                                                                        : i);
                        }
                        return;
                    }
                    const auto T = Target[Physical.size()];
                    for (auto X : Alphabet) {
                        const bool CanReplace = X == FTile{TileSuit::Wild, -1} ||
                                                (X == FTile{TileSuit::Characters, -1} &&
                                                 T.Suit == TileSuit::Characters) ||
                                                (X == FTile{TileSuit::Wild, 2} && T.Rank == 2 &&
                                                 T.Suit != TileSuit::Symbols);
                        if (X != T && (Wilds == 2 || !CanReplace))
                            continue;
                        Physical.push_back(X);
                        Recurse(Recurse, Wilds + (X != T));
                        Physical.pop_back();
                    }
                };
                Replace(Replace, 0);
            }
        }
    }

    Tiles Input;
    auto Compare = [&](auto&& Recurse, std::size_t From, int Wilds) -> void {
        if (Input.size() < 5) {
            for (auto i = From; i < Alphabet.size(); ++i) {
                const auto X = Alphabet[i];
                const int Count = Wilds + (X.Rank == -1 || X.Suit == TileSuit::Wild);
                if (Count <= 2) {
                    Input.push_back(X);
                    Recurse(Recurse, i, Count);
                    Input.pop_back();
                }
            }
            return;
        }
        auto Key = Input;
        std::sort(Key.begin(), Key.end());
        FHand Hand{.PureHand = Input};
        SortHand(Hand);
        std::string Spec;
        for (auto T : Input)
            Spec += T.ToString();
        CAPTURE(Spec);
        std::set<Shape> Actual;
        const auto Results =
            SearchCombinations(Hand, {C::ChowPungKong, C::Pair}, Targets, Key.back());
        for (const auto& R : Results) {
            const auto& Set = R.Combinations.at(0);
            const auto& Pair = R.Combinations.at(1);
            const int Win = Pair.Exposure == ExposureType::Win ? 3 : R.LastTileIndexInCombination;
            Actual.emplace(Set.Type, FTile{Set.Tiles[0].Suit, Set.Tiles[0].Rank},
                           FTile{Pair.Tiles[0].Suit, Pair.Tiles[0].Rank}, Win);
            auto Originals = Set.OriginalTiles;
            Originals.insert(Originals.end(), Pair.OriginalTiles.begin(), Pair.OriginalTiles.end());
            std::sort(Originals.begin(), Originals.end());
            REQUIRE(Originals == Key);
        }
        REQUIRE(Actual == Expected[Key]);
    };
    Compare(Compare, 0, 0);
}

TEST_CASE("Search preserves the physical winning tile", "[SearchCombination]") {
    using C = CombinationType;
    SECTION("The winning red five can be in either chow") {
        const FHand Hand{.PureHand = ParseTilesSpec("345067m")};
        const auto Red = ParseTilesSpec("0m").front();
        for (const bool Early : {false, true}) {
            const auto Results = SearchCombinations(Hand, {C::Chow, C::Chow}, {}, Red, Early);
            REQUIRE(Results.size() == (Early ? 1 : 2));
            for (const auto& Result : Results) {
                int Reds = 0, Wins = 0;
                for (const auto& Comb : Result.Combinations) {
                    for (const auto& Tile : Comb.Tiles)
                        Reds += IsAka(Tile.Type);
                    if (Comb.Exposure != ExposureType::Win)
                        continue;
                    ++Wins;
                    const auto I = Result.LastTileIndexInCombination;
                    REQUIRE(I >= 0);
                    CHECK(Comb.Tiles.at(I) == Red);
                    CHECK(Comb.OriginalTiles.at(I) == Red);
                }
                CHECK(Wins == 1);
                CHECK(Reds == 1);
            }
        }
    }
    SECTION("A pair of wilds preserves both originals") {
        const auto All = ParseTilesSpec("1m7z");
        const FHand Hand{.PureHand = ParseTilesSpec("WWw")};
        const auto Results = SearchCombinations(Hand, {C::Pair}, All);
        REQUIRE(Results.size() == 2);
        for (const auto& R : Results)
            CHECK(R.Combinations.front().OriginalTiles == Hand.PureHand);
    }
    SECTION("A ranked wild can start the search from the middle of a chow") {
        FHand Hand{.PureHand = ParseTilesSpec("2wWmWw")};
        Hand.PureHand.front().Type = TileType::AkaTransparent;
        const auto Winner = Hand.PureHand.front();
        const auto All = ParseTilesSpec("123456789m");
        for (bool MarkWinner : {false, true}) {
            const auto Results = SearchCombinations(
                Hand, {C::Chow}, All, MarkWinner ? std::optional{Winner} : std::nullopt);
            REQUIRE(Results.size() == 2); // 123m and 234m
            for (const auto& Result : Results) {
                const auto& Chow = Result.Combinations.front();
                const int Index = 2 - Chow.Tiles.front().Rank;
                REQUIRE((Index == 0 || Index == 1));
                CHECK(Chow.OriginalTiles.at(Index) == Winner);
                CHECK(Chow.Tiles.at(Index) ==
                      FTile{TileSuit::Characters, 2, TileType::WildAssignedAkaTransparent});
                CHECK(Result.LastTileIndexInCombination == (MarkWinner ? Index : -1));
                auto Originals = Chow.OriginalTiles;
                std::sort(Originals.begin(), Originals.end());
                auto Expected = Hand.PureHand;
                std::sort(Expected.begin(), Expected.end());
                CHECK(Originals == Expected);
            }
        }
    }
    SECTION("Reserving a winner between two other copies preserves their exact types") {
        const FTile Red{TileSuit::Characters, 5, TileType::Aka};
        const FTile Visible{TileSuit::Characters, 5, TileType::AkaTransparent};
        const FHand Hand{.PureHand = {{TileSuit::Characters, 5}, Red, Visible}};
        const auto Results = SearchCombinations(Hand, {C::Pung}, {}, Red);
        REQUIRE(Results.size() == 1);
        auto Originals = Results.front().Combinations.front().OriginalTiles;
        std::sort(Originals.begin(), Originals.end());
        CHECK(Originals == Hand.PureHand);
        CHECK(SearchCombinations(Hand, {C::Pung}, {},
                                 FTile{TileSuit::Characters, 5, TileType::Transparent})
                  .empty());
    }
    SECTION("A flower does not occupy a combination slot or shift exposure indices") {
        const FHand Hand{
            .PureHand = ParseTilesSpec("11m"),
            .Exposures = {{.Type = ExposureType::Flowers, .Tiles = ParseTilesSpec("1f")},
                          {.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("222z")}}};
        const auto Results = SearchCombinations(Hand, {C::Pair, C::Pung}, {});
        REQUIRE(Results.size() == 1);
        CHECK(Results.front().Combinations.front().ExposureIdx == 1);
    }
    SECTION("Fourteen Cardinals requires the entire closed hand") {
        FHand Hand{.PureHand = ParseTilesSpec("119m19s19p1234567z")};
        Hand.Exposures.push_back({.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("222z")});
        CHECK(SearchFourteenCardinals(Hand) == FourteenCardinalResults::None);
        Hand.Exposures.clear();
        Hand.PureHand.push_back(FTile{TileSuit::Symbols, 7});
        CHECK(SearchFourteenCardinals(Hand) == FourteenCardinalResults::None);
    }
}

TEST_CASE("Search handles the last usable mask bit and rejects oversized inputs",
          "[SearchCombination]") {
    FHand Hand{.PureHand = ParseTilesSpec("123456789m123456789s123456789p12345z")};
    CombinationPattern Pattern(32, CombinationType::Single);
    CHECK(SearchCombinations(Hand, Pattern, {}).size() == 1);
    CHECK(SearchCombinations(Hand, {CombinationType::Count}, {}).empty());
    Hand.PureHand.push_back({TileSuit::Symbols, 6});
    Pattern.push_back(CombinationType::Single);
    CHECK(SearchCombinations(Hand, Pattern, {}).empty());
}

TEST_CASE("SearchCombination", "[SearchCombination]") {
    SECTION("should parse simple combination") {
        const CombinationPattern Pattern{CombinationType::Pung};
        const FHand Hand{.PureHand = ParseTilesSpec("111m"), .Exposures = {}};
        const auto Results = SearchCombinations(Hand, Pattern, {});
        REQUIRE(Results.size() == 1);

        REQUIRE(Results[0].Combinations.size() == 1);

        CHECK(Results[0].Combinations[0].Exposure == ExposureType::None);
        CHECK(Results[0].Combinations[0].Type == CombinationType::Pung);
        CHECK(Results[0].Combinations[0].Tiles == Hand.PureHand);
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
