#include <thread>
#include <boost/json.hpp>
#include <catch2/catch_test_macros.hpp>
#include "AI/RiichiAI.h"
#include "FrontendWeb/Choices.h"
#include "FrontendWeb/Lobby.h"
#include "FrontendWeb/RuleForm.h"
#include "FrontendWeb/Table.h"
#include "Network/Protocol.h"
#include "Network/RemoteClient.h"

namespace {
using namespace MajorcaWeb;
using MajorcaNet::Connection;
using MajorcaNet::Decode;
using MajorcaNet::RemoteClient;
using namespace std::chrono_literals;
namespace json = boost::json;

TEST_CASE("Web automation distinguishes open kongs from own-turn kongs") {
    const auto Kind = [](CallType Type) {
        return Choice{{.Type = TranscriptEventType::Call, .Data = {static_cast<int32>(Type)}},
                      "Call"}.Kind();
    };
    for (const auto Type : {CallType::Chow, CallType::Pung, CallType::OpenKong})
        CHECK(Kind(Type) == "exposure");
    for (const auto Type : {CallType::Ron, CallType::Tsumo})
        CHECK(Kind(Type) == "win");
    for (const auto Type : {CallType::ConcealedKong, CallType::SemiOpenKong, CallType::Riichi,
                            CallType::DeclareNoGame})
        CHECK(Kind(Type) == "manual");
    const Choice Pass{{.Type = TranscriptEventType::Pass}, "Pass"};
    CHECK(Pass.Kind() == "pass");
}

constexpr auto Join = R"({"type":"join","version":1,"token":""})";

std::string Act(const json::value& State, int Index) {
    return json::serialize(
        json::object{{"type", "act"}, {"turn", State.at("turn")}, {"index", Index}});
}

TEST_CASE("Each web player receives only their own hand and acts once per prompt") {
    std::array<json::value, 7> Latest;
    std::array<json::value, 7> Tokens;
    auto Options = StandardRiichiOptions();
    Options.CommonOptions.Seed = 113;
    Table Match(
        [&](Peer Id, std::string Text) {
            auto Msg = json::parse(Text);
            if (Msg.at("type") == "welcome")
                Tokens[Id] = Msg.at("token");
            Latest[Id] = std::move(Msg);
        },
        4, Options, 0ms);
    Match.Message(1, "not JSON");
    CHECK(Latest[1].at("type") == "error");
    Match.Message(1, R"({"type":"join","version":99,"token":""})");
    CHECK(Latest[1].at("type") == "error");
    for (Peer Id = 1; Id <= 4; ++Id) {
        Match.Message(Id, Join);
        if (Id < 4)
            REQUIRE(Latest[Id].at("type") == "lobby");
    }
    Match.Message(5, Join);
    CHECK(Latest[5].at("type") == "error");
    Peer Dealer = 0;
    for (Peer Id = 1; Id <= 4; ++Id) {
        const auto& State = Latest[Id];
        REQUIRE(State.at("type") == "state");
        const auto& Players = State.at("view").at("players").as_array();
        REQUIRE(Players.size() == 4);
        for (std::size_t P = 0; P < 4; ++P) {
            const auto& Hand = Players[P].at("hand").as_array();
            REQUIRE(Hand.size() >= 13);
            for (const auto& Tile : Hand)
                REQUIRE((Tile == "?") == (P + 1 != Id));
        }
        for (const auto& V : State.at("events").as_array()) {
            const auto E = Decode(V);
            if (E.Type == TranscriptEventType::Pick)
                for (const auto& Tile : E.Tiles)
                    REQUIRE((Tile.Rank == 0) == (E.Player + 1 != static_cast<int>(Id)));
        }
        if (!State.at("actions").as_array().empty()) {
            CHECK(State.at("actions").as_array().back().at("kind") == "discard");
            REQUIRE(Dealer == 0);
            Dealer = Id;
        }
    }
    REQUIRE(Dealer != 0);
    const auto State = Latest[Dealer];
    const auto Discard = Act(State, static_cast<int>(State.at("actions").as_array().size()) - 1);
    Match.Message(Dealer, Act(State, -1));
    CHECK(Latest[Dealer].at("type") == "error");
    const Peer Other = Dealer % 4 + 1;
    Match.Message(Other, Discard);
    CHECK(Latest[Other].at("type") == "error");
    Match.Disconnected(Dealer);
    Match.Message(5, R"({"type":"join","version":1,"token":"bad"})");
    CHECK(Latest[5].at("type") == "error");
    Match.Message(5, json::serialize(json::object{
                         {"type", "join"}, {"version", 1}, {"token", Tokens[Dealer]}}));
    REQUIRE(Latest[5].at("view") == State.at("view"));
    REQUIRE(Latest[5].at("actions") == State.at("actions"));
    Match.Message(Dealer, Discard);
    CHECK(Latest[Dealer].at("type") == "error");
    Match.Message(5, Discard);
    CHECK(Latest[5].at("type") == "state");
    CHECK(Latest[5].at("turn") != State.at("turn"));
    Match.Message(5, Discard);
    CHECK(Latest[5].at("type") == "error");
    CHECK(Latest[5].at("code") == "stale");
}

TEST_CASE("Native and web clients play through a hand over real WebSockets") {
    auto Rules = StandardRiichiOptions();
    Rules.CommonOptions.Seed = 17;
    Rules.CommonOptions.bAutoDetermineTenPai = false;
    Rules.CommonOptions.bIsOyaRepeatOptional = true;
    Listener* Socket = nullptr;
    Table Match([&](Peer Id, std::string Text) { Socket->Send(Id, std::move(Text)); }, 2, Rules,
                0ms);
    Listener Server("127.0.0.1", 0, {}, Match);
    Socket = &Server;
    const auto Port = Server.Port();
    std::jthread Thread([&](std::stop_token Stop) {
        std::stop_callback OnExit(Stop, [&] { Server.Stop(); });
        Server.Run();
    });
    MahjongClientSystem System;
    RemoteClient Native(System, "127.0.0.1", Port);
    const auto Options = Native.Join();
    REQUIRE_FALSE(Options.CommonOptions.bAutoDetermineTenPai);
    REQUIRE(Options.CommonOptions.bIsOyaRepeatOptional);
    auto& Player = static_cast<CommonMahjongPlayer&>(*System.Player);
    System.Frontend = std::make_unique<RiichiAI::Frontend>(Player, System.SelfPlayerIdx, Options);
    auto& Bot = static_cast<RiichiAI::Frontend&>(*System.Frontend);

    Connection Browser("127.0.0.1", Port);
    Browser.Send(Join);
    int Discards = 0;
    bool SawResult = false;
    const auto Timeout = std::chrono::steady_clock::now() + 45s;
    while (Player.GameInfo.CommonData.TotalGameIndex == 1 && !Player.HasMatchEnded()) {
        REQUIRE(std::chrono::steady_clock::now() < Timeout);
        Native.Poll();
        if (auto Input = Bot.TakeAction())
            Native.SendInput(*Input);
        if (auto Frame = Browser.Poll()) {
            const auto Msg = json::parse(*Frame);
            REQUIRE(Msg.at("type") != "error");
            if (Msg.at("type") == "state") {
                const auto& Actions = Msg.at("actions").as_array();
                SawResult |= !Msg.at("view").at("result").is_null();
                if (!Actions.empty()) {
                    // Take the last offered discard, pass calls and acknowledge settlement.
                    if (Actions.back().at("kind") == "discard")
                        ++Discards;
                    Browser.Send(Act(Msg, static_cast<int>(Actions.size()) - 1));
                }
            }
        }
        std::this_thread::sleep_for(1ms);
    }
    CHECK(Discards > 0);
    CHECK(SawResult);
    CHECK(Player.GameInfo.CommonData.TotalGameIndex == 2);
}

TEST_CASE("Web settings round-trip preset rules and reject invalid overrides") {
    const auto House = StandardRiichiOptions();
    const auto Menu = RuleMenu(House, 2);
    REQUIRE(Menu.at("presets").as_array().size() == 4);
    for (const auto& Item : Menu.at("presets").as_array()) {
        const auto Id = Item.at("id").as_string();
        const auto R = ConfigureRules(House, Id, Item.at("values").as_object());
        CHECK(R.WinOptions.Nagashi.Enabled == (Id != "wrc"));
        CHECK(R.PatternOptions.HumanWinHan == (Id == "wrc" ? 5 : -1));
        CHECK(R.WinOptions.bStandaloneHumanWin == (Id == "wrc"));
        CHECK(R.WinOptions.TotalNumAkas == (Id == "wrc" ? 0 : 3));
        CHECK(R.CommonOptions.StartScore.front() == (Id == "wrc" ? 30000 : 25000));
        using Policy = CommonMahjongOptions::TiePolicy;
        CHECK(R.CommonOptions.Ties == (Id == "wrc" ? Policy::SplitTies : Policy::PreferFirstPlayer));
        using Ron = CommonMahjongOptions::MultiRonOption;
        CHECK(R.CommonOptions.TripleRon == (Id == "soul" ? Ron::AllowAll :
            Id == "wrc" ? Ron::AllowOne : Ron::NoGame));
    }
    const auto R = ConfigureRules(House, "tenhou", {{"renhou", 3}, {"ties", 1},
                                                     {"nuki", {"4z", "1s"}}, {"halfHan", 1},
                                                     {"rinshan", true}, {"base", 3000}});
    CHECK(R.Flower.NukiTiles == ParseTilesSpec("4z1s"));
    CHECK(R.CommonOptions.Ties == CommonMahjongOptions::TiePolicy::PreferLastPlayer);
    CHECK(R.PatternOptions.HumanWinHan == 3);
    CHECK(R.WinOptions.bStandaloneHumanWin);
    CHECK(R.WinOptions.HalfHanPerFlower == 1);
    CHECK(R.PatternOptions.FlowerCountsAsKongTsumo);
    CHECK(R.WinOptions.Nagashi.BaseScore == 3000);
    for (const auto& Bad : {R"({"ties":3})", R"({"nuki":["8z"]})", R"({"nuki":["1s","1s"]})",
                            R"({"halfHan":1.5})", R"({"base":-10})", R"({"triple":3})",
                            R"({"unexpected":true})", R"({"nine":1})"})
        CHECK_THROWS_AS(ConfigureRules(House, "house", json::parse(Bad).as_object()),
                        std::invalid_argument);
}

TEST_CASE("Web tables isolate rules and resume only with the correct room and token") {
    std::array<json::value, 6> Latest;
    std::array<json::value, 6> Welcome;
    Lobby Rooms([&](Peer Id, std::string Text) {
        auto Msg = json::parse(Text);
        if (Msg.at("type") == "welcome")
            Welcome[Id] = Msg;
        Latest[Id] = std::move(Msg);
    }, 1, StandardRiichiOptions(), 0ms);
    Rooms.Message(1, R"({"type":"menu"})");
    CHECK(Latest[1].at("type") == "menu");
    Rooms.Message(1, R"({"type":"create","version":1,"preset":"soul","humans":2,"rules":{"start":42000}})");
    REQUIRE(Latest[1].at("type") == "lobby");
    Rooms.Message(2, R"({"type":"create","version":1,"preset":"wrc","humans":1,"rules":{}})");
    REQUIRE(Latest[2].at("view").at("players").at(0).at("score") == 30000);
    CHECK(Welcome[1].at("room") != Welcome[2].at("room"));
    json::object JoinRoom{{"type","join"},{"version",1},{"room",Welcome[1].at("room")},{"token",""}};
    Rooms.Message(3, json::serialize(JoinRoom));
    REQUIRE(Latest[1].at("type") == "state");
    CHECK(Latest[3].at("view").at("players").at(0).at("score") == 42000);
    Rooms.Disconnected(1);
    JoinRoom["token"] = Welcome[2].at("token");
    Rooms.Message(4, json::serialize(JoinRoom));
    CHECK(Latest[4].at("code") == "token");
    JoinRoom["token"] = Welcome[1].at("token");
    Rooms.Message(4, json::serialize(JoinRoom));
    CHECK(Latest[4].at("view") == Latest[1].at("view"));
    Rooms.Message(5, Join);
    CHECK(Latest[5].at("view").at("players").at(0).at("score") == 25000);
}
} // namespace
