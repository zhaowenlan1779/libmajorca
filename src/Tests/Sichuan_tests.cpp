#include <utility>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include "AI/SichuanAI.h"
#include "Core/WinMatcher/SichuanWinMatcher.h"
#include "Tests/CoreTestTable.h"

namespace {
using Config = SichuanMahjongOptions;
struct Match : SichuanMahjongMatch {
    using CommonMahjongMatch::bMatchEnded;
    using CommonMahjongMatch::Game;
    using CommonMahjongMatch::ProcessInput;
    using CommonMahjongMatch::StartMatch;
    using SichuanMahjongMatch::SichuanMahjongMatch;
};

Config Quick() {
    return {.Deals = 2, .Seed = 15, .bExchangeThree = false, .bDeclareSuit = false};
}

struct Board {
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M;
    explicit Board(Config O = Quick()) : M(O, System) {
        M.StartMatch();
    }
    CommonMahjong& G() {
        return *M.Game;
    }
    FPlayerInfo& Seat(int P) {
        return G().GameInfo.PlayerStates[P];
    }
    void Set(int P, std::string_view Spec) {
        Seat(P).Hand.PureHand = ParseTilesSpec(Spec);
    }
    void Prepare() {
        G().GameInfo.CommonData.PlayerSeats = {0, 1, 2, 3};
        G().NextDiscardPlayer = 0;
        G().NextPickPlayer = -1;
        G().Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("1m")}};
        Set(0, "1245789m34679s23p");
        for (int P = 1; P < 4; ++P)
            Set(P, "4789m14578s1479p");
    }
    bool Send(FTranscriptEvent E) {
        return M.ProcessInput(E.Player, E);
    }
    bool Call(int P, CallType Type) {
        return Send({.Type = Event::Call, .Player = P, .Data = {static_cast<int32>(Type)}});
    }
    bool Discard() {
        return Send({.Type = Event::Discard,
                     .Player = 0,
                     .Tiles = ParseTilesSpec("1m"),
                     .Data = {0},
                     .bIsLastPickedTile = true});
    }
    void Finish() {
        for (int P = 0; P < 4; ++P)
            REQUIRE(Send({.Type = Event::GameEndOk, .Player = P}));
    }
};

TEST_CASE("Sichuan last discard allows pung and a final discard, but no kong", "[Sichuan]") {
    Board B;
    B.Prepare();
    B.Set(1, "1114789m145s147p");
    auto& G = B.G();
    G.GameInfo.WallIndex += G.GameInfo.GetNumRemainingTiles();
    REQUIRE(B.Discard());
    CHECK_FALSE(B.Send({.Type = Event::Call,
                        .Player = 1,
                        .Tiles = ParseTilesSpec("1111m"),
                        .Data = {static_cast<int32>(CallType::OpenKong), 0, 1}}));
    REQUIRE(B.Send({.Type = Event::Call,
                    .Player = 1,
                    .Tiles = ParseTilesSpec("111m"),
                    .Data = {static_cast<int32>(CallType::Pung), 0, 1}}));
    CHECK(G.NextDiscardPlayer == 1);
    REQUIRE(
        B.Send({.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("4m"), .Data = {0}}));
    CHECK(G.Transcript.back().Type == Event::GameEnd);
    CHECK(G.Transcript.back().Data.front() == static_cast<int32>(GameEndReason::WallGame));
}

TEST_CASE("Sichuan opening commits privately and enforces the declared suit", "[Sichuan]") {
    const bool Forced = GENERATE(false, true);
    Board B({.Seed = 13, .bRequireExcludedSuitFirst = Forced});
    CHECK(B.G().GameInfo.GetNumRemainingTiles() == 55);
    auto& Events = static_cast<RecordingServer&>(*B.System.Server).SeatZeroEvents;
    const auto Start = Events.size();
    const auto& Seats = B.G().GameInfo.CommonData.PlayerSeats;
    const int D = B.G().GetStartingPlayer();
    CHECK_FALSE(B.Discard());
    for (int P = 0; P < 4; ++P) {
        B.Set(P, "123m12345s12345p");
        if (P == D)
            B.Seat(P).Hand.PureHand.push_back(ParseTilesSpec("7p")[0]);
        B.Seat(P).Hand.PureHand[0].Rank = P + 1;
        FTranscriptEvent E{
            .Type = Event::CharlestonDiscard, .Player = P, .Tiles = ParseTilesSpec("23m1p")};
        CHECK_FALSE(B.Send(E));
        E.Tiles = ParseTilesSpec("999m");
        CHECK_FALSE(B.Send(E));
        E.Tiles = ParseTilesSpec("123m");
        E.Tiles[0].Rank = P + 1;
        REQUIRE(B.Send(E));
        CHECK_FALSE(B.Send(E));
        if (P < 3)
            CHECK(Events.size() == Start);
    }
    REQUIRE(Events.size() == Start + 8);
    for (auto I = Start; I < Events.size(); ++I) {
        for (const auto& T : Events[I].Tiles)
            CHECK((T.Rank == 0) == (Events[I].Player != 0));
    }
    auto Offset = Events.back().Data.at(0);
    for (int P = 0; P < 4; ++P) {
        const auto& Hand = B.Seat(P).Hand.PureHand;
        auto Source = Hand[Hand.size() - 3].Rank - 1;
        REQUIRE(Source != P);
        CHECK((Seats[Source] + Offset) % 4 == Seats[P]);
        CHECK_FALSE(B.Send({.Type = Event::CharlestonOption, .Player = P, .Data = {256}}));
        REQUIRE(B.Send({.Type = Event::CharlestonOption, .Player = P, .Data = {0}}));
        if (P != 3)
            CHECK(B.Seat(P).ExcludeSuit == -1);
    }
    CHECK(B.G().NextDiscardPlayer == D);
    const auto Choices = B.G().GetValidDiscards(D);
    REQUIRE_FALSE(Choices.empty());
    CHECK(std::all_of(Choices.begin(), Choices.end(), [](const auto& Choice) {
        return Choice.Event.Tiles[0].Suit == TileSuit::Characters;
    }) == Forced);
    CHECK(B.Send({.Type = Event::Discard, .Player = D, .Tiles = ParseTilesSpec("1p"),
                  .Data = {0}}) == !Forced);
    if (Forced)
        CHECK(B.Send(Choices.front().Event));
}

TEST_CASE("A dealer can win Heaven after exchanging the last dealt tile", "[Sichuan][Charleston]") {
    auto O = Quick();
    O.bExchangeThree = true;
    O.bDeclareSuit = GENERATE(false, true);
    Board B(O);
    auto& G = B.G();
    const int Dealer = G.GetStartingPlayer();
    // Any exchange direction completes the dealer's hand. The original
    // fourteenth tile is no longer present after the exchange.
    for (int P = 0; P < 4; ++P)
        B.Set(P, P == Dealer ? "123456789m55p789s" : "123p123456789s1m");
    G.Transcript.back().Tiles = G.FullTranscript.back().Tiles = B.Seat(Dealer).Hand.PureHand;
    for (int P = 0; P < 4; ++P)
        REQUIRE(B.Send({.Type = Event::CharlestonDiscard, .Player = P,
                        .Tiles = ParseTilesSpec(P == Dealer ? "789s" : "123p")}));
    if (O.bDeclareSuit)
        for (int P = 0; P < 4; ++P)
            REQUIRE(B.Send({.Type = Event::CharlestonOption, .Player = P,
                            .Data = {static_cast<int>(TileSuit::Bamboos)}}));

    MahjongClientSystem Client;
    Client.SelfPlayerIdx = Dealer;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    SichuanMahjongPlayer View(O, Client);
    for (auto E : G.FullTranscript) {
        for (auto& Tile : E.Tiles)
            Tile = TileVisibility{Dealer}.InHand(E.Player, Tile);
        static_cast<MahjongPlayer&>(View).ProcessEvent(E);
    }
    REQUIRE(View.GameInfo.PlayerStates[Dealer].Hand.PureHand == B.Seat(Dealer).Hand.PureHand);
    CHECK_FALSE(View.HasDrawnTile(Dealer));
    CHECK(G.GetLastPickedTiles().empty());
    const auto Discards = View.GetValidDiscards(Dealer);
    REQUIRE_FALSE(Discards.empty());
    for (const auto& D : Discards)
        CHECK_FALSE(D.Event.bIsLastPickedTile);
    REQUIRE(std::ranges::any_of(View.GetAllowedCalls(), [](const auto& Entry) {
        return Entry.first == CallType::Tsumo;
    }));
    const auto Win = View.GetWinMatcher().ScoreWin(Dealer);
    REQUIRE(Win);
    CHECK(Win->Han == O.HeavenlyWin);
    REQUIRE(B.Call(Dealer, CallType::Tsumo));
    CHECK(B.Seat(Dealer).bSkipped);
    CHECK(G.GameInfo.PlayerPersistentStates[Dealer].Score == 3 * Win->BaseScore);
    CHECK(G.HasDrawnTile(G.NextDiscardPlayer));
}

TEST_CASE("Sichuan announces a meld preempted by Ron at most once", "[Sichuan][Calls]") {
    auto O = Quick();
    O.bDisclosePreemptableCallsImmediately = GENERATE(false, true);
    O.bDisclosePreemptedCallsAfterResolution = GENERATE(false, true);
    O.bDiscloseProposedTiles = GENERATE(false, true);
    const auto Type = GENERATE(CallType::Pung, CallType::OpenKong);
    Board B(O);
    B.Prepare();
    B.Set(1, "1114789m145s147p");
    B.Set(2, "23m456m234789p44p");
    REQUIRE(B.Discard());
    auto& Seen = static_cast<RecordingServer&>(*B.System.Server).SeatZeroEvents;
    Seen.clear();
    const auto Tiles = ParseTilesSpec(Type == CallType::Pung ? "111m" : "1111m");
    REQUIRE(B.Send({.Type = Event::Call, .Player = 1, .Tiles = Tiles,
                    .Data = {static_cast<int32>(Type), 0, 1}}));
    REQUIRE(Seen.size() == (O.bDisclosePreemptableCallsImmediately ? 1u : 0u));
    REQUIRE(B.Call(2, CallType::Ron));
    CHECK(B.Seat(1).Hand.Exposures.empty());
    const bool Announced = O.bDisclosePreemptableCallsImmediately ||
                           O.bDisclosePreemptedCallsAfterResolution;
    REQUIRE(Seen.size() >= (Announced ? 3u : 2u));
    const auto& Ron = Seen[O.bDisclosePreemptableCallsImmediately ? 1 : 0];
    CHECK(Ron.Type == Event::Call);
    CHECK(Ron.Player == 2);
    CHECK(Seen[Announced ? 2 : 1].Type == Event::Win);
    if (Announced) {
        const auto& Notice = Seen[O.bDisclosePreemptableCallsImmediately ? 0 : 1];
        CHECK(Notice.Type == Event::CallAnnouncement);
        CHECK(Notice.Player == 1);
        CHECK(Notice.Data == std::vector<int32>{static_cast<int32>(Type)});
        CHECK(Notice.Tiles == (O.bDiscloseProposedTiles ? Tiles : std::vector<FTile>{}));
    }
}

TEST_CASE("Sichuan multiple Ron continues from the last winner and chooses the next dealer",
          "[Sichuan]") {
    auto O = Quick();
    O.bDeferWinScoreDisclosure = GENERATE(false, true);
    Board B(O);
    B.Prepare();
    B.Set(1, "23m456m234789p44p");
    B.Set(3, "23m456m234789p33p");
    REQUIRE(B.Discard());
    REQUIRE(B.Call(3, CallType::Ron));
    REQUIRE(B.Call(1, CallType::Ron));
    CHECK(B.Seat(1).bSkipped);
    CHECK(B.Seat(3).bSkipped);
    CHECK(B.G().NextDiscardPlayer == 0);
    REQUIRE(B.G().WinSnapshot.size() == 2);
    CHECK(B.G().GameInfo.PlayerPersistentStates[0].Score == -2);
    B.Set(0, "123456789m12355p");
    REQUIRE(B.Call(0, CallType::Tsumo));
    CHECK(B.G().Transcript.back().Type == Event::GameEnd);
    CHECK(B.G().GameInfo.PlayerPersistentStates[1].Score == 1);
    CHECK(B.G().GameInfo.PlayerPersistentStates[2].Score == -2);
    int Wins = 0, Reveals = 0;
    for (const auto& E : static_cast<RecordingServer&>(*B.System.Server).SeatZeroEvents) {
        if (E.Type == Event::Win) {
            CHECK(E.ScoreChanges.empty() == O.bDeferWinScoreDisclosure);
            ++Wins;
        } else if (E.Type == Event::RevealWinSnapshot) {
            REQUIRE(Wins == 3);
            CHECK(E.ScoreChanges.empty() != O.bDeferWinScoreDisclosure);
            ++Reveals;
        }
    }
    CHECK(Reveals == 3);
    B.Finish();
    CHECK(B.G().GetStartingPlayer() == 0);
    CHECK(B.G().GameInfo.CommonData.TotalGameIndex == 2);
    B.Prepare();
    B.G().GameInfo.WallIndex = 108;
    REQUIRE(B.Discard());
    REQUIRE(B.G().Transcript.back().Type == Event::GameEnd);
    B.Finish();
    CHECK(B.M.bMatchEnded);
}

TEST_CASE("Sichuan doubles settle all Rons before ending a deal", "[Sichuan][Teams]") {
    auto O = Config::CompetitiveDoubles();
    O.Seed = 38;
    O.bRevealAllHandsAtGameEnd = GENERATE(false, true);
    Board B(O);
    B.Prepare();
    auto& G = B.G();
    const auto& Scores = G.GameInfo.PlayerPersistentStates;
    B.Set(1, "23m456m234789p44p");
    SECTION("Partners win the same discard on the last tile without wall payments") {
        B.Set(3, "23m456m234789p33p");
        G.GameInfo.WallIndex = 108;
        REQUIRE(B.Discard());
        REQUIRE(B.Call(3, CallType::Ron));
        REQUIRE(B.Call(1, CallType::Ron));
        REQUIRE(G.WinSnapshot.size() == 2);
        REQUIRE(G.Transcript.back().Type == Event::GameEnd);
        CHECK(G.Transcript.back().Data.front() == static_cast<int32>(GameEndReason::Normal));
        for (int P = 0; P < 4; ++P)
            CHECK(G.HasHandRevealSinceLastPick(P) == O.bRevealAllHandsAtGameEnd);
        CHECK(Scores[0].Score == -4); // Two last-tile Rons.
        CHECK(Scores[2].Score == -4);
        CHECK(Scores[1].Score == 4);
        CHECK(Scores[3].Score == 4);
        B.Finish();
        CHECK(B.G().GetStartingPlayer() == 1);
        CHECK(B.G().GameInfo.PlayerPersistentStates[2].Score == -4);
    }
    SECTION("Opposing winners continue, partner Ron is free, only active opponents pay Tsumo") {
        B.Set(2, "23m456m234789p33p");
        REQUIRE(B.Discard());
        REQUIRE(B.Call(2, CallType::Ron));
        REQUIRE(B.Call(1, CallType::Ron));
        REQUIRE(G.Transcript.back().Type == Event::Pick);
        REQUIRE(G.NextDiscardPlayer == 3);
        for (int P = 0; P < 4; ++P)
            CHECK_FALSE(G.HasHandRevealSinceLastPick(P));
        REQUIRE(B.Seat(2).bSkipped);
        CHECK(Scores[0].Score == -1);
        CHECK(Scores[2].Score == -1);
        B.Set(3, "123456789m12355p");
        REQUIRE(B.Call(3, CallType::Tsumo));
        CHECK(G.Transcript.back().Type == Event::GameEnd);
        CHECK(Scores[0].Score == -3);
        CHECK(Scores[2].Score == -3);
        CHECK(Scores[1].Score == 3);
        CHECK(Scores[3].Score == 3);
    }
}

TEST_CASE("Doubles only collect kong money from opponents and refund once", "[Sichuan][Teams]") {
    Board B(Config::CompetitiveDoubles());
    B.Prepare();
    auto& G = B.G();
    const auto& W = G.GetWinMatcher();
    FTranscriptEvent E{.Type = Event::Call, .Player = 2,
                       .Data = {static_cast<int32>(CallType::OpenKong)}};
    W.ScoreCall(E);
    CHECK(E.ScoreChanges == std::vector<int32>(4));
    E.Player = 1;
    W.ScoreCall(E);
    CHECK(E.ScoreChanges == std::vector<int32>{-2, 2, -2, 2});

    E.Player = 0;
    E.Data[0] = static_cast<int32>(CallType::ConcealedKong);
    W.ScoreCall(E);
    REQUIRE(E.ScoreChanges == std::vector<int32>{4, -4, 4, -4});
    G.RecordEventAndScore(E);
    G.Transcript.push_back({.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("1m")});
    B.Set(1, "23m456m234789p44p");
    B.Set(2, "23m456m234789p33p");
    REQUIRE(B.Discard());
    REQUIRE(B.Call(2, CallType::Ron));
    REQUIRE(B.Call(1, CallType::Ron));
    // Both clients' public team balances get the refund before either hand is shown.
    std::vector<int32> Public(4);
    for (const auto& Seen : static_cast<RecordingServer&>(*B.System.Server).SeatZeroEvents) {
        if (Seen.Type == Event::Win)
            CHECK(Seen.ScoreChanges.empty());
        if (Seen.Type == Event::Call)
            for (std::size_t P = 0; P < Seen.ScoreChanges.size(); ++P)
                Public[P] += Seen.ScoreChanges[P];
    }
    CHECK(Public == std::vector<int32>{-4, 4, -4, 4});
    // One scoring Ron for two, one partner Ron and the kong fully refunded.
    for (int P = 0; P < 4; ++P)
        CHECK(G.GameInfo.PlayerPersistentStates[P].Score == (P % 2 ? 2 : -2));
    B.Set(0, "14789m12456789p");
    B.Set(3, "14789m12456789p");
    CHECK(W.GetWallGameScoreChanges({}) == std::vector<int32>(4));
}

TEST_CASE("Doubles wall payments use the actual opposing hands", "[Sichuan][Teams]") {
    Board B(Config::CompetitiveDoubles());
    B.Prepare();
    const auto& W = static_cast<const SichuanWinMatcher&>(B.G().GetWinMatcher());
    B.Set(0, "14789m12456789p");
    B.Set(2, "14789m12456789p");
    B.Set(3, "45m666m222555p77p");
    B.Seat(1).Discards.Tiles = ParseTilesSpec("123p");
    CHECK_FALSE(W.IsFlowerPig(1));
    CHECK(W.GetWallGameScoreChanges({3}) == std::vector<int32>{-4, 4, -4, 4});
    B.Seat(1).Discards.Tiles = ParseTilesSpec("12p3s");
    CHECK(W.IsFlowerPig(1));
    CHECK(W.GetWallGameScoreChanges({3}) == std::vector<int32>{12, -12, 12, -12});
}

TEST_CASE("A later multiple Ron cannot displace the first winner as dealer", "[Sichuan][Match]") {
    Board B;
    B.Prepare();
    B.Set(2, "23m456m234789p44p");
    REQUIRE(B.Discard());
    REQUIRE(B.Call(2, CallType::Ron));
    REQUIRE(B.G().NextDiscardPlayer == 3);

    B.Set(0, "23m456m234789p55p");
    B.Set(1, "23m456m234789p33p");
    auto& Draw = B.G().Transcript.back();
    REQUIRE(Draw.Type == Event::Pick);
    Draw.Tiles = ParseTilesSpec("1m");
    B.Seat(3).Hand.PureHand.back() = Draw.Tiles.front();
    REQUIRE(B.Send({.Type = Event::Discard, .Player = 3, .Tiles = Draw.Tiles,
                    .Data = {0}, .bIsLastPickedTile = true}));
    REQUIRE(B.Call(0, CallType::Ron));
    REQUIRE(B.Call(1, CallType::Ron));
    B.Finish();
    CHECK(B.G().GetStartingPlayer() == 2);
}

TEST_CASE("Sichuan shapes, situational scoring and Tsumo caps", "[Sichuan]") {
    auto O = Quick();
    O.SelfDraw = GENERATE(Config::Tsumo::ExtraPoint, Config::Tsumo::ExtraHan);
    Board B(O);
    B.Prepare();
    auto Score = [&](std::string_view Tiles) {
        B.Set(0, Tiles);
        return B.G().GetWinMatcher().ScoreWin(0);
    };
    CHECK_FALSE(Score("123456m123s12355p"));
    auto Dragon = Score("11112233445566m");
    REQUIRE(Dragon);
    int Bonus = O.SelfDraw == Config::Tsumo::ExtraHan;
    CHECK(Dragon->Han == 5 + Bonus);
    CHECK(Dragon->BaseScore == (O.SelfDraw == Config::Tsumo::ExtraPoint ? 9 : 8));
    REQUIRE(Score("222555m22288855s"));
    CHECK(Score("222555m22288855s")->Han == 3 + Bonus);
    REQUIRE(Score("123789m12378999p"));
    CHECK(Score("123789m12378999p")->Han == 2 + Bonus);
    B.Seat(0).ExcludeSuit = 2;
    CHECK_FALSE(Score("123789m12378999p"));
}

TEST_CASE("Sichuan wall payments distinguish flower pig, ordinary no-ten and the best wait",
          "[Sichuan]") {
    auto O = Quick();
    O.Penalty = GENERATE(Config::FlowerPig::MinimumHan, Config::FlowerPig::Double);
    Board B(O);
    B.Prepare();
    B.Seat(0).bSkipped = true;
    B.Set(2, "14789m12456789p");
    B.Set(3, "45m666m222555p77p");
    const auto& W = B.G().GetWinMatcher();
    REQUIRE(W.IsTenPaiAtWallGame(3));
    auto Expected = O.Penalty == Config::FlowerPig::Double ? std::vector<int32>{0, -6, 0, 6}
                                                           : std::vector<int32>{0, -16, 6, 10};
    CHECK(W.GetWallGameScoreChanges({3}) == Expected);
}

TEST_CASE("Golden Hook replaces All Pungs and earns one big-han bonus", "[Sichuan]") {
    auto O = Quick();
    O.BigHans = GENERATE(Config::BigHan::Disabled, Config::BigHan::HandPatterns,
                         Config::BigHan::IncludeSituational);
    O.MaxHan = 8;
    Board B(O);
    B.Prepare();
    B.Set(0, "11m");
    for (auto Set : {"222m", "444m", "666s", "888s"})
        B.Seat(0).Hand.Exposures.push_back({.Type = ExposureType::Pung, .Tiles = ParseTilesSpec(Set)});
    const auto Win = B.G().GetWinMatcher().ScoreWin(0);
    REQUIRE(Win);
    REQUIRE(Win->Patterns.size() == 1);
    CHECK(Win->Patterns.front().PatternId == ToPatternID(SichuanPattern::GoldenHook));
    const int Han = O.BigHans == Config::BigHan::Disabled ? 2 : 3;
    CHECK(Win->Han == Han);
    CHECK(Win->BaseScore == (1 << Han) + 1);
}

TEST_CASE("Sichuan pattern exclusions apply only when the stronger pattern scores", "[Sichuan]") {
    auto O = Quick();
    O.AllPungs258 = GENERATE(0, 3);
    O.AllSimples = 1;
    Board B(O);
    B.Prepare();
    const bool Hook = GENERATE(false, true);
    B.Set(0, Hook ? "55m" : "555s55m");
    if (Hook)
        B.Seat(0).Hand.Exposures.push_back({.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("555s")});
    for (auto Set : {"222m", "888m", "222s"})
        B.Seat(0).Hand.Exposures.push_back({.Type = ExposureType::Pung, .Tiles = ParseTilesSpec(Set)});
    const auto Win = B.G().GetWinMatcher().ScoreWin(0);
    REQUIRE(Win);
    const auto Has = [&](SichuanPattern Id) {
        return std::ranges::any_of(Win->Patterns, [Id](auto P) {
            return P.PatternId == ToPatternID(Id);
        });
    };
    CHECK(Has(SichuanPattern::GoldenHook) == Hook);
    CHECK(Has(SichuanPattern::AllSimples));
    CHECK(Has(SichuanPattern::AllPungs258) == (O.AllPungs258 != 0));
    const bool OrdinaryPungs = !Hook && !O.AllPungs258;
    CHECK(Has(SichuanPattern::AllPungs) == OrdinaryPungs);
    CHECK(Win->Han == O.AllSimples + O.AllPungs258 + (Hook ? 2 : 0) + OrdinaryPungs);
}

TEST_CASE("Wall waits use the best Sichuan hand without winning-event bonuses", "[Sichuan]") {
    auto O = Quick();
    O.SelfDraw = Config::Tsumo::ExtraHan;
    O.MaxHan = 8;
    Board B(O);
    B.Prepare();
    B.G().GameInfo.WallIndex += B.G().GetNumRemainingTiles();
    B.Seat(2).bSkipped = B.Seat(3).bSkipped = true;
    B.Set(1, "14789m12456789p");
    // Drawing 7m offers both seven pairs and four chows in one suit.
    B.Set(0, "1122334455667m");
    const auto& W = B.G().GetWinMatcher();
    CHECK(W.GetWallGameScoreChanges({0}) == std::vector<int32>{16, -16, 0, 0});
    B.Set(0, "11223344556677m");
    const auto Win = W.ScoreWin(0);
    REQUIRE(Win);
    CHECK(Win->Han == 6); // Full flush, seven pairs, last tile and self-draw.
}

TEST_CASE("Sichuan immediate added Kong can be robbed before payment", "[Sichuan]") {
    Board B;
    B.Prepare();
    B.Set(0, "145789m34679s");
    B.Seat(0).Hand.Exposures = {{.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("111m")}};
    B.Set(1, "23m456m234789p44p");
    REQUIRE(B.Send({.Type = Event::Call,
                    .Player = 0,
                    .Tiles = ParseTilesSpec("1m"),
                    .Data = {static_cast<int32>(CallType::SemiOpenKong), 0}}));
    CHECK(B.G().Transcript.back().Type == Event::CallFirstPhase);
    const bool Rob = GENERATE(true, false);
    if (Rob) {
        REQUIRE(B.Call(1, CallType::Ron));
        CHECK(B.Seat(0).Hand.Exposures[0].Type == ExposureType::Pung);
        CHECK(B.G().GameInfo.PlayerPersistentStates[0].Score == -2);
        CHECK(B.G().NextDiscardPlayer == 2);
    } else {
        REQUIRE(B.Send({.Type = Event::Pass, .Player = 1}));
        CHECK(B.Seat(0).Hand.Exposures[0].Type == ExposureType::SemiOpenKong);
        CHECK(B.G().GameInfo.PlayerPersistentStates[0].Score == 3);
        CHECK(B.G().NextDiscardPlayer == 0);
        CHECK(B.G().GameInfo.WallIndexBack == 0);
    }
}

TEST_CASE("Sichuan Kong transfers and refunds balance for multiple Ron", "[Sichuan]") {
    auto O = Quick();
    O.bDeferWinScoreDisclosure = GENERATE(false, true);
    O.KongDealIn = GENERATE(Config::DealIn::Transfer, Config::DealIn::Keep, Config::DealIn::Refund);
    O.TransferRecipients = GENERATE(Config::MultipleRon::Split, Config::MultipleRon::Nearest,
                                    Config::MultipleRon::FullEach);
    O.bWholeKongChain = GENERATE(true, false);
    O.bReverseTransfersOnRefund = GENERATE(true, false);
    Board B(O);
    B.Prepare();
    B.Set(1, "23m456m234789p44p");
    B.Set(3, "23m456m234789p33p");
    auto& G = B.G();
    auto& W = G.GetWinMatcher();
    auto Add = [&](CallType Type, bool Drawn) {
        FTranscriptEvent E{.Type = Event::Call,
                           .Player = 0,
                           .Data = {static_cast<int32>(Type)},
                           .bIsLastPickedTile = Drawn};
        W.ScoreCall(E);
        G.RecordEventAndScore(E);
        G.Transcript.push_back({.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("1m")});
    };
    Add(CallType::ConcealedKong, false);
    G.Transcript.push_back({.Type = Event::CallFirstPhase,
                            .Player = 0,
                            .Data = {static_cast<int32>(CallType::SemiOpenKong), 0}});
    Add(CallType::SemiOpenKong, true);
    REQUIRE(G.GameInfo.PlayerPersistentStates[0].Score == 9);
    REQUIRE(B.Discard());
    REQUIRE(B.Call(3, CallType::Ron));
    REQUIRE(B.Call(1, CallType::Ron));
    std::vector<int32> Kong{9, -3, -3, -3};
    const int Amount = O.bWholeKongChain ? 9 : 3;
    if (O.KongDealIn == Config::DealIn::Refund)
        Kong = O.bWholeKongChain ? std::vector<int32>(4) : std::vector<int32>{6, -2, -2, -2};
    if (O.KongDealIn == Config::DealIn::Transfer) {
        const int A =
            O.TransferRecipients == Config::MultipleRon::Split ? (Amount + 1) / 2 : Amount;
        const int B = O.TransferRecipients == Config::MultipleRon::Nearest ? 0 : A;
        Kong[0] -= A + B;
        Kong[1] += A;
        Kong[3] += B;
    }
    std::vector<int32> Public{9, -3, -3, -3};
    for (const auto& E : static_cast<RecordingServer&>(*B.System.Server).SeatZeroEvents) {
        if (E.Type == Event::Win)
            CHECK(E.ScoreChanges.empty() == O.bDeferWinScoreDisclosure);
        if (E.Type == Event::Call)
            for (std::size_t P = 0; P < E.ScoreChanges.size(); ++P)
                Public[P] += E.ScoreChanges[P];
    }
    CHECK(Public == Kong);
    // Only the two active players participate in the wall check.
    B.Set(0, "14789m12456789p");
    B.Set(2, "14789m12456789p");
    const auto Refund = W.GetWallGameScoreChanges({});
    const std::array Ron{-4, 2, 0, 2}; // Ron immediately after Kong
    const bool Final = !O.bReverseTransfersOnRefund && O.KongDealIn == Config::DealIn::Transfer;
    for (int P = 0; P < 4; ++P) {
        CHECK(G.GameInfo.PlayerPersistentStates[P].Score == Kong[P] + Ron[P]);
        CHECK(Kong[P] + Refund[P] == (Final ? Kong[P] - (O.bWholeKongChain ? 0 : P ? -2 : 6) : 0));
    }
}

TEST_CASE("Sichuan temporary HuriTen compares different winning tiles and resets on draw",
          "[Sichuan]") {
    auto O = Quick();
    O.HuriTen = GENERATE(Config::RecentRound::Disabled, Config::RecentRound::EqualOrLowerHan,
                         Config::RecentRound::AllWins);
    Board B(O);
    B.Prepare();
    B.Set(2, "45m666m222555p77p");
    SichuanWinMatcher W(B.G(), O);
    const FTranscriptEvent Three{
        .Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("3m")};
    const FTranscriptEvent Six{.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("6m")};
    auto& Log = B.G().Transcript;
    Log.push_back(Three);
    REQUIRE(W.IsRonAllowed(2));
    W.BeforeEvent({.Type = Event::Pick, .Player = 1}, {});
    CHECK(W.IsRonAllowed(2) == (O.HuriTen == Config::RecentRound::Disabled));
    Log.push_back(Six);
    CHECK(W.IsRonAllowed(2) == (O.HuriTen != Config::RecentRound::AllWins));
    W.BeforeEvent({.Type = Event::Pick, .Player = 3}, {});
    Log.push_back(Three);
    CHECK(W.IsRonAllowed(2) == (O.HuriTen == Config::RecentRound::Disabled));
    W.BeforeEvent({.Type = Event::Pick, .Player = 2}, {});
    CHECK(W.IsRonAllowed(2));
}

TEST_CASE("Sichuan big hans increase each eligible pattern but leave Roots alone", "[Sichuan]") {
    auto O = Quick();
    O.MaxHan = 10;
    O.BigHans = GENERATE(Config::BigHan::Disabled, Config::BigHan::HandPatterns,
                         Config::BigHan::IncludeSituational);
    Board B(O);
    B.Prepare();
    B.Set(0, "333555m66688s");
    B.Seat(0).Hand.Exposures = {
        {.Type = ExposureType::ConcealedKong, .Tiles = ParseTilesSpec("4444m")}};
    B.G().Transcript = {
        {.Type = Event::Call, .Player = 0, .Data = {static_cast<int32>(CallType::ConcealedKong)}},
        {.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("8s")}};
    auto Win = B.G().GetWinMatcher().ScoreWin(0);
    REQUIRE(Win);
    const int Expected = O.BigHans == Config::BigHan::Disabled       ? 3
                         : O.BigHans == Config::BigHan::HandPatterns ? 4
                                                                     : 5;
    CHECK(Win->Han == Expected);
    CHECK(Win->BaseScore == (1 << Expected) + 1);
}

TEST_CASE("Sichuan opening win bonuses and optional hand patterns", "[Sichuan]") {
    auto O = Quick();
    O.ConcealedHand = 1;
    O.AllSimples = 1;
    O.bEarthlyOnFirstDiscard = GENERATE(false, true);
    Board B(O);
    B.Prepare();
    const auto& W = B.G().GetWinMatcher();
    B.Set(0, "234567m34567855p");
    B.G().Transcript.back().Tiles = B.Seat(0).Hand.PureHand;
    REQUIRE(W.ScoreWin(0));
    CHECK(W.ScoreWin(0)->Han == 5);
    B.Set(1, "23m456m234789p44p");
    B.G().Transcript.push_back(
        {.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m")});
    B.Seat(0).Discards.Tiles = ParseTilesSpec("1m");
    REQUIRE(W.ScoreWin(1));
    CHECK(W.ScoreWin(1)->Han == (O.bEarthlyOnFirstDiscard ? 3 : 1));
    B.G().Transcript.push_back({.Type = Event::Pick, .Player = 1, .Tiles = ParseTilesSpec("1m")});
    B.Seat(1).Hand.PureHand.push_back(B.G().Transcript.back().Tiles[0]);
    REQUIRE(W.ScoreWin(1));
    CHECK(W.ScoreWin(1)->Han == 3);
}

TEST_CASE("Sichuan delayed added Kong scores separately and skips earlier winners", "[Sichuan]") {
    auto O = Quick();
    O.DelayedAddedKong = GENERATE(0, 4);
    Board B(O);
    B.Prepare();
    B.Set(0, "145789m34679s");
    B.Seat(0).Hand.Exposures = {{.Type = ExposureType::Pung, .Tiles = ParseTilesSpec("111m")}};
    B.Seat(2).bSkipped = true;
    B.G().Transcript.back().Tiles = ParseTilesSpec("9s");
    REQUIRE(B.Send({.Type = Event::Call,
                    .Player = 0,
                    .Tiles = ParseTilesSpec("1m"),
                    .Data = {static_cast<int32>(CallType::SemiOpenKong), 0}}));
    const auto& Scores = B.G().GameInfo.PlayerPersistentStates;
    CHECK(Scores[0].Score == 2 * O.DelayedAddedKong);
    CHECK(Scores[1].Score == -O.DelayedAddedKong);
    CHECK(Scores[2].Score == 0);
    CHECK(Scores[3].Score == -O.DelayedAddedKong);
}

TEST_CASE("Sichuan bots pass a cheap early Ron only while the wait is live", "[Sichuan][AI]") {
    auto O = Quick();
    O.SelfDraw = Config::Tsumo::ExtraHan;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    SichuanMahjongPlayer View(O, Client);
    auto& Info = View.GameInfo;
    Info.PlayerStates.resize(4);
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    Info.TotalNumTiles = 108;
    Info.TotalRetainTiles = 0;
    Info.WallIndex = 53;
    Info.PlayerStates[0].Hand.PureHand = ParseTilesSpec("123456m23467s11s");
    View.Transcript = {{.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("5s")}};
    auto& River = Info.PlayerStates[3].Discards;
    River.Tiles = ParseTilesSpec("5s");
    bool ExpectPass = false;
    SECTION("Early, seven copies left") { ExpectPass = true; }
    SECTION("Only one copy left") { River.Tiles = ParseTilesSpec("5558885s"); }
    SECTION("Last few draws") { Info.WallIndex = 102; }
    SECTION("One opponent remaining") {
        Info.PlayerStates[1].bSkipped = Info.PlayerStates[2].bSkipped = true;
    }
    River.TileOrientations.resize(River.Tiles.size(), TileOrientation::Normal);
    View.UpdateAllowedCalls();
    REQUIRE(View.GetWinMatcher().ScoreWin(0));
    const auto Action = SichuanAI::Choose(View, 0, MahjongFrontend::Command::ReadyForCall, O);
    REQUIRE(Action);
    if (ExpectPass)
        CHECK(Action->Type == Event::Pass);
    else {
        REQUIRE(Action->Type == Event::Call);
        CHECK(Action->Data.front() == static_cast<int32>(CallType::Ron));
    }
}

TEST_CASE("A live fourth copy makes passing Ron more attractive at the han cap", "[Sichuan][AI]") {
    auto O = Quick();
    O.SelfDraw = Config::Tsumo::ExtraHan;
    O.MaxHan = 0;
    O.ConcealedKong = GENERATE(0, 2);
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    SichuanMahjongPlayer View(O, Client);
    auto& Info = View.GameInfo;
    Info.PlayerStates.resize(4);
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    Info.TotalNumTiles = 108;
    Info.TotalRetainTiles = 0;
    Info.WallIndex = 53;
    Info.PlayerStates[0].Hand.PureHand = ParseTilesSpec("111456m23467s11s");
    View.Transcript = {{.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("5s")}};
    const bool Live = GENERATE(false, true);
    auto& River = Info.PlayerStates[3].Discards;
    River.Tiles = ParseTilesSpec(Live ? "5s" : "1m5s");
    River.TileOrientations.resize(River.Tiles.size(), TileOrientation::Normal);
    View.UpdateAllowedCalls();
    const auto Action = SichuanAI::Choose(View, 0, MahjongFrontend::Command::ReadyForCall, O);
    REQUIRE(Action);
    CHECK((Action->Type == Event::Pass) == (Live && O.ConcealedKong > 0));
}

TEST_CASE("Sichuan bots defend between tenpai discards and respect suit exclusions", "[Sichuan][AI]") {
    auto O = Quick();
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    SichuanMahjongPlayer View(O, Client);
    View.NextDiscardPlayer = 0;
    auto& Info = View.GameInfo;
    Info.PlayerStates.resize(4);
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    const int Remaining = GENERATE(5, 32);
    Info.WallIndex = Info.GetNumRemainingTiles() - Remaining;
    auto& Self = Info.PlayerStates[0];
    Self.ExcludeSuit = 2;
    Self.Hand.PureHand = ParseTilesSpec("123456m123456s9m9s");
    auto& River = Info.PlayerStates[1].Discards;
    River.Tiles = ParseTilesSpec("99s");
    River.TileOrientations.resize(2, TileOrientation::Normal);
    const bool SafeMan = GENERATE(false, true);
    if (SafeMan)
        for (int P = 1; P < 4; ++P)
            Info.PlayerStates[P].ExcludeSuit = 0;
    const auto Action = SichuanAI::Choose(View, 0, MahjongFrontend::Command::ReadyForDiscard, O);
    REQUIRE(Action);
    // Three unseen 9m against one 9s. Only trade the better wait for
    // a safe discard when there is little time left to draw it.
    CHECK(Action->Tiles == ParseTilesSpec(SafeMan && Remaining == 5 ? "9m" : "9s"));
}

TEST_CASE("Sichuan bots clear the last forbidden tile before wall settlement", "[Sichuan][AI]") {
    auto O = Quick();
    O.bDeclareSuit = GENERATE(false, true);
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    SichuanMahjongPlayer View(O, Client);
    View.NextDiscardPlayer = 0;
    auto& Info = View.GameInfo;
    Info.PlayerStates.resize(4);
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    Info.WallIndex = Info.GetNumRemainingTiles() - 1;
    auto& Self = Info.PlayerStates[0];
    Self.Hand.PureHand = ParseTilesSpec("11245789m34679s1p");
    if (O.bDeclareSuit) {
        Self.ExcludeSuit = 2;
        for (int P = 1; P < 4; ++P)
            Info.PlayerStates[P].ExcludeSuit = 0; // A safe alternative to the unseen 1p.
    }
    const auto Action = SichuanAI::Choose(View, 0, MahjongFrontend::Command::ReadyForDiscard, O);
    REQUIRE(Action);
    CHECK(Action->Tiles == ParseTilesSpec("1p"));
}

struct DoublesPosition {
    Config O = Config::CompetitiveDoubles();
    MahjongClientSystem Client;
    SichuanMahjongPlayer View{O, Client};
    FGameInfo& Info = View.GameInfo;

    DoublesPosition() {
        Client.SelfPlayerIdx = 0;
        Info.PlayerStates.resize(4);
        Info.CommonData.PlayerSeats = {0, 1, 2, 3};
        Info.TotalNumTiles = 108;
        Info.TotalRetainTiles = 0;
        Info.WallIndex = 53;
    }

    void River(int P, std::string_view Spec) {
        auto& D = Info.PlayerStates[P].Discards;
        D.Tiles = ParseTilesSpec(Spec);
        D.TileOrientations.resize(D.Tiles.size(), TileOrientation::Normal);
    }

    void Pung(int P, std::string_view Spec) {
        Info.PlayerStates[P].Hand.Exposures.push_back(
            {.Type = ExposureType::Pung, .Tiles = ParseTilesSpec(Spec)});
    }

    FTranscriptEvent Decide(MahjongFrontend::Command Cmd, SichuanAI::Weights W = {}) {
        View.UpdateAllowedCalls();
        const auto Action = SichuanAI::Choose(View, 0, Cmd, O, W);
        REQUIRE(Action);
        return *Action;
    }
};

TEST_CASE("Doubles weighs a free Ron against the risk of paying twice", "[Sichuan][AI]") {
    DoublesPosition T;
    T.Info.PlayerStates[0].Hand.PureHand = ParseTilesSpec("123456m23467s11s");
    T.Info.WallIndex = 96;
    T.River(2, "5558885s");
    bool Pass = true;
    SECTION("Nearly dead wait and time for an enemy Tsumo") {
        Pass = false;
    }
    SECTION("A good wait still has value") {
        T.River(2, "5s");
    }
    SECTION("A poor wait early without a threat") {
        T.Info.WallIndex = 54;
    }
    SECTION("An opponent has opened three times") {
        T.Info.WallIndex = 65;
        T.Pung(1, "111p");
        T.Pung(1, "222p");
        T.Pung(1, "333p");
        Pass = false;
    }
    SECTION("Keep partner's kong money") {
        T.View.Transcript = {{.Type = Event::Call,
                              .Player = 2,
                              .Data = {static_cast<int32>(CallType::ConcealedKong)},
                              .ScoreChanges = {4, -4, 4, -4}},
                             {.Type = Event::Pick, .Player = 2}};
    }
    SECTION("Need a scoring win on the final deal") {
        T.Info.CommonData.TotalGameIndex = T.O.Deals;
        T.Info.PlayerPersistentStates[0].Score = -3;
    }
    SECTION("Stay ready for wall payments on the last discard") {
        T.Info.WallIndex = 108;
    }
    T.View.Transcript.push_back(
        {.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("5s")});
    REQUIRE(T.View.GetWinMatcher().ScoreWin(0));
    const auto Action = T.Decide(MahjongFrontend::Command::ReadyForCall);
    CHECK((Action.Type == Event::Pass) == Pass);
    if (!Pass)
        CHECK(Action.Data.at(0) == static_cast<int32>(CallType::Ron));
}

TEST_CASE("Doubles helps the partner even with defense disabled", "[Sichuan][AI]") {
    DoublesPosition T;
    T.View.NextDiscardPlayer = 0;
    T.View.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("9s")}};
    T.Info.PlayerStates[0].Hand.PureHand = ParseTilesSpec("111222333444m9p9s");
    const bool Dots = GENERATE(true, false);
    enum class Clue { Declaration, Exposures, Discards };
    const auto Hint = GENERATE(Clue::Declaration, Clue::Exposures, Clue::Discards);
    for (int P : {1, 3}) {
        if (Hint == Clue::Declaration) {
            T.Info.PlayerStates[P].ExcludeSuit =
                static_cast<int>(ParseTilesSpec(Dots ? "9p" : "9s").front().Suit);
        } else if (Hint == Clue::Exposures) {
            T.Pung(P, P == 1 ? "555m" : "666m");
            T.Pung(P, Dots ? (P == 1 ? "111s" : "222s") : (P == 1 ? "111p" : "222p"));
        } else {
            T.River(P, Dots ? "1245p" : "1245s");
        }
    }
    const auto Action = T.Decide(MahjongFrontend::Command::ReadyForDiscard, {.Caution = 0});
    CHECK(Action.Tiles == ParseTilesSpec(Dots ? "9p" : "9s"));
}

TEST_CASE("Doubles estimates only the undisclosed part of the team balance", "[Sichuan][AI]") {
    DoublesPosition T;
    T.Info.PlayerPersistentStates[0].Score = 3;
    T.Info.PlayerPersistentStates[2].Score = 3;
    auto& Log = T.View.Transcript;
    Log = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m")},
           {.Type = Event::Win, .Player = 2, .WinSourceIndex = 0}};
    T.View.WinSnapshot.emplace_back(T.Info, 1);
    CHECK(SichuanAI::EstimatedTeamScore(T.View, 0, T.O) == 3);
    T.Info.PlayerStates[2].bSkipped = true;
    Log.push_back({.Type = Event::Pick, .Player = 1});
    Log.push_back({.Type = Event::Win, .Player = 1, .WinSourceIndex = 2});
    T.View.WinSnapshot.emplace_back(T.Info, 3);
    // Only one active opponent pays the self-draw. A hidden hand is never inspected.
    CHECK(SichuanAI::EstimatedTeamScore(T.View, 0, T.O) == 1);
    auto& Before = T.View.WinSnapshot.back().first;
    Before.PlayerStates[1].Hand.PureHand = ParseTilesSpec("11223344556677m");
    CHECK(SichuanAI::EstimatedTeamScore(T.View, 0, T.O) == 1);
    Before.PlayerStates[2].bSkipped = false;
    CHECK(SichuanAI::EstimatedTeamScore(T.View, 0, T.O) == -1);
    Log.back().ScoreChanges = {-4, 4, -4, 4};
    CHECK(SichuanAI::EstimatedTeamScore(T.View, 0, T.O) == 3);
}

TEST_CASE("Doubles trades wait width for All Pungs when chasing", "[Sichuan][AI]") {
    DoublesPosition T;
    T.Info.CommonData.TotalGameIndex = T.O.Deals;
    T.View.NextDiscardPlayer = 0;
    T.View.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("8p")}};
    T.Pung(0, "111m");
    T.Pung(0, "222m");
    T.Pung(0, "333m");
    T.Info.PlayerStates[0].Hand.PureHand = ParseTilesSpec("66778p");
    const bool Behind = GENERATE(false, true);
    T.Info.PlayerPersistentStates[0].Score = Behind ? -5 : 0;
    const auto Action = T.Decide(MahjongFrontend::Command::ReadyForDiscard);
    CAPTURE(Action.Tiles.front().ToString(), Behind);
    CHECK(Action.Tiles == ParseTilesSpec(Behind ? "8p" : "7p"));
}

TEST_CASE("Doubles avoids ending the match short of the target", "[Sichuan][AI]") {
    DoublesPosition T;
    T.Info.PlayerStates[0].Hand.PureHand = ParseTilesSpec("123456m23467s11s");
    T.Info.PlayerStates[2].bSkipped = true;
    T.Info.CommonData.TotalGameIndex = T.O.Deals;
    T.Info.PlayerPersistentStates[0].Score = -3;
    T.View.Transcript = {{.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("5s")}};
    T.River(1, "5s");
    bool Pass = false;
    SECTION("Pass for a four-point self-draw") {
        Pass = true;
    }
    SECTION("A one-point win ties the match") {
        T.Info.PlayerPersistentStates[0].Score = -1;
    }
    SECTION("Finish quickly on an earlier deal") {
        --T.Info.CommonData.TotalGameIndex;
    }
    SECTION("No time to improve") {
        T.Info.WallIndex = 108;
    }
    const auto Action = T.Decide(MahjongFrontend::Command::ReadyForCall);
    CHECK((Action.Type == Event::Pass) == Pass);
}

TEST_CASE("Sichuan bots finish fixed matches using only filtered events", "[Sichuan]") {
    using Cmd = MahjongFrontend::Command;
    struct Prompt : MahjongFrontend {
        Cmd Pending = Cmd::None;
        void ProcessEvent(const FTranscriptEvent&) override {}
        void ProcessCommand(Cmd C) override {
            Pending = C;
        }
    };
    struct Router : MahjongServer {
        std::array<MahjongClientSystem, 4> Clients;
        void SendEvent(int32 P, const FTranscriptEvent& E) override {
            Clients[P].Player->ProcessEvent(E);
        }
    };
    auto O = Quick();
    O.bTeams = GENERATE(false, true);
    O.bExchangeThree = GENERATE(false, true);
    O.bDeclareSuit = GENERATE(false, true);
    O.bRequireExcludedSuitFirst = GENERATE(false, true);
    O.bDeferWinScoreDisclosure = GENERATE(false, true);
    O.Seed = 181 + 2 * O.bExchangeThree + O.bDeclareSuit;
    MahjongServerSystem S{std::make_unique<Router>(), {}};
    auto& Clients = static_cast<Router&>(*S.Server).Clients;
    for (int P = 0; P < 4; ++P) {
        auto& C = Clients[P];
        C.SelfPlayerIdx = P;
        C.Frontend = std::make_unique<Prompt>();
        C.Player = std::make_unique<SichuanMahjongPlayer>(O, C);
    }
    Match M(O, S);
    M.StartMatch();
    const auto Opening = M.Game->GameInfo.CommonData;
    int Deals = 0;
    for (int Step = 0; Step < 500 && !M.bMatchEnded; ++Step) {
        bool Moved = false;
        for (int P = 0; P < 4; ++P) {
            auto& C = Clients[P];
            auto& View = static_cast<SichuanMahjongPlayer&>(*C.Player);
            auto Command = std::exchange(static_cast<Prompt&>(*C.Frontend).Pending, Cmd::None);
            const auto Action = SichuanAI::Choose(View, P, Command, O);
            if (!Action)
                continue;
            CAPTURE(P, Step, O.bExchangeThree, O.bDeclareSuit, static_cast<int>(Command));
            if (Command == Cmd::ReadyForGameEnd && P == 0)
                ++Deals;
            REQUIRE(M.ProcessInput(P, *Action));
            Moved = true;
            break;
        }
        REQUIRE(Moved);
        const auto& Info = M.Game->GameInfo;
        int Total = 0;
        for (int P = 0; P < 4; ++P) {
            const auto& View = static_cast<SichuanMahjongPlayer&>(*Clients[P].Player);
            const auto& Client = View.GameInfo;
            REQUIRE(Client.WallIndex == Info.WallIndex);
            REQUIRE(Client.PlayerStates[P].Hand.PureHand == Info.PlayerStates[P].Hand.PureHand);
            REQUIRE(Client.PlayerStates[P].ExcludeSuit == Info.PlayerStates[P].ExcludeSuit);
            // Every seat, including the winner, sees Kong payments immediately.
            // Before settlement subtract only the undisclosed win payments.
            const bool Hidden = O.bDeferWinScoreDisclosure &&
                                View.Transcript.back().Type != Event::GameEnd;
            for (int I = 0; I < 4; ++I) {
                int Expected = Info.PlayerPersistentStates[I].Score;
                for (std::size_t W = 0; !M.bMatchEnded && W < M.Game->WinSnapshot.size(); ++W) {
                    const auto& [Before, Index] = M.Game->WinSnapshot[W];
                    const auto& Changes = M.Game->Transcript.at(Index).ScoreChanges;
                    const auto& Seen = View.Transcript.at(Index).ScoreChanges;
                    if (Hidden) {
                        REQUIRE(Seen.empty());
                        Expected -= Changes[I];
                    } else {
                        REQUIRE(Seen == Changes);
                        CHECK(View.WinSnapshot.at(W).first.PlayerPersistentStates[I].Score ==
                              Before.PlayerPersistentStates[I].Score);
                    }
                }
                REQUIRE(Client.PlayerPersistentStates[I].Score == Expected);
            }
            if (O.bTeams) {
                const auto Partner = O.Partner(Opening, P);
                REQUIRE(O.Partner(Info.CommonData, P) == Partner);
                REQUIRE(Client.PlayerPersistentStates[Partner].Score == Client.PlayerPersistentStates[P].Score);
            }
            Total += Info.PlayerPersistentStates[P].Score;
        }
        REQUIRE(Total == 0);
    }
    REQUIRE(M.bMatchEnded);
    CHECK(Deals == O.Deals);
}
} // namespace
