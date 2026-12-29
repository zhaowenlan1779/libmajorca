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

        SECTION("A full wild can complete a dragon kong") {
            Hand.PureHand = ParseTilesSpec("123m456s789p1z777zWw");
            SortHand(Hand);
            const auto Choices = Call->GetAllowedEvents(0, Hand);
            REQUIRE(Choices.Calls.size() == 1);
            const auto& Event = Choices.Calls.front().Event;
            CHECK(Event.Data == std::vector<int32>{static_cast<int32>(CallType::ConcealedKong),
                                                   static_cast<int32>(TileSuit::Symbols), 7});
            CHECK(Event.Tiles == ParseTilesSpec("777zWw"));
            REQUIRE(Call->ValidateCall(Event));
            Call->ApplyCall(TileVisibility{}, Event);
            REQUIRE(Hand.Exposures.size() == 1);
            const auto& Kong = Hand.Exposures.front();
            CHECK(Kong.OriginalTiles == Event.Tiles);
            REQUIRE(Kong.Tiles.size() == 4);
            CHECK(IsSameSuitRank(Kong.Tiles.back(), FTile{TileSuit::Symbols, 7}));
            CHECK(IsWildAssigned(Kong.Tiles.back().Type));
        }
        SECTION("Honor kong after Riichi must use the drawn tile") {
            GameView.GameInfo.PlayerStates[0].bRiichi = true;
            Hand.PureHand = ParseTilesSpec("123m456s78p22m7777z");
            SortHand(Hand);
            GameView.Transcript.back().Tiles = ParseTilesSpec("7z");
            const auto Choices = Call->GetAllowedEvents(0, Hand);
            REQUIRE(Choices.Calls.size() == 1);
            CHECK(Choices.bForceSelectLastPickedTile);
            CHECK(Choices.Calls.front().Event.Tiles == ParseTilesSpec("7777z"));
            GameView.Transcript.back().Tiles = ParseTilesSpec("2m");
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

            GameView.RegisterCall(CallType::ConcealedKong, std::move(Call));
            GameView.ExecuteCall(Allowed.Calls[0].Event, false);
            CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
            REQUIRE(Hand.Exposures.size() == 1);
            CheckExposure(Hand.Exposures[0]);
            CHECK(GameView.NextPickPlayer == 0);
        }

        SECTION("Hidden kong preserves transparent tiles in the opponent's view") {
            ConcealedKong Hidden(GameView, {.bTilesHidden = true}, *WinMatch);
            auto Event = Allowed.Calls.front().Event;
            Event.Tiles.front().Type = TileType::Transparent;
            const auto Filtered = Hidden.FilterCall(Event);
            REQUIRE(Filtered);
            CHECK(Filtered->Data[2] == 0);
            CHECK(Filtered->Tiles.front() == Event.Tiles.front());
            CHECK(Filtered->Tiles.back().Rank == 0);
            CHECK(Event.Tiles.back().Rank == 3);

            const FTile Unknown{.Suit = TileSuit::Flower};
            Hand.PureHand = {Unknown, Unknown, Event.Tiles.front(), Unknown, Unknown};
            Hidden.ApplyCall(TileVisibility{1}, *Filtered);
            CHECK(Hand.PureHand == std::vector{Unknown});
            REQUIRE(Hand.Exposures.size() == 1);
            CHECK(Hand.Exposures.front().OriginalTiles == Filtered->Tiles);
            CHECK(GameView.bNextPickFromBack);
        }

        SECTION("ApplyCall") {
            SECTION("Self event") {
                Call->ApplyCall(TileVisibility{0}, Allowed.Calls[0].Event);
                CHECK(Hand.PureHand == ParseTilesSpec("123s123p999z"));
                REQUIRE(Hand.Exposures.size() == 1);
                CheckExposure(Hand.Exposures[0]);
                CHECK(GameView.NextPickPlayer == 0);
            }

            SECTION("Others event") {
                Hand.PureHand = std::vector{9, FTile{.Suit = TileSuit::Flower, .Rank = 0}};
                Call->ApplyCall(TileVisibility{1}, Allowed.Calls[0].Event);
                CHECK(Hand.PureHand == std::vector(5, FTile{.Suit = TileSuit::Flower, .Rank = 0}));
                REQUIRE(Hand.Exposures.size() == 1);
                CheckExposure(Hand.Exposures[0]);
                CHECK(GameView.NextPickPlayer == 0);
            }
        }
    }

    // TODO: Scoring (when that's properly implemented)
}
