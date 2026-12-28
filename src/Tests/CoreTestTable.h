#pragma once

#include <catch2/catch_test_macros.hpp>
#include "Core/Rules/RiichiMahjong.h"

namespace {
using Event = TranscriptEventType;
using MultiRon = CommonMahjongOptions::MultiRonOption;

struct RecordingFrontend final : MahjongFrontend {
    int WinCount = 0;
    void ProcessCommand(Command) override {}
    void ProcessEvent(const FTranscriptEvent& E) override {
        if (E.Type == Event::Win) {
            ++WinCount;
        }
    }
};

struct RecordingServer final : MahjongServer {
    std::vector<FTranscriptEvent> SeatZeroEvents;
    void SendEvent(int32 Player, const FTranscriptEvent& E) override {
        if (Player == 0) {
            SeatZeroEvents.push_back(E);
        }
    }
};

RiichiMahjongOptions MakeOptions(MultiRon Policy) {
    RiichiMahjongOptions O;
    O.CommonOptions.DoubleRon = Policy;
    O.CommonOptions.Seed = 42;
    O.CommonOptions.AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z");
    for (auto Tile : O.CommonOptions.AllTiles) {
        O.CommonOptions.WallTiles.insert(O.CommonOptions.WallTiles.end(), 4, Tile);
    }
    return O;
}

// Use the real Riichi game and the same factory as RiichiMahjongMatch.
// The subclass gives the fixture access to the game for setting up turns.
struct TestMatch final : CommonMahjongMatch {
    RiichiMahjongOptions Rules;
    TestMatch(MahjongServerSystem& S, RiichiMahjongOptions O)
        : CommonMahjongMatch(S, O.CommonOptions), Rules(std::move(O)) {}
    void CreateGame(FGameInfo Info) override {
        Game = std::make_unique<RiichiMahjong>(Rules, *this, std::move(Info));
    }
    using CommonMahjongMatch::Game;
    using CommonMahjongMatch::MatchTranscript;
    using CommonMahjongMatch::ProcessInput;
    using CommonMahjongMatch::StartMatch;
};

struct Table {
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    TestMatch Match;
    explicit Table(MultiRon Policy = MultiRon::AllowAll) : Table(MakeOptions(Policy)) {}
    explicit Table(RiichiMahjongOptions Options) : Match(System, std::move(Options)) {
        Match.StartMatch();
    }

    CommonMahjong& Game() { return *Match.Game; }
    FHand& Hand(int32 Player) { return Game().GameInfo.PlayerStates[Player].Hand; }
    void PrepareTurn() {
        auto& G = Game();
        G.GameInfo.CommonData.PlayerSeats = {0, 1, 2, 3};
        G.GameInfo.DoraIndicators.clear();
        G.GameInfo.UraDoraIndicators.clear();
        G.NextDiscardPlayer = 0;
        G.NextPickPlayer = -1;
        Hand(0).PureHand = ParseTilesSpec("2346789m138s267p1m");
        Hand(1).PureHand = ParseTilesSpec("479m14578s1479p1z");
        Hand(2).PureHand = ParseTilesSpec("11m14789s1479p12z");
        Hand(3).PureHand = ParseTilesSpec("479m14789s1479p2z");
        G.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("1m")}};
    }
    bool DiscardOne() {
        return Match.ProcessInput(0, {.Type = Event::Discard, .Player = 0,
                                      .Tiles = ParseTilesSpec("1m"), .Data = {0},
                                      .bIsLastPickedTile = true});
    }
    bool Call(int32 Player, CallType Type) {
        return Match.ProcessInput(Player, {.Type = Event::Call, .Player = Player,
                                           .Data = {static_cast<int32>(Type)}});
    }
    void Acknowledge() {
        for (int32 i = 0; i < 4; ++i) {
            REQUIRE(Match.ProcessInput(i, {.Type = Event::GameEndOk, .Player = i}));
        }
    }
    void DoubleRon() {
        PrepareTurn();
        Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
        Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
        REQUIRE(DiscardOne());
        REQUIRE(Call(2, CallType::Ron));
        REQUIRE(Call(3, CallType::Ron));
    }
};
} // namespace
