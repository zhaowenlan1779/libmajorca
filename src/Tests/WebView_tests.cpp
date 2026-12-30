#include <boost/json.hpp>
#include "FrontendWeb/WebView.h"
#include "Tests/CoreTestTable.h"

namespace {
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
    const auto View = MajorcaWeb::WebView(Player, 0, 1, T.Match.Rules.WinOptions);
    const auto& Wins = View.at("result").at("wins").as_array();
    REQUIRE(Wins.size() == 2);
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
    CHECK(Win.at("unit") == "Yakuman");
    CHECK(Win.at("total") == 1);
    CHECK(Win.at("yaku").at(0).at("value") == 1);
    CHECK(Win.at("ura").as_array().empty());
    CHECK(View.at("ura").as_array().empty());
}
} // namespace
