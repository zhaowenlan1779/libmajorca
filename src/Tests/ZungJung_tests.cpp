#include <algorithm>
#include "AI/ZungJungAI.h"
#include "Core/WinMatcher/ZungJungWinMatcher.h"
#include "Tests/CoreTestTable.h"

namespace {
using P = ZungJung::Pattern;
using X = ExposureType;

FTranscriptEvent Discard(int Id, std::string_view Tile) {
    return {.Type = Event::Discard, .Player = Id, .Tiles = ParseTilesSpec(Tile), .Data = {0}};
}

struct Board {
    MahjongClientSystem Client;
    ZungJungMahjongPlayer View;
    const WinMatcher& Matcher;
    explicit Board(ZungJungMahjongOptions O = {}) : View(O, Client), Matcher(View.GetWinMatcher()) {
        Client.SelfPlayerIdx = 0;
        View.GameInfo.PlayerStates.resize(4);
        View.GameInfo.CommonData.PlayerSeats = {0, 1, 2, 3};
        View.GameInfo.TotalNumTiles = 136;
        View.GameInfo.WallIndex = 60;
    }

    std::optional<WinningCombination> Win(std::string_view Spec, std::string_view Tile,
                                          bool Draw = false, std::vector<FExposure> Sets = {}) {
        FHand Hand{ParseTilesSpec(Spec), std::move(Sets)};
        SortHand(Hand);
        auto Source = Discard(3, Tile);
        if (Draw) {
            Source.Type = Event::Pick;
            Source.Player = 0;
        }
        View.Transcript = {Source};
        return Matcher.ScoreWin(0, Hand, Source.Tiles.front());
    }
    int Score(std::string_view Spec, std::string_view Tile, bool Draw = false,
              std::vector<FExposure> Sets = {}) {
        CAPTURE(Spec, Tile, Draw);
        const auto W = Win(Spec, Tile, Draw, std::move(Sets));
        REQUIRE(W);
        return W->BaseScore;
    }
    std::vector<int32> Pay(int Points) const {
        const auto Index = static_cast<int32>(View.Transcript.size()) - 1;
        return Matcher.CalculateScoreChanges(
            {.Type = Event::Win, .Player = 0, .WinSourceIndex = Index}, {.BaseScore = Points});
    }
};

TEST_CASE("Zung Jung Pin Hu has no pair, wait, concealment or method restriction", "[ZungJung]") {
    Board B;
    const std::vector<FExposure> Open{{X::Chow, ParseTilesSpec("123m")}};
    for (auto Tile : {"7z", "5m", "3p"})
        for (bool Draw : {false, true})
            CHECK(B.Score("456m345p678s77z", Tile, Draw, Open) == 5);
    CHECK(B.Score("123m456m345p678s11z", "1z") == 10);
    CHECK(B.Score("456s789p444p22s", "2s", false, Open) == 1);
    Board Strict({.bAllowChickenHand = false});
    CHECK_FALSE(Strict.Win("456s789p444p22s", "2s", false, Open));
    CHECK(Strict.Score("456m345p678s77z", "7z", false, Open) == 5);
}

TEST_CASE("Zung Jung compares complete interpretations and preserves the winning tile",
          "[ZungJung]") {
    Board B;
    CHECK(B.Score("112233m445566p77s", "7s") == 70);
    CHECK(B.Score("1111m44m225588p33s", "3s") == 30);
    CHECK(B.Score("1199m1199s1199p11z", "9m") == 130);
    CHECK(B.Score("19m19s19p11234567z", "7z") == 160);
    CHECK(B.Score("19m19s19p11234567z", "1z") == 160);
    CHECK(B.Score("222666m444p888s11p", "8s", true) == 160);
    CHECK(B.Score("222666m444p888s11p", "1p") == 160);
    CHECK(B.Score("222666m444p888s11p", "8s") == 65);
    CHECK(B.Score("11122233344455m", "5m", true) == 320);
    CHECK(B.Score("11123455678999m", "5m") == 480);
    CHECK(B.Score("11123455678999m", "1m") < 480);
    CHECK(B.Score("11112222333344m", "4m") == 480);
    const auto Winds = B.Win("11122233344455z", "5z");
    REQUIRE(Winds);
    CHECK(Winds->BaseScore == 400);
    REQUIRE(Winds->Patterns.size() == 1);
    CHECK(Winds->Patterns.front().PatternId == static_cast<int>(P::BigFourWinds));
    CHECK(B.Pay(400) == std::vector<int32>{1200, -25, -25, -1150});
}

TEST_CASE("Zung Jung scores event patterns on the original draw or discard", "[ZungJung]") {
    Board B;
    auto& Log = B.View.Transcript;
    auto& States = B.View.GameInfo.PlayerStates;
    States[0].Hand.PureHand = ParseTilesSpec("114477m225588p33s");
    Log = {{.Type = Event::Pick, .Player = 0, .Tiles = States[0].Hand.PureHand}};
    REQUIRE(B.Matcher.ScoreWin(0));
    CHECK(B.Matcher.ScoreWin(0)->BaseScore == 185);
    States[1].Hand.PureHand = ParseTilesSpec("114477m225588p3s");
    Log.push_back(Discard(0, "3s"));
    REQUIRE(B.Matcher.ScoreWin(1));
    CHECK(B.Matcher.ScoreWin(1)->BaseScore == 185);
    Log.front() = {.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("3s")};
    CHECK(B.Matcher.ScoreWin(1)->BaseScore == 30);
    B.View.GameInfo.WallIndex = 122;
    CHECK(B.Matcher.ScoreWin(1)->BaseScore == 40);
    auto& Hand = States[0].Hand;
    Hand.PureHand = ParseTilesSpec("456m345p678s77z");
    Hand.Exposures = {{X::ConcealedKong, ParseTilesSpec("1111m")}};
    Log = {
        {.Type = Event::Call, .Player = 0, .Data = {static_cast<int32>(CallType::ConcealedKong)}},
        {.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("7z")}};
    REQUIRE(B.Matcher.ScoreWin(0));
    CHECK(B.Matcher.ScoreWin(0)->BaseScore == 30);
    Log.pop_back();
    CHECK_FALSE(B.Matcher.IsTsumoAllowed(0));
    B.View.GameInfo.WallIndex = 60;
    Log = {{.Type = Event::CallFirstPhase,
            .Player = 0,
            .Tiles = ParseTilesSpec("3s"),
            .Data = {static_cast<int32>(CallType::SemiOpenKong)}}};
    CHECK(B.Matcher.IsRonAllowed(1));
    CHECK(B.Matcher.ScoreWin(1)->BaseScore == 40);
    Log.back().Data[0] = static_cast<int32>(CallType::ConcealedKong);
    CHECK_FALSE(B.Matcher.IsRonAllowed(1));
}

TEST_CASE("Zung Jung payments follow the winner's inclusive discard interval", "[ZungJung]") {
    Board B;
    auto& Log = B.View.Transcript;
    Log = {Discard(1, "7s"), Discard(0, "9m"), Discard(2, "4s"), Discard(3, "7s")};
    CHECK(B.Pay(1) == std::vector<int32>{3, -1, -1, -1});
    CHECK(B.Pay(25) == std::vector<int32>{75, -25, -25, -25});
    CHECK(B.Pay(26) == std::vector<int32>{78, -25, -25, -28});
    CHECK(B.Pay(80) == std::vector<int32>{240, -25, -25, -190});
    Log = {Discard(0, "9m"),
           Discard(1, "7s"),
           {.Type = Event::Call, .Player = 2},
           Discard(2, "7s"),
           Discard(3, "7s")};
    CHECK(B.Pay(70) == std::vector<int32>{210, -160, -25, -25});
    Log.erase(Log.begin());
    CHECK(B.Pay(70) == std::vector<int32>{210, -160, -25, -25});
    Log.back() = {.Type = Event::CallFirstPhase,
                  .Player = 3,
                  .Tiles = ParseTilesSpec("7s"),
                  .Data = {static_cast<int32>(CallType::SemiOpenKong)}};
    CHECK(B.Pay(70) == std::vector<int32>{210, -160, -25, -25});
    Log = {Discard(0, "7s"), Discard(1, "7s"), Discard(3, "7s")};
    CHECK(B.Matcher.IsRonAllowed(0));
    CHECK(B.Pay(70) == std::vector<int32>{210, -70, -70, -70});
    Board Custom({.PaymentThreshold = 10, .bSameTurnImmunity = false});
    Custom.View.Transcript = Log;
    CHECK(Custom.Pay(70) == std::vector<int32>{210, -10, -10, -190});
    Log = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("7s")}};
    CHECK(B.Pay(80) == std::vector<int32>{240, -80, -80, -80});
}
TEST_CASE("Zung Jung stacks independent series but only the best within a series", "[ZungJung]") {
    Board B;
    const auto Check = [&](std::string_view Spec, P Pattern, int Points) {
        CAPTURE(Spec, Pattern, Points);
        auto W = B.Win(Spec, Spec.substr(Spec.size() - 2));
        REQUIRE(W);
        const auto Id = static_cast<int>(Pattern);
        const auto Match = [&](const FPattern& V) {
            return V.PatternId == Id && V.BaseScore == Points;
        };
        CHECK(std::count_if(W->Patterns.begin(), W->Patterns.end(), Match) == 1);
    };
    Check("123456789m55577z", P::Straight, 40);
    Check("123456789m55577z", P::HalfFlush, 40);
    Check("123456789m34577m", P::FullFlush, 80);
    Check("123456m55566677z", P::SmallThreeDragons, 40);
    CHECK(B.Score("123456m55566677z", "7z") == 110);
    Check("123m55p555666777z", P::BigThreeDragons, 130);
    Check("123456m11122233z", P::SmallThreeWinds, 30);
    Check("123m55p111222333z", P::BigThreeWinds, 120);
    Check("123m11122233344z", P::SmallFourWinds, 320);
    Check("11223344556677z", P::AllHonors, 320);
    Check("222m333p456s789m55z", P::TwoConcealed, 5);
    Check("112233m456p789s55z", P::IdenticalSequences, 10);
    // With Ron on the pair, the concealed triplets beat three identical sequences.
    CHECK(B.Score("111222333m456p55z", "5z") == 135);
    Check("456p55z111222333m", P::ThreeIdenticalSequences, 120);
    Check("234456m345p678s22s", P::AllSimples, 5);
    Check("234m234p234678s55z", P::SimilarSequences, 35);
    Check("333m333p33s456789p", P::SmallSimilarTriplets, 30);
    Check("333m333p333s456p55z", P::SimilarTriplets, 120);
    Check("333444555m666p22s", P::ThreeConsecutive, 100);
    Check("333444555666m22s", P::FourConsecutive, 200);
    Check("123789m111p789s55z", P::HalfOutside, 40);
    Check("123789m111p789s99m", P::FullOutside, 50);
    Check("111999m111p999s11s", P::AllTerminals, 400);
    const std::vector<FExposure> Kongs{{X::OpenKong, ParseTilesSpec("1111m")},
                                       {X::ConcealedKong, ParseTilesSpec("3333p")},
                                       {X::SemiOpenKong, ParseTilesSpec("6666s")},
                                       {X::OpenKong, ParseTilesSpec("8888m")}};
    CHECK(B.Score("22p", "2p", false, Kongs) == 480);
    CHECK_FALSE(B.Win("23p", "3p", false, Kongs));
    CHECK(B.Score("456m22p", "2p", false, {Kongs[0], Kongs[1], Kongs[2]}) == 120);
    CHECK(B.Score("456m789s22p", "2p", false, {Kongs[0], Kongs[1]}) == 20);
}

TEST_CASE("Zung Jung bots distinguish legal open sequence waits from chicken hands",
          "[ZungJung][AI]") {
    ZungJungMahjongOptions Options{.bAllowChickenHand = false};
    Board B(Options);
    B.View.NextPickPlayer = 0;
    B.View.Transcript = {Discard(3, "1m")};
    auto& States = B.View.GameInfo.PlayerStates;
    States[3].Discards = {ParseTilesSpec("1m"), {TileOrientation::Normal}};
    bool Chow = false;
    SECTION("Open Pin Hu on a closed wait") {
        States[0].Hand.PureHand = ParseTilesSpec("23m456p789s44z68p1z");
        Chow = true;
    }
    SECTION("The same wait with a non-scoring triplet") {
        States[0].Hand.PureHand = ParseTilesSpec("23m555p789s44z68p1z");
    }
    SECTION("All copies of the waiting tile are visible") {
        States[0].Hand.PureHand = ParseTilesSpec("23m456p789s44z68p1z");
        States[2].Discards = {ParseTilesSpec("7777p"), std::vector<TileOrientation>(4)};
    }
    B.View.UpdateAllowedCalls();
    REQUIRE_FALSE(B.View.GetAllowedCalls().empty());
    const auto E = ZungJungAI::Choose(B.View, 0, MahjongFrontend::Command::ReadyForCall, Options);
    REQUIRE(E);
    if (Chow) {
        REQUIRE(E->Type == Event::Call);
        CHECK(E->Data.front() == static_cast<int>(CallType::Chow));
    } else {
        CHECK(E->Type == Event::Pass);
    }
}

TEST_CASE("Under the five-point minimum an open All Simples route can justify Chow",
          "[ZungJung][AI]") {
    ZungJungMahjongOptions Rules{.bAllowChickenHand = false};
    Board B(Rules);
    B.View.NextPickPlayer = 0;
    B.View.Transcript = {Discard(3, "2m")};
    auto& States = B.View.GameInfo.PlayerStates;
    States[3].Discards = {ParseTilesSpec("2m"), {TileOrientation::Normal}};
    States[0].Hand.PureHand = ParseTilesSpec("34m555p67s88m24p2s8p");
    B.View.UpdateAllowedCalls();
    const auto E = ZungJungAI::Choose(B.View, 0, MahjongFrontend::Command::ReadyForCall, Rules);
    REQUIRE(E);
    REQUIRE(E->Type == Event::Call);
    CHECK(E->Data.front() == static_cast<int>(CallType::Chow));
}

TEST_CASE("Zung Jung bots only take a late one-point wait when it can win", "[ZungJung][AI]") {
    for (const bool Allow : {false, true}) {
        CAPTURE(Allow);
        ZungJungMahjongOptions Rules{.bAllowChickenHand = Allow};
        Board B(Rules);
        B.View.GameInfo.WallIndex = 110;
        B.View.NextPickPlayer = 0;
        B.View.Transcript = {Discard(3, "1m")};
        auto& States = B.View.GameInfo.PlayerStates;
        States[3].Discards = {ParseTilesSpec("1m"), {TileOrientation::Normal}};
        // Chow 123m, discard East and wait on 7p. The concealed 555p
        // rules out All Sequences and there is no other scoring pattern.
        States[0].Hand.PureHand = ParseTilesSpec("23m555p789s44z68p1z");
        B.View.UpdateAllowedCalls();
        const auto E = ZungJungAI::Choose(B.View, 0, MahjongFrontend::Command::ReadyForCall, Rules);
        REQUIRE(E);
        CHECK(E->Type == (Allow ? Event::Call : Event::Pass));
    }
}

TEST_CASE("Zung Jung bots consider visible scoring patterns when discarding", "[ZungJung][AI]") {
    Board B;
    auto& V = B.View;
    V.NextDiscardPlayer = 0;
    auto& Hand = V.GameInfo.PlayerStates[0].Hand;
    const auto Choose = [&]() {
        V.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = {Hand.PureHand.back()}}};
        V.UpdateAllowedCalls();
        const auto E = ZungJungAI::Choose(V, 0, MahjongFrontend::Command::ReadyForDiscard, {});
        REQUIRE(E);
        REQUIRE(E->Type == Event::Discard);
        return E->Tiles;
    };
    SECTION("Keep the single-suit route when both discards preserve progress") {
        Hand.PureHand = ParseTilesSpec("1355678m55577z9p9m");
        CHECK(Choose() == ParseTilesSpec("9p"));
    }
    SECTION("With equal waits avoid feeding the opponent's exposed suit") {
        Hand.PureHand = ParseTilesSpec("567m567p123789s1m1p");
        auto& Opponent = V.GameInfo.PlayerStates[1].Hand;
        Opponent.Exposures = {{X::Chow, ParseTilesSpec("234p")}, {X::Chow, ParseTilesSpec("678p")}};
        CHECK(Choose() == ParseTilesSpec("1m"));
        Opponent.Exposures = {{X::Chow, ParseTilesSpec("234m")}, {X::Chow, ParseTilesSpec("678m")}};
        CHECK(Choose() == ParseTilesSpec("1p"));
    }
}

struct Match : ZungJungMahjongMatch {
    using CommonMahjongMatch::Game;
    using CommonMahjongMatch::ProcessInput;
    using CommonMahjongMatch::StartMatch;
    using ZungJungMahjongMatch::ZungJungMahjongMatch;
};

TEST_CASE("Zung Jung resolves claims in seat order and rotates after the deal", "[ZungJung]") {
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M({.Cycles = 1, .Seed = 19}, System);
    M.StartMatch();
    auto& G = *M.Game;
    CHECK(G.GetNumRemainingTiles() == 69);
    auto& Players = G.GameInfo.PlayerStates;
    const auto& Scores = G.GameInfo.PlayerPersistentStates;
    G.GameInfo.CommonData.PlayerSeats = {0, 1, 2, 3};
    G.NextDiscardPlayer = 2;
    G.NextPickPlayer = -1;
    G.Transcript = {Discard(3, "1m"),
                    Discard(0, "7s"),
                    Discard(1, "2s"),
                    {.Type = Event::Pick, .Player = 2, .Tiles = ParseTilesSpec("7s")}};
    for (auto& Player : Players)
        Player.Hand.PureHand = ParseTilesSpec("14789m14589s147p");
    Players[2].Hand.PureHand.push_back(ParseTilesSpec("7s").front());
    auto Throw = Discard(2, "7s");
    Throw.bIsLastPickedTile = true;
    const auto Ron = [&](int Player) {
        return M.ProcessInput(
            Player,
            {.Type = Event::Call, .Player = Player, .Data = {static_cast<int>(CallType::Ron)}});
    };
    SECTION("North wins ahead of South even when South answers first, and East pays") {
        Players[3].Hand.PureHand = ParseTilesSpec("112233m445566p7s");
        Players[1].Hand.PureHand = ParseTilesSpec("123456m123789p7s");
        REQUIRE(M.ProcessInput(2, Throw));
        REQUIRE(Ron(1));
        REQUIRE(Ron(3));
        CHECK(Scores[0].Score == -160);
        CHECK(Scores[1].Score == -25);
        CHECK(Scores[2].Score == -25);
        CHECK(Scores[3].Score == 210);
        const auto Win = std::find_if(G.Transcript.begin(), G.Transcript.end(),
                                      [](const auto& E) { return E.Type == Event::Win; });
        REQUIRE(Win != G.Transcript.end());
        CHECK(G.Transcript[Win->WinSourceIndex].Player == 2);
    }
    SECTION("Last discard allows no Pung, Chow, hand reveal or tenpai payments") {
        G.GameInfo.WallIndex += G.GetNumRemainingTiles();
        Players[3].Hand.PureHand = ParseTilesSpec("14789m14678s147p");
        Players[1].Hand.PureHand = ParseTilesSpec("14789m14779s147p");
        REQUIRE(M.ProcessInput(2, Throw));
        REQUIRE(G.Transcript.back().Type == Event::GameEnd);
        CHECK(G.Transcript.back().Data.front() == static_cast<int>(GameEndReason::WallGame));
        for (const auto& E : G.FullTranscript) {
            CHECK(E.Type != Event::WallGameDeclaration);
            CHECK(E.Type != Event::RevealHand);
        }
        for (const auto& State : Scores)
            CHECK(State.Score == 0);
    }
    SECTION("A concealed Kong after Chow draws once from the back without a payment") {
        Players[2].Hand.PureHand = ParseTilesSpec("1111m345p789s2z");
        Players[2].Hand.Exposures = {{X::Chow, ParseTilesSpec("456m")}};
        G.Transcript.push_back({.Type = Event::Call,
                                .Player = 2,
                                .Tiles = ParseTilesSpec("456m"),
                                .Data = {static_cast<int>(CallType::Chow)}});
        REQUIRE(M.ProcessInput(2, {.Type = Event::Call,
                                   .Player = 2,
                                   .Tiles = ParseTilesSpec("1111m"),
                                   .Data = {static_cast<int>(CallType::ConcealedKong), 0, 1}}));
        CHECK(Players[2].Hand.Exposures.back().Type == X::ConcealedKong);
        CHECK(Players[2].Hand.PureHand.size() == 8);
        CHECK(G.GameInfo.WallIndexBack == 1);
        CHECK(G.GetNumRemainingTiles() == 68);
        CHECK(G.NextDiscardPlayer == 2);
        for (const auto& State : Scores)
            CHECK(State.Score == 0);
        return;
    }
    SECTION("An added Kong is robbed before any replacement draw") {
        Players[2].Hand.PureHand = ParseTilesSpec("14789m1489s17p");
        Players[2].Hand.Exposures = {{X::Pung, ParseTilesSpec("111m")}};
        Players[3].Hand.PureHand = ParseTilesSpec("23m456m234789p44p");
        REQUIRE(M.ProcessInput(2, {.Type = Event::Call,
                                   .Player = 2,
                                   .Tiles = ParseTilesSpec("1m"),
                                   .Data = {static_cast<int>(CallType::SemiOpenKong), 0}}));
        REQUIRE(Ron(3));
        CHECK(Players[2].Hand.Exposures[0].Type == X::Pung);
        CHECK(G.GameInfo.WallIndexBack == 0);
        CHECK(Scores[3].Score == 60);
    }
    REQUIRE(G.Transcript.back().Type == Event::GameEnd);
    for (int I = 0; I < 4; ++I)
        REQUIRE(M.ProcessInput(I, {.Type = Event::GameEndOk, .Player = I}));
    CHECK(M.Game->GetStartingPlayer() == 1);
    CHECK(M.Game->GameInfo.CommonData.TotalGameIndex == 2);
    CHECK(M.Game->GameInfo.CommonData.GameRepeatIndex == 0);
}
} // namespace
