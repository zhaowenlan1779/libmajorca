#include <boost/json.hpp>
#include "Core/Rules/SichuanMahjong.h"
#include "Core/Rules/MCRMahjong.h"
#include "FrontendWeb/Choices.h"
#include "Core/Rules/ZungJungMahjong.h"
#include "FrontendWeb/WebView.h"
#include "Tests/CoreTestTable.h"

namespace {
TEST_CASE("MCR turns all concealed kongs face up only at settlement", "[MCR][WebView]") {
    struct Match : MCRMahjongMatch {
        using MCRMahjongMatch::MCRMahjongMatch;
        using CommonMahjongMatch::Game;
        using CommonMahjongMatch::ProcessInput;
        using CommonMahjongMatch::StartMatch;
    };
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M({.Seed = 7}, System);
    M.StartMatch();
    auto& G = *M.Game;
    while (G.IsOpeningFlowers()) {
        const int P = G.NextDiscardPlayer;
        REQUIRE(M.ProcessInput(P, {.Type = Event::Pass, .Player = P}));
    }
    auto Kong = [&](int P, const char* Spec) {
        const auto Tiles = ParseTilesSpec(Spec);
        G.NextDiscardPlayer = P;
        G.GameInfo.PlayerStates[P].Hand.PureHand = Tiles;
        REQUIRE(M.ProcessInput(P, {.Type = Event::Call,
                                   .Player = P,
                                   .Tiles = Tiles,
                                   .Data = {static_cast<int>(CallType::ConcealedKong),
                                            static_cast<int>(Tiles.front().Suit), Tiles.front().Rank}}));
    };
    Kong(1, "2222s");
    Kong(1, "3333p");
    Kong(2, "9999m");

    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    MCRMahjongPlayer Player({}, Client);
    std::size_t Processed = 0;
    auto Observe = [&] {
        auto& Events = static_cast<RecordingServer&>(*System.Server).SeatZeroEvents;
        while (Processed < Events.size())
            static_cast<MahjongPlayer&>(Player).ProcessEvent(Events[Processed++]);
        return MajorcaWeb::WebView(Player, 0, 4, nullptr);
    };
    auto CheckKong = [](const auto& View, int P, int Index, const char* Tile) {
        const auto& Row = View.at("players").at(P).at("exposures").at(Index).at("tiles").as_array();
        REQUIRE(Row.size() == 4);
        for (auto& T : Row)
            CHECK(T == Tile);
    };
    const auto Before = Observe();
    CheckKong(Before, 1, 0, "?");
    CheckKong(Before, 1, 1, "?");
    CheckKong(Before, 2, 0, "?");
    SECTION("Wall game") {
        M.OnGameEnd({.Type = Event::GameEnd, .Data = {static_cast<int>(GameEndReason::WallGame)}});
    }
    SECTION("Win") {
        G.GameInfo.PlayerStates[2].Hand.PureHand = ParseTilesSpec("11122233344m");
        G.Transcript.back().Tiles = ParseTilesSpec("4m");
        REQUIRE(M.ProcessInput(2, {.Type = Event::Call,
                                   .Player = 2,
                                   .Data = {static_cast<int>(CallType::Tsumo)}}));
        REQUIRE(G.Transcript.back().Type == Event::GameEnd);
        CHECK(G.Transcript.back().Data.front() == static_cast<int>(GameEndReason::Normal));
    }
    const auto After = Observe();
    CheckKong(After, 1, 0, "2s");
    CheckKong(After, 1, 1, "3p");
    CheckKong(After, 2, 0, "9m");
    for (auto& T : After.at("players").at(1).at("hand").as_array())
        CHECK(T == "?");
    CHECK_FALSE(Player.HasHandRevealSinceLastPick(1));
    CHECK(Player.GameInfo.PlayerStates[1].Hand.Exposures[0].Type == ExposureType::ConcealedKong);
}

TEST_CASE("MCR win offers give the same information above and below the minimum", "[MCR][WebView]") {
    using Command = MahjongFrontend::Command;
    for (bool Draw : {false, true}) {
        for (int Minimum : {0, 8}) {
            CAPTURE(Draw, Minimum);
            MahjongClientSystem Client;
            Client.SelfPlayerIdx = 0;
            MCRMahjongPlayer Player({.MinimumPoints = Minimum}, Client);
            auto& Info = Player.GameInfo;
            Info.CommonData.PlayerSeats = {0, 1, 2, 3};
            Info.PlayerStates.resize(4);
            auto& Hand = Info.PlayerStates[0].Hand.PureHand;
            Hand = ParseTilesSpec("123m456p23478s44z");
            if (Draw) {
                Hand.push_back(ParseTilesSpec("6s").front());
                Player.NextDiscardPlayer = 0;
            } else {
                Player.NextPickPlayer = 0;
            }
            Player.Transcript = {{.Type = Draw ? Event::Pick : Event::Discard,
                                  .Player = Draw ? 0 : 3, .Tiles = ParseTilesSpec("6s")}};
            Player.UpdateAllowedCalls();
            auto Actions = MajorcaWeb::Choices(Player, 0, Draw ? Command::ReadyForDiscard
                                                              : Command::ReadyForCall);
            REQUIRE_FALSE(Actions.empty());
            CHECK(Actions.front().Label == (Draw ? "Tsumo" : "Ron"));
            CHECK(Actions.front().Kind() == "win");
        }
    }
}

TEST_CASE("MCR reveals Chonbo only after the server rules on a declaration", "[MCR][WebView]") {
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    MCRMahjongPlayer Player({}, Client);
    auto& Info = Player.GameInfo;
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    Info.PlayerStates.resize(4);
    Info.TotalRetainTiles = 0;
    auto& State = Info.PlayerStates[0];
    State.Hand.PureHand = ParseTilesSpec("123m456p234678s44z");
    Player.NextDiscardPlayer = 0;
    Player.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("6s")}};
    Player.UpdateAllowedCalls();
    using Command = MahjongFrontend::Command;
    auto Actions = MajorcaWeb::Choices(Player, 0, Command::ReadyForDiscard);
    REQUIRE_FALSE(Actions.empty());
    CHECK(Actions.front().Label == "Tsumo");
    CHECK(Actions.front().Kind() == "win");
    auto Send = [&](FTranscriptEvent E) { static_cast<MahjongPlayer&>(Player).ProcessEvent(E); };
    Send(Actions.front().Event);
    Send({.Type = Event::RevealHand, .Player = 0, .Tiles = State.Hand.PureHand});
    Send({.Type = Event::Chonbo, .Player = 0, .Data = {static_cast<int32>(ChonboReason::InvalidWin)},
          .ScoreChanges = {-30,10,10,10}});
    auto View = MajorcaWeb::WebView(Player, 0, 1, nullptr);
    CHECK(View.at("players").at(0).at("disqualified") == true);
    const auto& Notice = View.at("calls").as_array().back();
    CHECK(Notice.at("label") == "Chonbo");
    CHECK(Notice.at("tiles").as_array().size() == 14);
    Actions = MajorcaWeb::Choices(Player, 0, Command::ReadyForDiscard);
    REQUIRE_FALSE(Actions.empty());
    for (auto& A : Actions)
        CHECK(A.Kind() == "discard");
}

TEST_CASE("A Chonbo reveal lasts through the discard and ends on the offender's next draw",
          "[MCR][WebView]") {
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    MCRMahjongPlayer Player({}, Client);
    auto& Info = Player.GameInfo;
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    Info.PlayerStates.resize(4);
    auto Send = [&](FTranscriptEvent E) { static_cast<MahjongPlayer&>(Player).ProcessEvent(E); };
    auto View = [&] { return MajorcaWeb::WebView(Player, 0, 4, nullptr); };
    Info.PlayerStates[0].Hand.PureHand = ParseTilesSpec("479m14789s1479p2z");
    const auto Hand = ParseTilesSpec("123m456p234678s44z");
    const auto Mask = TileVisibility::ForOpponent(Hand.front());
    Info.PlayerStates[1].Hand.PureHand.assign(13, Mask);
    Send({.Type = Event::Pick, .Player = 1, .Tiles = {Mask}});
    Send({.Type = Event::RevealHand, .Player = 1, .Tiles = Hand});
    Send({.Type = Event::Chonbo, .Player = 1, .Data = {static_cast<int>(ChonboReason::InvalidWin)}});
    CHECK(View().at("players").at(1).at("hand").at(0) == "1m");
    Send({.Type = Event::Discard, .Player = 1, .Tiles = {Hand.front()}, .Data = {0}});
    Send({.Type = Event::Pick, .Player = 2, .Tiles = {Mask}});
    const auto Visible = View();
    REQUIRE(Visible.at("players").at(1).at("hand").as_array().size() == 13);
    CHECK(Visible.at("players").at(1).at("hand").at(0) == "2m");
    Send({.Type = Event::Pick, .Player = 1, .Tiles = {Mask}});
    const auto Hidden = View();
    for (const auto& Tile : Hidden.at("players").at(1).at("hand").as_array())
        CHECK(Tile == "?");
    CHECK(Info.PlayerStates[1].Hand.PureHand == std::vector<FTile>(14, Mask));
    CHECK(Hidden.at("calls").as_array().back().at("tiles").as_array().size() == 14);
}

TEST_CASE("A Riichi settlement keeps the two backs on a concealed kong", "[WebView]") {
    Table T;
    T.PrepareTurn();
    MahjongClientSystem Client;
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    Player.GameInfo = T.Game().GameInfo;
    Player.GameInfo.PlayerStates[1].Hand.Exposures.push_back(
        {.Type = ExposureType::ConcealedKong, .Tiles = ParseTilesSpec("2222s")});
    Player.Transcript = {
        {.Type = Event::GameEnd, .Data = {static_cast<int>(GameEndReason::WallGame), 0}}};
    const auto View = MajorcaWeb::WebView(Player, 0, 4, T.Match.Rules.WinOptions);
    const auto& Row = View.at("players").at(1).at("exposures").at(0).at("tiles");
    CHECK(Row == boost::json::array({"?", "2s", "2s", "?"}));
}

TEST_CASE("Zung Jung displays the actual supplier and the first liable discard separately",
          "[ZungJung][WebView]") {
    Table T;
    T.PrepareTurn();
    MahjongClientSystem Client;
    ZungJungMahjongPlayer Player({}, Client);
    Player.GameInfo = T.Game().GameInfo;
    Player.GameInfo.PlayerStates[0].Hand.PureHand = ParseTilesSpec("112233m445566p7s");
    Player.Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("9m")},
                         {.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("7s")},
                         {.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("7s")}};
    Player.WinSnapshot.emplace_back(Player.GameInfo, Player.Transcript.size());
    Player.Transcript.push_back({.Type = Event::Win, .Player = 0, .WinSourceIndex = 2});
    Player.Transcript.push_back({.Type = Event::GameEnd, .Data = {0}});
    const auto View = MajorcaWeb::WebView(Player, 0, 1, nullptr);
    const auto& Win = View.at("result").at("wins").at(0);
    CHECK(Win.at("from") == 3);
    CHECK(Win.at("responsible") == 1);
    CHECK(Win.at("total") == 70);
    CHECK(View.at("players").at(0).at("hand").as_array().back() == "7s");
}

TEST_CASE("Sichuan winners stay identifiable while play continues", "[WebView]") {
    Table T;
    T.PrepareTurn();
    MahjongClientSystem Client;
    SichuanMahjongPlayer Player({}, Client);
    Player.GameInfo = T.Game().GameInfo;
    auto& States = Player.GameInfo.PlayerStates;
    States[0].Discards = {ParseTilesSpec("3s6p"), {TileOrientation::Normal, TileOrientation::Normal}};
    Player.Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("6p")}};
    auto Win = [&](int P, int Source) {
        Player.WinSnapshot.emplace_back(Player.GameInfo, Player.Transcript.size());
        Player.Transcript.push_back({.Type = Event::Win, .Player = P, .WinSourceIndex = Source});
        States[P].bSkipped = true;
    };
    SECTION("Two Rons share a discard that is no longer the last in the river") {
        Win(1, 0);
        Win(2, 0);
        States[0].Discards.Tiles.push_back(ParseTilesSpec("6p").front());
        States[0].Discards.TileOrientations.push_back(TileOrientation::Normal);
        const auto View = MajorcaWeb::WebView(Player, 0, 1, nullptr);
        const auto& Players = View.at("players");
        const auto& River = Players.at(0).at("river");
        CHECK_FALSE(River.at(0).at("taken").as_bool());
        CHECK(River.at(1).at("taken").as_bool());
        CHECK_FALSE(River.at(2).at("taken").as_bool());
        for (int P : {1, 2}) {
            const auto& Row = Players.at(P);
            CHECK(Row.at("winType") == "Ron");
            CHECK(Row.at("drawn").as_bool());
            const auto& Hand = Row.at("hand").as_array();
            REQUIRE(Hand.size() == 14);
            CHECK(Hand.back() == "6p");
            for (int I = 0; I < 13; ++I)
                CHECK(Hand[I] == "?");
        }
    }
    SECTION("Tsumo marks the existing draw without revealing its face") {
        States[1].Hand.PureHand.push_back(ParseTilesSpec("4p").front());
        Player.Transcript.push_back({.Type = Event::Pick, .Player = 1, .Tiles = ParseTilesSpec("4p")});
        Win(1, 1);
        const auto View = MajorcaWeb::WebView(Player, 0, 1, nullptr);
        const auto& Winner = View.at("players").at(1);
        CHECK(Winner.at("winType") == "Tsumo");
        CHECK(Winner.at("drawn").as_bool());
        REQUIRE(Winner.at("hand").as_array().size() == 14);
        CHECK(Winner.at("hand").as_array().back() == "?");
    }
    SECTION("Robbing a kong leaves earlier discards untouched") {
        Player.Transcript.push_back({.Type = Event::CallFirstPhase, .Player = 0,
                                     .Tiles = ParseTilesSpec("4m"),
                                     .Data = {static_cast<int32>(CallType::SemiOpenKong), 0}});
        Win(1, 1);
        const auto View = MajorcaWeb::WebView(Player, 0, 1, nullptr);
        const auto& Players = View.at("players");
        CHECK_FALSE(Players.at(0).at("river").at(1).at("taken").as_bool());
        CHECK(Players.at(1).at("hand").as_array().back() == "4m");
    }
}

TEST_CASE("Web call notices track proposals, delayed calls and repeated declarations", "[WebView]") {
    Table T;
    T.PrepareTurn();
    MahjongClientSystem Client;
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    Player.GameInfo = T.Game().GameInfo;
    auto& Log = Player.FullTranscript;
    const auto Add = [&](Event Stage, int P, CallType Type) {
        Log.push_back({.Type = Stage, .Player = P, .Data = {static_cast<int32>(Type)}});
    };
    Add(Event::CallFirstPhase, 0, CallType::Riichi);
    Log.push_back({.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("5p")});
    Add(Event::Call, 0, CallType::Riichi);
    Add(Event::CallAnnouncement, 1, CallType::Chow);
    Add(Event::CallAnnouncement, 2, CallType::Pung);
    Log.back().Tiles = ParseTilesSpec("55p");
    const auto Pending = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
    const auto& Calls = Pending.at("calls").as_array();
    REQUIRE(Calls.size() == 3);
    CHECK(Calls[0].at("label") == "Riichi");
    CHECK(Calls[1].at("label") == "Chow");
    CHECK(Calls[1].at("proposed").as_bool());
    CHECK(Calls[1].at("pending").as_bool());
    CHECK(Calls[2].at("pending").as_bool());
    CHECK_FALSE(Calls[1].as_object().contains("tiles"));
    CHECK(Calls[2].at("tiles").at(0) == "5p");
    Add(Event::Call, 2, CallType::Pung);
    const auto Accepted = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
    const auto& After = Accepted.at("calls").as_array();
    REQUIRE(After.size() == 3);
    CHECK(After[1].at("proposed").as_bool());
    CHECK_FALSE(After[2].at("proposed").as_bool());
    CHECK_FALSE(After[1].as_object().contains("pending"));
    CHECK_FALSE(After[2].as_object().contains("pending"));

    // A losing claim first announced after resolution is never pending.
    {
        Add(Event::CallAnnouncement, 3, CallType::Chow);
        const auto Late = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
        const auto& Last = Late.at("calls").as_array().back();
        CHECK(Last.at("proposed").as_bool());
        CHECK_FALSE(Last.as_object().contains("pending"));
        Log.pop_back();
    }
    Log.push_back({.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("4m")});
    Add(Event::Call, 1, CallType::Chow);
    Add(Event::CallFirstPhase, 1, CallType::ConcealedKong);
    Add(Event::Call, 1, CallType::ConcealedKong);
    const auto Result = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
    const auto& Resolved = Result.at("calls").as_array();
    REQUIRE(Resolved.size() == 5);
    CHECK(Resolved[1].at("proposed").as_bool());
    CHECK_FALSE(Resolved[2].at("proposed").as_bool());
    CHECK(Resolved[3].at("label") == "Chow");
    CHECK(Resolved[4].at("label") == "Concealed kong");
    CHECK(Resolved[4].at("short") == "Kong");
}

TEST_CASE("Web view preserves the called and added tiles of an upgraded pung", "[WebView]") {
    Table T;
    T.PrepareTurn();
    MahjongClientSystem Client;
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    Player.GameInfo = T.Game().GameInfo;
    Player.Transcript = T.Game().Transcript;
    auto& Info = Player.GameInfo;
    Info.CommonData.TotalGameIndex = 7;
    auto& Sets = Info.PlayerStates[0].Hand.Exposures;
    Sets.push_back({.Type = ExposureType::SemiOpenKong, .Tiles = ParseTilesSpec("5550m"),
                    .CalledTileIndex = 0, .FromPlayer = 1});
    Sets.push_back({.Type = ExposureType::OpenKong, .Tiles = ParseTilesSpec("0555p"),
                    .CalledTileIndex = 0, .FromPlayer = 1});
    const auto View = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
    CHECK(View.at("deal") == 7);
    const auto& Exposures = View.at("players").at(0).at("exposures").as_array();
    REQUIRE(Exposures.size() == 2);
    CHECK(Exposures[0].at("added").as_bool());
    CHECK(Exposures[0].at("called") == 2);
    CHECK(Exposures[0].at("tiles").at(3) == "0m");
    CHECK_FALSE(Exposures[1].at("added").as_bool());
    CHECK(Exposures[1].at("called") == 3);
    CHECK(Exposures[1].at("tiles").at(3) == "0p");
}

TEST_CASE("The web result separates each Ron and its eligible indicators", "[WebView]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.PlayerStates[2].bRiichi = true;
    G.Transcript.insert(G.Transcript.begin(), {.Type = Event::Call, .Player = 2,
                                               .Data = {static_cast<int32>(CallType::Riichi)}});
    G.GameInfo.DoraIndicators = ParseTilesSpec("9s");
    G.GameInfo.UraDoraIndicators = ParseTilesSpec("9m");
    T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
    T.Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Call(2, CallType::Ron));
    REQUIRE(T.Call(3, CallType::Ron));

    MahjongClientSystem Client;
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    Player.GameInfo = G.GameInfo;
    Player.Transcript = G.Transcript;
    Player.WinSnapshot = G.WinSnapshot;
    Player.FullTranscript = G.FullTranscript;
    const auto View = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
    const auto& Wins = View.at("result").at("wins").as_array();
    REQUIRE(Wins.size() == 2);
    const auto& Calls = View.at("calls").as_array();
    REQUIRE(Calls.size() == 2);
    CHECK(Calls[0].at("label") == "Ron");
    CHECK(Calls[1].at("label") == "Ron");
    CHECK(Calls[0].at("player") != Calls[1].at("player"));
    for (const auto& Win : Wins) {
        const auto Id = Win.at("player").as_int64();
        CHECK(Win.at("from") == 0);
        CHECK(Win.at("dora").at(0) == "9s");
        if (Id == 2)
            CHECK(Win.at("ura").at(0) == "9m");
        else
            CHECK(Win.at("ura").as_array().empty());
        const auto& Hand = View.at("players").at(Id).at("hand").as_array();
        REQUIRE(Hand.size() == 14);
        CHECK(Hand.back() == "1m");
        CHECK(Win.at("unit") == "Han");
        int Total = 0;
        for (const auto& Yaku : Win.at("yaku").as_array())
            Total += Yaku.at("value").as_int64();
        CHECK(Total == Win.at("total"));
    }
}

TEST_CASE("Web Tsumo keeps one winning tile and uses yakuman units", "[WebView]") {
    Table T;
    auto& G = T.Game();
    const auto Dealer = G.GetStartingPlayer();
    T.Hand(Dealer).PureHand = ParseTilesSpec("123m456s234789p44z");
    G.Transcript.back().Tiles = T.Hand(Dealer).PureHand;
    REQUIRE(T.Call(Dealer, CallType::Tsumo));
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    RiichiMahjongPlayer Player(T.Match.Rules, Client);
    for (const auto& E : static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents)
        static_cast<MahjongPlayer&>(Player).ProcessEvent(E);

    const auto View = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
    const auto& Hand = View.at("players").at(Dealer).at("hand").as_array();
    REQUIRE(Hand.size() == 14);
    CHECK(Hand.back() == "4z");
    const auto& Win = View.at("result").at("wins").at(0);
    CHECK(Win.at("from") == -1);
    CHECK(View.at("calls").at(0).at("label") == "Tsumo");
    CHECK(Win.at("unit") == "Yakuman");
    CHECK(Win.at("total") == 1);
    CHECK(Win.at("yaku").at(0).at("value") == 1);
    CHECK(Win.at("ura").as_array().empty());
    CHECK(View.at("ura").as_array().empty());
}
} // namespace
