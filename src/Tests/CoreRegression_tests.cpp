#include <array>
#include <catch2/generators/catch_generators.hpp>
#include "Tests/CoreTestTable.h"

TEST_CASE("A kong may sort after pungs in a scoring pattern", "[Core][Score]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    auto& Hand = T.Hand(1);
    RiichiPatterns Expected;
    std::string_view Kong;
    SECTION("Three suits") {
        Kong = "2222m";
        Hand.PureHand = ParseTilesSpec("222s222p456m77z");
        Expected = RiichiPatterns::ThreeSuitPungs;
    }
    SECTION("Big three dragons") {
        Kong = "5555z";
        Hand.PureHand = ParseTilesSpec("666777z456m77s");
        Expected = RiichiPatterns::MajorDragons;
    }
    SECTION("Big four winds") {
        Kong = "1111z";
        Hand.PureHand = ParseTilesSpec("222333444z77s");
        Expected = RiichiPatterns::MajorWinds;
    }
    auto Tiles = ParseTilesSpec(Kong);
    Hand.Exposures = {{.Type = ExposureType::OpenKong, .Tiles = Tiles, .OriginalTiles = Tiles}};
    G.Transcript = {{.Type = Event::Discard, .Player = 1},
                    {.Type = Event::Pick, .Player = 1, .Tiles = {Hand.PureHand.back()}}};
    const auto Win = G.GetWinMatcher().ScoreWin(1);
    REQUIRE(Win);
    CHECK(std::any_of(Win->Patterns.begin(), Win->Patterns.end(),
                      [&](auto P) { return P.PatternId == ToPatternID(Expected); }));
}

TEST_CASE("Waits can count physical copies in the pure hand or the whole hand", "[Core]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    auto& Limits = O.WinOptions.WaitOptions;
    bool TenPai = false;
    SECTION("Riichi counts the whole hand by default") {}
    SECTION("Counting only the pure hand allows the wait") {
        Limits.LimitNumRealTilesInHand = -1;
        TenPai = true;
    }
    SECTION("The whole-hand limit works independently") {
        Limits.LimitNumRealTilesInPureHand = -1;
    }

    Table T(O);
    T.PrepareTurn();
    auto& H = T.Hand(1);
    H.PureHand = ParseTilesSpec("123m456s789p5z");
    H.Exposures = {{.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("555z")}};
    const auto& Matcher = T.Game().GetWinMatcher();
    CHECK(Matcher.IsTenPaiAtWallGame(1) == TenPai);
    H.Exposures.front().Tiles = ParseTilesSpec("666z");
    CHECK(Matcher.IsTenPaiAtWallGame(1));
    H.Exposures.clear();
    H.PureHand = ParseTilesSpec("123m456s789p5555z");
    CHECK_FALSE(Matcher.IsTenPaiAtWallGame(1));
}

TEST_CASE("A concealed kong counts all four copies including red fives", "[Core]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.WinOptions.bNoRemainingTileCountsAsTenPai = false;
    SECTION("Count the kong in the hand") {}
    SECTION("Count only the pure hand") {
        O.WinOptions.WaitOptions.LimitNumRealTilesInHand = -1;
    }
    Table T(O);
    T.PrepareTurn();
    auto& H = T.Hand(1);
    H.PureHand = ParseTilesSpec("46m123s789p11z");
    H.Exposures = {{.Type = ExposureType::ConcealedKong, .Tiles = ParseTilesSpec("5555m")}};
    H.Exposures.front().Tiles.back().Type = TileType::Aka;
    const auto& Matcher = T.Game().GetWinMatcher();
    CHECK(Matcher.GetWaitingTilesInForm(H).empty() ==
          (O.WinOptions.WaitOptions.LimitNumRealTilesInHand == 4));
    CHECK_FALSE(Matcher.IsTenPaiAtWallGame(1));
}

TEST_CASE("Virtual waits affect only the assigned copy count", "[Core]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    auto& Limits = O.WinOptions.WaitOptions;
    SECTION("The hypothetical tile is excluded") {}
    SECTION("The hypothetical tile counts as an assignment") {
        Limits.bWaitingInFormUsesVirtualTiles = false;
    }
    Table T(O);
    T.PrepareTurn();
    auto& H = T.Hand(1);
    H.PureHand = ParseTilesSpec("123m456s789p5z");
    H.Exposures = {{.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("555z")}};
    auto& Pung = H.Exposures.front();
    const auto& Matcher = T.Game().GetWinMatcher();
    CHECK(Matcher.GetWaitingTilesInForm(H).empty());
    Pung.OriginalTiles = Pung.Tiles;
    Pung.OriginalTiles.back() = {TileSuit::Wild, -1};
    Pung.Tiles.back().Type = TileType::WildAssigned;
    const auto Expected =
        Limits.bWaitingInFormUsesVirtualTiles ? ParseTilesSpec("5z") : std::vector<FTile>{};
    CHECK(Matcher.GetWaitingTilesInForm(H) == Expected);
    auto Completed = H;
    Completed.PureHand.push_back(H.PureHand.back());
    SortHand(Completed);
    CHECK_FALSE(Matcher.IsWinningInForm(Completed));
    Pung.OriginalTiles.clear();
    CHECK(Matcher.GetWaitingTilesInForm(H) == Expected);
}

TEST_CASE("Disabling both physical limits permits a purely structural wait", "[Core]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.WinOptions.WaitOptions.LimitNumRealTilesInHand = -1;
    O.WinOptions.WaitOptions.LimitNumRealTilesInPureHand = -1;
    Table T(O);
    T.PrepareTurn();
    T.Hand(1).PureHand = ParseTilesSpec("123m456s789p5555z");
    CHECK(T.Game().GetWinMatcher().GetWaitingTilesInForm(T.Hand(1)) == ParseTilesSpec("5z"));
}

TEST_CASE("A chow has to leave a legal discard", "[Core][Calls]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    bool Allowed = false;
    SECTION("No kuikae") {}
    SECTION("A penalized discard is still possible") {
        O.GeneralOptions.ChowSlideInExposure = PenaltyType::ImmediateChonbo;
        Allowed = true;
    }
    SECTION("Allow sliding the chow") {
        O.GeneralOptions.ChowSlideInExposure = PenaltyType::Allowed;
        Allowed = true;
    }
    Table T(O);
    T.PrepareTurn();
    auto& H = T.Hand(1);
    H.PureHand = ParseTilesSpec("2344m");
    for (auto S : {"456s", "789p", "123s"})
        H.Exposures.push_back({.Type = ExposureType::Chow, .Tiles = ParseTilesSpec(S)});
    REQUIRE(T.DiscardOne());
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 1;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.NextPickPlayer = 1;
    const auto& Chow = V.GetCall(CallType::Chow);
    CHECK(Chow.CheckCall(1, H) == Allowed);
    CHECK(Chow.GetAllowedEvents(1, H).Calls.size() == (Allowed ? 1 : 0));
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
    if (!Allowed)
        CHECK(T.Game().NextDiscardPlayer == 1);
    CHECK(T.Match.ProcessInput(1, {.Type = Event::Call, .Player = 1,
                                   .Tiles = ParseTilesSpec("123m"),
                                   .Data = {static_cast<int>(CallType::Chow),
                                            static_cast<int>(TileSuit::Characters), 1}}) == Allowed);
    if (Allowed) {
        const auto Choices = T.Game().GetValidDiscards(1);
        REQUIRE(Choices.size() == 1);
        CHECK(Choices.front().Event.Tiles == ParseTilesSpec("4m"));
        CHECK((Choices.front().Consequence == Penalty{PenaltyType::Allowed}) ==
              (O.GeneralOptions.ChowSlideInExposure == PenaltyType::Allowed));
        REQUIRE(T.Match.ProcessInput(1, Choices.front().Event));
        CHECK(T.Game().GameInfo.PlayerPersistentStates[1].Chonbo ==
              (O.GeneralOptions.ChowSlideInExposure == PenaltyType::ImmediateChonbo));
    }
}

TEST_CASE("Filter each chow separately when the only remaining tiles are restricted",
          "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    T.Hand(0).PureHand.back() = ParseTilesSpec("3m").front();
    T.Game().Transcript.back().Tiles = ParseTilesSpec("3m");
    auto& H = T.Hand(1);
    H.PureHand = ParseTilesSpec("346m");
    H.PureHand.push_back({TileSuit::Wild, -1});
    for (auto S : {"456s", "789p", "123s"})
        H.Exposures.push_back({.Type = ExposureType::Chow, .Tiles = ParseTilesSpec(S)});
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Discard, .Player = 0,
                                   .Tiles = ParseTilesSpec("3m"), .Data = {0},
                                   .bIsLastPickedTile = true}));
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 1;
    RiichiMahjongPlayer V(T.Match.Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.NextPickPlayer = 1;
    const auto& Chow = V.GetCall(CallType::Chow);
    const auto Choices = Chow.GetAllowedEvents(1, H);
    // 345 leaves only 3 and 6, both illegal. 234 can discard 6.
    REQUIRE(Choices.Calls.size() == 1);
    const auto& Legal = Choices.Calls.front().Event;
    CHECK(Legal.Data.back() == 2);
    auto Blocked = Legal;
    Blocked.Data.back() = 3;
    Blocked.Tiles = {Legal.Tiles[1], Legal.Tiles[2], Legal.Tiles[0]};
    CHECK_FALSE(Chow.ValidateCall(Blocked));
    CHECK_FALSE(T.Match.ProcessInput(1, Blocked));
    CHECK(T.Match.ProcessInput(1, Legal));
}

TEST_CASE("Exposed Riichi normally requires a draw after a chow",
          "[Core][Calls]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.Riichi.bAllowRiichiAfterExposure = true;
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(1).PureHand = ParseTilesSpec("23m444m77s23466p1p");
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
    REQUIRE(T.Match.ProcessInput(1, {.Type = Event::Call, .Player = 1,
                                     .Tiles = ParseTilesSpec("123m"),
                                     .Data = {static_cast<int>(CallType::Chow), 0, 1}}));
    CHECK_FALSE(T.Call(1, CallType::Riichi));
    CHECK_FALSE(T.Match.ProcessInput(1, {.Type = Event::Discard, .Player = 1,
                                        .Tiles = ParseTilesSpec("1p"), .Data = {0},
                                        .bIsLastPickedTile = true}));
    CHECK_FALSE(T.Match.ProcessInput(1, {.Type = Event::Discard, .Player = 1,
                                        .Tiles = ParseTilesSpec("4m"), .Data = {0}}));
    G.Transcript.push_back({.Type = Event::Pick, .Player = 1, .Tiles = ParseTilesSpec("1p")});
    REQUIRE(T.Call(1, CallType::Riichi));
}

TEST_CASE("Immediate exposed Riichi requires a legal declaration discard", "[Core][Calls]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.Riichi.bAllowRiichiAfterExposure = true;
    O.Riichi.bAllowRiichiImmediatelyAfterExposure = true;
    bool Allowed = true;
    bool Pung = false;
    auto Tiles = ParseTilesSpec("234m123s5z");
    SECTION("Chow with an optional slide and a legal alternative") {}
    SECTION("Pung") {
        Pung = true;
        Tiles = ParseTilesSpec("11m456s78p55z9s");
    }
    SECTION("Only sliding the chow would leave tenpai") {
        Tiles = ParseTilesSpec("234m23s55z");
        Allowed = false;
    }
    SECTION("Disabling exposed Riichi takes priority") {
        O.Riichi.bAllowRiichiAfterExposure = false;
        Allowed = false;
    }
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    auto& H = T.Hand(1);
    H.PureHand = Tiles;
    H.Exposures.push_back({.Type = ExposureType::Chow, .Tiles = ParseTilesSpec("123p")});
    if (!Pung)
        H.Exposures.push_back({.Type = ExposureType::Chow, .Tiles = ParseTilesSpec("789p")});
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
    REQUIRE(
        T.Match.ProcessInput(1, {.Type = Event::Call,
                                 .Player = 1,
                                 .Tiles = ParseTilesSpec(Pung ? "111m" : "123m"),
                                 .Data = {static_cast<int>(Pung ? CallType::Pung : CallType::Chow),
                                          static_cast<int>(TileSuit::Characters), 1}}));
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 1;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = G.GameInfo;
    V.Transcript = G.Transcript;
    V.NextDiscardPlayer = 1;
    const auto Before = V.GetValidDiscards(1);
    REQUIRE_FALSE(Before.empty());
    for (const auto& Choice : Before) {
        CHECK_FALSE(Choice.Event.bIsLastPickedTile);
        if (!Pung)
            CHECK(Choice.Event.Tiles != ParseTilesSpec("4m"));
    }
    CHECK(V.GetCall(CallType::Riichi).GetAllowedEvents(1, H).Calls.size() == (Allowed ? 1 : 0));
    REQUIRE(T.Call(1, CallType::Riichi) == Allowed);
    if (!Allowed)
        return;

    V.Transcript = G.Transcript;
    CHECK_FALSE(G.HasDrawnTile(1));
    CHECK_FALSE(V.HasDrawnTile(1));
    const auto Sideways = static_cast<int>(TileOrientation::Sideways);
    const auto Discard = [&](std::string_view Spec, bool Picked = false) {
        return T.Match.ProcessInput(1, {.Type = Event::Discard,
                                        .Player = 1,
                                        .Tiles = ParseTilesSpec(Spec),
                                        .Data = {Sideways},
                                        .bIsLastPickedTile = Picked});
    };
    if (!Pung) {
        CHECK_FALSE(Discard("4m")); // Kuikae, even though the hand would be tenpai.
        CHECK_FALSE(Discard("2s")); // Legal after the chow alone, but no-ten.
        CHECK(V.ValidateDiscards(1, ParseTilesSpec("4m"), {TileOrientation::Sideways}, false) ==
              Penalty{PenaltyType::Disallowed});
    }
    const auto Legal = Pung ? "9s" : "5z";
    const auto After = V.GetValidDiscards(1);
    REQUIRE(After.size() == 1);
    CHECK(After.front().Event.Tiles == ParseTilesSpec(Legal));
    CHECK(After.front().Event.Data == std::vector<int32>{Sideways});
    CHECK_FALSE(Discard(Legal, true));
    REQUIRE(Discard(Legal));
    CHECK(G.GameInfo.PlayerStates[1].bRiichi);
    CHECK(G.GameInfo.CommonData.RiichiAmount == O.Riichi.Price);
}

TEST_CASE("Strict post-Riichi kongs preserve both the waits and the decompositions", "[Core]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.ConcealedKong.bDisallowChangingWaitAfterRiichi = false;
    bool Allowed = false;
    auto Tiles = ParseTilesSpec("222333444p77m67s2p");
    auto Kong = ParseTilesSpec("2222p");
    SECTION("Same waits but the alternative three chows disappear") {}
    SECTION("Wait-only rules permit the loss of three chows") {
        O.ConcealedKong.bDisallowChangingWaitAfterRiichi = true;
        O.ConcealedKong.bDisallowChangingFormAfterRiichi = false;
        Allowed = true;
    }
    SECTION("The strict rule alone rejects a change of waits") {
        Tiles = ParseTilesSpec("11123m456s789p55z1m");
        Kong = ParseTilesSpec("1111m");
    }
    SECTION("A fixed pung unrelated to the waits is safe") {
        Tiles = ParseTilesSpec("111m456s789p5566z1m");
        Kong = ParseTilesSpec("1111m");
        Allowed = true;
    }
    Table T(O);
    T.PrepareTurn();
    T.Hand(0).PureHand = Tiles;
    T.Game().Transcript.back().Tiles = {Kong.front()};
    T.Game().GameInfo.PlayerStates[0].bRiichi = true;
    CHECK(T.Match.ProcessInput(
              0, {.Type = Event::Call,
                  .Player = 0,
                  .Tiles = Kong,
                  .Data = {static_cast<int>(CallType::ConcealedKong),
                           static_cast<int>(Kong.front().Suit), Kong.front().Rank}}) == Allowed);
}

TEST_CASE("Temporary furiten expires on the next draw, Riichi furiten persists", "[Core]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(1).PureHand = ParseTilesSpec("23m456s234789p44z");
    bool Locked = false;
    SECTION("No Riichi") {}
    SECTION("Passed after Riichi") {
        Locked = true;
    }
    G.GameInfo.PlayerStates[1].bRiichi = Locked;
    if (Locked)
        G.Transcript.push_back(
            {.Type = Event::Call, .Player = 1, .Data = {static_cast<int>(CallType::Riichi)}});
    G.Transcript.push_back({.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("4m")});
    G.Transcript.push_back({.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("1m")});
    CHECK(G.GetWinMatcher().IsRonAutomaticChonbo(1));
    G.Transcript.push_back({.Type = Event::Pick, .Player = 1, .Tiles = ParseTilesSpec("9m")});
    G.Transcript.push_back({.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("9m")});
    G.Transcript.push_back({.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("1m")});
    CHECK(G.GetWinMatcher().IsRonAutomaticChonbo(1) == Locked);
}

TEST_CASE("Optional temporary Tsumo furiten looks just before the winning draw", "[Core]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    bool Replacement = false;
    SECTION("Default rules permit Tsumo after passing Ron") {}
    SECTION("The optional restriction applies on the next draw") {
        O.WinOptions.bTsumoHuriTenByRecentRound = true;
    }
    SECTION("A completed open kong starts a fresh interval before the replacement") {
        O.WinOptions.bTsumoHuriTenByRecentRound = true;
        Replacement = true;
    }
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    auto& H = T.Hand(1);
    H.PureHand = ParseTilesSpec("11123m456s789p44z4m");
    G.Transcript = {{.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("7z")},
                    {.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("4m")}};
    if (Replacement) {
        const auto Kong = ParseTilesSpec("1111m");
        H.PureHand = ParseTilesSpec("23m456s789p44z4m");
        H.Exposures = {{.Type = ExposureType::OpenKong, .Tiles = Kong, .OriginalTiles = Kong}};
        G.Transcript.push_back(
            {.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("1m")});
        G.Transcript.push_back({.Type = Event::Call,
                                .Player = 1,
                                .Tiles = Kong,
                                .Data = {static_cast<int>(CallType::OpenKong), 0, 1}});
    }
    G.Transcript.push_back({.Type = Event::Pick, .Player = 1, .Tiles = ParseTilesSpec("4m")});
    CHECK(G.GetWinMatcher().IsTsumoAutomaticChonbo(1) ==
          (O.WinOptions.bTsumoHuriTenByRecentRound && !Replacement));
}

TEST_CASE("Valid discards distinguish the draw, held copies, and red fives", "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(0).PureHand = ParseTilesSpec("123s123p44z11z5555m");
    T.Hand(0).PureHand[10].Type = TileType::Aka;
    G.Transcript.back().Tiles = ParseTilesSpec("5m");
    CHECK(G.GetValidDiscards(1).empty());
    int Drawn = 0, Held = 0, Red = 0;
    for (const auto& Choice : G.GetValidDiscards(0)) {
        const auto& Tile = Choice.Event.Tiles.front();
        if (IsSameSuitRank(Tile, G.Transcript.back().Tiles.front())) {
            if (Choice.Event.bIsLastPickedTile)
                ++Drawn;
            else if (IsAka(Tile.Type))
                ++Red;
            else
                ++Held;
        }
    }
    CHECK(Drawn == 1);
    CHECK(Held == 1);
    CHECK(Red == 1);
    auto& Mine = G.GameInfo.PlayerStates[0];
    Mine.bRiichi = true;
    Mine.Discards.Tiles = ParseTilesSpec("9s");
    Mine.Discards.TileOrientations = {TileOrientation::Sideways};
    const auto Locked = G.GetValidDiscards(0);
    REQUIRE(Locked.size() == 1);
    CHECK(Locked.front().Event.bIsLastPickedTile);
    CHECK(Locked.front().Event.Tiles == ParseTilesSpec("5m"));
    CHECK(T.Match.ProcessInput(0, Locked.front().Event));
}

TEST_CASE("Only the first surviving riichi marker is sideways", "[Core][Calls]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    auto& Mine = G.GameInfo.PlayerStates[0];
    Mine.bRiichi = true;
    Mine.Discards.Tiles = ParseTilesSpec("7s");
    Mine.Discards.TileOrientations = {TileOrientation::Sideways};
    const auto Allowed = [&](TileOrientation Orientation) {
        return G.ValidateDiscards(0, ParseTilesSpec("1m"), {Orientation}, true) ==
               Penalty{PenaltyType::Allowed};
    };
    CHECK(Allowed(TileOrientation::Normal));
    CHECK_FALSE(Allowed(TileOrientation::Sideways));
    Mine.Discards.TileOrientations[0] = TileOrientation::Taken;
    CHECK_FALSE(Allowed(TileOrientation::Normal));
    CHECK(Allowed(TileOrientation::Sideways));
}

TEST_CASE("A completed riichi immediately before the final draw does not cancel haitei",
          "[Core][Score]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.WallIndex += G.GetNumRemainingTiles();
    T.Hand(1).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    G.Transcript = {{.Type = Event::Discard, .Player = 1},
                    {.Type = Event::Call, .Player = 0, .Data = {static_cast<int>(CallType::Riichi)}},
                    {.Type = Event::Pick, .Player = 1, .Tiles = ParseTilesSpec("1m")}};
    const auto Win = G.GetWinMatcher().ScoreWin(1);
    REQUIRE(Win);
    CHECK(std::any_of(Win->Patterns.begin(), Win->Patterns.end(), [](const auto& P) {
        return P.PatternId == ToPatternID(RiichiPatterns::LastTsumo);
    }));
}

TEST_CASE("Dora cannot supply the common yaku across all waits", "[Core][Score]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.WinOptions.bRequireCommonYakuForAllWaits = true;
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.DoraIndicators = ParseTilesSpec("6m");
    T.Hand(1).PureHand = ParseTilesSpec("234777m789p5566z");
    G.Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("6z")}};
    CHECK_FALSE(G.GetWinMatcher().ScoreWin(1));
}

TEST_CASE("Tsumo furiten checks the waits before drawing the winning tile", "[Core]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.WinOptions.bTsumoHuriTenByDiscard = true;
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    G.GameInfo.PlayerStates[0].Discards.Tiles = ParseTilesSpec("4m");
    CHECK(G.GetWinMatcher().IsTsumoAutomaticChonbo(0));
}

namespace {
// Compare each delivered event with the already-applied authoritative state.
// This hand uses ordinary tiles, public discards and exposures.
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
            REQUIRE(Local.HasHandRevealSinceLastPick(i) == Server.HasHandRevealSinceLastPick(i));
            REQUIRE(B.DeclaredTenPai == A.DeclaredTenPai);
            if (i == Observer || Server.HasHandRevealSinceLastPick(i)) {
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

TEST_CASE("Wall declarations start with East and follow seat order", "[Core][Match]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.CommonOptions.bAutoDetermineTenPai = GENERATE(false, true);
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    // South discards last. West would draw next, but East must declare first.
    G.GameInfo.CommonData.PlayerSeats = {1, 3, 0, 2};
    T.Hand(2).PureHand = ParseTilesSpec("479m14578s1479p4z");
    G.GameInfo.WallIndex += G.GetNumRemainingTiles();
    REQUIRE(T.DiscardOne());

    const std::vector<int32> Order{2, 0, 3, 1};
    if (!Options.CommonOptions.bAutoDetermineTenPai) {
        const auto Declare = [&](int32 P) {
            return T.Match.ProcessInput(
                P, {.Type = Event::WallGameDeclaration, .Player = P, .Data = {0}});
        };
        CHECK_FALSE(Declare(3));
        for (const auto P : Order)
            REQUIRE(Declare(P));
    }
    std::vector<int32> Declarations;
    for (const auto& E : G.FullTranscript)
        if (E.Type == Event::WallGameDeclaration)
            Declarations.push_back(E.Player);
    CHECK(Declarations == Order);
    CHECK(G.Transcript.back().Type == Event::GameEnd);
}

TEST_CASE("Four client views follow every event through a wall game", "[Core][Match]") {
    MahjongServerSystem System;
    auto Options = MakeOptions(MultiRon::AllowAll);
    SECTION("No-ten stays private by default") {}
    SECTION("All wall declarations reveal") {
        Options.CommonOptions.bRevealNoTenAtWallGame = true;
    }
    TestMatch Match(System, Options);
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
    for (int P = 0; P < 4; ++P) {
        const auto& State = Game.GameInfo.PlayerStates[P];
        REQUIRE(State.DeclaredTenPai.has_value());
        const bool Show = *State.DeclaredTenPai || Options.CommonOptions.bRevealNoTenAtWallGame;
        CHECK(Game.HasHandRevealSinceLastPick(P) == Show);
        for (int Observer = 0; Observer < 4; ++Observer) {
            const auto& Final = Table.View(Observer).WinSnapshot.back().first.PlayerStates[P];
            CHECK(Table.View(Observer).HasHandRevealSinceLastPick(P) == Show);
            if (Show || Observer == P)
                CHECK(Final.Hand.PureHand == State.Hand.PureHand);
            else
                CHECK(std::all_of(Final.Hand.PureHand.begin(), Final.Hand.PureHand.end(),
                                  [](const auto& Tile) { return Tile.Rank == 0; }));
        }
    }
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
    static_assert(!IsValidExposureSuit(static_cast<int32>(TileSuit::Wild)));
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

TEST_CASE("Deferred double Ron pays deposits once and reveals both payments at settlement",
          "[Core][Score]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.CommonOptions.bDeferWinScoreDisclosure = true;
    Table T(O);
    T.Game().GameInfo.CommonData.RiichiAmount = 1000;
    T.DoubleRon();
    const auto& Server = T.Game();
    REQUIRE(Server.WinSnapshot.size() == 2);
    CHECK(Server.GameInfo.CommonData.RiichiAmount == 0);
    CHECK(Server.GameInfo.PlayerPersistentStates[2].Score == 27000);
    CHECK(Server.GameInfo.PlayerPersistentStates[3].Score == 26000);

    int Wins = 0, Reveals = 0;
    for (const auto& E : static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents) {
        if (E.Type == Event::Win) {
            CHECK(E.ScoreChanges.empty());
            ++Wins;
        } else if (E.Type == Event::RevealWinSnapshot) {
            REQUIRE(Wins == 2);
            const auto& Win = Server.Transcript.at(Server.WinSnapshot.at(Reveals++).second);
            REQUIRE_FALSE(Win.ScoreChanges.empty());
            CHECK(E.Player == Win.Player);
            CHECK(E.ScoreChanges == Win.ScoreChanges);
        }
    }
    CHECK(Reveals == 2);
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
    REQUIRE(Player.Transcript.back().Type == Event::Pick);
    P.ProcessEvent({.Type = Event::Win, .Player = Dealer,
                    .WinSourceIndex = static_cast<int32>(Player.Transcript.size() - 1)});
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

TEST_CASE("Meld priority can follow receipt order while Ron is pending", "[Core][Calls]") {
    const auto Preset = GENERATE(RiichiPreset::WRC2025, RiichiPreset::Tenhou);
    const bool ChowFirst = GENERATE(false, true);
    const bool Kong = GENERATE(false, true);
    Table T(PresetRiichiOptions(Preset));
    T.PrepareTurn();
    T.Hand(1).PureHand = ParseTilesSpec("23m444m77s23466p1p");
    if (Kong)
        T.Hand(2).PureHand = ParseTilesSpec("111m4789s1479p12z");
    T.Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
    REQUIRE(T.DiscardOne());

    const FTranscriptEvent Chow{.Type = Event::Call, .Player = 1,
                                .Tiles = ParseTilesSpec("123m"),
                                .Data = {static_cast<int32>(CallType::Chow), 0, 1}};
    const auto Type = Kong ? CallType::OpenKong : CallType::Pung;
    const FTranscriptEvent Other{.Type = Event::Call, .Player = 2,
                                 .Tiles = ParseTilesSpec(Kong ? "1111m" : "111m"),
                                 .Data = {static_cast<int32>(Type), 0, 1}};
    for (const auto& Call : {ChowFirst ? Chow : Other, ChowFirst ? Other : Chow}) {
        REQUIRE(T.Match.ProcessInput(Call.Player, Call));
        CHECK(T.Game().Transcript.back().Type == Event::Discard);
    }
    REQUIRE(T.Match.ProcessInput(3, {.Type = Event::Pass, .Player = 3}));
    const int Winner = ChowFirst && Preset == RiichiPreset::WRC2025 ? 1 : 2;
    CHECK(T.Game().NextDiscardPlayer == Winner);
    CHECK(T.Hand(Winner).Exposures.size() == 1);
    CHECK(T.Hand(3 - Winner).Exposures.empty());
}

TEST_CASE("A lone Chow stays below Ron when the other melds are unavailable", "[Core][Calls]") {
    Table T(PresetRiichiOptions(RiichiPreset::WRC2025));
    T.PrepareTurn();
    T.Hand(1).PureHand = ParseTilesSpec("23m444m77s23466p1p");
    T.Hand(2).PureHand = ParseTilesSpec("479m14578s1479p1z");
    T.Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Match.ProcessInput(1, {.Type = Event::Call, .Player = 1,
                                     .Tiles = ParseTilesSpec("123m"),
                                     .Data = {static_cast<int32>(CallType::Chow), 0, 1}}));
    REQUIRE(T.Call(3, CallType::Ron));
    CHECK(T.Hand(1).Exposures.empty());
    CHECK(T.Game().WinSnapshot.size() == 1);
}

TEST_CASE("Preemptable calls disclose only the selected information at the selected time",
          "[Core][Calls]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    auto& Rules = O.CommonOptions;
    Rules.bDisclosePreemptableCallsImmediately = GENERATE(false, true);
    Rules.bDisclosePreemptedCallsAfterResolution = GENERATE(false, true);
    Rules.bDiscloseProposedTiles = GENERATE(false, true);
    const bool Preempted = GENERATE(false, true);
    Table T(O);
    T.PrepareTurn();
    T.Hand(1).PureHand = ParseTilesSpec("23m444m77s23466p1p");
    REQUIRE(T.DiscardOne());
    auto& G = T.Game();
    const auto Before = G.Transcript;
    auto& Seen = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents;
    Seen.clear();
    const int Chow = static_cast<int>(CallType::Chow);
    const int Pung = static_cast<int>(CallType::Pung);
    FTranscriptEvent Attempt{
        .Type = Event::Call, .Player = 1, .Tiles = ParseTilesSpec("123m"), .Data = {Chow, 0, 1}};
    CHECK_FALSE(T.Call(1, CallType::Chow)); // malformed
    CHECK_FALSE(
        T.Match.ProcessInput(1, {.Type = Event::CallAnnouncement, .Player = 1, .Data = {Chow}}));
    CHECK(Seen.empty());
    REQUIRE(T.Match.ProcessInput(1, Attempt));
    CHECK_FALSE(T.Match.ProcessInput(1, Attempt));
    CHECK(Seen.size() == (Rules.bDisclosePreemptableCallsImmediately ? 1u : 0u));
    CHECK(G.Transcript == Before);
    CHECK(T.Hand(1).Exposures.empty());
    if (Preempted) {
        REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Call,
                                         .Player = 2,
                                         .Tiles = ParseTilesSpec("111m"),
                                         .Data = {Pung, 0, 1}}));
    } else {
        REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
    }
    const bool Announced = Rules.bDisclosePreemptableCallsImmediately ||
                           (Preempted && Rules.bDisclosePreemptedCallsAfterResolution);
    REQUIRE(Seen.size() == (Announced ? 2u : 1u));
    const auto& Accepted = Rules.bDisclosePreemptableCallsImmediately ? Seen.back() : Seen.front();
    CHECK(Accepted.Type == Event::Call);
    CHECK(Accepted.Data.front() == (Preempted ? Pung : Chow));
    CHECK(G.Transcript.size() == Before.size() + 1);
    CHECK(G.NextDiscardPlayer == (Preempted ? 2 : 1));
    CHECK(T.Hand(1).Exposures.empty() == Preempted);
    CHECK(T.Hand(2).Exposures.empty() != Preempted);
    if (Announced) {
        const auto& Notice =
            Rules.bDisclosePreemptableCallsImmediately ? Seen.front() : Seen.back();
        CHECK(Notice.Type == Event::CallAnnouncement);
        CHECK(Notice.Player == 1);
        CHECK(Notice.Data == std::vector<int32>{Chow});
        CHECK(Notice.Tiles ==
              (Rules.bDiscloseProposedTiles ? Attempt.Tiles : std::vector<FTile>{}));
        CHECK(Notice.ScoreChanges.empty());
        CHECK(std::count(G.FullTranscript.begin(), G.FullTranscript.end(), Notice) == 1);
    }
}

TEST_CASE("Suppressed Ron follows disclosure settings without changing settlement",
          "[Core][Calls]") {
    auto O = MakeOptions(MultiRon::AllowOne);
    auto& Rules = O.CommonOptions;
    const bool Limit = GENERATE(false, true);
    if (Limit) {
        Rules.DoubleRon = Rules.TripleRon = MultiRon::AllowAll;
        Rules.MaxNumProcessedValidWinners = 1;
    }
    const bool Reverse = GENERATE(false, true);
    if (Reverse)
        Rules.WinOrdering = CommonMahjongOptions::WinOrdering::LastSeatFirst;
    const bool LowerFirst = GENERATE(false, true);
    const bool Immediate = GENERATE(false, true);
    const bool Delayed = GENERATE(false, true);
    Rules.bDisclosePreemptableCallsImmediately = Immediate;
    Rules.bDisclosePreemptedCallsAfterResolution = Delayed;
    Table T(O);
    T.PrepareTurn();
    T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
    T.Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
    REQUIRE(T.DiscardOne());
    const int Winner = Reverse ? 3 : 2;
    const int Suppressed = Reverse ? 2 : 3;
    auto& Seen = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents;
    Seen.clear();
    REQUIRE(T.Call(LowerFirst ? Suppressed : Winner, CallType::Ron));
    CHECK(Seen.size() == (LowerFirst && Immediate ? 1u : 0u));
    REQUIRE(T.Call(LowerFirst ? Winner : Suppressed, CallType::Ron));
    REQUIRE(Seen.size() >= 2);
    const auto& Accepted = Immediate ? Seen[1] : Seen[0];
    CHECK(Accepted.Type == Event::Call);
    CHECK(Accepted.Player == Winner);
    if (Immediate || Delayed) {
        const auto& Notice = Immediate ? Seen[0] : Seen[1];
        CHECK(Notice.Type == Event::CallAnnouncement);
        CHECK(Notice.Player == Suppressed);
        CHECK(Notice.Data == std::vector<int32>{static_cast<int32>(CallType::Ron)});
        CHECK(Notice.Tiles.empty());
        CHECK(Notice.WinSourceIndex == -1);
    }
    CHECK(std::count_if(Seen.begin(), Seen.end(), [](const auto& E) {
              return E.Type == Event::CallAnnouncement;
          }) == (Immediate || Delayed ? 1 : 0));
    CHECK(std::none_of(T.Game().Transcript.begin(), T.Game().Transcript.end(),
                       [Suppressed](const auto& E) {
                           return E.Type == Event::CallAnnouncement ||
                                  (E.Type == Event::Call && E.Player == Suppressed);
                       }));
    CHECK(T.Game().WinSnapshot.size() == 1);
    CHECK(T.Game().GameInfo.PlayerPersistentStates[Suppressed].Score == 25000);
    CHECK(T.Game().GameInfo.PlayerPersistentStates[Winner].Score > 25000);
}

TEST_CASE("Delayed disclosure follows the accepted Ron and precedes settlement", "[Core][Calls]") {
    const bool SecondRon = GENERATE(false, true);
    auto O = MakeOptions(MultiRon::AllowOne);
    O.CommonOptions.WinOrdering = CommonMahjongOptions::WinOrdering::LastSeatFirst;
    O.CommonOptions.bDisclosePreemptedCallsAfterResolution = true;
    O.CommonOptions.bDiscloseProposedTiles = true;
    Table T(O);
    T.PrepareTurn();
    T.Hand(1).PureHand = ParseTilesSpec("23m444m77s23466p1p");
    if (SecondRon)
        T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
    T.Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
    REQUIRE(T.DiscardOne());
    auto& G = T.Game();
    const auto Source = G.Transcript.size() - 1;
    auto& Seen = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents;
    Seen.clear();
    REQUIRE(T.Match.ProcessInput(1, {.Type = Event::Call,
                                     .Player = 1,
                                     .Tiles = ParseTilesSpec("123m"),
                                     .Data = {static_cast<int>(CallType::Chow), 0, 1}}));
    if (SecondRon) {
        REQUIRE(T.Call(2, CallType::Ron));
    } else {
        REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Call,
                                         .Player = 2,
                                         .Tiles = ParseTilesSpec("111m"),
                                         .Data = {static_cast<int>(CallType::Pung), 0, 1}}));
    }
    CHECK(Seen.empty());
    REQUIRE(T.Call(3, CallType::Ron));
    REQUIRE(Seen.size() >= 4);
    CHECK(Seen.front().Type == Event::Call);
    CHECK(Seen.front().Player == 3);
    CHECK(Seen[1].Type == Event::CallAnnouncement);
    CHECK(Seen[2].Type == Event::CallAnnouncement);
    CHECK(Seen[1].Player != Seen[2].Player);
    for (int i : {1, 2}) {
        const auto Type =
            Seen[i].Player == 1 ? CallType::Chow : (SecondRon ? CallType::Ron : CallType::Pung);
        CHECK(Seen[i].Data == std::vector<int32>{static_cast<int32>(Type)});
        if (Type == CallType::Ron)
            CHECK(Seen[i].Tiles.empty());
        else
            CHECK(Seen[i].Tiles == ParseTilesSpec(Seen[i].Player == 1 ? "123m" : "111m"));
        CHECK(T.Hand(i).Exposures.empty());
    }
    CHECK(Seen[3].Type == Event::Win);
    CHECK(Seen[3].WinSourceIndex == static_cast<int>(Source));
    CHECK(G.Transcript[Source + 1].Type == Event::Call);
    CHECK(G.Transcript[Source + 2].Type == Event::Win);
}

TEST_CASE("The disclosure rules do not suppress multiple accepted Ron claims", "[Core][Calls]") {
    const bool Abort = GENERATE(false, true);
    auto O = MakeOptions(Abort ? MultiRon::NoGame : MultiRon::AllowAll);
    O.CommonOptions.bDisclosePreemptableCallsImmediately = true;
    O.CommonOptions.bDisclosePreemptedCallsAfterResolution = true;
    Table T(O);
    T.DoubleRon();
    const auto& Log = T.Game().FullTranscript;
    CHECK(std::none_of(Log.begin(), Log.end(),
                       [](const auto& E) { return E.Type == Event::CallAnnouncement; }));
    CHECK(std::count_if(Log.begin(), Log.end(), [](const auto& E) {
              return E.Type == Event::Call && E.Data.front() == static_cast<int>(CallType::Ron);
          }) == 2);
    CHECK(T.Game().WinSnapshot.size() == (Abort ? 0u : 2u));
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

TEST_CASE("Wall reveals follow the declaration even when a ready player chooses no-ten",
          "[Core][Match]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    auto& O = Options.CommonOptions;
    SECTION("Automatic tenpai") {}
    SECTION("Voluntary no-ten stays private") {
        O.bAutoDetermineTenPai = false;
    }
    SECTION("Voluntary no-ten is public when enabled") {
        O.bAutoDetermineTenPai = false;
        O.bRevealNoTenAtWallGame = true;
    }
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    T.Hand(2).PureHand = ParseTilesSpec("479m14578s1479p4z");
    G.GameInfo.WallIndex += G.GetNumRemainingTiles();
    REQUIRE(T.DiscardOne());
    REQUIRE(G.GetWinMatcher().IsTenPaiAtWallGame(0));
    if (!O.bAutoDetermineTenPai) {
        REQUIRE(T.Match.ProcessInput(0, {.Type = Event::WallGameDeclaration,
                                         .Player = 0, .Data = {0}}));
    }
    const auto& Dealer = G.GameInfo.PlayerStates[0];
    REQUIRE(Dealer.DeclaredTenPai.has_value());
    CHECK(*Dealer.DeclaredTenPai == O.bAutoDetermineTenPai);
    CHECK(G.HasHandRevealSinceLastPick(0) == (O.bAutoDetermineTenPai || O.bRevealNoTenAtWallGame));
}

TEST_CASE("Manual wall declarations and optional dealer repeat", "[Core][Match]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.CommonOptions.bAutoDetermineTenPai = false;
    Options.CommonOptions.bIsOyaRepeatOptional = true;
    bool Repeat = false;
    SECTION("Continue") {
        Repeat = true;
    }
    SECTION("Rotate") {}
    SECTION("Reveal remaining hands only after the last declaration") {
        Options.CommonOptions.bRevealAllHandsAtGameEnd = true;
    }
    SECTION("Reveal manual no-ten") {
        Options.CommonOptions.bRevealNoTenAtWallGame = true;
    }
    SECTION("Rotate and increment") {
        Options.CommonOptions.bIncrementRepeatOnDecline = true;
    }
    SECTION("Wall payments move the dealer into first on the last hand") {
        Repeat = true;
        auto& O = Options.CommonOptions;
        O.bIsOyaRepeatOptional = false;
        O.RegularNumSets = O.NumGamesPerSet = 1;
        O.OyaEndGameOnLastTenPai = CommonMahjongOptions::OyaOption::OptionalIfTop;
        O.StartScore = {28000, 30000, 21000, 21000};
    }
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    T.Hand(2).PureHand = ParseTilesSpec("479m14578s1479p4z");
    G.GameInfo.WallIndex += G.GetNumRemainingTiles();
    REQUIRE(T.DiscardOne());
    REQUIRE(G.FullTranscript.back().Type == Event::WallGame);
    const auto Declare = [&](int P, int Value) {
        return T.Match.ProcessInput(
            P, {.Type = Event::WallGameDeclaration, .Player = P, .Data = {Value}});
    };
    const auto Before = G.FullTranscript.size();
    CHECK_FALSE(Declare(1, 0));
    CHECK(G.FullTranscript.size() == Before);
    REQUIRE(Declare(0, 1));
    REQUIRE(G.HasHandRevealSinceLastPick(0));
    CHECK(G.FullTranscript.back().Type == Event::WallGameDeclaration);
    const auto After = G.FullTranscript.size();
    CHECK_FALSE(Declare(1, 1));
    CHECK(G.FullTranscript.size() == After);
    CHECK_FALSE(G.HasHandRevealSinceLastPick(1));
    for (int P = 1; P < 4; ++P) {
        REQUIRE(Declare(P, 0));
        CHECK(G.HasHandRevealSinceLastPick(P) ==
              (Options.CommonOptions.bRevealNoTenAtWallGame ||
               (P == 3 && Options.CommonOptions.bRevealAllHandsAtGameEnd)));
    }
    const auto& Network = static_cast<const RecordingServer&>(*T.System.Server);
    std::array<int, 4> Reveals{};
    for (const auto& E : Network.SeatZeroEvents) {
        if (E.Type == Event::RevealHand) {
            CHECK(E.Tiles == T.Hand(E.Player).PureHand);
            ++Reveals.at(E.Player);
        }
    }
    CHECK(Reveals[0] == 1);
    for (int P = 1; P < 4; ++P)
        CHECK(Reveals[P] == (Options.CommonOptions.bRevealNoTenAtWallGame ||
                              Options.CommonOptions.bRevealAllHandsAtGameEnd));
    REQUIRE(G.Transcript.back().Type == Event::GameEnd);
    CHECK(G.Transcript.back().Data ==
          std::vector<int32>{static_cast<int32>(GameEndReason::WallGame), 1});
    CHECK(G.Transcript.back().ScoreChanges == std::vector<int32>{3000, -1000, -1000, -1000});
    CHECK_FALSE(T.Match.ProcessInput(0, {.Type = Event::GameEndOk, .Player = 0}));
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::GameEndOk, .Player = 0, .Data = {Repeat}}));
    for (int P = 1; P < 4; ++P)
        REQUIRE(T.Match.ProcessInput(P, {.Type = Event::GameEndOk, .Player = P}));
    CHECK(T.Game().GetStartingPlayer() == (Repeat ? 0 : 1));
    const bool Increment = Repeat || Options.CommonOptions.bIncrementRepeatOnDecline;
    CHECK(T.Game().GameInfo.CommonData.GameRepeatIndex == (Increment ? 1 : 0));
}

TEST_CASE("Dealer rotation uses the completed hand", "[Core][Match]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    using SeatChange = CommonMahjongOptions::GameSeatChange;
    int32 Expected = 1;
    SECTION("Next seat") {}
    SECTION("First winner") {
        Options.CommonOptions.SeatChange = SeatChange::FirstWinnerGoesFirst;
        Expected = 2;
    }
    SECTION("Discarder when the first winners share a source") {
        Options.CommonOptions.SeatChange = SeatChange::FirstWinnerOrDiscarderOnMultiRon;
        Expected = 0;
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

TEST_CASE("Clients can declare concealed wind and dragon kongs", "[Core][Calls]") {
    for (auto Tile : ParseTilesSpec("1234567z")) {
        CAPTURE(Tile.ToString());
        Table T;
        T.PrepareTurn();
        auto& G = T.Game();
        T.Hand(0).PureHand = ParseTilesSpec("123m456s78p22m");
        T.Hand(0).PureHand.insert(T.Hand(0).PureHand.end(), 4, Tile);
        G.Transcript.back().Tiles = {Tile};
        MahjongClientSystem Client;
        Client.SelfPlayerIdx = 0;
        RiichiMahjongPlayer Local(T.Match.Rules, Client);
        Local.GameInfo = G.GameInfo;
        Local.Transcript = G.Transcript;
        Local.NextDiscardPlayer = 0;
        Local.UpdateAllowedCalls();
        const auto Choices = Local.GetAllowedCalls();
        auto Kong = std::find_if(Choices.begin(), Choices.end(), [](const auto& C) {
            return C.first == CallType::ConcealedKong;
        });
        REQUIRE(Kong != Choices.end());
        REQUIRE(Kong->second.Calls.size() == 1);
        const auto& Choice = Kong->second.Calls.front();
        CHECK(Choice.CalledTileIndex == -1);
        CHECK(Choice.Event.Tiles == std::vector<FTile>(4, Tile));
        REQUIRE(T.Match.ProcessInput(0, Choice.Event));
        CHECK(T.Hand(0).CountKongs() == 1);
        CHECK(T.Hand(0).PureHand.size() == 11);
        CHECK(G.NextDiscardPlayer == 0);
    }
}

TEST_CASE("Missing tiles can be substituted without invalid iterators", "[Core]") {
    const auto Tile = ParseTilesSpec("5p").front();
    CHECK(FindCalls({.PureHand = ParseTilesSpec("123456789m1234s")}, Tile,
                    ExposureType::Pung, {}).empty());
    CHECK_FALSE(FindCalls({.PureHand = ParseTilesSpec("WWp")}, Tile,
                          ExposureType::Pung, {}).empty());
}

