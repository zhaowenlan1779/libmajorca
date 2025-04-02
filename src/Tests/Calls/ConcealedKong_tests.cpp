// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/Calls/ConcealedKong.h"
#include "Core/CommonMahjong.h"
#include "Tests/Calls/CallTests.h"

namespace {

void PrepareTranscript(MahjongGameView& GameView, int32 Player, const FTile& DiscardTile,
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

void CheckEvent(const FTranscriptEvent& Event) {
    CHECK(Event.Type == TranscriptEventType::Call);
    CHECK(Event.Player == 0);
    CHECK(Event.ScoreChanges.empty());

    const std::vector<int32> ExpectedData{static_cast<int32>(CallType::ConcealedKong),
                                          static_cast<int32>(TileSuit::Characters), 3};
    CHECK(Event.Data == ExpectedData);
    REQUIRE(Event.Tiles.size() == 4);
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

void CheckAllowedEventsPresent(const AllowedEvents& Allowed) {
    REQUIRE(Allowed.Calls.size() == 1);
    CheckEvent(Allowed.Calls[0].Event);
}

void CheckExposure(const FExposure& Exposure) {
    CHECK(Exposure.Type == ExposureType::ConcealedKong);
    CHECK(Exposure.FromPlayer == -1);
    CHECK(Exposure.OriginalTiles == Exposure.Tiles);
    CHECK(Exposure.CalledTileIndex == -1);

    REQUIRE(Exposure.Tiles.size() == 4);
    bool bSeenCalledTile = false;
    for (const auto& Tile : Exposure.Tiles) {
        if (Tile == CalledTile) {
            CHECK(!bSeenCalledTile);
            bSeenCalledTile = true;
        } else {
            CHECK(Tile == FTile{.Suit = TileSuit::Characters, .Rank = 3});
        }
    }
}

class ConcealedKongDummyWinMatcher final : public DummyWinMatcher {
public:
    using DummyWinMatcher::DummyWinMatcher;

    virtual bool DoesConcealedKongChangeForm(int32 Player, const FHand& Hand,
                                             const std::vector<FTile>& KongTiles,
                                             const FTile& TargetTile) const override {
        return bConcealedKongChangesForm;
    }

    bool bConcealedKongChangesForm = false;
};

} // namespace

TEST_CASE("ConcealedKong", "[Calls]") {
    auto [ServerSystem, GameView] = MakeDummyMahjong();

    PrepareTranscript(GameView, 0, CalledTile);
    auto& Hand = GameView.GameInfo.PlayerStates[0].Hand;

    Hand.PureHand = ParseTilesSpec("123s123p999z333m");
    Hand.PureHand.emplace_back(CalledTile);
    SortHand(Hand);

    GameView.NextDiscardPlayer = 0;

    // This is a dummy
    auto WinMatch = std::make_unique<ConcealedKongDummyWinMatcher>(GameView, WinMatcherOptions{});
    auto Call = std::make_unique<ConcealedKong>(GameView, ConcealedKongOptions{}, *WinMatch);
    SECTION("GetAllowedEvents") {
        SECTION("Invalid hand") {
            Hand.PureHand = ParseTilesSpec("123s123p999z25m333m");
            SortHand(Hand);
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

            SECTION("Force not change form when Riichi") {
                GameView.GameInfo.PlayerStates[0].bRiichi = true;
                WinMatch->bConcealedKongChangesForm = true;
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

            Call->ExecuteCall(GameView, Allowed.Calls[0].Event);
            CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
            REQUIRE(Hand.Exposures.size() == 1);
            CheckExposure(Hand.Exposures[0]);
            CHECK(GameView.NextPickPlayer == 0);
        }

        SECTION("OnEvent") {
            SECTION("Self event") {
                Call->OnEvent(0, Allowed.Calls[0].Event);
                CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
                REQUIRE(Hand.Exposures.size() == 1);
                CheckExposure(Hand.Exposures[0]);
                CHECK(GameView.NextPickPlayer == 0);
            }

            SECTION("Others event") {
                Hand.PureHand = std::vector{9, FTile{.Suit = TileSuit::Flower, .Rank = 0}};
                Call->OnEvent(1, Allowed.Calls[0].Event);
                CHECK(Hand.PureHand == std::vector(5, FTile{.Suit = TileSuit::Flower, .Rank = 0}));
                REQUIRE(Hand.Exposures.size() == 1);
                CheckExposure(Hand.Exposures[0]);
                CHECK(GameView.NextPickPlayer == 0);
            }
        }
    }

    // TODO: Scoring (when that's properly implemented)
}
