#include <array>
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

// Compare each delivered event with the already-applied authoritative state.
// This hand uses ordinary tiles, public discards and open melds.
struct CheckingServer final : MahjongServer {
    TestMatch& Match;
    std::array<MahjongClientSystem, 4> Clients;
    bool bUraRevealed = false;

    explicit CheckingServer(TestMatch& InMatch) : Match(InMatch) {
        for (int32 i = 0; i < 4; ++i) {
            auto& Client = Clients[i];
            Client.SelfPlayerIdx = i;
            Client.Frontend = std::make_unique<RecordingFrontend>();
            Client.Player = std::make_unique<RiichiMahjongPlayer>(Match.Rules, Client);
        }
    }

    RiichiMahjongPlayer& View(int32 Player) {
        return static_cast<RiichiMahjongPlayer&>(*Clients[Player].Player);
    }

    void SendEvent(int32 Observer, const FTranscriptEvent& E) override {
        CAPTURE(Observer, E.Type, E.Player);
        Clients[Observer].Player->ProcessEvent(E);
        const auto& Server = *Match.Game;
        const auto& Local = View(Observer);
        REQUIRE(Local.NextDiscardPlayer == Server.NextDiscardPlayer);
        REQUIRE(Local.NextPickPlayer == Server.NextPickPlayer);
        REQUIRE(Local.NextPickNumTiles == Server.NextPickNumTiles);
        REQUIRE(Local.bNextPickFromBack == Server.bNextPickFromBack);
        REQUIRE(Local.Transcript.size() == Server.Transcript.size());
        REQUIRE(Local.FullTranscript.size() == Server.FullTranscript.size());

        const auto& Actual = Server.GameInfo;
        const auto& Seen = Local.GameInfo;
        REQUIRE(Seen.WallIndex == Actual.WallIndex);
        REQUIRE(Seen.WallIndexBack == Actual.WallIndexBack);
        REQUIRE(Seen.CommonData.RiichiAmount == Actual.CommonData.RiichiAmount);
        REQUIRE(Seen.DoraIndicators == Actual.DoraIndicators);
        bUraRevealed |= E.Type == Event::RevealUraDora;
        if (bUraRevealed) {
            REQUIRE(Seen.UraDoraIndicators == Actual.UraDoraIndicators);
        } else {
            REQUIRE(Seen.UraDoraIndicators == std::vector<FTile>(Actual.UraDoraIndicators.size()));
        }
        for (int32 i = 0; i < 4; ++i) {
            CAPTURE(i);
            const auto& A = Actual.PlayerStates[i];
            const auto& B = Seen.PlayerStates[i];
            REQUIRE(Seen.PlayerPersistentStates[i].Score == Actual.PlayerPersistentStates[i].Score);
            REQUIRE(B.bRiichi == A.bRiichi);
            REQUIRE(B.bSkipped == A.bSkipped);
            REQUIRE(B.bDisqualified == A.bDisqualified);
            REQUIRE(B.Discards.Tiles == A.Discards.Tiles);
            REQUIRE(B.Discards.TileOrientations == A.Discards.TileOrientations);
            REQUIRE(B.Hand.Exposures.size() == A.Hand.Exposures.size());
            for (std::size_t j = 0; j < A.Hand.Exposures.size(); ++j) {
                REQUIRE(B.Hand.Exposures[j].Type == A.Hand.Exposures[j].Type);
                REQUIRE(B.Hand.Exposures[j].OriginalTiles == A.Hand.Exposures[j].OriginalTiles);
            }
            if (i == Observer) {
                REQUIRE(B.Hand.PureHand == A.Hand.PureHand);
            } else {
                REQUIRE(B.Hand.PureHand.size() == A.Hand.PureHand.size());
                REQUIRE(std::all_of(B.Hand.PureHand.begin(), B.Hand.PureHand.end(),
                                    [](const FTile& Tile) { return Tile.Rank == 0; }));
            }
        }
    }
};
} // namespace

TEST_CASE("Four client views follow every event through a wall game", "[Core][Match]") {
    MahjongServerSystem System;
    TestMatch Match(System, MakeOptions(MultiRon::AllowAll));
    auto Network = std::make_unique<CheckingServer>(Match);
    auto& Table = *Network;
    System.Server = std::move(Network);
    Match.StartMatch();
    const auto& Game = *Match.Game;

    // Take the first available chow or pung, pass on other responses, and play to the wall.
    bool bClaimed = false;
    for (int32 Turn = 0; Turn < 100 && Game.Transcript.back().Type != Event::GameEnd; ++Turn) {
        const int32 Player = Game.NextDiscardPlayer;
        REQUIRE(Player >= 0);
        auto& Local = Table.View(Player);
        const auto& Hand = Local.GameInfo.PlayerStates[Player].Hand.PureHand;
        const bool bPicked = Local.Transcript.back().Type == Event::Pick;
        const auto It = std::find_if(Hand.rbegin(), Hand.rend(), [&](const FTile& Tile) {
            return Local.ValidateDiscards(Player, {Tile}, {TileOrientation::Normal}, bPicked) ==
                   Penalty{PenaltyType::Allowed};
        });
        REQUIRE(It != Hand.rend());
        REQUIRE(Match.ProcessInput(Player, {.Type = Event::Discard,
                                            .Player = Player,
                                            .Tiles = {*It},
                                            .Data = {0},
                                            .bIsLastPickedTile = bPicked}));

        for (int32 i = 0;
             i < 4 && Game.NextDiscardPlayer == -1 && Game.Transcript.back().Type != Event::GameEnd;
             ++i) {
            const auto Choices = Table.View(i).GetAllowedCalls();
            if (Choices.empty()) {
                continue;
            }
            auto Response = FTranscriptEvent{.Type = Event::Pass, .Player = i};
            for (const auto& [Type, Events] : Choices) {
                if (!bClaimed && (Type == CallType::Chow || Type == CallType::Pung)) {
                    Response = Events.Calls.front().Event;
                    bClaimed = true;
                    break;
                }
            }
            REQUIRE(Match.ProcessInput(i, Response));
        }
    }
    CHECK(bClaimed);
    CHECK(Game.GameInfo.GetNumRemainingTiles() == 0);
    CHECK(Game.Transcript.back().Type == Event::GameEnd);
    CHECK(Table.bUraRevealed);
}

TEST_CASE("A partial pattern must not count as a match", "[Core]") {
    const FHand H{.PureHand = ParseTilesSpec("111m")};
    const CombinationPattern Pattern{CombinationType::Pung, CombinationType::Pair};
    CHECK(SearchCombinations(H, Pattern, {}).empty());
    CHECK(SearchCombinations(H, Pattern, {}, {}, true).empty());
}

TEST_CASE("Both FourteenCardinals waits score", "[Core]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    auto& H = T.Hand(2);
    H.PureHand = ParseTilesSpec("119m19s19p1234567z");
    REQUIRE(G.GetWinMatcher().IsWinningInForm(H));
    for (const auto Last : {"1m", "7z"}) {
        CAPTURE(Last);
        G.Transcript = {{.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec(Last)}};
        const auto Win = G.GetWinMatcher().ScoreWin(2, H, G.Transcript.back().Tiles.back());
        CHECK(Win.has_value());
        if (Win) {
            CHECK(Win->BaseScore == (std::string_view(Last) == "1m" ? 16000 : 8000));
        }
    }
}

TEST_CASE("PinHu distinguishes edge waits from two-sided waits", "[Core]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    auto& H = T.Hand(2);
    H.PureHand = ParseTilesSpec("123m456s234789p44z");
    for (const auto Last : {"2p", "3m", "7p"}) {
        CAPTURE(Last);
        G.Transcript = {{.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec(Last)}};
        const auto Win = G.GetWinMatcher().ScoreWin(2, H, G.Transcript.back().Tiles.back());
        CHECK(Win.has_value() == (std::string_view(Last) == "2p"));
    }
}

TEST_CASE("Parameterless calls validate their own payloads", "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    MahjongClientSystem Client;
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    Player.GameInfo = T.Game().GameInfo;
    Player.Transcript = T.Game().Transcript;
    Player.NextDiscardPlayer = 0;

    for (const auto Type : {CallType::Tsumo, CallType::Riichi, CallType::Ron}) {
        CAPTURE(Type);
        const auto& Call = Player.GetCall(Type);
        FTranscriptEvent E{.Type = Event::Call, .Player = 0, .Data = {static_cast<int32>(Type)}};
        REQUIRE(Call.ValidateCall(E));
        E.Tiles = ParseTilesSpec("1m");
        CHECK_FALSE(Call.ValidateCall(E));
        E.Tiles.clear();
        E.Data.push_back(0);
        CHECK_FALSE(Call.ValidateCall(E));
        E.Data = {static_cast<int32>(CallType::Chow)};
        CHECK_FALSE(Call.ValidateCall(E));
        E.Data.clear();
        CHECK_FALSE(Call.ValidateCall(E));
    }
}

TEST_CASE("Enum validation precedes narrowing event integers", "[Core][Calls]") {
    static_assert(IsSuitValid(TileSuit::Wild));
    static_assert(!IsValidMeldSuit(static_cast<int32>(TileSuit::Wild)));
    static_assert(!IsValidEnumValue<TileSuit>(-1));
    static_assert(!IsValidEnumValue<CallType>(static_cast<int32>(CallType::Count)));
    static_assert(!IsValid(TileOrientation::Count));

    Table T;
    T.PrepareTurn();
    CHECK_FALSE(T.Match.ProcessInput(0, {.Type = Event::Discard, .Player = 0,
                                        .Tiles = ParseTilesSpec("1m"), .Data = {256},
                                        .bIsLastPickedTile = true}));
    REQUIRE(T.DiscardOne());
    FTranscriptEvent E{.Type = Event::Call, .Player = 2, .Tiles = ParseTilesSpec("111m"),
                       .Data = {static_cast<int32>(CallType::Pung), 0, 1}};
    E.Data[0] += 256;
    CHECK_FALSE(T.Match.ProcessInput(2, E));
    E.Data[0] -= 256;
    E.Data[1] = 256;
    CHECK_FALSE(T.Match.ProcessInput(2, E));
    E.Data[1] = 0;
    REQUIRE(T.Match.ProcessInput(2, E));
}

TEST_CASE("An invalid pre-discard call reports rejection", "[Core]") {
    Table T;
    T.PrepareTurn();
    const auto Before = T.Game().Transcript;
    CHECK_FALSE(T.Call(1, CallType::Tsumo));
    CHECK(T.Game().Transcript == Before);
}

TEST_CASE("An open kong schedules a replacement draw", "[Core]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(2).PureHand = ParseTilesSpec("111m4789s1479p12z");
    REQUIRE(T.DiscardOne());
    const FTranscriptEvent E{.Type = Event::Call, .Player = 2,
                             .Tiles = ParseTilesSpec("1111m"),
                             .Data = {static_cast<int32>(CallType::OpenKong), 0, 1}};
    REQUIRE(T.Match.ProcessInput(2, E));
    CHECK(G.NextPickPlayer == -1);
    CHECK(G.NextDiscardPlayer == 2);
    CHECK(G.GameInfo.WallIndexBack == 1);
    CHECK(T.Hand(2).PureHand.size() == 11);
    CHECK(G.Transcript.back().Type == Event::Pick);
}

TEST_CASE("A semi-open kong waits for eligible ron responses", "[Core]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(0).Exposures = {{.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("111m"),
                            .OriginalTiles = ParseTilesSpec("111m"), .CalledTileIndex = 0,
                            .FromPlayer = 1}};
    T.Hand(0).PureHand = ParseTilesSpec("46789m138s26p1m");
    T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Call, .Player = 0,
                                     .Tiles = ParseTilesSpec("1m"),
                                     .Data = {static_cast<int32>(CallType::SemiOpenKong), 0}}));
    CHECK(G.GameInfo.WallIndexBack == 0);
    CHECK(G.Transcript.back().Type == Event::CallFirstPhase);
    CHECK(T.Hand(0).Exposures.front().Type == ExposureType::Pung);

    SECTION("Pass commits the kong and draws once") {
        REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
        CHECK(G.GameInfo.WallIndexBack == 1);
        CHECK(T.Hand(0).Exposures.front().Type == ExposureType::SemiOpenKong);
        CHECK(G.NextDiscardPlayer == 0);
    }
    SECTION("Ron cancels the upgrade") {
        REQUIRE(T.Call(2, CallType::Ron));
        CHECK(G.GameInfo.WallIndexBack == 0);
        CHECK(T.Hand(0).Exposures.front().Type == ExposureType::Pung);
        CHECK(G.Transcript.back().Type == Event::GameEnd);
        REQUIRE(G.WinSnapshot.size() == 1);
        CHECK(G.GetWinMatcher().ScoreWin(2, &G.WinSnapshot[0]).has_value());
    }
}

TEST_CASE("The discarder pays both ron winners", "[Core]") {
    Table T;
    T.DoubleRon();
    const auto& Scores = T.Game().GameInfo.PlayerPersistentStates;
    CHECK(Scores[0].Score == 23000);
    CHECK(Scores[1].Score == 25000);
    CHECK(Scores[2].Score == 26000);
    CHECK(Scores[3].Score == 26000);
}

TEST_CASE("AllowOne limits settlement to one winner", "[Core]") {
    Table T(MultiRon::AllowOne);
    T.DoubleRon();
    CHECK(T.Game().WinSnapshot.size() == 1);
    CHECK(T.Game().GameInfo.PlayerPersistentStates[3].Score == 25000);
}

TEST_CASE("First-discard riichi is recognized after phase two", "[Core]") {
    Table T;
    T.PrepareTurn();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    T.Hand(2).PureHand = ParseTilesSpec("14789m4789s1479p");
    REQUIRE(T.Call(0, CallType::Riichi));
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Discard, .Player = 0,
                                     .Tiles = ParseTilesSpec("1m"),
                                     .Data = {static_cast<int32>(TileOrientation::Sideways)},
                                     .bIsLastPickedTile = true}));
    auto& G = T.Game();
    REQUIRE(G.GameInfo.PlayerStates[0].bRiichi);
    G.Transcript.push_back({.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("4m")});
    const auto Win = G.GetWinMatcher().ScoreWin(0);
    REQUIRE(Win.has_value());
    CHECK(std::any_of(Win->Patterns.begin(), Win->Patterns.end(), [](const FPattern& P) {
        return P.PatternId == ToPatternID(RiichiPatterns::DoubleRiichi);
    }));
}

TEST_CASE("Reveals preserve snapshot indicators and do not redeliver Win", "[Core]") {
    Table T;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    auto& P = static_cast<MahjongPlayer&>(Player);
    const auto& Events = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents;
    for (const auto& E : Events) {
        P.ProcessEvent(E);
    }
    CHECK(Player.GameInfo.UraDoraIndicators.size() == 1);
    const int32 Dealer = Player.GetStartingPlayer();
    P.ProcessEvent({.Type = Event::Win, .Player = Dealer});
    P.ProcessEvent({.Type = Event::RevealUraDora, .Tiles = T.Game().GameInfo.UraDoraIndicators});
    P.ProcessEvent({.Type = Event::RevealWinSnapshot, .Player = Dealer,
                    .Tiles = T.Hand(Dealer).PureHand, .Data = {0}});
    REQUIRE(Player.WinSnapshot.size() == 1);
    CHECK(Player.WinSnapshot.front().first.UraDoraIndicators == T.Game().GameInfo.UraDoraIndicators);
    CHECK(static_cast<RecordingFrontend&>(*Client.Frontend).WinCount == 1);
}

TEST_CASE("Sole eligible player passes", "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Game().NextPickPlayer == 1);
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
    CHECK(T.Game().NextDiscardPlayer == 1);
}

TEST_CASE("Sole eligible player claims pung", "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Call, .Player = 2,
                                     .Tiles = ParseTilesSpec("111m"),
                                     .Data = {static_cast<int32>(CallType::Pung), 0, 1}}));
    CHECK(T.Game().NextDiscardPlayer == 2);
    CHECK(T.Hand(2).Exposures.size() == 1);
}

TEST_CASE("Second ron snapshot can be rescored", "[Core][Calls]") {
    Table T;
    T.DoubleRon();
    REQUIRE(T.Game().WinSnapshot.size() == 2);
    CHECK(T.Game().GetWinMatcher().ScoreWin(3, &T.Game().WinSnapshot[1]).has_value());
}

TEST_CASE("Rejected inputs leave every pending response available", "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    CHECK_FALSE(T.Call(0, CallType::Ron));
    CHECK_FALSE(T.Call(4, CallType::Tsumo));
    CHECK_FALSE(T.Match.ProcessInput(-1, {.Type = Event::Pass, .Player = -1}));
    REQUIRE(T.DiscardOne());
    const auto Before = T.Game().Transcript;
    CHECK_FALSE(T.Match.ProcessInput(2, {.Type = Event::Call, .Player = 2}));
    CHECK_FALSE(T.Call(2, CallType::Pung));
    CHECK_FALSE(T.Call(2, CallType::Ron));
    CHECK_FALSE(T.Match.ProcessInput(3, {.Type = Event::Pass, .Player = 3}));
    CHECK(T.Game().Transcript == Before);
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
    CHECK(T.Game().NextDiscardPlayer == 1);
}

TEST_CASE("A queued pung resolves after the ron candidate passes", "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    T.Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Call, .Player = 2,
                                     .Tiles = ParseTilesSpec("111m"),
                                     .Data = {static_cast<int32>(CallType::Pung), 0, 1}}));
    CHECK(T.Hand(2).Exposures.empty());
    REQUIRE(T.Match.ProcessInput(3, {.Type = Event::Pass, .Player = 3}));
    CHECK(T.Hand(2).Exposures.size() == 1);
    CHECK(T.Game().NextDiscardPlayer == 2);
}

TEST_CASE("Dealer rotation uses the completed hand", "[Core][Match]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    int32 Expected = 1;
    SECTION("Next seat") {}
    SECTION("First winner") {
        Options.CommonOptions.SeatChange = CommonMahjongOptions::GameSeatChange::FirstWinnerGoesFirst;
        Expected = 2;
    }
    Table T(Options);
    T.DoubleRon();
    T.Acknowledge();
    REQUIRE(T.Match.MatchTranscript.size() == 1);
    CHECK(T.Game().GetStartingPlayer() == Expected);
    CHECK(T.Game().GameInfo.CommonData.GameIndex == 2);
    CHECK(T.Game().Transcript.back().Player == Expected);
}

TEST_CASE("The final hand is archived and the match stops", "[Core][Match]") {
    auto Options = MakeOptions(MultiRon::AllowOne);
    Options.CommonOptions.MaxNumSets = 1;
    Options.CommonOptions.NumGamesPerSet = 1;
    Table T(Options);
    T.DoubleRon();
    T.Acknowledge();
    REQUIRE(T.Match.MatchTranscript.size() == 1);
    const auto& Last = T.Match.MatchTranscript.front();
    REQUIRE_FALSE(Last.Transcript.empty());
    CHECK(Last.Transcript.back().Type == Event::GameEnd);
    REQUIRE_FALSE(Last.FullTranscript.empty());
    CHECK(Last.FullTranscript.back().Type == Event::GameEnd);
    const auto& Events = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents;
    CHECK(Events.back().Type == Event::MatchEnd);
    CHECK_FALSE(T.Match.ProcessInput(0, {.Type = Event::GameEndOk, .Player = 0}));
    CHECK_FALSE(T.Call(2, CallType::Ron));
}

TEST_CASE("A fixed seed reproduces seats and starting hands", "[Core][Match]") {
    Table A;
    Table B;
    CHECK(A.Game().GameInfo.CommonData.PlayerSeats == B.Game().GameInfo.CommonData.PlayerSeats);
    CHECK(A.Game().Transcript == B.Game().Transcript);
    const auto Dealer = A.Game().GetStartingPlayer();
    CHECK(A.Game().Transcript.back().Player == Dealer);
    CHECK(A.Hand(Dealer).PureHand.size() == 14);
    CHECK(A.Game().GameInfo.WallIndex == 53);
}

TEST_CASE("The dealer's opening win uses only the dealer's pick", "[Core][Match]") {
    Table T;
    auto& G = T.Game();
    const auto Dealer = G.GetStartingPlayer();
    T.Hand(Dealer).PureHand = ParseTilesSpec("123m456s234789p44z");
    REQUIRE(G.Transcript.back().Player == Dealer);
    G.Transcript.back().Tiles = T.Hand(Dealer).PureHand;
    REQUIRE(T.Call(Dealer, CallType::Tsumo));
    REQUIRE(G.WinSnapshot.size() == 1);
    const auto Win = G.GetWinMatcher().ScoreWin(Dealer, &G.WinSnapshot.front());
    REQUIRE(Win.has_value());
    REQUIRE(Win->Patterns.size() == 1);
    CHECK(Win->Patterns.front().PatternId == ToPatternID(RiichiPatterns::HeavenWin));
    CHECK(G.Transcript.back().Type == Event::GameEnd);

    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    for (auto E : static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents) {
        if (E.Type == Event::Pick && E.Player == Dealer) {
            // Exercise the spectator's masked view regardless of the shuffled seats.
            E.Tiles.assign(14, FTile{TileSuit::Flower, 0});
        }
        static_cast<MahjongPlayer&>(Player).ProcessEvent(std::move(E));
    }
    REQUIRE(Player.WinSnapshot.size() == 2);
    const auto Replay = Player.GetWinMatcher().ScoreWin(Dealer, &Player.WinSnapshot.front());
    REQUIRE(Replay.has_value());
    CHECK(Replay->BaseScore == Win->BaseScore);
}

TEST_CASE("Strict riichi checks include the proposed discard", "[Core][Calls]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.GeneralOptions.HuriTenRiichi = PenaltyType::Disallowed;
    Table T(Options);
    T.PrepareTurn();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    auto& G = T.Game();
    G.Transcript.push_back({.Type = Event::CallFirstPhase, .Player = 0,
                            .Data = {static_cast<int32>(CallType::Riichi)}});
    const std::vector<TileOrientation> Sideways{TileOrientation::Sideways};
    CHECK(G.ValidateDiscards(0, ParseTilesSpec("1m"), Sideways, true) ==
          Penalty{PenaltyType::Disallowed});
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z9m");
    CHECK(G.ValidateDiscards(0, ParseTilesSpec("9m"), Sideways, true) ==
          Penalty{PenaltyType::Allowed});
    G.GameInfo.PlayerStates[0].Discards.Tiles = ParseTilesSpec("4m");
    CHECK(G.ValidateDiscards(0, ParseTilesSpec("9m"), Sideways, true) ==
          Penalty{PenaltyType::Disallowed});
}

TEST_CASE("Riichi discard rules use each role's own game view", "[Core][Calls]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.WinOptions.bAllowHuriTenRiichi = false;
    Table T(Options);
    T.PrepareTurn();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z9m");
    auto& Server = T.Game();
    Server.Transcript.push_back({.Type = Event::CallFirstPhase, .Player = 0,
                                 .Data = {static_cast<int32>(CallType::Riichi)}});

    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer Player(Options, Client);
    CommonMahjongPlayer& Local = Player;
    Local.GameInfo = Server.GameInfo;
    Local.Transcript = Server.Transcript;

    const auto Discard = ParseTilesSpec("9m");
    const std::vector<TileOrientation> Sideways{TileOrientation::Sideways};
    CHECK(Local.ValidateDiscards(0, Discard, Sideways, true) == Penalty{PenaltyType::Allowed});
    Local.GameInfo.PlayerStates[0].Discards.Tiles = ParseTilesSpec("4m");
    CHECK(Local.ValidateDiscards(0, Discard, Sideways, true) == Penalty{PenaltyType::Disallowed});
    CHECK(Server.ValidateDiscards(0, Discard, Sideways, true) == Penalty{PenaltyType::Allowed});
    Server.GameInfo.PlayerStates[0].Discards.Tiles = ParseTilesSpec("4m");
    CHECK(Server.ValidateDiscards(0, Discard, Sideways, true) == Penalty{PenaltyType::Disallowed});
}

TEST_CASE("A taken discard is counted once for live waits", "[Core]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.WinOptions.bNoRemainingTileCountsAsTenPai = false;
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    auto& River = G.GameInfo.PlayerStates[3].Discards;
    // The 4m end is exhausted. Only three distinct 1m are visible.
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z");
    T.Hand(2).Exposures = {{.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("111m"),
                            .OriginalTiles = ParseTilesSpec("111m")}};
    River = {ParseTilesSpec("14444m"), {TileOrientation::Taken}};
    CHECK(G.GetWinMatcher().IsTenPaiAtWallGame(0));
    River.TileOrientations[0] = TileOrientation::Normal;
    CHECK_FALSE(G.GetWinMatcher().IsTenPaiAtWallGame(0));
}


TEST_CASE("Ura-only reveals allocate hidden indicators", "[Core]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.GeneralOptions.NumDorasToStart = 0;
    Table T(Options);
    const auto& Events = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents;
    REQUIRE(Events.back().Type == Event::RevealDora);
    CHECK(Events.back().Tiles.empty());
    CHECK(Events.back().Data == std::vector<int32>{1});
    CHECK(T.Game().GameInfo.UraDoraIndicators.size() == 1);
}

TEST_CASE("Missing tiles can be substituted without invalid iterators", "[Core]") {
    const auto Tile = ParseTilesSpec("5p").front();
    CHECK(FindCalls({.PureHand = ParseTilesSpec("123456789m1234s")}, Tile,
                    ExposureType::Pung, {}).empty());
    CHECK_FALSE(FindCalls({.PureHand = ParseTilesSpec("WWp")}, Tile,
                          ExposureType::Pung, {}).empty());
}

