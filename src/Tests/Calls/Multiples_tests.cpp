// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_template_test_macros.hpp>
#include "Core/Calls/Multiples.h"
#include "Core/Calls/Riichi.h"
#include "Core/CommonMahjong.h"
#include "Tests/Calls/CallTests.h"

static void PrepareTranscriptForExposure(MahjongGameView& GameView, int32 Player,
                                         const FTile& DiscardTile, int32 TilesRemaining = 15) {
    GameView.GameInfo.WallIndex =
        GameView.GameInfo.TotalNumTiles - GameView.GameInfo.TotalRetainTiles - TilesRemaining - 1;
    GameView.GameInfo.WallIndexBack = 1;

    GameView.Transcript.clear();
    for (int32 i : {0, 1, 2, 3}) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = i});
    }
    for (int32 i : {0, 1, 2, 3}) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = i});
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Discard, .Player = i});
    }
    GameView.Transcript.emplace_back(
        FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = Player});
    GameView.Transcript.emplace_back(
        FTranscriptEvent{.Type = TranscriptEventType::Discard,
                         .Player = Player,
                         .Tiles = {DiscardTile},
                         .Data = {static_cast<int32>(TileOrientation::Normal)}});

    auto DiscardTiles = ParseTilesSpec("12345678p");
    DiscardTiles.emplace_back(DiscardTile);
    GameView.GameInfo.PlayerStates[Player].Discards = {
        .Tiles = std::move(DiscardTiles),
        .TileOrientations{9, TileOrientation::Normal},
    };
}

constexpr FTile CalledTile{.Suit = TileSuit::Characters, .Rank = 3, .Type = TileType::Aka};

TEST_CASE("Only adjacent calls explicitly linked share priority", "[Core][Calls]") {
    auto [System, Game] = MakeDummyMahjong();
    PrepareTranscriptForExposure(Game, 3, CalledTile);
    Game.NextPickPlayer = 0;
    Game.GameInfo.PlayerStates[0].Hand.PureHand = ParseTilesSpec("24m");
    Game.GameInfo.PlayerStates[2].Hand.PureHand = ParseTilesSpec("333m");

    auto& Calls = Game.Rules.Calls;
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering, std::make_unique<Pung>(Game, false));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(Game, false), true);
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly,
                       std::make_unique<Chow>(Game, false));

    const auto Groups = Game.GetAllowedCalls();
    REQUIRE(Groups.size() == 2);
    using Choices = std::vector<std::pair<int32, CallType>>;
    CHECK(Groups[0].Calls == Choices{{2, CallType::Pung}, {2, CallType::OpenKong}});
    CHECK(Groups[1].Calls == Choices{{0, CallType::Chow}});
}

template <typename TestType>
static std::vector<FTile> GetTestTilesNonWild() {
    if constexpr (std::is_same_v<TestType, Chow>) {
        return ParseTilesSpec("24m");
    } else if constexpr (std::is_same_v<TestType, Pung>) {
        return ParseTilesSpec("33m");
    } else if constexpr (std::is_same_v<TestType, OpenKong>) {
        return ParseTilesSpec("333m");
    } else if constexpr (std::is_same_v<TestType, Quint>) {
        return ParseTilesSpec("3333m");
    } else { // Sextet
        return ParseTilesSpec("33333m");
    }
}

template <typename TestType>
static constexpr CallType ToCallType() {
    if constexpr (std::is_same_v<TestType, Chow>) {
        return CallType::Chow;
    } else if constexpr (std::is_same_v<TestType, Pung>) {
        return CallType::Pung;
    } else if constexpr (std::is_same_v<TestType, OpenKong>) {
        return CallType::OpenKong;
    } else if constexpr (std::is_same_v<TestType, Quint>) {
        return CallType::Quint;
    } else { // Sextet
        return CallType::Sextet;
    }
}

template <typename TestType>
static constexpr ExposureType ToExposureType() {
    if constexpr (std::is_same_v<TestType, Chow>) {
        return ExposureType::Chow;
    } else if constexpr (std::is_same_v<TestType, Pung>) {
        return ExposureType::Pung;
    } else if constexpr (std::is_same_v<TestType, OpenKong>) {
        return ExposureType::OpenKong;
    } else if constexpr (std::is_same_v<TestType, Quint>) {
        return ExposureType::Quint;
    } else { // Sextet
        return ExposureType::Sextet;
    }
}

template <typename TestType>
static void CheckEvent(const FTranscriptEvent& Event) {
    CHECK(Event.Type == TranscriptEventType::Call);
    CHECK(Event.Player == 0);
    CHECK(Event.ScoreChanges.empty());
    CHECK(Event.bIsLastPickedTile == false);

    if (std::is_same_v<TestType, Chow>) {
        const std::vector<int32> ExpectedData{static_cast<int32>(ToCallType<TestType>()),
                                              static_cast<int32>(TileSuit::Characters), 2};
        CHECK(Event.Data == ExpectedData);

        REQUIRE(Event.Tiles.size() == 3);
        for (std::size_t i = 0; i < 3; ++i) {
            if (i == 1) {
                CHECK(Event.Tiles[i] == CalledTile);
            } else {
                CHECK(Event.Tiles[i] ==
                      FTile{.Suit = TileSuit::Characters, .Rank = static_cast<int32>(i + 2)});
            }
        }
    } else {
        const std::vector<int32> ExpectedData{static_cast<int32>(ToCallType<TestType>()),
                                              static_cast<int32>(TileSuit::Characters), 3};
        CHECK(Event.Data == ExpectedData);

        const auto TestTiles = GetTestTilesNonWild<TestType>();
        REQUIRE(Event.Tiles.size() == TestTiles.size() + 1);
        bool bSeenCalledTile = false;
        for (const auto& Tile : Event.Tiles) {
            if (Tile == CalledTile) {
                CHECK(!bSeenCalledTile);
                bSeenCalledTile = true;
            } else {
                CHECK(Tile == FTile{.Suit = TileSuit::Characters, .Rank = 3});
            }
        }
    }
}

template <typename TestType>
static void CheckAllowedEventsPresent(const AllowedEvents& Allowed) {
    REQUIRE(Allowed.Calls.size() == 1);
    CHECK(!Allowed.bForceSelectLastPickedTile);
    CheckEvent<TestType>(Allowed.Calls[0].Event);
    if constexpr (std::is_same_v<TestType, Chow>) {
        CHECK(Allowed.Calls[0].CalledTileIndex == 1);
    }
}

template <typename TestType>
static void CheckExposure(const FExposure& Exposure) {
    CHECK(Exposure.Type == ToExposureType<TestType>());
    CHECK(Exposure.FromPlayer == 2);
    CHECK(Exposure.OriginalTiles == Exposure.Tiles);
    if constexpr (std::is_same_v<TestType, Chow>) {
        REQUIRE(Exposure.Tiles.size() == 3);
        for (std::size_t i = 0; i < 3; ++i) {
            if (i == 1) {
                CHECK(Exposure.Tiles[i] == CalledTile);
            } else {
                CHECK(Exposure.Tiles[i] ==
                      FTile{.Suit = TileSuit::Characters, .Rank = static_cast<int32>(i + 2)});
            }
        }
        CHECK(Exposure.CalledTileIndex == 1);
    } else {
        const auto TestTiles = GetTestTilesNonWild<TestType>();
        REQUIRE(Exposure.Tiles.size() == TestTiles.size() + 1);
        for (std::size_t i = 0; i < Exposure.Tiles.size(); ++i) {
            const auto& Tile = Exposure.Tiles[i];
            if (Tile == CalledTile) {
                CHECK(Exposure.CalledTileIndex == static_cast<int32>(i));
            } else {
                CHECK(Tile == FTile{.Suit = TileSuit::Characters, .Rank = 3});
            }
        }
    }
}

TEMPLATE_TEST_CASE("ExposureCall", "[Calls][ExposureCall]", Chow, Pung, OpenKong, Quint, Sextet) {
    auto [ServerSystem, GameView] = MakeDummyMahjong();

    PrepareTranscriptForExposure(GameView, 2, CalledTile);
    auto& Hand = GameView.GameInfo.PlayerStates[0].Hand;

    Hand.PureHand = ParseTilesSpec("123s123p999z");
    const auto TestTiles = GetTestTilesNonWild<TestType>();
    Hand.PureHand.insert(Hand.PureHand.end(), TestTiles.begin(), TestTiles.end());
    SortHand(Hand);

    auto Call = std::make_unique<TestType>(GameView, false);
    const bool bShouldAllowNonNext = !std::is_same_v<TestType, Chow>;
    SECTION("CheckCall, GetAllowedEvents") {
        SECTION("Invalid hand") {
            Hand.PureHand = ParseTilesSpec("123s123p999z25m");
            SortHand(Hand);
            CHECK(!Call->CheckCall(0, Hand));
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Valid hand") {
            SECTION("Self is not next player") {
                GameView.NextPickPlayer = 1;
                if (std::is_same_v<TestType, Chow>) {
                    CHECK(!Call->CheckCall(0, Hand));
                    CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
                } else {
                    CHECK(Call->CheckCall(0, Hand));
                    CheckAllowedEventsPresent<TestType>(Call->GetAllowedEvents(0, Hand));
                }
            }

            SECTION("Self is next player") {
                GameView.NextPickPlayer = 0;
                SECTION("Normal") {
                    CHECK(Call->CheckCall(0, Hand));
                    CheckAllowedEventsPresent<TestType>(Call->GetAllowedEvents(0, Hand));
                }

                SECTION("Prohibit when Riichi") {
                    GameView.GameInfo.PlayerStates[0].bRiichi = true;
                    CHECK(!Call->CheckCall(0, Hand));
                    CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
                }

                SECTION("Prohibit when no remaining tiles") {
                    GameView.GameInfo.WallIndex = GameView.GameInfo.TotalNumTiles -
                                                  GameView.GameInfo.TotalRetainTiles -
                                                  GameView.GameInfo.WallIndexBack;
                    CHECK(!Call->CheckCall(0, Hand));
                    CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
                }
            }
        }
    }

    SECTION("Handling calls") {
        GameView.NextPickPlayer = 0;
        const auto& Allowed = Call->GetAllowedEvents(0, Hand);
        REQUIRE(Allowed.Calls.size() > 0);

        SECTION("ValidateCall, ExecuteCall") {
            auto Event = Allowed.Calls[0].Event;
            CHECK(Call->ValidateCall(Event));

            ++Event.Data[2];
            CHECK(!Call->ValidateCall(Event));

            GameView.RegisterCall(ToCallType<TestType>(), std::move(Call));
            GameView.ExecuteCall(Allowed.Calls[0].Event, false);
            CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
            REQUIRE(Hand.Exposures.size() == 1);
            CheckExposure<TestType>(Hand.Exposures[0]);
            CHECK(GameView.GameInfo.PlayerStates[2].Discards.TileOrientations.back() ==
                  TileOrientation::Taken);

            // Isolate the timing rule from the dummy matcher's lack of winning forms.
            DummyWinMatcher Matcher(GameView, WinMatcherOptions{});
            Riichi Declaration(GameView, Matcher,
                               {.bAllowRiichiAfterExposure = true,
                                .bAllowRiichiImmediatelyAfterExposure = true,
                                .Price = 0,
                                .bAllowNoTenRiichiChonbo = true,
                                .bAllowHuriTenRiichiChonbo = true});
            const bool Immediate = GameView.NextDiscardPlayer == 0;
            CHECK((GameView.GetDiscardExposure(0) != nullptr) == Immediate);
            CHECK(Declaration.GetAllowedEvents(0, Hand).Calls.size() == (Immediate ? 1 : 0));
            if (Immediate) {
                GameView.Transcript.push_back(
                    {.Type = TranscriptEventType::Call,
                     .Player = 0,
                     .Data = {static_cast<int32>(CallType::JokerExchange)}});
                CHECK_FALSE(GameView.GetDiscardExposure(0));
                CHECK(Declaration.GetAllowedEvents(0, Hand).Calls.empty());
            }
        }

        SECTION("ApplyCall") {
            SECTION("Self event") {
                Call->ApplyCall(TileVisibility{0}, Allowed.Calls[0].Event);
                CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
                REQUIRE(Hand.Exposures.size() == 1);
                CheckExposure<TestType>(Hand.Exposures[0]);
                CHECK(GameView.GameInfo.PlayerStates[2].Discards.TileOrientations.back() ==
                      TileOrientation::Taken);
            }

            SECTION("Others event") {
                Hand = {.PureHand{9, FTile{.Suit = TileSuit::Flower, .Rank = 0}}, .Exposures = {}};
                Call->ApplyCall(TileVisibility{1}, Allowed.Calls[0].Event);

                CHECK(Hand.PureHand ==
                      std::vector<FTile>(9 - TestTiles.size(),
                                         FTile{.Suit = TileSuit::Flower, .Rank = 0}));
                REQUIRE(Hand.Exposures.size() == 1);
                CheckExposure<TestType>(Hand.Exposures[0]);
                CHECK(GameView.GameInfo.PlayerStates[2].Discards.TileOrientations.back() ==
                      TileOrientation::Taken);
            }
        }
    }
}
