// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/Calls/Flower.h"
#include "Core/Calls/JokerExchange.h"
#include "Core/Calls/NoGame.h"
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/WinMatcher/WinMatcher.h"
#include "Tests/Calls/CallTests.h"

namespace {
class TestServer final : public MahjongServer {
public:
    explicit TestServer() = default;
    virtual ~TestServer() override = default;

    virtual void SendEvent(int32 Player, const FTranscriptEvent& Event) override {}
};

class DummyMahjongMatch final : public CommonMahjongMatch {
public:
    using CommonMahjongMatch::CommonMahjongMatch;

    virtual void CreateGame(FGameInfo InitGameInfo) override {
        Game = std::make_unique<DummyCommonMahjong>(*this, std::move(InitGameInfo));
    }

    DummyCommonMahjong& GetGame() {
        return static_cast<DummyCommonMahjong&>(*Game);
    }
};
} // namespace

std::pair<std::unique_ptr<MahjongServerSystem>, DummyCommonMahjong&> MakeDummyMahjong() {
    auto ServerSystem = std::make_unique<MahjongServerSystem>();
    ServerSystem->Server = std::make_unique<TestServer>();
    auto Match = std::make_unique<DummyMahjongMatch>(
        *ServerSystem,
        CommonMahjongOptions{
            .AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z"),
            .WallTiles = ParseTilesSpec(
                "111122223333444455506666777788889999m111122223333444455506666777788889999s11112222"
                "3333444455506666777788889999p1111222233334444555566667777z")});
    FGameInfo InitGameInfo{
        .CommonData = {.SetIndex = 1, .GameIndex = 1, .PlayerSeats = {0, 1, 2, 3}},
        .TotalNumTiles = 136,
        .TotalRetainTiles = 14,
    };
    InitGameInfo.PlayerStates.resize(4);
    InitGameInfo.PlayerPersistentStates.resize(4);
    Match->CreateGame(std::move(InitGameInfo));
    auto& Game = Match->GetGame();
    ServerSystem->Backend = std::move(Match);
    return {std::move(ServerSystem), Game};
}

TEST_CASE("No-game offers and validation use the supplied rules", "[Calls][NoGame]") {
    struct TestRules final : NoGameRules {
        bool CanDeclare(const MahjongGameView& View, int32 Player, const FHand& Hand) const override {
            return Player == View.NextDiscardPlayer && Hand.PureHand.size() == 1;
        }
    } Rules;

    auto [System, Game] = MakeDummyMahjong();
    NoGameCall Call(Game, Rules);
    Game.NextDiscardPlayer = 0;
    auto& Hand = Game.GameInfo.PlayerStates[0].Hand;
    Hand.PureHand = ParseTilesSpec("5m");
    const auto Allowed = Call.GetAllowedEvents(0, Hand);
    REQUIRE(Allowed.Calls.size() == 1);
    auto Event = Allowed.Calls.front().Event;
    CHECK(Call.ValidateCall(Event));

    // Even a permissive ruleset cannot accept a malformed declaration.
    Event.Tiles = Hand.PureHand;
    CHECK_FALSE(Call.ValidateCall(Event));
    Event.Tiles.clear();
    Event.Player = -1;
    CHECK_FALSE(Call.ValidateCall(Event));
    Event.Player = 0;

    Hand.PureHand.clear();
    CHECK(Call.GetAllowedEvents(0, Hand).Calls.empty());
    CHECK_FALSE(Call.ValidateCall(Event));
}

TEST_CASE("Exchanging a joker preserves its identity for the recipient", "[Core][Calls]") {
    const auto Tile = ParseTilesSpec("5m").front();
    const FTile Joker{.Suit = TileSuit::Wild, .Rank = -1};
    for (const auto Visibility : {TileVisibility{}, TileVisibility{0}, TileVisibility{1}}) {
        auto [System, Game] = MakeDummyMahjong();
        auto& Hand = Game.GameInfo.PlayerStates[0].Hand;
        auto& Other = Game.GameInfo.PlayerStates[1].Hand;
        Hand.PureHand = {Visibility.InHand(0, Tile)};
        Other.Exposures = {{.Type = ExposureType::Pung,
                            .Tiles = {Tile, Tile, Tile},
                            .OriginalTiles = {Joker, Tile, Tile}}};
        JokerExchange Exchange(Game, {});
        Exchange.ApplyCall(Visibility,
                           {.Type = TranscriptEventType::Call,
                            .Player = 0,
                            .Tiles = {Tile},
                            .Data = {static_cast<int32>(CallType::JokerExchange), 1, 0, 0}});
        REQUIRE(Hand.PureHand.size() == 1);
        if (Visibility.Observer == 1) {
            CHECK(Hand.PureHand.front().Rank == 0);
        } else {
            CHECK(Hand.PureHand.front() == Joker);
        }
        CHECK(Other.Exposures[0].OriginalTiles[0] == Tile);
    }
}

TEST_CASE("Flower removes the tile before committing the exposure and replacement draw",
          "[Calls]") {
    auto [System, Game] = MakeDummyMahjong();
    const auto North = ParseTilesSpec("4z");
    auto& Hand = Game.GameInfo.PlayerStates[0].Hand;
    Hand.PureHand = North;
    Game.NextDiscardPlayer = 0;
    Game.Transcript = {{.Type = TranscriptEventType::Pick, .Player = 0, .Tiles = North}};
    auto Call = std::make_unique<Flower>(Game, FlowerOptions{.NukiTiles = North});
    const FTranscriptEvent Event{
        .Type = TranscriptEventType::Call,
        .Player = 0,
        .Tiles = North,
        .Data = {static_cast<int32>(CallType::Flower), static_cast<int32>(TileSuit::Symbols), 4}};
    REQUIRE(Call->ValidateCall(Event));
    Game.RegisterCall(CallType::Flower, std::move(Call));
    Game.ExecuteCall(Event, false);
    CHECK(Game.Transcript.back().Type == TranscriptEventType::CallFirstPhase);
    CHECK(Game.Transcript.back().bIsLastPickedTile);
    CHECK(Hand.PureHand.empty());
    CHECK(Hand.Exposures.empty());
    CHECK(Game.NextDiscardPlayer == -1);

    Game.FinishDelayedCall();
    CHECK(Game.Transcript.back().Type == TranscriptEventType::Call);
    REQUIRE(Hand.Exposures.size() == 1);
    CHECK(Hand.Exposures.front().OriginalTiles == North);
    CHECK(Game.NextPickPlayer == 0);
    CHECK(Game.NextPickNumTiles == 1);
    CHECK(Game.bNextPickFromBack);
}
