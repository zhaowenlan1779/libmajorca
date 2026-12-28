// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/Calls/SemiOpenKong.h"
#include "Core/CommonMahjong.h"
#include "Tests/Calls/CallTests.h"

static void PrepareTranscript(MahjongGameView& GameView, int32 Player, const FTile& DiscardTile,
                              int32 TilesRemaining = 15) {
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
    GameView.Transcript.emplace_back(FTranscriptEvent{
        .Type = TranscriptEventType::Pick, .Player = Player, .Tiles = {DiscardTile}});
}

constexpr FTile CalledTile{.Suit = TileSuit::Characters, .Rank = 3, .Type = TileType::Aka};

static void CheckEvent(const FTranscriptEvent& Event) {
    CHECK(Event.Type == TranscriptEventType::Call);
    CHECK(Event.Player == 0);
    CHECK(Event.ScoreChanges.empty());

    const std::vector<int32> ExpectedData{static_cast<int32>(CallType::SemiOpenKong), 1};
    CHECK(Event.Data == ExpectedData);
    CHECK(Event.Tiles == std::vector{CalledTile});
}

static void CheckAllowedEventsPresent(const AllowedEvents& Allowed) {
    REQUIRE(Allowed.Calls.size() == 1);
    CheckEvent(Allowed.Calls[0].Event);
}

static const FExposure OriginalExposure{
    .Type = ExposureType::Pung,
    .Tiles = ParseTilesSpec("333m"),
    .OriginalTiles = ParseTilesSpec("333m"),
    .CalledTileIndex = 0,
    .FromPlayer = 1,
};

static void CheckExposure(const FExposure& Exposure) {
    CHECK(Exposure.Type == ExposureType::SemiOpenKong);
    CHECK(Exposure.FromPlayer == OriginalExposure.FromPlayer);

    auto Tiles = OriginalExposure.Tiles;
    Tiles.emplace_back(CalledTile);
    CHECK(Exposure.Tiles == Tiles);
    CHECK(Exposure.OriginalTiles == Tiles);
    CHECK(Exposure.CalledTileIndex == OriginalExposure.CalledTileIndex);
}

TEST_CASE("SemiOpenKong", "[Calls]") {
    auto [ServerSystem, GameView] = MakeDummyMahjong();

    PrepareTranscript(GameView, 0, CalledTile);
    auto& Hand = GameView.GameInfo.PlayerStates[0].Hand;

    Hand.PureHand = ParseTilesSpec("123s123p999z");
    Hand.PureHand.emplace_back(CalledTile);
    Hand.Exposures = {FExposure{
                          .Type = ExposureType::Chow,
                          .Tiles = ParseTilesSpec("234m"),
                          .OriginalTiles = ParseTilesSpec("234m"),
                          .CalledTileIndex = 1,
                          .FromPlayer = 1,
                      },
                      OriginalExposure};
    SortHand(Hand);

    GameView.NextDiscardPlayer = 0;

    auto Call = std::make_unique<SemiOpenKong>(GameView, SemiOpenKongOptions{});
    SECTION("GetAllowedEvents") {
        SECTION("Invalid hand") {
            Hand.PureHand = ParseTilesSpec("123s123p999z25m");
            SortHand(Hand);
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Invalid exposure") {
            Hand.Exposures.back() = Hand.Exposures[0];
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Valid hand") {
            SECTION("Normal, last picked") {
                CheckAllowedEventsPresent(Call->GetAllowedEvents(0, Hand));
            }

            SECTION("Normal, non last picked") {
                GameView.Transcript.back().Tiles = {FTile{.Suit = TileSuit::Bamboos, .Rank = 1}};
                CheckAllowedEventsPresent(Call->GetAllowedEvents(0, Hand));
            }

            SECTION("Prohibit if not next discard") {
                GameView.NextDiscardPlayer = 1;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit kong after call") {
                GameView.Transcript.back() =
                    FTranscriptEvent{.Type = TranscriptEventType::Call,
                                     .Player = 0,
                                     .Tiles = {CalledTile},
                                     .Data = {static_cast<int32>(CallType::Pung),
                                              static_cast<int32>(TileSuit::Symbols), 3}};
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit when no remaining tiles") {
                GameView.GameInfo.WallIndex = GameView.GameInfo.TotalNumTiles -
                                              GameView.GameInfo.TotalRetainTiles -
                                              GameView.GameInfo.WallIndexBack;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Force last picked when Riichi") {
                GameView.GameInfo.PlayerStates[0].bRiichi = true;
                GameView.Transcript.back().Tiles = {FTile{.Suit = TileSuit::Bamboos, .Rank = 1}};
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }
        }
    }

    SECTION("Handling calls") {
        const auto& Allowed = Call->GetAllowedEvents(0, Hand);
        REQUIRE(Allowed.Calls.size() > 0);

        SECTION("ValidateCall, ExecuteCall") {
            auto Event = Allowed.Calls[0].Event;
            CHECK(Call->ValidateCall(Event));

            ++Event.Data[1];
            CHECK(!Call->ValidateCall(Event));

            GameView.RegisterCall(CallType::SemiOpenKong, std::move(Call));
            GameView.ExecuteCall(Allowed.Calls[0].Event, false);
            CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
            GameView.FinishDelayedCall();
            REQUIRE(Hand.Exposures.size() == 2);
            CheckExposure(Hand.Exposures[1]);
            CHECK(GameView.NextPickPlayer == 0);
        }

        SECTION("ApplyCall") {
            SECTION("Self event") {
                Call->ApplyCall(TileVisibility{0}, Allowed.Calls[0].Event);
                CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
                Call->ApplyCallSecondPhase(TileVisibility{0}, Allowed.Calls[0].Event);
                REQUIRE(Hand.Exposures.size() == 2);
                CheckExposure(Hand.Exposures[1]);
                CHECK(GameView.NextPickPlayer == 0);
            }

            SECTION("Others event") {
                Hand.PureHand = std::vector{9, FTile{.Suit = TileSuit::Flower, .Rank = 0}};
                Call->ApplyCall(TileVisibility{1}, Allowed.Calls[0].Event);
                CHECK(Hand.PureHand == std::vector(8, FTile{.Suit = TileSuit::Flower, .Rank = 0}));
                Call->ApplyCallSecondPhase(TileVisibility{1}, Allowed.Calls[0].Event);
                REQUIRE(Hand.Exposures.size() == 2);
                CheckExposure(Hand.Exposures[1]);
                CHECK(GameView.NextPickPlayer == 0);
            }
        }
    }

    // TODO: Scoring (when that's properly implemented)
}
