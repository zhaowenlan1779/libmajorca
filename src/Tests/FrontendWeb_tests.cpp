#include <set>
#include <thread>
#include <boost/json.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "AI/MCRAI.h"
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
    Choice Flower{{.Type = TranscriptEventType::Call, .Tiles = ParseTilesSpec("1f"),
                   .Data = {static_cast<int32>(CallType::Flower)}}, "Flower"};
    CHECK(Flower.Kind() == "flower");
    Flower.Event.Tiles = ParseTilesSpec("4z");
    CHECK(Flower.Kind() == "manual");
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
    CHECK(Server.LocalUrl() == "http://127.0.0.1:" + std::to_string(Port) + "/");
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
                if (!SawResult && !Msg.at("view").at("result").is_null()) {
                    SawResult = true;
                    const auto& Entry = Msg.at("deals").at(0);
                    CHECK(Entry.at("honba") == Msg.at("view").at("honba"));
                    for (int Id = 0; Id < 4; ++Id)
                        CHECK(Entry.at("scores").at(Id) == Msg.at("view").at("players").at(Id).at("score"));
                } else {
                    CHECK_FALSE(Msg.as_object().contains("deals"));
                }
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
    REQUIRE(Menu.at("presets").as_array().size() == 12);
    for (const auto& Item : Menu.at("presets").as_array()) {
        const auto Id = Item.at("id").as_string();
        if (Id == "gauntlet") {
            const auto R = ConfigureGauntlet(House, Item.at("values").as_object());
            CHECK(R.PerHundredRiichi == 1);
            CHECK(R.PerMCR == 1);
            CHECK(R.PerZungJung == 1);
            CHECK(R.PerSichuan == 10);
            CHECK(R.ZungJung.bAllowChickenHand);
            CHECK(R.Sichuan.bExchangeThree);
            CHECK(R.MCR.Patterns.MixedKongPoints == 5);
            CHECK(R.MCR.ChonboChanges == MCRMahjongOptions::MIL2025().ChonboChanges);
            CHECK(GauntletOptions{}.MCR.Patterns.MixedKongPoints == 5);
            const auto Alt = ConfigureGauntlet(House, {{"zungPreset", 1}, {"sichuanPreset", 1}});
            CHECK_FALSE(Alt.ZungJung.bAllowChickenHand);
            CHECK_FALSE(Alt.Sichuan.bExchangeThree);
            CHECK(Alt.Sichuan.bDeclareSuit);
            CHECK(Alt.MCR.Patterns.MixedKongPoints == 5);
            CHECK(ConfigureGauntlet(House, {{"mcrPreset", 2}}).MCR.Patterns.MixedKongPoints == 6);
            CHECK_THROWS_AS(ConfigureGauntlet(House, {{"mcrPreset", 3}}), std::invalid_argument);
            CHECK_THROWS_AS(ConfigureGauntlet(House, {{"zungPreset", 2}}), std::invalid_argument);
            CHECK_THROWS_AS(ConfigureGauntlet(House, {{"sichuanPreset", 2}}), std::invalid_argument);
            CHECK_THROWS_AS(ConfigureGauntlet(House, {{"riichiRate", 0}}), std::invalid_argument);
            CHECK_THROWS_AS(ConfigureGauntlet(House, {{"length", 4}}), std::invalid_argument);
            continue;
        }
        CHECK(Item.at("values").at("revealAllHands") == (Id == "sichuan2v2"));
        if (Id == "twohand") {
            auto R = ConfigureMCR(Item.at("values").as_object(), Id);
            CHECK(R.Seats == 3);
            CHECK(R.BasePayment == 24);
            CHECK(R.MinimumPoints == 12);
            CHECK(R.Patterns.ChickenPoints == 12);
            CHECK(R.Patterns.SevenPairsPoints == 10);
            const auto MIL = MCRPatternOptions::MIL2025();
            CHECK(R.Patterns.MixedKongPoints == MIL.MixedKongPoints);
            CHECK(R.Patterns.TwoConcealedKongPoints == MIL.TwoConcealedKongPoints);
            CHECK(R.Patterns.ExcludeFullyConcealedHand == MIL.ExcludeFullyConcealedHand);
            CHECK(R.Patterns.SevenPairsExtensions == MIL.SevenPairsExtensions);
            CHECK(ConfigureMCR({{"seats", 2}, {"mixedKongs", 6}}, Id).Patterns.MixedKongPoints == 6);
            CHECK(ConfigureMCR({{"seats", 2}}, Id).Common().NumGamesPerSet == 2);
            CHECK_THROWS_AS(ConfigureMCR({{"seats", 4}}, Id), std::invalid_argument);
            continue;
        }
        if (Id == "mcr" || Id == "mcr98" || Id == "mil") {
            CHECK(Item.at("group") == "MCR");
            auto R = ConfigureMCR(Item.at("values").as_object(), Id);
            CHECK(ConfigureMCR({{"revealAllHands", true}}, Id).Common().bRevealAllHandsAtGameEnd);
            CHECK_FALSE(R.bDeclarePatterns);
            CHECK(ConfigureMCR({{"declarePatterns", true}}, Id).bDeclarePatterns);
            CHECK(R.MinimumPoints == 8);
            CHECK(R.ChonboChanges[0] == (Id == "mil" ? -40 : -30));
            CHECK(R.BasePayment == 8);
            CHECK(R.bDisclosePreemptableCallsImmediately);
            CHECK(R.Patterns.MixedKongPoints == (Id == "mcr" ? 6 : Id == "mil" ? 5 : 0));
            auto Custom = ConfigureMCR({{"minimum", 4}, {"base", 15}, {"penalty", 2}}, Id);
            CHECK(Custom.MinimumPoints == 4);
            CHECK(Custom.BasePayment == 15);
            CHECK(Custom.ChonboChanges == std::vector<int32>{-30, 10, 10, 10});
            CHECK_THROWS_AS(ConfigureMCR({{"base", -1}}, Id), std::invalid_argument);
            continue;
        }
        if (Id == "zungjung") {
            CHECK(Item.at("group") == "Zung Jung");
            const auto R = ConfigureZungJung(Item.at("values").as_object());
            CHECK(ConfigureZungJung({{"revealAllHands", true}}).Common().bRevealAllHandsAtGameEnd);
            CHECK(R.Cycles == 4);
            CHECK(R.bSameTurnImmunity);
            CHECK(R.bAllowChickenHand);
            CHECK(R.PaymentThreshold == 25);
            const auto Custom = ConfigureZungJung({{"threshold", 0}, {"immunity", false},
                                                   {"chicken", false}, {"immediate", true}});
            CHECK_FALSE(Custom.bSameTurnImmunity);
            CHECK_FALSE(Custom.bAllowChickenHand);
            CHECK(Custom.PaymentThreshold == 0);
            CHECK(Custom.Common().bDisclosePreemptableCallsImmediately);
            CHECK_THROWS_AS(ConfigureZungJung({{"threshold", -1}}), std::invalid_argument);
            CHECK_THROWS_AS(ConfigureZungJung({{"length", 0}}), std::invalid_argument);
            CHECK_THROWS_AS(ConfigureZungJung({{"riichi", true}}), std::invalid_argument);
            continue;
        }
        if (Id == "sichuan" || Id == "sichuan2v2") {
            CHECK(Item.at("group") == "Sichuan");
            CHECK(Item.at("name") == (Id == "sichuan" ? "Blood Battle" : "Competitive 2v2"));
            const auto& Values = Item.at("values");
            for (auto Key : {"immediate", "preempted", "proposed"})
                CHECK(Values.at(Key) == false);
            const auto Calls = ConfigureSichuan({{"preempted", true}, {"proposed", true}}, Id).Common();
            CHECK(Calls.ShouldDiscloseAfterResolution());
            CHECK(Calls.bDiscloseProposedTiles);
            CHECK(ConfigureSichuan({{"immediate", true}}, Id).Common().bDisclosePreemptableCallsImmediately);
            CHECK_THROWS_AS(ConfigureSichuan({{"proposed", 1}}, Id), std::invalid_argument);
        }
        if (Id == "sichuan2v2") {
            const auto R = ConfigureSichuan(Item.at("values").as_object(), Id);
            CHECK(R.bTeams);
            CHECK(R.Common().bRevealAllHandsAtGameEnd);
            CHECK_FALSE(ConfigureSichuan({{"revealAllHands", false}}, Id)
                            .Common()
                            .bRevealAllHandsAtGameEnd);
            CHECK(R.Common().bDeferWinScoreDisclosure);
            CHECK_FALSE(ConfigureSichuan({{"deferWinScores", false}}, Id).Common().bDeferWinScoreDisclosure);
            CHECK_FALSE(R.bExchangeThree);
            CHECK_FALSE(R.bDeclareSuit);
            CHECK(R.HuriTen == SichuanMahjongOptions::RecentRound::Disabled);
            CHECK(R.Common().SeatChange == CommonMahjongOptions::GameSeatChange::Rotation);
            CHECK(R.KongDealIn == SichuanMahjongOptions::DealIn::Refund);
            CHECK_FALSE(R.bWholeKongChain);
            CHECK(R.bRefundNoTenKongs);
            CHECK(ConfigureSichuan({{"length", 4}}, Id).bTeams);
            CHECK_THROWS_AS(ConfigureSichuan({{"dealIn", 0}}, Id), std::invalid_argument);
            continue;
        }
        if (Id == "sichuan") {
            const auto R = ConfigureSichuan(Item.at("values").as_object());
            CHECK(R.Deals == 8);
            using SeatChange = CommonMahjongOptions::GameSeatChange;
            CHECK(R.Common().SeatChange == SeatChange::FirstWinnerOrDiscarderOnMultiRon);
            CHECK(ConfigureSichuan({{"seatChange", 0}}).Common().SeatChange == SeatChange::Rotation);
            CHECK(ConfigureSichuan({{"seatChange", 1}}).Common().SeatChange ==
                  SeatChange::FirstWinnerGoesFirst);
            CHECK(R.bExchangeThree);
            CHECK(R.bDeclareSuit);
            CHECK_FALSE(R.bRequireExcludedSuitFirst);
            CHECK(ConfigureSichuan({{"missingFirst", true}}).bRequireExcludedSuitFirst);
            CHECK_FALSE(R.bDeferWinScoreDisclosure);
            CHECK(ConfigureSichuan({{"deferWinScores", true}}).Common().bDeferWinScoreDisclosure);
            CHECK_FALSE(R.MinimumHan);
            CHECK_THROWS_AS(ConfigureSichuan({{"cap", 100}}), std::invalid_argument);
            continue;
        }
        CHECK(Item.at("group") == "Riichi");
        const auto R = ConfigureRules(House, Id, Item.at("values").as_object());
        CHECK(ConfigureRules(House, Id, {{"revealAllHands", true}})
                  .CommonOptions.bRevealAllHandsAtGameEnd);
        CHECK_FALSE(R.CommonOptions.bDeferWinScoreDisclosure);
        CHECK(ConfigureRules(House, Id, {{"deferWinScores", true}}).CommonOptions.bDeferWinScoreDisclosure);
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

TEST_CASE("Sichuan web tables play through private choices to the final standings", "[Sichuan]") {
    json::value State;
    int Errors = 0;
    const bool Defer = GENERATE(false, true);
    std::array<int, 4> Visible{};
    int Wins = 0;
    Table Game([&](Peer, std::string Text) {
        auto Msg = json::parse(Text);
        if (Msg.at("type") == "error")
            ++Errors;
        if (Msg.at("type") != "state")
            return;
        State = std::move(Msg);
        const auto& View = State.at("view");
        for (const auto& Item : State.at("events").as_array()) {
            const auto E = Decode(Item);
            if (E.Type == TranscriptEventType::Win) {
                CHECK(E.ScoreChanges.empty() == Defer);
                ++Wins;
            }
            if (E.Type == TranscriptEventType::RevealWinSnapshot) {
                CHECK_FALSE(View.at("result").is_null());
                CHECK(E.ScoreChanges.empty() != Defer);
            }
            for (std::size_t P = 0; P < E.ScoreChanges.size(); ++P)
                Visible.at(P) += E.ScoreChanges[P];
        }
        for (std::size_t P = 0; P < Visible.size(); ++P) {
            CHECK(View.at("players").at(P).at("score") == Visible[P]);
            if (!View.at("result").is_null() && !View.at("finished").as_bool())
                CHECK(View.at("result").at("changes").at(P) == Visible[P]);
        }
    }, 1, SichuanMahjongOptions{.Deals = 1, .Seed = 19, .bDeferWinScoreDisclosure = Defer}, 0ms);
    Game.Message(1, Join);
    REQUIRE(State.at("view").at("sichuan") == true);
    REQUIRE(State.at("actions").as_array().size() == 1);
    const auto& Exchange = State.at("actions").at(0);
    CHECK(Exchange.at("kind") == "exchange");
    CHECK(Exchange.at("count") == 3);
    CHECK(Exchange.at("sameSuit") == true);
    const auto& Hand = State.at("view").at("players").at(0).at("hand").as_array();
    std::map<char, json::array> Suits;
    for (std::size_t I = 0; I < Hand.size(); ++I)
        Suits[Hand[I].as_string()[1]].emplace_back(I);
    const auto Largest = std::max_element(Suits.begin(), Suits.end(), [](const auto& A, const auto& B) {
        return A.second.size() < B.second.size();
    });
    const auto& Same = Largest->second;
    REQUIRE(Same.size() >= 3);
    auto Submit = [&](json::array Indices) {
        auto Msg = json::parse(Act(State, 0));
        Msg.as_object()["indices"] = std::move(Indices);
        Game.Message(1, json::serialize(Msg));
    };
    Game.Message(1, Act(State, 0));
    Submit({0, 1});
    Submit({0, 0, 1});
    Submit({0, 1, 99});
    REQUIRE(Errors == 4);
    REQUIRE(Suits.size() >= 2);
    Submit({Suits.begin()->second[0], std::next(Suits.begin())->second[0], Same[1]});
    REQUIRE(Errors == 5);
    Submit({Same[0], Same[1], Same[2]});
    for (int I = 0; I < 3; ++I)
        Game.Tick();
    REQUIRE(State.at("actions").as_array().size() == 3);
    for (const auto& A : State.at("actions").as_array()) {
        REQUIRE(A.at("kind") == "suit");
        const std::array Names{"Characters", "Bamboos", "Dots"};
        CHECK(A.at("label") == Names.at(A.at("suit").as_int64()));
    }
    for (const auto& E : State.at("events").as_array()) {
        auto Event = Decode(E);
        for (auto T : Event.Tiles)
            CHECK((T.Rank != 0) == (Event.Player == 0));
    }
    Game.Message(1, Act(State, 0));
    bool SawResult = false;
    for (int I = 0; I < 350; ++I) {
        const auto& View = State.at("view");
        if (View.at("finished") == true)
            break;
        if (!View.at("result").is_null()) {
            if (!SawResult) {
                const auto& Entry = State.at("deals").at(0);
                CHECK(Entry.at("wins").as_array().size() == View.at("result").at("wins").as_array().size());
                for (const auto& Win : Entry.at("wins").as_array()) {
                    CHECK(Win.at("sichuan") == true);
                    CHECK_FALSE(Win.at("hand").as_array().empty());
                }
            }
            SawResult = true;
            int Total = 0;
            for (auto& Change : View.at("result").at("changes").as_array())
                Total += Change.as_int64();
            CHECK(Total == 0);
            for (auto& Win : View.at("result").at("wins").as_array()) {
                CHECK(Win.at("sichuan") == true);
                CHECK(Win.at("dora").as_array().empty());
                CHECK(Win.at("points").as_int64() > 0);
                if (Win.at("from") == -1)
                    CHECK(Win.at("each").to_number<int>() == Win.at("points").as_int64());
                else
                    CHECK_FALSE(Win.as_object().contains("each"));
            }
        }
        if (!State.at("actions").as_array().empty())
            Game.Message(1, Act(State, 0));
        else
            Game.Tick();
    }
    CHECK(Errors == 5);
    CHECK(Wins > 0);
    CHECK(SawResult);
    CHECK(State.at("view").at("finished") == true);
    const auto& Lines = State.at("view").at("result").at("lines").as_array();
    REQUIRE(Lines.size() == 4);
    for (const auto& Line : Lines)
        CHECK(Line.as_string().find(": ") != std::string_view::npos);
}

TEST_CASE("Zung Jung web table plays one complete cycle with bots", "[ZungJung]") {
    json::value State;
    auto Options = ConfigureZungJung({{"length", 1}, {"chicken", false}});
    Options.Seed = 19;
    Table Game([&](Peer, std::string Text) {
        auto Msg = json::parse(Text);
        REQUIRE(Msg.at("type") != "error");
        if (Msg.at("type") == "state")
            State = std::move(Msg);
    }, 1, Options, 0ms);
    Game.Message(1, Join);
    int Wins = 0;
    int Deals = 0;
    for (int Step = 0; Step < 1500; ++Step) {
        const auto& View = State.at("view");
        if (View.at("finished") == true)
            break;
        const auto& Result = View.at("result");
        if (!Result.is_null() && View.at("deal").as_int64() > Deals) {
            ++Deals;
            CHECK(View.at("zungjung") == true);
            CHECK(View.at("sichuan") == false);
            CHECK(State.at("deals").at(0).at("deal") == Deals);
            CHECK(State.at("deals").at(0).at("lines") == Result.at("lines"));
            const auto& Changes = Result.at("changes");
            int Sum = 0;
            for (const auto& Change : Changes.as_array())
                Sum += Change.as_int64();
            CHECK(Sum == 0);
            for (const auto& Win : Result.at("wins").as_array()) {
                ++Wins;
                CHECK(Win.at("unit") == "Points");
                CHECK(Win.at("total").as_int64() >= 5);
                CHECK(Changes.at(Win.at("player").as_int64()).as_int64() == 3 * Win.at("total").as_int64());
            }
        }
        if (!State.at("actions").as_array().empty())
            Game.Message(1, Act(State, 0));
        else
            Game.Tick();
    }
    CHECK(Wins > 0);
    CHECK(Deals == 4);
    REQUIRE(State.at("view").at("finished") == true);
    CHECK(State.at("view").at("result").at("lines").as_array().size() == 4);
}

TEST_CASE("An MCR web player can correct a rejected declaration on the same turn", "[MCR][Declare]") {
    struct Prompt final : MahjongFrontend {
        Command Pending{};
        void ProcessEvent(const FTranscriptEvent&) override {}
        void ProcessCommand(Command Next) override { Pending = Next; }
    };
    enum class Reply { Correct, AcceptPenalty, ZeroPoints };
    const auto Response = GENERATE(Reply::Correct, Reply::AcceptPenalty, Reply::ZeroPoints);
    MCRMahjongOptions Options{.Seed = 19, .bDeclarePatterns = true};
    if (Response == Reply::ZeroPoints)
        Options.MinimumPoints = 0;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Player = std::make_unique<MCRMahjongPlayer>(Options, Client);
    Client.Frontend = std::make_unique<Prompt>();
    const auto& View = static_cast<const MCRMahjongPlayer&>(*Client.Player);
    json::value State, Error;
    Table Game(
        [&](Peer, std::string Text) {
            auto Msg = json::parse(Text);
            if (Msg.at("type") == "error")
                Error = std::move(Msg);
            else if (Msg.at("type") == "state") {
                for (const auto& Event : Msg.at("events").as_array())
                    Client.Player->ProcessEvent(Decode(Event));
                State = std::move(Msg);
            }
        },
        1, Options, 0ms);
    Game.Message(1, Join);
    // Play the human seat using only events delivered to its web connection.
    for (int Step = 0; Step < 4000 && State.at("view").at("finished") != true; ++Step) {
        REQUIRE(Error.is_null());
        const auto& Actions = State.at("actions").as_array();
        if (Actions.empty()) {
            Game.Tick();
            continue;
        }
        const auto Ready = static_cast<Prompt&>(*Client.Frontend).Pending;
        const auto Input = MCRAI::Choose(View, 0, Ready, Options);
        REQUIRE(Input);
        if (Ready != MahjongFrontend::Command::ReadyForPatterns) {
            const auto Offered = Choices(View, 0, Ready);
            const auto It = std::ranges::find(Offered, *Input, &Choice::Event);
            REQUIRE(It != Offered.end());
            Game.Message(1, Act(State, static_cast<int>(It - Offered.begin())));
            continue;
        }
        REQUIRE(Actions.size() == 1);
        CHECK(Actions[0].at("kind") == "patterns");
        CHECK(Actions[0].at("allowChonbo") == (Options.MinimumPoints > 0));
        CHECK(Actions[0].at("minimum") == Options.MinimumPoints);
        const auto& Menu = Actions[0].at("patterns").as_array();
        REQUIRE(Menu.size() == 82);
        CHECK(Menu.front().at("points") == 1);
        CHECK(Menu.back().at("points") == 88);
        CHECK(Menu.back().at("maxCount") == 1);
        for (const auto& Fan : Menu) {
            if (Fan.at("id") == ToPatternID(MCRPatterns::PureDoubleChow))
                CHECK(Fan.at("maxCount") == 2);
            if (Fan.at("id") == ToPatternID(MCRPatterns::FlowerTiles))
                CHECK(Fan.at("maxCount") == 1);
        }
        // Omitting the patterns field must never count as accepting a penalty.
        Game.Message(1, Act(State, 0));
        REQUIRE(Error.at("code") == "patterns");
        Error = nullptr;
        auto Submit = json::parse(Act(State, 0));
        const auto Id = Menu.back().at("id");
        Submit.as_object()["patterns"] = json::array{Id, Id};
        Game.Message(1, json::serialize(Submit));
        REQUIRE(Error.at("code") == "patterns");
        REQUIRE_FALSE(Error.at("rejected").as_array().empty());
        CHECK(Error.at("rejected").as_array().back() == 1);
        Error = nullptr;
        Submit.at("patterns") = Response == Reply::Correct ? json::value_from(Input->Data)
                                                            : json::value(json::array{});
        Game.Message(1, json::serialize(Submit));
        REQUIRE(Error.is_null());
        if (Response == Reply::AcceptPenalty) {
            CHECK(State.at("view").at("players").at(0).at("disqualified") == true);
        } else {
            const auto& Win = State.at("view").at("result").at("wins").at(0);
            CHECK(Win.at("player") == 0);
            if (Response == Reply::ZeroPoints)
                CHECK(Win.at("total") == 0);
        }
        return;
    }
    FAIL("Expected a declaration from the web player");
}

TEST_CASE("Two-hand tables play full rounds with a private selection", "[MCR][TwoHand]") {
    struct Prompt final : MahjongFrontend {
        Command Pending{};
        void ProcessEvent(const FTranscriptEvent&) override {}
        void ProcessCommand(Command Next) override { Pending = Next; }
    };
    const int Seats = GENERATE(2, 3);
    auto Options = MCRMahjongOptions::TwoHand(Seats);
    Options.Cycles = 1;
    Options.Seed = 19;
    Options.bDeclarePatterns = GENERATE(false, true);
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Player = std::make_unique<MCRMahjongPlayer>(Options, Client);
    Client.Frontend = std::make_unique<Prompt>();
    const auto& View = static_cast<const MCRMahjongPlayer&>(*Client.Player);
    json::value State, Preview;
    int Wins = 0, Deals = 0;
    std::string Token;
    Table Game([&](Peer, std::string Text) {
        auto Msg = json::parse(Text);
        INFO(Text.substr(0, 150));
        REQUIRE(Msg.at("type") != "error");
        if (Msg.at("type") == "welcome")
            Token = Msg.at("token").as_string().c_str();
        if (Msg.at("type") == "handCheck")
            Preview = Msg;
        if (Msg.at("type") == "state") {
            for (const auto& Event : Msg.at("events").as_array())
                Client.Player->ProcessEvent(Decode(Event));
            State = std::move(Msg);
        }
    }, 1, Options, 0ms);
    Game.Message(1, Join);
    bool Reconnected = false;
    for (int Step = 0; Step < 2000; ++Step) {
        CAPTURE(Seats, Step, Options.bDeclarePatterns);
        const auto& Board = State.at("view");
        REQUIRE(Board.at("players").as_array().size() == static_cast<std::size_t>(Seats));
        if (Board.at("finished") == true)
            break;
        const auto& Completed = Board.at("twoHand").as_array();
        if (!Board.at("result").is_null() && Board.at("deal").as_int64() > Deals) {
            ++Deals;
            std::vector<int> Scores(Seats);
            for (const auto& Award : Completed) {
                ++Wins;
                const int N = Award.at("number").as_int64();
                REQUIRE(N >= 1);
                const int Points = N * (24 + Award.at("points").as_int64());
                CHECK(Award.at("award") == Points);
                Scores[Award.at("player").as_int64()] += Points;
            }
            CHECK(Board.at("result").at("changes") == json::value_from(Scores));
            REQUIRE(State.at("deals").as_array().size() == 1);
            CHECK(State.at("deals").at(0).at("wins") == Completed);
        }
        if (State.at("actions").as_array().empty()) {
            Game.Tick();
            continue;
        }
        const auto Ready = static_cast<Prompt&>(*Client.Frontend).Pending;
        auto Input = MCRAI::Choose(View, 0, Ready, Options);
        REQUIRE(Input);
        auto Offered = Choices(View, 0, Ready);
        const bool Win = Input->Type == TranscriptEventType::Call &&
            IsWinDeclaration(static_cast<CallType>(Input->Data.front()));
        auto Data = Input->Data;
        if (Win)
            Input->Data.resize(1);
        if (Ready == MahjongFrontend::Command::ReadyForPatterns)
            Input->Data.clear();
        auto It = std::ranges::find(Offered, *Input, &Choice::Event);
        REQUIRE(It != Offered.end());
        auto Submit = json::parse(Act(State, static_cast<int>(It - Offered.begin())));
        if (Win) {
            if (!Reconnected) {
                Game.Disconnected(1);
                Game.Message(1, json::serialize(json::object{{"type", "join"}, {"version", MajorcaNet::Version}, {"token", Token}}));
                Reconnected = true;
            }
            json::array Selection{Data.at(1), Data.at(2)};
            auto Check = Submit;
            Check.at("type") = "checkHand";
            Check.as_object()["revision"] = 1;
            Check.as_object()["selection"] = Selection;
            Game.Message(1, json::serialize(Check));
            REQUIRE(Preview.at("valid") == true);
            Submit.as_object()["indices"] = Selection;
        }
        if (Ready == MahjongFrontend::Command::ReadyForPatterns)
            Submit.as_object()["patterns"] = json::value_from(Data);
        Game.Message(1, json::serialize(Submit));
    }
    CHECK(Deals == Seats);
    CHECK(Reconnected);
    CHECK(Wins > 0);
    REQUIRE(State.at("view").at("finished") == true);
}

TEST_CASE("MCR web tables play one complete cycle with bots", "[MCR]") {
    json::value State;
    std::string Token;
    json::array Sheet;
    const auto Preset = GENERATE("mcr98", "mil", "mcr");
    CAPTURE(Preset);
    auto Options = ConfigureMCR({{"length", 1}, {"penalty", 0}}, Preset);
    Options.bDeclarePatterns = GENERATE(false, true);
    Options.Seed = 19;
    Table Game(
        [&](Peer, std::string Text) {
            auto Msg = json::parse(Text);
            REQUIRE(Msg.at("type") != "error");
            if (Msg.at("type") == "welcome") {
                Token = Msg.at("token").as_string().c_str();
                CHECK(Msg.at("startScores") == json::array{0, 0, 0, 0});
            }
            if (Msg.at("type") == "state")
                State = std::move(Msg);
        },
        1, Options, 0ms);
    Game.Message(1, Join);
    int Wins = 0;
    int Deals = 0;
    for (int Step = 0; Step < 1500; ++Step) {
        const auto& View = State.at("view");
        if (View.at("finished") == true)
            break;
        const auto& Result = View.at("result");
        if (!Result.is_null() && View.at("deal").as_int64() > Deals) {
            ++Deals;
            REQUIRE(State.at("deals").as_array().size() == 1);
            const auto& Entry = State.at("deals").at(0);
            CHECK(Entry.at("deal") == Deals);
            CHECK(Entry.at("title") == Result.at("title"));
            CHECK_FALSE(Entry.as_object().contains("players"));
            for (int Id = 0; Id < 4; ++Id) {
                CHECK(Entry.at("scores").at(Id) == View.at("players").at(Id).at("score"));
                CHECK(Entry.at("seats").at(Id) == View.at("players").at(Id).at("seat"));
            }
            for (const auto& Win : Entry.at("wins").as_array()) {
                const auto Id = Win.at("player").as_int64();
                CHECK(Win.at("hand") == View.at("players").at(Id).at("hand"));
                CHECK(Win.at("exposures") == View.at("players").at(Id).at("exposures"));
                CHECK(Win.at("yaku") == Result.at("wins").at(0).at("yaku"));
            }
            Sheet.push_back(Entry);
            CHECK(View.at("mcr") == true);
            CHECK(View.at("sichuan") == false);
            const auto& Changes = Result.at("changes");
            int Sum = 0;
            for (const auto& Change : Changes.as_array())
                Sum += Change.as_int64();
            CHECK(Sum == 0);
            for (const auto& Win : Result.at("wins").as_array()) {
                ++Wins;
                CHECK(Win.at("unit") == "Points");
                CHECK(Win.at("total").as_int64() >= 8);
                CHECK(Changes.at(Win.at("player").as_int64()).as_int64() ==
                      24 + (Win.at("from") == -1 ? 3 : 1) * Win.at("total").as_int64());
            }
        }
        if (!State.at("actions").as_array().empty())
            Game.Message(1, Act(State, 0));
        else
            Game.Tick();
    }
    CHECK(Wins > 0);
    CHECK(Deals == 4);
    REQUIRE(State.at("view").at("finished") == true);
    CHECK(State.at("view").at("result").at("lines").as_array().size() == 4);
    CHECK_FALSE(State.as_object().contains("deals"));
    Game.Disconnected(1);
    Game.Message(2, json::serialize(json::object{{"type","join"},{"version",1},{"token",Token}}));
    CHECK(State.at("deals") == Sheet);
}

TEST_CASE("Competitive Sichuan shows partners, shared scores and two final places", "[Sichuan][Teams]") {
    json::value State;
    auto Options = ConfigureSichuan({{"length", 2}}, "sichuan2v2");
    int HiddenWins = 0;
    Options.Seed = 19;
    Table Game([&](Peer, std::string Text) {
        auto Msg = json::parse(Text);
        REQUIRE(Msg.at("type") != "error");
        if (Msg.at("type") != "state")
            return;
        for (const auto& Item : Msg.at("events").as_array()) {
            const auto E = Decode(Item);
            if (E.Type == TranscriptEventType::Win) {
                CHECK(E.ScoreChanges.empty());
                if (Msg.at("view").at("result").is_null())
                    CHECK_FALSE(Msg.as_object().contains("deals"));
                ++HiddenWins;
            }
            if (E.Type == TranscriptEventType::RevealWinSnapshot) {
                CHECK_FALSE(Msg.at("view").at("result").is_null());
                CHECK(E.ScoreChanges.size() == 4);
            }
        }
        State = std::move(Msg);
    }, 1, Options, 0ms);
    Game.Message(1, Join);
    const auto Partner = State.at("view").at("players").at(0).at("partner").as_int64();
    REQUIRE(Partner > 0);
    for (int Step = 0; Step < 700; ++Step) {
        const auto& View = State.at("view");
        const auto& Players = View.at("players");
        CHECK(Players.at(0).at("partner") == Partner);
        for (int P = 0; P < 4; ++P) {
            const auto& Row = Players.at(P);
            const auto& Other = Players.at(Row.at("partner").as_int64());
            CHECK(Other.at("partner") == P);
            CHECK(Other.at("seat") == (Row.at("seat").as_int64() + 2) % 4);
            CHECK(Other.at("score") == Row.at("score"));
            if (!View.at("result").is_null()) {
                for (const auto& Tile : Row.at("hand").as_array())
                    CHECK(Tile != "?");
            } else if (P != 0 && !Row.at("hand").as_array().empty()) {
                CHECK(Row.at("hand").at(0) == "?");
            }
        }
        if (View.at("finished") == true)
            break;
        if (!State.at("actions").as_array().empty())
            Game.Message(1, Act(State, 0));
        else
            Game.Tick();
    }
    const auto& View = State.at("view");
    REQUIRE(View.at("finished") == true);
    CHECK(View.at("deal") == 2);
    CHECK(HiddenWins > 0);
    REQUIRE(View.at("result").at("lines").as_array().size() == 2);
    for (const auto& Line : View.at("result").at("lines").as_array())
        CHECK(Line.as_string().find(" & ") != std::string_view::npos);
}

TEST_CASE("Only the owning browser or a recovery code can reclaim a seat") {
    std::array<json::value, 9> Latest, Welcome;
    std::vector<Peer> Closed;
    Lobby Rooms([&](Peer Id, std::string Text) {
        Latest[Id] = json::parse(Text);
        if (Latest[Id].at("type") == "welcome")
            Welcome[Id] = Latest[Id];
    }, 4, StandardRiichiOptions(), 0ms, [&](Peer Id) { Closed.push_back(Id); });
    Rooms.Connected(1, "owner");
    Rooms.Message(1, Join);
    const auto Original = Welcome[1].at("token");
    REQUIRE(Original.as_string().size() == 64);
    CHECK(Welcome[1].at("botAfter") == 0);
    Rooms.Message(2, Join);
    Rooms.Message(7, Join);
    Rooms.Message(8, Join);
    const auto Opening = Latest[1].at("view");
    Rooms.Disconnected(1);
    REQUIRE(Latest[2].at("type") == "presence");
    CHECK(Latest[2].at("offline").at(0).at("bot") == false);
    Rooms.Tick(Lobby::Clock::now() + 24h);
    constexpr auto Menu = R"({"type":"menu"})";
    constexpr auto Resume = R"({"type":"join","version":1,"token":"","resume":0})";
    Rooms.Connected(3, "other");
    Rooms.Message(3, Menu);
    CHECK_FALSE(Latest[3].as_object().contains("resume"));
    Rooms.Message(3, Resume);
    CHECK(Latest[3].at("code") == "token");
    Rooms.Connected(4, "owner");
    Rooms.Message(4, Menu);
    const auto& Entry = Latest[4].at("resume").at(0);
    CHECK(Entry.at("online") == false);
    CHECK_FALSE(Entry.as_object().contains("token"));
    Rooms.Message(4, Resume);
    CHECK(Latest[4].at("view") == Opening);
    CHECK(Latest[2].at("offline").as_array().empty());

    json::object Transfer{{"type","join"},{"version",1},{"token",Original}};
    Rooms.Message(3, json::serialize(Transfer));
    CHECK(Latest[3].at("code") == "connected");
    CHECK(Closed.empty());
    Transfer["takeover"] = true;
    Rooms.Message(3, json::serialize(Transfer));
    CHECK(Latest[4].at("type") == "replaced");
    REQUIRE(Closed == std::vector<Peer>{4});
    CHECK(Latest[3].at("view") == Opening);
    CHECK(Welcome[3].at("token") != Original);
    Rooms.Disconnected(4); // delayed close of the replaced connection
    Rooms.Connected(5, "owner");
    Rooms.Message(5, json::serialize(Transfer));
    CHECK(Latest[5].at("code") == "token");
    Rooms.Message(5, Resume);
    CHECK(Latest[5].at("code") == "token");
    Rooms.Message(3, Resume);
    CHECK(Latest[3].at("message") == "Unexpected message");
    Rooms.Disconnected(3);
    Rooms.Disconnected(2);
    Rooms.Disconnected(7);
    Rooms.Disconnected(8);
    Rooms.Tick(Lobby::Clock::now() + 31min);
    Rooms.Connected(6, "other");
    Rooms.Message(6, Resume);
    CHECK(Latest[6].at("code") == "token");
    Rooms.Message(6, Join);
    CHECK(Latest[6].at("type") == "lobby");
}

TEST_CASE("Waiting room reservations survive a refresh but expire or release on leave") {
    std::array<json::value, 5> Latest;
    Lobby Rooms([&](Peer Id, std::string Text) { Latest[Id] = json::parse(Text); },
                3, StandardRiichiOptions(), 0ms);
    Rooms.Connected(1, "owner");
    Rooms.Message(1, Join);
    Rooms.Message(2, Join);
    Rooms.Disconnected(1);
    Rooms.Tick(Lobby::Clock::now() + 30s);
    Rooms.Connected(3, "owner");
    constexpr auto Resume = R"({"type":"join","version":1,"token":"","resume":0})";
    Rooms.Message(3, Resume);
    REQUIRE(Latest[3].at("joined") == 2);
    Rooms.Message(3, R"({"type":"leave"})");
    Rooms.Message(3, Resume);
    CHECK(Latest[3].at("code") == "token");
    Rooms.Message(3, Join);
    Rooms.Disconnected(3);
    Rooms.Tick(Lobby::Clock::now() + 61s);
    Rooms.Connected(4, "owner");
    Rooms.Message(4, Resume);
    CHECK(Latest[4].at("code") == "token");
    Rooms.Message(4, Join);
    CHECK(Latest[4].at("joined") == 2);
}

TEST_CASE("Optional substitutes respect the grace period and relinquish the next choice") {
    const auto Delay = GENERATE(0s, 15s);
    auto Rules = StandardRiichiOptions();
    Rules.CommonOptions.Seed = 113;
    std::array<json::value, 6> State, Welcome, Presence;
    Table Match([&](Peer Id, std::string Text) {
        auto Packet = json::parse(Text);
        if (Packet.at("type") == "welcome")
            Welcome[Id] = Packet;
        if (Packet.at("type") == "state")
            State[Id] = Packet;
        if (Packet.at("type") == "presence")
            Presence[Id] = Packet;
    }, 4, Rules, 0ms, "", Delay);
    for (Peer Id = 1; Id <= 4; ++Id)
        Match.Message(Id, Join);
    Peer Dealer = 1;
    while (Dealer <= 4 && State[Dealer].at("actions").as_array().empty())
        ++Dealer;
    REQUIRE(Dealer <= 4);
    const auto Other = Dealer % 4 + 1;
    const auto Before = State[Other];
    Match.Disconnected(Dealer);
    Match.Tick(Table::Clock::now() + 10s);
    CHECK(State[Other] == Before);
    CHECK(Presence[Other].at("offline").at(0).at("bot") == false);
    Match.Tick(Table::Clock::now() + 1h);
    CHECK(Presence[Other].at("offline").at(0).at("bot") == (Delay != 0s));
    CHECK((State[Other] != Before) == (Delay != 0s));
    Match.Message(5, json::serialize(json::object{
        {"type","join"},{"version",1},{"token",Welcome[Dealer].at("token")}}));
    CHECK(Presence[Other].at("offline").as_array().empty());
    CHECK((State[5].at("turn") != State[Dealer].at("turn")) == (Delay != 0s));
    const auto After = State;
    Match.Tick(Table::Clock::now() + 2h);
    CHECK(State == After);
}

TEST_CASE("Rejoining includes a score sheet entry for a deal completed while offline") {
    auto Rules = StandardRiichiOptions();
    Rules.CommonOptions.Seed = 113;
    std::array<json::value, 4> State;
    json::value Token, Settled;
    Table Game([&](Peer Id, std::string Text) {
        auto Packet = json::parse(Text);
        REQUIRE(Packet.at("type") != "error");
        if (Id == 1 && Packet.at("type") == "welcome")
            Token = Packet.at("token");
        if (Packet.at("type") == "state") {
            if (Id == 2 && Packet.as_object().contains("deals"))
                Settled = Packet.at("deals").at(0);
            State[Id] = std::move(Packet);
        }
    }, 2, Rules, 0ms, "", 1s);
    Game.Message(1, Join);
    Game.Message(2, Join);
    Game.Disconnected(1);
    for (int Step = 0; Step < 500 && State[2].at("view").at("deal") == 1; ++Step) {
        const auto& Actions = State[2].at("actions").as_array();
        if (Actions.empty())
            Game.Tick(Table::Clock::now() + 5s);
        else
            Game.Message(2, Act(State[2], static_cast<int>(Actions.size()) - 1));
    }
    REQUIRE(State[2].at("view").at("deal") == 2);
    REQUIRE_FALSE(Settled.is_null());
    Game.Message(3, json::serialize(json::object{{"type","join"},{"version",1},{"token",Token}}));
    REQUIRE(State[3].at("deals").as_array().size() == 1);
    const auto& Entry = State[3].at("deals").at(0);
    CHECK(Entry.at("deal") == 1);
    CHECK(Entry.at("scores") == Settled.at("scores"));
    CHECK(Entry.at("wins") == Settled.at("wins"));
    CHECK(State[3].at("events").as_array().empty());
}

TEST_CASE("Gauntlet converts net changes and returns only outstanding sticks", "[Gauntlet]") {
    GauntletOptions Options;
    Options.Seed = 17;
    Options.PerHundredRiichi = 3;
    Gauntlet Series(Options);
    std::set<Gauntlet::Family> Played;
    std::int64_t Balance = 0;
    FGameInfo Info;
    Info.PlayerPersistentStates.resize(4);
    for (int Cycle = 1; Cycle <= 4; ++Cycle) {
        REQUIRE(Played.insert(Series.Current()).second);
        REQUIRE(Series.Cycle() == Cycle);
        const auto Rules = Series.Rules();
        const auto* R = std::get_if<RiichiMahjongOptions>(&Rules);
        for (int P = 0; P < 4; ++P)
            Info.PlayerPersistentStates[P].Score = R ? R->CommonOptions.StartScore[P] : 0;
        CHECK(Series.Score(Info, 0, false) == Balance);
        if (R) {
            REQUIRE(R->CommonOptions.PlacementBonus.empty());
            auto Pay = [&](int P, int Pool) {
                FTranscriptEvent E{.Type = TranscriptEventType::Call, .Player = P,
                                   .Data = {static_cast<int32>(CallType::Riichi)},
                                   .ScoreChanges = {0, 0, 0, 0}};
                E.ScoreChanges[P] = -1000;
                Info.PlayerPersistentStates[P].Score -= 1000;
                Series.Observe(E, Pool);
            };
            Pay(0, 1000);
            Series.Observe({.Type = TranscriptEventType::Win, .ScoreChanges = {0, 1000, 0, 0}}, 0);
            Pay(0, 1000);
            Pay(2, 2000);
            CHECK(Series.Score(Info, 0, false) == Balance - 6000);
            CHECK(Series.Score(Info, 2, true) == 0);
            Balance -= 3000;
        } else {
            const int Rate = Series.Current() == Gauntlet::Family::Sichuan ? 10 : 1;
            Info.PlayerPersistentStates[0].Score = 13;
            Balance += 1300 * Rate;
        }
        CHECK(Series.Score(Info, 0, true) == Balance);
        if (!Series.Last())
            Series.Advance(Info);
    }
}

TEST_CASE("A gauntlet keeps the seat and all four cycles across reconnection", "[Gauntlet]") {
    const auto Variant = GENERATE(0, 1);
    auto Options = ConfigureGauntlet(StandardRiichiOptions(),
                                     {{"zungPreset", Variant}, {"sichuanPreset", Variant}});
    Options.Seed = Variant ? 104u : 22u;
    Options.Riichi.CommonOptions.Seed = 113;
    Options.Sichuan.Seed = Options.MCR.Seed = Options.ZungJung.Seed = 91;
    json::value State, Token;
    Table Game([&](Peer, std::string Text) {
        auto Msg = json::parse(Text);
        REQUIRE(Msg.at("type") != "error");
        if (Msg.at("type") == "welcome") {
            Token = Msg.at("token");
            CHECK(Msg.at("startScores") == json::array{0, 0, 0, 0});
        }
        if (Msg.at("type") == "state")
            State = std::move(Msg);
    }, 1, Options, 0ms, "1234", 1s);
    Game.Message(1, Join);
    const auto FirstTurn = State.at("turn").as_int64();
    Game.Disconnected(1);
    for (int Step = 0; Step < 6000 && !Game.Finished(); ++Step)
        Game.Tick(Table::Clock::now() + 5s);
    REQUIRE(Game.Finished());
    Game.Message(2, json::serialize(json::object{{"type","join"},{"version",1},{"token",Token}}));
    CHECK(State.at("turn").as_int64() > FirstTurn);
    const auto& Sheet = State.at("deals").as_array();
    REQUIRE(Sheet.size() >= 16);
    std::set<std::string> Families;
    const auto Opening = json::value_to<std::vector<int32>>(Sheet[0].at("seats"));
    int Deal = 0;
    for (int Wind = 1; Wind <= 4; ++Wind) {
        const auto Family = Sheet.at(Deal).at("family");
        CHECK(Families.emplace(Family.as_string().c_str()).second);
        auto Seats = MCRMahjongMatch::CycleSeats(Opening, Wind);
        for (int Turn = 1; Turn <= 4; ++Turn) {
            static constexpr std::array Winds{"East ", "South ", "West ", "North "};
            const json::value Name(Winds[Wind - 1] + std::to_string(Turn));
            do {
                const auto& Row = Sheet.at(Deal++);
                CHECK(Row.at("deal") == Deal);
                CHECK(Row.at("family") == Family);
                CHECK(Row.at("round") == Name);
                CHECK(Row.at("seats") == json::value_from(Seats));
                for (const auto& Win : Row.at("wins").as_array()) {
                    if (Variant && Family == "Zung Jung")
                        CHECK(Win.at("total").as_int64() >= 5);
                    if (Family == "Sichuan" && Win.at("from") == -1)
                        CHECK(Win.at("each").to_number<int>() ==
                              Options.PerSichuan * Win.at("points").as_int64());
                    else
                        CHECK_FALSE(Win.as_object().contains("each"));
                }
                double Sum = 0;
                for (const auto& Score : Row.at("scores").as_array())
                    Sum += Score.to_number<double>();
                if (Family != "Riichi")
                    CHECK(Sum == 0);
            } while (Family == "Riichi" && Deal < static_cast<int>(Sheet.size()) &&
                     Sheet[Deal].at("round") == Name);
            for (auto& Seat : Seats)
                Seat = (Seat + 3) % 4;
        }
    }
    REQUIRE(Deal == static_cast<int>(Sheet.size()));
    const auto& View = State.at("view");
    CHECK(View.at("finished") == true);
    CHECK(View.at("result").at("lines").as_array().size() == 4);
    double Sum = 0;
    for (int P = 0; P < 4; ++P) {
        const auto& Score = View.at("players").at(P).at("score");
        CHECK(Score == Sheet.back().at("scores").at(P));
        Sum += Score.to_number<double>();
    }
    CHECK(Sum == 0);
}

TEST_CASE("Substitute bots use the pending choice for each web ruleset") {
    const std::string Preset = GENERATE("sichuan", "sichuan2v2", "zungjung", "mcr", "twohand");
    CAPTURE(Preset);
    std::array<json::value, 6> State, Welcome;
    Lobby Rooms([&](Peer Id, std::string Text) {
        auto Packet = json::parse(Text);
        if (Packet.at("type") == "welcome")
            Welcome[Id] = Packet;
        if (Packet.at("type") == "state")
            State[Id] = Packet;
    }, 1, StandardRiichiOptions(), 0ms);
    const int Players = Preset == "twohand" ? 2 : 4;
    json::object Rules;
    if (Players == 2)
        Rules["seats"] = 2;
    json::object Create{{"type", "create"}, {"version", 1}, {"humans", Players},
                        {"preset", Preset}, {"rules", Rules}, {"botAfter", 15}};
    Rooms.Message(1, json::serialize(Create));
    REQUIRE(Welcome[1].at("botAfter") == 15);
    json::object Request{{"type", "join"}, {"version", 1}, {"room", Welcome[1].at("room")},
                         {"token", ""}};
    for (int I = 2; I <= Players; ++I)
        Rooms.Message(I, json::serialize(Request));
    int Player = 1;
    while (Player <= Players && State[Player].at("actions").as_array().empty())
        ++Player;
    REQUIRE(Player <= Players);
    Rooms.Disconnected(Player);
    Rooms.Tick(Lobby::Clock::now() + 20s);
    Request["token"] = Welcome[Player].at("token");
    Rooms.Message(5, json::serialize(Request));
    CHECK(State[5].at("turn").as_int64() > State[Player].at("turn").as_int64());
    CHECK(State[5].at("events").as_array().empty());
}

TEST_CASE("Each concurrent custom table has a unique four-digit code") {
    std::set<std::string> Codes;
    json::value Latest;
    Lobby Rooms([&](Peer, std::string Text) {
        Latest = json::parse(Text);
        if (Latest.at("type") == "welcome") {
            const std::string Code(Latest.at("room").as_string());
            CHECK(Code.size() == 4);
            CHECK(Code.find_first_not_of("0123456789") == std::string::npos);
            CHECK(Codes.insert(Code).second);
        }
    }, 1, StandardRiichiOptions(), 0ms);
    constexpr auto Create = R"({"type":"create","version":1,"preset":"house","humans":2,"rules":{}})";
    for (Peer Id = 1; Id <= 64; ++Id)
        Rooms.Message(Id, Create);
    REQUIRE(Codes.size() == 64);
    Rooms.Message(65, Create);
    CHECK(Latest.at("message") == "All tables are in use");
    Rooms.Message(65, R"({"type":"join","version":1,"room":"01a2","token":""})");
    CHECK(Latest.at("message") == "Invalid table code");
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
