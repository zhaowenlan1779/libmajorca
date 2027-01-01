#include <catch2/generators/catch_generators.hpp>
#include "Core/Calls/Call.h"
#include "Core/Rules/TwoHandMCR.h"
#include "Tests/CoreTestTable.h"

namespace {
using P = MCRPatterns;
using X = ExposureType;
using Options = MCRPatternOptions;

int Points(const WinningCombination& W, P Fan) {
    int Value = 0;
    for (const auto& F : W.Patterns)
        if (F.PatternId == ToPatternID(Fan))
            Value += F.BaseScore;
    return Value;
}
FExposure Group(X Type, std::string_view Spec) {
    auto Tiles = ParseTilesSpec(Spec);
    return {.Type = Type, .Tiles = Tiles, .OriginalTiles = Tiles};
}
struct Board {
    MahjongClientSystem Client;
    MCRMahjongPlayer View;
    const WinMatcher& Matcher;
    explicit Board(MCRMahjongOptions O = {.MinimumPoints = 0})
        : View(O, Client), Matcher(View.GetWinMatcher()) {
        Client.SelfPlayerIdx = 0;
        View.GameInfo.PlayerStates.resize(4);
        View.GameInfo.CommonData.PlayerSeats = {0, 1, 2, 3};
        View.GameInfo.CommonData.SetIndex = 1;
        View.GameInfo.TotalNumTiles = 144;
        View.GameInfo.TotalRetainTiles = 0;
        View.GameInfo.WallIndex = 60;
    }
    std::optional<WinningCombination> Try(std::string_view Spec, std::string_view Tile,
                                          bool Draw = false, std::vector<FExposure> Sets = {},
                                          CallType Prior = CallType::None) {
        FHand Hand{ParseTilesSpec(Spec), std::move(Sets)};
        auto Last = ParseTilesSpec(Tile).front();
        SortHand(Hand);
        View.GameInfo.PlayerStates[0].Hand = Hand;
        View.Transcript.clear();
        if (Prior != CallType::None && Draw)
            View.Transcript.push_back(
                {.Type = Event::Call, .Player = 0, .Data = {static_cast<int32>(Prior)}});
        View.Transcript.push_back({.Type = Draw                      ? Event::Pick
                                           : Prior == CallType::None ? Event::Discard
                                                                     : Event::CallFirstPhase,
                                   .Player = Draw ? 0 : 3,
                                   .Tiles = {Last},
                                   .Data = {static_cast<int32>(Prior)}});
        return Matcher.ScoreWin(0, Hand, Last);
    }
    WinningCombination Score(std::string_view Spec, std::string_view Tile, bool Draw = false,
                             std::vector<FExposure> Sets = {}, CallType Prior = CallType::None) {
        CAPTURE(Spec, Tile, Draw);
        auto W = Try(Spec, Tile, Draw, std::move(Sets), Prior);
        REQUIRE(W);
        int Sum = 0;
        for (auto F : W->Patterns) {
            CHECK(MCRPatternName(F.PatternId) != "Unknown");
            Sum += F.BaseScore;
        }
        CHECK(Sum == W->BaseScore);
        return *W;
    }
};
TEST_CASE("MCR Seven Pairs interpretations and draw exclusions", "[MCR]") {
    for (auto Rules : {Options::China1998(), Options::MIL2025(), Options::World()}) {
        Board B({.Patterns = Rules});
        const bool Strict = Rules.MixedKongPoints == 0;
        CHECK(B.Score("11223344556677z", "7z").BaseScore == (Strict ? 24 : 88));
        CHECK(B.Score("445566m4455p4466s", "4s").BaseScore == (Strict ? 26 : 48));
        CHECK(B.Score("11223344556677z", "7z", true).BaseScore == (Strict ? 25
                                                                   : Rules.MixedKongPoints == 5
                                                                       ? 89
                                                                       : 92));
        const auto W = B.Score("111199m1199p1199s", "9s");
        CHECK(Points(W, P::TileHog) == 2);
        CHECK(Points(W, P::AllTerminals) == (Strict ? 0 : 64));
        CHECK_FALSE(Points(W, P::AllPungs));
        CHECK_FALSE(Points(W, P::SingleWait));
        CHECK(Points(B.Score("223344668888s66z", "6z"), P::AllGreen) == (Strict ? 0 : 88));
        CHECK(Points(B.Score("1199m1199s11p1122z", "2z"), P::AllTerminalsAndHonors) ==
              (Strict ? 0 : 32));
    }
    auto Rules = Options::China1998();
    Rules.SevenPairsExtensions.insert(P::AllHonors);
    Board B({.Patterns = Rules});
    CHECK(B.Score("11223344556677z", "7z").BaseScore == 88);
    CHECK(B.Score("445566m4455p4466s", "4s").BaseScore == 26);
}

TEST_CASE("MCR distinct forms, legal reuse and mandatory exclusions", "[MCR]") {
    Board B;
    const auto Straight = B.Score("123123456789m55p", "5p");
    CHECK(Points(Straight, P::PureStraight) == 16);
    CHECK(Points(Straight, P::PureDoubleChow) + Points(Straight, P::TwoTerminalChows) +
              Points(Straight, P::ShortStraight) ==
          1);
    const auto Double = B.Score("123456456m55p", "5p", false, {Group(X::Chow, "123m")});
    CHECK(Points(Double, P::PureDoubleChow) + Points(Double, P::ShortStraight) == 3);
    auto Quad = B.Score("111122223333m55p", "5p");
    CHECK(Points(Quad, P::QuadrupleChow) == 48);
    CHECK_FALSE(Points(Quad, P::TileHog));
    CHECK_FALSE(Points(Quad, P::PureTripleChow));
    auto High = B.Score("11122233344455m", "5m", true);
    CHECK(Points(High, P::FourConcealedPungs) == 64);
    CHECK(Points(High, P::FourPureShiftedPungs) == 48);
    CHECK_FALSE(Points(High, P::AllPungs));
    CHECK_FALSE(Points(High, P::PureTripleChow));
    auto Winds = B.Score("111222333z999m55p", "5p");
    CHECK(Points(Winds, P::BigThreeWinds) == 12);
    CHECK(Points(Winds, P::PungOfTerminalsOrHonors) == 1);
    CHECK(Points(Winds, P::SeatWind) == 2);
    CHECK(Points(Winds, P::PrevalentWind) == 2);
    auto Four = B.Score("11122233344455z", "5z");
    CHECK(Points(Four, P::BigFourWinds) == 88);
    CHECK_FALSE(Points(Four, P::PrevalentWind));
    CHECK_FALSE(Points(Four, P::SeatWind));
    CHECK_FALSE(Points(Four, P::PungOfTerminalsOrHonors));
    auto Orphans = B.Score("19m19s19p11234567z", "1z");
    CHECK(Orphans.BaseScore == 88);
    CHECK(Points(Orphans, P::ThirteenOrphans) == 88);
}
TEST_CASE("MCR knitted hands, ordinary pair and winning placement", "[MCR]") {
    Board B;
    auto Greater = B.Score("147m258p3s1234567z", "7z");
    CHECK(Points(Greater, P::GreaterHonorsAndKnittedTiles) == 24);
    CHECK_FALSE(Points(Greater, P::AllTypes));
    auto Lesser = B.Score("147m258p369s12345z", "5z");
    CHECK(Points(Lesser, P::LesserHonorsAndKnittedTiles) == 12);
    CHECK(Points(Lesser, P::KnittedStraight) == 12);
    auto Knitted = B.Score("147m258p369s77p", "7p", false, {Group(X::Chow, "123s")});
    CHECK(Points(Knitted, P::KnittedStraight) == 12);
    CHECK(Points(Knitted, P::AllChows) == 2);
    CHECK(Points(Knitted, P::SingleWait) == 1);
    auto Closed = B.Score("147m258p369s123p55z", "2p");
    CHECK(Points(Closed, P::ClosedWait) == 1);
    CHECK_FALSE(Points(Closed, P::AllChows));
    CHECK_FALSE(B.Try("147m258p368s12345z", "5z"));
    CHECK_FALSE(B.Try("147m258p369s11234z", "4z"));
}

TEST_CASE("MCR MIL rulings where the reference calculators disagree", "[MCR]") {
    Board B(MCRMahjongOptions::MIL2025());
    SECTION("The fourth pung must continue the sequence") {
        auto W = B.Score("22233344466688s", "2s");
        CHECK(W.BaseScore == 162);
        CHECK(Points(W, P::PureShiftedPungs) == 24);
        CHECK_FALSE(Points(W, P::FourPureShiftedPungs));
    }
    SECTION("The winning tile can finish the pair as well as the knitted straight") {
        auto W = B.Score("112347m25888p369s", "8p");
        CHECK(W.BaseScore == 17);
        CHECK(Points(W, P::KnittedStraight) == 12);
        CHECK(Points(W, P::SingleWait) == 1);
    }
    SECTION("Last Tile Draw absorbs Self-Drawn even for special hands") {
        B.View.GameInfo.WallIndex = 144;
        auto W = B.Score("19m19p19s11234567z", "3z", true);
        CHECK(W.BaseScore == 96);
        CHECK(Points(W, P::LastTileDraw) == 8);
        CHECK_FALSE(Points(W, P::SelfDrawn));
    }
}

TEST_CASE("MCR kong and concealed pung accounting", "[MCR]") {
    auto Open = Group(X::OpenKong, "1111m"), Hidden = Group(X::ConcealedKong, "2222s");
    auto Other = Group(X::ConcealedKong, "4444p");
    for (auto O : {Options::China1998(), Options::MIL2025(), Options::World()}) {
        Board B({.Patterns = O, .MinimumPoints = 0});
        auto W = B.Score("123p567s99m", "9m", false, {Open, Hidden});
        CHECK(Points(W, P::MixedKongs) == O.MixedKongPoints);
        CHECK(Points(W, P::ConcealedKong) == (O.MixedKongPoints ? 0 : 2));
        CHECK(Points(W, P::MeldedKong) == (O.MixedKongPoints ? 0 : 1));
        W = B.Score("123p567s99m", "9m", false, {Hidden, Other});
        CHECK(Points(W, P::TwoConcealedKongs) == O.TwoConcealedKongPoints);
        CHECK_FALSE(Points(W, P::TwoConcealedPungs));
        W = B.Score("333p99m", "9m", false, {Open, Hidden, Other});
        CHECK(Points(W, P::ThreeKongs) == 32);
        CHECK(Points(W, P::ThreeConcealedPungs) == 16);
        CHECK(Points(W, P::TwoConcealedKongs) == (O.bAddConcealedKongBonuses ? 8 : 0));
        W = B.Score("99m", "9m", false, {Open, Hidden, Other, Group(X::OpenKong, "5555z")});
        CHECK(Points(W, P::FourKongs) == 88);
        CHECK_FALSE(Points(W, P::SingleWait));
        CHECK_FALSE(Points(W, P::AllPungs));
    }
}

TEST_CASE("MCR event points and flower minimum", "[MCR]") {
    Board B;
    const auto Open = Group(X::Chow, "123m");
    const auto Flowers = Group(X::Flowers, "12345678f");
    auto W = B.Score("456p234s678s44z", "6s", false, {Open, Flowers});
    CHECK(Points(W, P::ChickenHand) == 8);
    CHECK(W.BaseScore == 16);
    CHECK(Points(W, P::FlowerTiles) == 8);
    CHECK(Points(B.Score("456p234s678s44z", "6s", true, {Open, Flowers}, CallType::Flower),
                 P::OutWithReplacementTile) == 0);
    CHECK(Points(B.Score("456p234s678s44z", "6s", false, {Open}, CallType::SemiOpenKong),
                 P::RobbingTheKong) == 8);
    B.View.GameInfo.WallIndex = 144;
    W = B.Score("456p234s678s44z", "6s", true, {Group(X::OpenKong, "1111m")}, CallType::OpenKong);
    CHECK(Points(W, P::LastTileDraw) == 8);
    CHECK(Points(W, P::OutWithReplacementTile) == 8);
    CHECK_FALSE(Points(W, P::SelfDrawn));
    CHECK(Points(B.Score("456p234s678s44z", "6s", false, {Open}), P::LastTileClaim) == 8);
    Board Strict({.MinimumPoints = 8, .BasePayment = 12});
    CHECK_FALSE(Strict.Try("456p234s678s44z", "4z", false, {Open, Flowers}));
    CHECK(Strict.Score("456p234s678s44z", "6s", false, {Open, Flowers}).BaseScore == 16);
    FTranscriptEvent Win{.Type = Event::Win, .Player = 0, .WinSourceIndex = 0};
    CHECK(Strict.Matcher.CalculateScoreChanges(Win, {.BaseScore = 10}) ==
          std::vector<int32>{46, -12, -12, -22});
    Strict.View.Transcript[0].Type = Event::Pick;
    CHECK(Strict.Matcher.CalculateScoreChanges(Win, {.BaseScore = 10}) ==
          std::vector<int32>{66, -22, -22, -22});
}

TEST_CASE("MCR rank, suit and set fans use the winning interpretation", "[MCR]") {
    Board B;
    struct Example {
        P Fan;
        int Value;
        const char* Hand;
        const char* Last;
    };
    const Example Cases[]{{P::BigThreeDragons, 88, "555666777z123m22p", "2p"},
                          {P::NineGates, 88, "11123455678999m", "5m"},
                          {P::SevenShiftedPairs, 88, "11223344556677p", "7p"},
                          {P::LittleFourWinds, 64, "11122233344z789m", "4z"},
                          {P::LittleThreeDragons, 64, "55566677z789m123p", "7z"},
                          {P::PureTerminalChows, 64, "11223355778899m", "5m"},
                          {P::FourPureShiftedChows, 32, "123345567789m88p", "8p"},
                          {P::AllEvenPungs, 24, "222m444s666888p44m", "4m"},
                          {P::FullFlush, 24, "11224455778899m", "9m"},
                          {P::MiddleTiles, 24, "445566m4455p4466s", "4m"},
                          {P::SevenPairs, 24, "112299m3377s4466p", "4p"},
                          {P::PureShiftedPungs, 24, "222333444m456s55p", "5p"},
                          {P::UpperTiles, 24, "778899m7788s7799p", "9p"},
                          {P::LowerTiles, 24, "112233m1122s1133p", "3p"},
                          {P::ThreeSuitedTerminalChows, 16, "123789m123789s55p", "5p"},
                          {P::PureShiftedChows, 16, "123234345m789p33s", "3s"},
                          {P::AllFives, 16, "345m456s567p555s55m", "5p"},
                          {P::TriplePung, 16, "333m333p333s777z22p", "2p"},
                          {P::UpperFour, 12, "667788m6699s6677p", "7p"},
                          {P::LowerFour, 12, "112233m1144s2244p", "4s"},
                          {P::MixedStraight, 8, "123m456p789s333z11s", "1s"},
                          {P::ReversibleTiles, 8, "11223344p225588s", "8s"},
                          {P::MixedTripleChow, 8, "123m123p123s777z88s", "8s"},
                          {P::MixedShiftedPungs, 8, "222m333p444s567m22s", "2s"},
                          {P::AllPungs, 6, "222m555p999s333p22s", "2m"},
                          {P::HalfFlush, 6, "222m555m999m333z22z", "2m"},
                          {P::MixedShiftedChows, 6, "234m345p456s111z22s", "2s"},
                          {P::AllTypes, 6, "123m456s234p111z55z", "5z"},
                          {P::TwoDragonPungs, 6, "555666z123s567p44m", "4m"},
                          {P::OutsideHand, 4, "123m789s999p111z55z", "5z"},
                          {P::DragonPung, 2, "123m789s222p555z11z", "1z"},
                          {P::ConcealedHand, 2, "123m789s222p555z11z", "1z"},
                          {P::DoublePung, 2, "123m789s222p222s11z", "1z"},
                          {P::TwoConcealedPungs, 2, "123m789s222p555z11z", "1z"},
                          {P::AllSimples, 2, "234m456s678p555m44s", "4s"},
                          {P::MixedDoubleChow, 1, "123m123p678s555z44s", "4s"},
                          {P::TwoTerminalChows, 1, "123789m678s555z44s", "4s"},
                          {P::OneVoidedSuit, 1, "123789m678s555z44s", "4s"},
                          {P::NoHonors, 1, "222m345s789p567m44s", "4s"},
                          {P::EdgeWait, 1, "123m456p678s555z44s", "3m"}};
    for (auto& T : Cases) {
        CAPTURE(T.Hand, T.Last, MCRPatternName(ToPatternID(T.Fan)));
        auto W = B.Score(T.Hand, T.Last);
        CHECK(Points(W, T.Fan) == T.Value);
        if (T.Fan != P::ConcealedHand)
            CHECK_FALSE(Points(B.Score("19m19s19p11234567z", "1z"), T.Fan));
    }
    auto Forced = B.Score("112233m456s55p", "1m", false, {Group(X::Chow, "123m")});
    CHECK(Points(Forced, P::PureTripleChow) == 24);
    CHECK_FALSE(Points(Forced, P::PureShiftedPungs));
    auto W = B.Score("11z", "1z", false,
                     {Group(X::OpenKong, "2222m"), Group(X::OpenKong, "6666p"),
                      Group(X::Chow, "456m"), Group(X::Pung, "555z")});
    CHECK(Points(W, P::MeldedHand) == 6);
    CHECK_FALSE(Points(W, P::SingleWait));
    CHECK(Points(W, P::TwoMeldedKongs) == 4);
    CHECK_FALSE(Points(W, P::MeldedKong));
}

TEST_CASE("MCR waits include a hypothetical fifth copy and distinguish the last visible copy",
          "[MCR]") {
    Board B;
    const auto W = B.Score("11112344m456p678s", "4m");
    CHECK_FALSE(Points(W, P::SingleWait));
    FHand Waiting{ParseTilesSpec("1111234m456p678s")};
    SortHand(Waiting);
    CHECK(B.Matcher.GetWaitingTilesInForm(Waiting) == ParseTilesSpec("14m"));
    auto& Pile = B.View.GameInfo.PlayerStates[2].Discards;
    Pile.Tiles = ParseTilesSpec("333m");
    Pile.TileOrientations.assign(3, TileOrientation::Normal);
    CHECK(Points(B.Score("123m456p678s555z44s", "3m", true), P::LastTile) == 4);
    Pile.TileOrientations.front() = TileOrientation::Taken;
    CHECK_FALSE(Points(B.Score("123m456p678s555z44s", "3m", true), P::LastTile));
    CHECK(Points(B.Score("123m456p678s555z44s", "3m", true), P::FullyConcealedHand) == 4);
    CHECK(Points(B.Score("456p234s678s44z", "6s", true, {Group(X::Chow, "123m")}), P::SelfDrawn) ==
          1);
}

TEST_CASE("MCR mutually exclusive terminal, wind and kong bonuses", "[MCR]") {
    for (auto O : {Options::China1998(), Options::MIL2025(), Options::World()}) {
        Board B({.Patterns = O, .MinimumPoints = 0});
        const auto W = B.Score("11123455678999m", "5m");
        CHECK(Points(W, P::PungOfTerminalsOrHonors) == (O.bNineGatesExtraTerminal ? 1 : 0));
        CHECK_FALSE(Points(W, P::FullFlush));
        CHECK_FALSE(Points(B.Score("11123455678999m", "1m"), P::NineGates));
        auto T = B.Score("111999m111999p11s", "1s");
        CHECK(Points(T, P::DoublePung) == (O.bTerminalsDoublePung ? 4 : 0));
        CHECK_FALSE(Points(T, P::OutsideHand));
        CHECK_FALSE(Points(T, P::AllPungs));
        T = B.Score("111999m111p111s99s", "9s");
        CHECK(Points(T, P::TriplePung) == (O.bTerminalsTriplePung ? 16 : 0));
        auto Green = B.Score("222333444888s66z", "6z");
        CHECK(Points(Green, P::HalfFlush) == (O.bGreenHalfFlush ? 6 : 0));
    }
}

struct Match : MCRMahjongMatch {
    using CommonMahjongMatch::Game;
    using CommonMahjongMatch::ProcessInput;
    using CommonMahjongMatch::StartMatch;
    using MCRMahjongMatch::MCRMahjongMatch;

    void PassFlowers() {
        for (int i = 0; Game->IsOpeningFlowers(); ++i) {
            REQUIRE(i < 4);
            const int P = Game->NextDiscardPlayer;
            REQUIRE(ProcessInput(P, {.Type = Event::Pass, .Player = P}));
        }
    }
};

FTranscriptEvent ReplaceFlower(int Player, FTile Tile) {
    return {
        .Type = Event::Call,
        .Player = Player,
        .Tiles = {Tile},
        .Data = {static_cast<int32>(CallType::Flower), static_cast<int32>(Tile.Suit), Tile.Rank}};
}

TEST_CASE("MCR declarations must fit one legal interpretation", "[MCR][Declare]") {
    Board B({.bDeclarePatterns = true});
    const auto& Matcher = static_cast<const MCRWinMatcher&>(B.Matcher);
    auto Prepare = [&](std::string_view Spec, std::string_view Tile, std::vector<FExposure> Sets = {}) {
        auto& Hand = B.View.GameInfo.PlayerStates[0].Hand;
        Hand = {ParseTilesSpec(Spec), std::move(Sets)};
        B.View.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec(Tile)},
                             {.Type = Event::Call, .Player = 0,
                              .Data = {static_cast<int32>(CallType::Tsumo)}, .WinSourceIndex = 0}};
    };
    auto Claim = [&](std::initializer_list<P> Fans) {
        std::vector<int32> Ids;
        for (auto Fan : Fans)
            Ids.push_back(ToPatternID(Fan));
        return Matcher.ScoreDeclaration(Ids);
    };
    SECTION("Menus start with the common one-point patterns") {
        const auto Menu = Matcher.PatternMenu();
        REQUIRE_FALSE(Menu.empty());
        CHECK(Menu.front().BaseScore == 1);
        CHECK(Menu.back().BaseScore == 88);
        CHECK(std::ranges::is_sorted(Menu, {}, &FPattern::BaseScore));
    }
    SECTION("Only repeatable patterns allow extra copies") {
        CHECK(Matcher.MaxDeclarations(ToPatternID(P::LowerFour)) == 1);
        CHECK(Matcher.MaxDeclarations(ToPatternID(P::FlowerTiles)) == 1);
        CHECK(Matcher.MaxDeclarations(ToPatternID(P::ShortStraight)) == 2);
        CHECK(Matcher.MaxDeclarations(ToPatternID(P::DragonPung)) == 3);
        CHECK(Matcher.MaxDeclarations(ToPatternID(P::TileHog)) == 3);
        CHECK(Matcher.MaxDeclarations(ToPatternID(P::PungOfTerminalsOrHonors)) == 4);
        CHECK(Matcher.MaxDeclarations(ToPatternID(P::TwoConcealedKongs)) == 2);
        Board Older(MCRMahjongOptions::China1998());
        CHECK(static_cast<const MCRWinMatcher&>(Older.Matcher).MaxDeclarations(
                  ToPatternID(P::TwoConcealedKongs)) == 1);
    }
    SECTION("Underclaiming and exclusion") {
        Prepare("123123m123p123s11s", "1s", {Group(X::Flowers, "123f")});
        REQUIRE(Claim({P::LowerFour}));
        CHECK(Claim({P::LowerFour})->BaseScore == 12);
        CHECK(Claim({P::LowerTiles})->BaseScore == 24);
        CHECK_FALSE(Claim({P::LowerFour, P::LowerTiles}));
        const std::array Names{ToPatternID(P::LowerFour), ToPatternID(P::LowerTiles),
                               ToPatternID(P::PureDoubleChow), ToPatternID(P::PureDoubleChow),
                               ToPatternID(P::FlowerTiles)};
        CHECK(Matcher.RejectedDeclarations(Names) == std::vector<int32>{1, 3});
        CHECK_FALSE(Claim({P::LowerFour, P::NoHonors}));
        CHECK_FALSE(Claim({P::ChickenHand}));
        CHECK_FALSE(Claim({P::UpperFour}));
        CHECK_FALSE(Claim({P::LowerFour, P::LowerFour}));
        REQUIRE(Claim({}));
        CHECK(Claim({})->BaseScore == 0);
        CHECK_FALSE(Claim({P::FlowerTiles, P::FlowerTiles}));
        CHECK_FALSE(Matcher.ScoreDeclaration(std::array<int32, 1>{-1}));
        auto Flowers = Claim({P::LowerFour, P::FlowerTiles});
        REQUIRE(Flowers);
        CHECK(Flowers->BaseScore == 15);
        auto Low = Claim({P::FullyConcealedHand, P::FlowerTiles, P::OneVoidedSuit});
        CHECK_FALSE(Low);
        Low = Claim({P::FullyConcealedHand, P::FlowerTiles, P::NoHonors});
        REQUIRE(Low);
        CHECK(Low->BaseScore == 8);
        CHECK_FALSE(Matcher.MeetsMinimum(*Low));
    }
    SECTION("The same relationship requires independent groups") {
        Prepare("123123456456m55p", "5p");
        auto Twice = Claim({P::PureDoubleChow, P::PureDoubleChow});
        REQUIRE(Twice);
        CHECK(Twice->BaseScore == 2);
        CHECK_FALSE(Claim({P::PureDoubleChow, P::PureDoubleChow, P::PureDoubleChow}));
        CHECK(Claim({P::ShortStraight, P::PureDoubleChow, P::PureDoubleChow}));
        CHECK_FALSE(Claim({P::ShortStraight, P::ShortStraight, P::PureDoubleChow,
                           P::PureDoubleChow}));
    }
    SECTION("Separate forms cannot be combined") {
        Prepare("11122233344455m", "5m");
        CHECK(Claim({P::AllPungs}));
        CHECK(Claim({P::PureTripleChow}));
        CHECK_FALSE(Claim({P::AllPungs, P::PureTripleChow}));
        CHECK(Claim({P::TwoConcealedPungs}));
        CHECK_FALSE(Claim({P::ThreeConcealedPungs, P::FourConcealedPungs}));
    }
    SECTION("Tile Hog may be claimed one copy at a time") {
        Prepare("111122223333m55p", "5p");
        const auto One = Claim({P::TileHog});
        const auto Three = Claim({P::TileHog, P::TileHog, P::TileHog});
        REQUIRE(One);
        REQUIRE(Three);
        CHECK(One->BaseScore == 2);
        CHECK(Three->BaseScore == 6);
        CHECK_FALSE(Claim({P::TileHog, P::TileHog, P::TileHog, P::TileHog}));
        CHECK_FALSE(Claim({P::TileHog, P::QuadrupleChow}));
    }
    SECTION("Bots can submit their automatic score") {
        Prepare("111122223333m55p", "5p", {Group(X::Flowers, "135f")});
        const auto Win = Matcher.ScoreDeclaration(Matcher.BestDeclaration());
        REQUIRE(Win);
        CHECK(Points(*Win, P::FlowerTiles) == 3);
        CHECK(Points(*Win, P::QuadrupleChow) == 48);
    }
}

TEST_CASE("MCR confirms the win before accepting names and settles only the declaration",
          "[MCR][Declare]") {
    const bool Draw = GENERATE(false, true);
    MCRMahjongOptions O{.Seed = 13, .MinimumPoints = GENERATE(0, 8), .bDeclarePatterns = true};
    const bool Prevent = GENERATE(false, true);
    if (Prevent)
        O.ChonboChanges.clear();
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M(O, System);
    M.StartMatch();
    M.PassFlowers();
    auto& G = *M.Game;
    auto& Info = G.GameInfo;
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    for (auto& S : Info.PlayerStates)
        S.Hand = {ParseTilesSpec("479m14789s1479p2z")};
    G.NextDiscardPlayer = 0;
    G.NextPickPlayer = -1;
    G.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("1s")}};
    const int Player = Draw ? 0 : 1;
    Info.PlayerStates[Player].Hand.PureHand = ParseTilesSpec("123123m123p123s1s");
    Info.PlayerStates[0].Hand.PureHand.push_back(ParseTilesSpec("1s").front());
    if (!Draw)
        REQUIRE(M.ProcessInput(0, {.Type = Event::Discard, .Player = 0,
                                   .Tiles = ParseTilesSpec("1s"), .Data = {0},
                                   .bIsLastPickedTile = true}));
    REQUIRE(M.ProcessInput(Player, {.Type = Event::Call, .Player = Player,
                                    .Data = {static_cast<int32>(Draw ? CallType::Tsumo : CallType::Ron)}}));
    REQUIRE(G.Transcript.back().Type == Event::Call);
    const auto Count = G.Transcript.size();
    const auto Submit = [&](int Who, P Fan) {
        return M.ProcessInput(Who, {.Type = Event::DeclarePatterns, .Player = Who,
                                     .Data = {ToPatternID(Fan)}});
    };
    CHECK_FALSE(M.ProcessInput(Player, {.Type = Event::Pass, .Player = Player}));
    CHECK_FALSE(Submit(2, P::LowerFour));
    CHECK_FALSE(Submit(Player, P::UpperFour));
    CHECK_FALSE(Submit(Player, P::DragonPung));
    CHECK(G.Transcript.size() == Count);
    CHECK(Info.PlayerPersistentStates[Player].Score == 0);
    CHECK_FALSE(Info.PlayerStates[Player].bDisqualified);
    SECTION("Valid underclaim") {
        REQUIRE(Submit(Player, P::LowerFour));
        REQUIRE(G.Transcript.back().Type == Event::GameEnd);
        REQUIRE(G.WinSnapshot.size() == 1);
        const auto& Snapshot = G.WinSnapshot.front();
        CHECK(G.Transcript[Snapshot.second].Data == std::vector<int32>{ToPatternID(P::LowerFour)});
        const auto Win = G.GetWinMatcher().ScoreWin(Player, &Snapshot);
        REQUIRE(Win);
        CHECK(Win->BaseScore == 12);
        CHECK(Info.PlayerPersistentStates[Player].Score == (Draw ? 60 : 36));
        CHECK_FALSE(Submit(Player, P::LowerTiles));
    }
    SECTION("Empty and one-point declarations follow the same minimum") {
        const int Points = GENERATE(0, 1);
        CHECK_FALSE(M.ProcessInput(2, {.Type = Event::DeclarePatterns, .Player = 2}));
        const bool Accepted = Points ? Submit(Player, P::NoHonors)
                                     : M.ProcessInput(Player, {.Type = Event::DeclarePatterns,
                                                               .Player = Player});
        if (O.MinimumPoints == 0) {
            REQUIRE(Accepted);
            REQUIRE(G.Transcript.back().Type == Event::GameEnd);
            REQUIRE(G.WinSnapshot.size() == 1);
            const auto Win = G.GetWinMatcher().ScoreWin(Player, &G.WinSnapshot.front());
            REQUIRE(Win);
            CHECK(Win->BaseScore == Points);
            CHECK(Win->Patterns.size() == static_cast<std::size_t>(Points));
            CHECK_FALSE(Info.PlayerStates[Player].bDisqualified);
            CHECK(Info.PlayerPersistentStates[Player].Score ==
                  3 * O.BasePayment + Points * (Draw ? 3 : 1));
        } else if (Prevent) {
            CHECK_FALSE(Accepted);
            CHECK(G.Transcript.size() == Count);
            REQUIRE(Submit(Player, P::LowerTiles));
        } else {
            REQUIRE(Accepted);
            CHECK(Info.PlayerStates[Player].bDisqualified);
            CHECK(Info.PlayerPersistentStates[Player].Score == -30);
            CHECK(G.NextDiscardPlayer == Player);
        }
    }
}

TEST_CASE("A second MCR Ron can declare after the first accepts Chonbo", "[MCR][Declare]") {
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M({.Seed = 13, .bDeclarePatterns = true}, System);
    M.StartMatch();
    M.PassFlowers();
    auto& G = *M.Game;
    auto& Info = G.GameInfo;
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    Info.PlayerStates[0].Hand = {ParseTilesSpec("479m14789s1479p2z1s")};
    Info.PlayerStates[1].Hand = {ParseTilesSpec("123m456p23423s44z")};
    Info.PlayerStates[2].Hand = {ParseTilesSpec("123123m123p123s1s")};
    Info.PlayerStates[3].Hand = {ParseTilesSpec("479m14789s1479p2z")};
    G.NextDiscardPlayer = 0;
    G.NextPickPlayer = -1;
    G.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("1s")}};
    REQUIRE(M.ProcessInput(0, {.Type = Event::Discard, .Player = 0,
                               .Tiles = ParseTilesSpec("1s"), .Data = {0},
                               .bIsLastPickedTile = true}));
    for (int Player : {2, 1})
        REQUIRE(M.ProcessInput(Player, {.Type = Event::Call, .Player = Player,
                                        .Data = {static_cast<int32>(CallType::Ron)}}));
    REQUIRE(G.Transcript.back().Type == Event::Call);
    REQUIRE(G.Transcript.back().Player == 1);
    const auto Source = G.Transcript.back().WinSourceIndex;
    REQUIRE(M.ProcessInput(1, {.Type = Event::DeclarePatterns, .Player = 1}));
    CHECK(Info.PlayerStates[1].bDisqualified);
    REQUIRE(G.Transcript.back().Type == Event::Call);
    CHECK(G.Transcript.back().Player == 2);
    CHECK(G.Transcript.back().WinSourceIndex == Source);
    REQUIRE(M.ProcessInput(2, {.Type = Event::DeclarePatterns, .Player = 2,
                               .Data = {ToPatternID(P::LowerFour)}}));
    REQUIRE(G.Transcript.back().Type == Event::GameEnd);
    CHECK(Info.PlayerPersistentStates[2].Score == 10 + 36);
    CHECK(Info.PlayerPersistentStates[0].Score == 10 - 20);
}

TEST_CASE("MCR opening flowers are optional and resolved in dealer order", "[MCR]") {
    const bool Replace = GENERATE(false, true);
    int Offers = 0;
    for (uint32 Seed = 1; Seed <= 8; ++Seed) {
        MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
        Match M({.Seed = Seed}, System);
        M.StartMatch();
        auto& G = *M.Game;
        const auto East = G.GetStartingPlayer();
        const auto Initial = G.GameInfo.PlayerStates;
        REQUIRE(G.GameInfo.GetNumRemainingTiles() == 91);
        int LastSeat = -1, Draws = 0;
        while (G.IsOpeningFlowers()) {
            REQUIRE(++Offers <= 64);
            const int P = G.NextDiscardPlayer;
            int Seat = G.GameInfo.CommonData.PlayerSeats[P];
            CHECK(Seat >= LastSeat);
            LastSeat = Seat;
            auto& Hand = G.GameInfo.PlayerStates[P].Hand;
            auto It = std::ranges::find(Hand.PureHand, TileSuit::Flower, &FTile::Suit);
            REQUIRE(It != Hand.PureHand.end());
            CHECK(G.GetValidDiscards(P).empty());
            const int Other = G.GetNextPlayer(P);
            CHECK_FALSE(M.ProcessInput(Other, {.Type = Event::Pass, .Player = Other}));
            CHECK_FALSE(M.ProcessInput(
                P, {.Type = Event::Discard, .Player = P, .Tiles = {*It}, .Data = {0}}));
            if (Replace) {
                const auto Tile = *It;
                REQUIRE(M.ProcessInput(P, ReplaceFlower(P, Tile)));
                REQUIRE_FALSE(Hand.Exposures.empty());
                CHECK(Hand.Exposures.back().Tiles.back() == Tile);
                CHECK(G.GameInfo.WallIndexBack == ++Draws);
            } else {
                REQUIRE(M.ProcessInput(P, {.Type = Event::Pass, .Player = P}));
            }
        }
        CHECK(G.GameInfo.GetNumRemainingTiles() == 91 - Draws);
        CHECK(G.NextDiscardPlayer == East);
        REQUIRE(G.HasDrawnTile(East));
        CHECK(G.GetLastPickedTiles().back() == G.GameInfo.PlayerStates[East].Hand.PureHand.back());
        for (int P = 0; P < 4; ++P) {
            auto& H = G.GameInfo.PlayerStates[P].Hand;
            CHECK(H.PureHand.size() == Initial[P].Hand.PureHand.size());
            if (!Replace) {
                CHECK(H.PureHand == Initial[P].Hand.PureHand);
                CHECK(H.Exposures.empty());
            } else {
                CHECK(std::ranges::find(H.PureHand, TileSuit::Flower, &FTile::Suit) ==
                      H.PureHand.end());
            }
        }
        // All seats advance identically, even if a player held no flowers.
        // Only the player holding a flower should see a choice.
        MahjongClientSystem Client;
        Client.SelfPlayerIdx = 0;
        Client.Frontend = std::make_unique<RecordingFrontend>();
        MCRMahjongPlayer View({}, Client);
        int Passes = 0, Replacements = 0;
        for (auto& E : static_cast<RecordingServer&>(*System.Server).SeatZeroEvents) {
            if (E.Type == Event::Pass) {
                CHECK(G.GameInfo.CommonData.PlayerSeats[E.Player] == Passes++);
                CHECK(E.Tiles.empty());
                CHECK(E.Data.empty());
            }
            if (E.Type == Event::Call) {
                CHECK(E.Data.at(0) == static_cast<int32>(CallType::Flower));
                ++Replacements;
            }
            if (E.Type == Event::Pick && E.Player != 0)
                for (auto T : E.Tiles)
                    CHECK(T.Rank == 0);
            static_cast<MahjongPlayer&>(View).ProcessEvent(E);
            if (View.IsOpeningFlowers()) {
                const auto Calls = View.GetAllowedCalls();
                const auto& Hand = View.GameInfo.PlayerStates[0].Hand.PureHand;
                if (View.NextDiscardPlayer == 0 &&
                    std::ranges::find(Hand, TileSuit::Flower, &FTile::Suit) != Hand.end()) {
                    REQUIRE(Calls.size() == 1);
                    CHECK(Calls.front().first == CallType::Flower);
                } else {
                    CHECK(Calls.empty());
                }
            }
        }
        CHECK(Passes == 4);
        CHECK(Replacements == Draws);
        CHECK_FALSE(View.IsOpeningFlowers());
        CHECK(View.GameInfo.GetNumRemainingTiles() == G.GameInfo.GetNumRemainingTiles());
        CHECK(View.GameInfo.PlayerStates[0].Hand.PureHand ==
              G.GameInfo.PlayerStates[0].Hand.PureHand);
        CHECK(View.NextDiscardPlayer == East);
        CHECK(View.HasDrawnTile(East));
        CHECK(View.Transcript.size() == G.Transcript.size());
    }
    CHECK(Offers > 0);
}

TEST_CASE("MCR a held flower can be replaced later, discarded or kept", "[MCR]") {
    const int Choice = GENERATE(0, 1, 2, 3);
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M({.Seed = 13}, System);
    M.StartMatch();
    M.PassFlowers();
    auto& G = *M.Game;
    const int East = G.GetStartingPlayer();
    auto& Hand = G.GameInfo.PlayerStates[East].Hand;
    Hand = {ParseTilesSpec("1f147m258p369s1234z")};
    const auto Flower = Hand.PureHand.front();
    G.Transcript = {{.Type = Event::Pick, .Player = East, .Tiles = ParseTilesSpec("4z")}};
    if (Choice == 3)
        G.GameInfo.WallIndex += G.GetNumRemainingTiles();
    auto Discards = G.GetValidDiscards(East);
    CHECK(Discards.size() == 14);
    if (Choice == 0) {
        REQUIRE(M.ProcessInput(East, ReplaceFlower(East, Flower)));
        CHECK(G.GameInfo.WallIndexBack == 1);
        REQUIRE(Hand.Exposures.size() == 1);
        CHECK(Hand.Exposures[0].Tiles == std::vector<FTile>{Flower});
        CHECK(G.NextDiscardPlayer == East);
    } else {
        if (Choice == 3)
            CHECK_FALSE(M.ProcessInput(East, ReplaceFlower(East, Flower)));
        const auto Tile = Choice == 2 ? Hand.PureHand.back() : Flower;
        REQUIRE(M.ProcessInput(East, {.Type = Event::Discard,
                                      .Player = East,
                                      .Tiles = {Tile},
                                      .Data = {0},
                                      .bIsLastPickedTile = Choice == 2}));
        CHECK(G.GameInfo.WallIndexBack == 0);
        CHECK(Hand.Exposures.empty());
        CHECK((std::ranges::find(Hand.PureHand, Flower) != Hand.PureHand.end()) == (Choice == 2));
        CHECK(G.GameInfo.PlayerStates[East].Discards.Tiles.back() == Tile);
    }
}

TEST_CASE("MCR seat rotation and no dealer repeats through all sixteen deals", "[MCR]") {
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M({.Seed = 7}, System);
    M.StartMatch();
    auto Initial = M.Game->GameInfo.CommonData.PlayerSeats;
    std::array<std::array<int, 4>, 4> Order{
        {{0, 1, 2, 3}, {1, 0, 3, 2}, {2, 3, 1, 0}, {3, 2, 0, 1}}};
    for (int Round = 0; Round < 4; ++Round) {
        for (int Deal = 0; Deal < 4; ++Deal) {
            auto& G = *M.Game;
            M.PassFlowers();
            const auto& Common = G.GameInfo.CommonData;
            REQUIRE(Common.SetIndex == Round + 1);
            REQUIRE(Common.GameIndex == Deal + 1);
            for (int Player = 0; Player < 4; ++Player)
                CHECK(Initial[Player] == Order[Round][(Common.PlayerSeats[Player] + Deal) % 4]);
            const int East = G.GetStartingPlayer();
            G.GameInfo.PlayerStates[East].Hand = {ParseTilesSpec("19m19s19p11234567z")};
            G.Transcript.back().Tiles = ParseTilesSpec("1z");
            REQUIRE(M.ProcessInput(East, {.Type = Event::Call,
                                          .Player = East,
                                          .Data = {static_cast<int32>(CallType::Tsumo)}}));
            REQUIRE(G.Transcript.back().Type == Event::GameEnd);
            for (int P = 0; P < 4; ++P)
                REQUIRE(M.ProcessInput(P, {.Type = Event::GameEndOk, .Player = P}));
        }
    }
    CHECK(static_cast<RecordingServer&>(*System.Server).SeatZeroEvents.back().Type ==
          Event::MatchEnd);
}

TEST_CASE("MCR below-minimum prevention and independent payment options", "[MCR]") {
    Board B({.MinimumPoints = 9, .BasePayment = 0, .ChonboChanges = {}});
    auto& View = B.View;
    View.GameInfo.PlayerStates[0].Hand = {ParseTilesSpec("456p23478s44z"),
                                          {Group(X::Chow, "123m")}};
    View.Transcript = {
        {.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("6s"), .Data = {0}}};
    auto Hand = View.GameInfo.PlayerStates[0].Hand;
    SortHand(Hand);
    CHECK_FALSE(View.GetCall(CallType::Ron).CheckCall(0, Hand));
    CHECK_FALSE(
        B.Try("456p234s678s44z", "6s", false, {Group(X::Chow, "123m"), Group(X::Flowers, "123f")}));
    Board C({.MinimumPoints = 8, .BasePayment = 0, .ChonboChanges = {-12, 5, 4, 3}});
    C.View.GameInfo.CommonData.PlayerSeats = {3, 0, 2, 1};
    CHECK(C.Matcher.GetChonboScoreChanges(2) == std::vector<int32>{5, 4, -12, 3});
    REQUIRE(C.Try("456p234s678s44z", "6s", false, {Group(X::Chow, "123m")}));
    CHECK(C.Matcher.CalculateScoreChanges({.Type = Event::Win, .Player = 0, .WinSourceIndex = 0},
                                          {.BaseScore = 8}) == std::vector<int32>{8, 0, 0, -8});
}

TEST_CASE("MCR kong splits keep independent concealed pung awards", "[MCR]") {
    for (auto R : {Options::MIL2025(), Options::World()}) {
        Board B({.Patterns = R, .MinimumPoints = 0});
        for (int Total = 3; Total <= 4; ++Total)
            for (int Hidden = 0; Hidden <= Total; ++Hidden) {
                CAPTURE(Total, Hidden, R.bAddConcealedKongBonuses);
                std::vector<FExposure> Groups;
                const char* Tiles[] = {"2222m", "4444p", "6666s", "8888m"};
                for (int i = 0; i < Total; ++i)
                    Groups.push_back(Group(i < Hidden ? X::ConcealedKong : X::OpenKong, Tiles[i]));
                auto W = B.Score(Total == 4 ? "55z" : "123p55z", "5z", false, Groups);
                CHECK(Points(W, P::TwoConcealedKongs) ==
                      (R.bAddConcealedKongBonuses ? 8 * (Hidden / 2) : 0));
                CHECK(Points(W, P::ConcealedKong) ==
                      (R.bAddConcealedKongBonuses ? 2 * (Hidden % 2) : 0));
                CHECK(Points(W, P::TwoConcealedPungs) ==
                      (!R.bAddConcealedKongBonuses && Hidden == 2 ? 2 : 0));
                CHECK(Points(W, P::ThreeConcealedPungs) == (Hidden == 3 ? 16 : 0));
                CHECK(Points(W, P::FourConcealedPungs) == (Hidden == 4 ? 64 : 0));
            }
    }
}

TEST_CASE("MCR under-minimum declarations reveal, disqualify and continue", "[MCR]") {
    const bool Draw = GENERATE(false, true);
    const bool Shared = GENERATE(false, true);
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    auto O = MCRMahjongOptions::MIL2025();
    O.Seed = 13;
    O.bDeclarePatterns = GENERATE(false, true);
    if (Shared)
        O.ChonboChanges = {-30, 10, 10, 10};
    Match M(O, System);
    M.StartMatch();
    auto& G = *M.Game;
    auto& Info = G.GameInfo;
    auto& States = Info.PlayerStates;
    M.PassFlowers();
    for (auto& S : States)
        S.Hand = {ParseTilesSpec("479m14789s1479p2z")};
    CHECK(Info.GetNumRemainingTiles() == 144 - 53);
    Info.CommonData.PlayerSeats = {0, 1, 2, 3};
    G.NextDiscardPlayer = 0;
    G.NextPickPlayer = -1;
    G.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("6s")}};
    States[0].Hand.PureHand = ParseTilesSpec(Draw ? "123m456p234678s44z" : "479m14789s1479p2z6s");
    if (!Draw)
        States[1].Hand.PureHand = ParseTilesSpec("123m456p23478s44z");
    const int P = Draw ? 0 : 1;
    if (!Draw)
        REQUIRE(M.ProcessInput(0, {.Type = Event::Discard,
                                   .Player = 0,
                                   .Tiles = ParseTilesSpec("6s"),
                                   .Data = {0},
                                   .bIsLastPickedTile = true}));
    REQUIRE(
        M.ProcessInput(P, {.Type = Event::Call,
                           .Player = P,
                           .Data = {static_cast<int32>(Draw ? CallType::Tsumo : CallType::Ron)}}));
    if (O.bDeclarePatterns) {
        REQUIRE(G.Transcript.back().Type == Event::Call);
        const auto Count = G.Transcript.size();
        CHECK_FALSE(States[P].bDisqualified);
        CHECK(Info.PlayerPersistentStates[P].Score == 0);
        CHECK_FALSE(M.ProcessInput(P, {.Type = Event::DeclarePatterns, .Player = P,
                                       .Data = {ToPatternID(MCRPatterns::BigFourWinds)}}));
        CHECK(G.Transcript.size() == Count);
        CHECK_FALSE(States[P].bDisqualified);
        CHECK_FALSE(G.HasHandRevealSinceLastPick(P));
        REQUIRE(M.ProcessInput(P, {.Type = Event::DeclarePatterns, .Player = P,
                                   .Data = {ToPatternID(Draw ? MCRPatterns::FullyConcealedHand
                                                            : MCRPatterns::ConcealedHand)}}));
    }
    CHECK(States[P].bDisqualified);
    auto& Events = static_cast<RecordingServer&>(*System.Server).SeatZeroEvents;
    auto It =
        std::find_if(Events.begin(), Events.end(), [](auto& E) { return E.Type == Event::Chonbo; });
    REQUIRE(It != Events.end());
    REQUIRE(It != Events.begin());
    CHECK((It - 1)->Type == Event::RevealHand);
    CHECK((It - 1)->Player == P);
    CHECK((It - 1)->Tiles.size() == (Draw ? 14 : 13));
    CHECK(Info.PlayerPersistentStates[P].Score == (Shared ? -30 : -40));
    CHECK(Info.PlayerPersistentStates[3].Score == (Shared ? 10 : 0));
    CHECK(Info.CommonData.RiichiAmount == 0);
    CHECK(G.NextDiscardPlayer == P);
    CHECK_FALSE(M.ProcessInput(
        P, {.Type = Event::Call, .Player = P, .Data = {static_cast<int32>(CallType::Tsumo)}}));
    REQUIRE(M.ProcessInput(
        P, {.Type = Event::Discard, .Player = P, .Tiles = ParseTilesSpec("4z"), .Data = {0}}));
    CHECK(G.NextDiscardPlayer == (P + 1) % 4);
}
TEST_CASE("Two-hand MCR preserves only an unused draw across a win", "[MCR][TwoHand]") {
    auto R = MCRMahjongOptions::TwoHand(2);
    R.Seed = 10;
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M(R, System);
    M.StartMatch();
    M.PassFlowers();
    auto& G = *M.Game;
    const auto& Matcher = dynamic_cast<const TwoHandMatcher&>(G.GetWinMatcher());
    auto& Hand = G.GameInfo.PlayerStates[0].Hand;
    G.GameInfo.CommonData.PlayerSeats = {0, 1};
    G.NextDiscardPlayer = 0;
    G.NextPickPlayer = -1;
    const auto Last = ParseTilesSpec("5z");
    G.Transcript = {{.Type = Event::Call, .Player = 0, .Data = {static_cast<int>(CallType::ConcealedKong)}},
                    {.Type = Event::Pick, .Player = 0, .Tiles = Last}};
    Hand = {ParseTilesSpec("123m456p789s11z456m456s456p22255z"),
            {Group(X::ConcealedKong, "7777z"), Group(X::Flowers, "12f")}};
    const int T = static_cast<int>(CallType::Tsumo);
    const int A = (1 << 11) - 1, B = (1 << 14) - 1;
    const auto Select = [&](int Tiles, int Sets) {
        return FTranscriptEvent{.Type = Event::Call, .Player = 0, .Data = {T, Tiles, Sets}};
    };
    SECTION("both orders pay exactly once") {
        const bool DrawFirst = GENERATE(true, false);
        const auto First = DrawFirst ? Select(B << 11, 0) : Select(A, 1);
        REQUIRE_FALSE(M.ProcessInput(0, Select(A, 3)));
        REQUIRE_FALSE(M.ProcessInput(0, Select(A, 0)));
        REQUIRE(M.ProcessInput(0, First));
        REQUIRE(Matcher.Results().size() == 1);
        CHECK(G.NextDiscardPlayer == 0);
        CHECK(G.HasDrawnTile(0) == !DrawFirst);
        CHECK(Matcher.AllowsCall(0, CallType::ConcealedKong));
        CHECK(Matcher.AllowsCall(0, CallType::Flower));
        REQUIRE(M.ProcessInput(0, DrawFirst ? Select(A, 1) : Select(B, 0)));
        REQUIRE(Matcher.Results().size() == 2);
        const auto& Held = Matcher.Results()[DrawFirst ? 1 : 0].Score;
        const auto& Draw = Matcher.Results()[DrawFirst ? 0 : 1].Score;
        CHECK(Points(Held, P::OutWithReplacementTile) == 0);
        CHECK(Points(Held, P::SingleWait) == 0);
        CHECK(Points(Held, P::FullyConcealedHand) == 4);
        CHECK(Points(Draw, P::SingleWait) == 1);
        CHECK(Points(Draw, P::OutWithReplacementTile) == 8);
        CHECK(Points(Draw, P::FlowerTiles) == 2);
        CHECK(Points(Held, P::FlowerTiles) == 2);
        CHECK(G.GameInfo.PlayerPersistentStates[1].Score == 0);
        int Total = 0;
        for (auto& Entry : Matcher.Results())
            Total += (24 + Entry.Score.BaseScore) * Entry.Number;
        CHECK(G.GameInfo.PlayerPersistentStates[0].Score == Total);
        CHECK(G.Transcript.back().Type == Event::GameEnd);
    }
    SECTION("a replacement after a first Tsumo leaves the first flower count frozen") {
        const bool DrawFirst = GENERATE(true, false);
        const auto Flower = ParseTilesSpec("3f").front();
        Hand.PureHand[DrawFirst ? 0 : 11] = Flower;
        REQUIRE(M.ProcessInput(0, DrawFirst ? Select(B << 11, 0) : Select(A, 1)));
        REQUIRE(Matcher.Wins(0) == 1);
        REQUIRE(M.ProcessInput(0, ReplaceFlower(0, Flower)));
        CHECK(G.Transcript.back().Type == Event::Pick);
        CHECK(G.HasDrawnTile(0));
        CHECK(Hand.Exposures.back().Tiles.size() == 3);
        CHECK(Matcher.Results().front().Hand.Exposures.back().Tiles.size() == 2);
        CHECK(Points(Matcher.Results().front().Score, P::FlowerTiles) == 2);
    }
    SECTION("active sets are capped at eight, then four") {
        for (int I = 0; I < 7; ++I)
            Hand.Exposures.push_back(Group(X::Pung, "333p"));
        for (auto C : {CallType::Chow, CallType::Pung, CallType::OpenKong, CallType::ConcealedKong})
            CHECK_FALSE(Matcher.AllowsCall(0, C));
        CHECK(Matcher.AllowsCall(0, CallType::SemiOpenKong));
        Hand.Exposures.resize(5);
        REQUIRE(M.ProcessInput(0, Select(B << 11, 0)));
        CHECK_FALSE(Matcher.AllowsCall(0, CallType::ConcealedKong));
        Hand.Exposures.pop_back();
        CHECK(Matcher.AllowsCall(0, CallType::ConcealedKong));
    }
    SECTION("kong after a first Tsumo consumes four tiles and draws a replacement") {
        Hand.PureHand = ParseTilesSpec("123m456p789s11z3333m456s456p2255z");
        REQUIRE(M.ProcessInput(0, Select(A, 1)));
        REQUIRE(M.ProcessInput(0, {.Type = Event::Call, .Player = 0,
            .Tiles = ParseTilesSpec("3333m"),
            .Data = {static_cast<int>(CallType::ConcealedKong), static_cast<int>(TileSuit::Characters), 3}}));
        CHECK(G.Transcript.back().Type == Event::Pick);
        CHECK(Hand.PureHand.size() == 11);
        CHECK(Hand.Exposures.back().Type == X::ConcealedKong);
    }
    SECTION("an unselected pung is visible but does not open the scoring hand") {
        Hand.Exposures[0] = Group(X::Pung, "555m");
        G.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("5m")}};
        Hand.PureHand = ParseTilesSpec("123m456p789s11z123m456s456p22z46m5m");
        auto Score = Matcher.Evaluate(Select(B << 11, 0));
        REQUIRE(Score);
        CHECK(Points(*Score, P::LastTile) == 4);
        CHECK(Points(*Score, P::FullyConcealedHand) == 4);
    }
    SECTION("shape search covers special forms and distinguishes an identical draw") {
        Hand.Exposures.clear();
        for (auto Spec : {"19m19s19p12345677z", "147m258p3s1234567z",
                          "147m258p369s11122z", "1122m3344s5566p77z"}) {
            CAPTURE(Spec);
            Hand.PureHand = ParseTilesSpec(Spec);
            Hand.PureHand.push_back(Hand.PureHand.back());
            G.Transcript.back().Tiles = {Hand.PureHand.back()};
            bool Held = false, Drawn = false;
            Matcher.VisitCandidates(0, CallType::Tsumo, [&](const FTranscriptEvent& Call) {
                if (Matcher.Valid(Call)) {
                    if (Call.Data[1] & (1 << 14))
                        Drawn = true;
                    else
                        Held = true;
                }
                return Drawn && Held;
            });
            CHECK(Held);
            CHECK(Drawn);
        }
    }
    SECTION("after Chow or Pung a held win is unavailable") {
        for (auto C : {CallType::Chow, CallType::Pung}) {
            G.Transcript.back() = {.Type = Event::Call, .Player = 0, .Data = {static_cast<int>(C)}};
            CHECK_FALSE(Matcher.Find(0, CallType::Tsumo));
            CHECK_FALSE(M.ProcessInput(0, Select(A, 1)));
        }
    }
    SECTION("a failed Tsumo does not consume either hand") {
        Hand = {ParseTilesSpec("123m456m789s234p55z456m456s456p22255z")};
        REQUIRE(M.ProcessInput(0, Select(B, 0)));
        REQUIRE(Matcher.Results().size() == 1);
        CHECK(Matcher.Wins(0) == 0);
        CHECK(Hand.PureHand.size() == 28);
        CHECK_FALSE(G.GameInfo.PlayerStates[0].bDisqualified);
        CHECK(G.GameInfo.PlayerPersistentStates[0].Score == -40);
        CHECK_FALSE(M.ProcessInput(0, Select(B << 14, 0)));
        CHECK_FALSE(G.GetValidDiscards(0).empty());
    }
}

TEST_CASE("Two-hand Chonbo releases a lower-priority claim on the same tile", "[MCR][TwoHand]") {
    auto R = MCRMahjongOptions::TwoHand();
    R.Seed = 19;
    R.bDeclarePatterns = GENERATE(false, true);
    R.ChonboChanges = {-17, 0, 0};
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M(R, System);
    M.StartMatch();
    M.PassFlowers();
    auto& G = *M.Game;
    auto& States = G.GameInfo.PlayerStates;
    G.GameInfo.CommonData.PlayerSeats = {0, 1, 2};
    G.NextDiscardPlayer = 0;
    G.NextPickPlayer = -1;
    G.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("5z")}};
    States[0].Hand = {ParseTilesSpec("5z")};
    States[1].Hand = {ParseTilesSpec("123m456m789s234p5z456m456s456p22277z")};
    States[2].Hand = {ParseTilesSpec("55z")};
    REQUIRE(M.ProcessInput(0, {.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("5z"),
                               .Data = {0}, .bIsLastPickedTile = true}));
    const auto Pung = FTranscriptEvent{.Type = Event::Call, .Player = 2, .Tiles = ParseTilesSpec("555z"),
                                       .Data = {static_cast<int>(CallType::Pung), 3, 5}};
    if (!R.bDeclarePatterns)
        REQUIRE(M.ProcessInput(2, Pung));
    REQUIRE(M.ProcessInput(1, {.Type = Event::Call, .Player = 1,
                              .Data = {static_cast<int>(CallType::Ron), (1 << 13) - 1, 0}}));
    if (R.bDeclarePatterns) {
        REQUIRE(M.ProcessInput(2, Pung));
        REQUIRE_FALSE(M.ProcessInput(1, {.Type = Event::DeclarePatterns, .Player = 1,
                                         .Data = {ToPatternID(P::BigFourWinds)}}));
        REQUIRE(M.ProcessInput(1, {.Type = Event::DeclarePatterns, .Player = 1}));
    }
    const auto& Matcher = dynamic_cast<const TwoHandMatcher&>(G.GetWinMatcher());
    REQUIRE(Matcher.Results().size() == 1);
    CHECK(Matcher.Results()[0].Award == -17);
    CHECK(Matcher.Results()[0].Hand.PureHand.size() == 14);
    CHECK(States[1].Hand.PureHand.size() == 27);
    CHECK_FALSE(States[1].bDisqualified);
    CHECK(G.NextDiscardPlayer == 2);
    REQUIRE(States[2].Hand.Exposures.size() == 1);
    CHECK(States[2].Hand.Exposures[0].Type == X::Pung);
    CHECK(States[0].Discards.TileOrientations.back() == TileOrientation::Taken);
}

TEST_CASE("Two-hand Ron takes the discard and prohibits replacements until discard", "[MCR][TwoHand]") {
    auto R = MCRMahjongOptions::TwoHand();
    R.Seed = 19;
    MahjongServerSystem System{std::make_unique<RecordingServer>(), nullptr};
    Match M(R, System);
    M.StartMatch();
    M.PassFlowers();
    auto& G = *M.Game;
    auto& States = G.GameInfo.PlayerStates;
    G.GameInfo.CommonData.PlayerSeats = {0, 1, 2};
    G.NextDiscardPlayer = 0;
    G.NextPickPlayer = -1;
    G.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("5z")}};
    States[0].Hand = {ParseTilesSpec("5z")};
    States[1].Hand = {ParseTilesSpec("123m456m789s234p5z456m456s456p22255z")};
    States[2].Hand = {ParseTilesSpec("111222333444m5z456m456s456p22255z")};
    const auto& Matcher = dynamic_cast<const TwoHandMatcher&>(G.GetWinMatcher());
    REQUIRE(M.ProcessInput(0, {.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("5z"),
                                .Data = {0}, .bIsLastPickedTile = true}));
    for (int Player : {2, 1}) {
        REQUIRE(Matcher.Find(Player, CallType::Ron));
        REQUIRE(M.ProcessInput(Player, {.Type = Event::Call, .Player = Player,
              .Data = {static_cast<int>(CallType::Ron), (1 << 13) - 1, 0}}));
    }
    REQUIRE(Matcher.Results().size() == 2);
    CHECK(Matcher.Results()[0].Award == -40);
    CHECK(Matcher.Wins(1) == 0);
    CHECK(Matcher.Wins(2) == 1);
    CHECK(States[1].Hand.PureHand.size() == 27);
    CHECK(States[2].Hand.PureHand.size() == 14);
    CHECK(States[0].Discards.TileOrientations.back() == TileOrientation::Taken);
    CHECK(G.NextDiscardPlayer == 2);
    CHECK_FALSE(Matcher.AllowsCall(2, CallType::Flower));
    CHECK_FALSE(Matcher.AllowsCall(2, CallType::ConcealedKong));
    CHECK_FALSE(Matcher.AllowsCall(2, CallType::SemiOpenKong));
    REQUIRE(M.ProcessInput(2, {.Type = Event::Call, .Player = 2,
          .Data = {static_cast<int>(CallType::Tsumo), (1 << 14) - 1, 0}}));
    CHECK(Matcher.Wins(2) == 2);
    CHECK_FALSE(Matcher.Results().back().HasWinningTile);
    CHECK(G.Transcript.back().Type == Event::GameEnd);
}
} // namespace
