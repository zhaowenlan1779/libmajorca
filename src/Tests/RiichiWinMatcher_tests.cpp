#include <memory>
#include <set>
#include <catch2/catch_test_macros.hpp>
#include "Core/CommonMahjongCommon.h"
#include "Core/WinMatcher/Patterns/RiichiPatterns.h"
#include "Core/WinMatcher/RiichiWinMatcher.h"

struct TestGameView final : MahjongGameView {
    std::vector<FTile> mAllTiles;
    std::vector<FTile> mWallTiles;

    virtual const std::vector<FTile>& AllTiles() const override {
        return mAllTiles;
    }

    virtual const std::vector<FTile>& WallTiles() const override {
        return mWallTiles;
    }
};
TestGameView GameView;
std::unique_ptr<WinMatcher> WinMatcher;

void TestWaitingTilesInForm(std::string_view HandSpec, std::string_view Expected) {
    FHand Hand{.PureHand = ParseTilesSpec(HandSpec)};
    auto WaitTiles = WinMatcher->GetWaitingTilesInForm(Hand);
    std::sort(WaitTiles.begin(), WaitTiles.end());

    auto ExpectedWaitTiles = ParseTilesSpec(Expected);
    std::sort(ExpectedWaitTiles.begin(), ExpectedWaitTiles.end());
    CHECK(WaitTiles == ExpectedWaitTiles);
}

FTranscriptEvent PrepareTranscript(int32 Player, bool IsTsumo) {

    GameView.GameInfo.CommonData =
        FGameCommonData{.SetIndex = 1, .GameIndex = 1, .PlayerSeats = {0, 1, 2, 3}};
    GameView.GameInfo.PlayerStates.clear();
    GameView.GameInfo.PlayerStates.resize(4);
    GameView.GameInfo.TotalNumTiles = 136;
    GameView.GameInfo.WallIndex = 17;
    GameView.GameInfo.WallIndexBack = 1;

    GameView.Transcript.clear();
    for (int32 i : {0, 1, 2, 3}) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = i});
    }
    for (int32 i : {0, 1, 2, 3}) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = i});
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Discard, .Player = i});
    }

    if (IsTsumo) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = Player});
    }
    return FTranscriptEvent{
        .Type = TranscriptEventType::Call,
        .Player = Player,
        .Data = {static_cast<int32>(IsTsumo ? CallType::Tsumo : CallType::Ron)}};
}

void PrepareTranscriptForHuriTenCheck(int32 Player, bool IsTsumo, FTile LastTile,
                                      std::vector<FTile> OwnDiscards,
                                      CallType WinEvent = CallType::None,
                                      std::vector<FTile> LastRoundDiscards = {},
                                      CallType LastRoundDiscardEvent = CallType::None,
                                      CallType LastRoundPickEvent = CallType::None,
                                      bool bIsRiichi = false) {

    GameView.GameInfo.CommonData =
        FGameCommonData{.SetIndex = 1, .GameIndex = 1, .PlayerSeats = {0, 1, 2, 3}};
    GameView.GameInfo.PlayerStates.clear();
    GameView.GameInfo.PlayerStates.resize(4);
    GameView.GameInfo.TotalNumTiles = 136;
    GameView.GameInfo.WallIndex = 17;
    GameView.GameInfo.WallIndexBack = 1;

    GameView.GameInfo.PlayerStates[Player].Discards.Tiles = OwnDiscards;

    GameView.Transcript.clear();
    GameView.Transcript.emplace_back(
        FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = Player});

    if (bIsRiichi) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Call,
                             .Player = Player,
                             .Data = {static_cast<int32>(CallType::Riichi)}});
    }
    GameView.Transcript.emplace_back(
        FTranscriptEvent{.Type = TranscriptEventType::Discard, .Player = Player, .Tiles = {{}}});
    for (const auto& Tile : LastRoundDiscards) {
        if (LastRoundPickEvent == CallType::None) {
            GameView.Transcript.emplace_back(
                FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = -1, .Tiles = {Tile}});
        } else {
            GameView.Transcript.emplace_back(
                FTranscriptEvent{.Type = TranscriptEventType::Call,
                                 .Player = -1,
                                 .Tiles = {},
                                 .Data = {static_cast<int32>(LastRoundPickEvent)}});
        }
        if (LastRoundDiscardEvent == CallType::None) {
            GameView.Transcript.emplace_back(FTranscriptEvent{
                .Type = TranscriptEventType::Discard, .Player = -1, .Tiles = {Tile}});
        } else {
            GameView.Transcript.emplace_back(
                FTranscriptEvent{.Type = TranscriptEventType::CallFirstPhase,
                                 .Player = -1,
                                 .Tiles = {Tile},
                                 .Data = {static_cast<int32>(LastRoundDiscardEvent)}});
            GameView.Transcript.emplace_back(
                FTranscriptEvent{.Type = TranscriptEventType::Call,
                                 .Player = -1,
                                 .Tiles = {Tile},
                                 .Data = {static_cast<int32>(LastRoundDiscardEvent)}});
        }
    }
    GameView.Transcript.emplace_back(
        FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = -1, .Tiles = {{}}});
    if (bIsRiichi) {
        GameView.GameInfo.PlayerStates[Player].bRiichi = true;
        // Add an intervening round of pick-discard such that recent round huriten no longer
        // applies
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = Player});
        GameView.Transcript.emplace_back(FTranscriptEvent{
            .Type = TranscriptEventType::Discard, .Player = Player, .Tiles = {{}}});
    }

    if (IsTsumo) {
        GameView.Transcript.emplace_back(FTranscriptEvent{
            .Type = TranscriptEventType::Pick, .Player = Player, .Tiles = {LastTile}});
    } else {
        if (WinEvent == CallType::None) {
            GameView.Transcript.emplace_back(FTranscriptEvent{
                .Type = TranscriptEventType::Discard, .Player = -1, .Tiles = {LastTile}});
        } else {
            GameView.Transcript.emplace_back(
                FTranscriptEvent{.Type = TranscriptEventType::CallFirstPhase,
                                 .Player = -1,
                                 .Tiles = {LastTile},
                                 .Data = {static_cast<int32>(WinEvent)}});
        }
    }
}

void TestScoreWin(int32 Player, FHand Hand, const std::optional<FTile>& LastTile,
                  int32 ExpectedBaseScore, int32 ExpectedFu, int32 ExpectedHan,
                  std::vector<RiichiPatterns> ExpectedPatterns) {
    SortHand(Hand);
    GameView.GameInfo.PlayerStates[Player].Hand = Hand;
    auto Result = WinMatcher->ScoreWin(Player, Hand, LastTile);
    if (ExpectedBaseScore == 0) {
        CHECK(!Result.has_value());
        return;
    }

    REQUIRE(Result.has_value());

    CHECK(Result->BaseScore == ExpectedBaseScore);
    CHECK(Result->Fu == ExpectedFu);
    CHECK(Result->Han == ExpectedHan);

    std::vector<int32> ExpectedPatternIDs;
    for (const auto& Pattern : ExpectedPatterns) {
        ExpectedPatternIDs.emplace_back(ToPatternID(Pattern));
    }
    std::sort(ExpectedPatternIDs.begin(), ExpectedPatternIDs.end());

    std::vector<int32> ActualPatterns;
    for (const auto& Pattern : Result->Patterns) {
        ActualPatterns.emplace_back(Pattern.PatternId);
    }
    std::sort(ActualPatterns.begin(), ActualPatterns.end());
    CHECK(ExpectedPatternIDs == ActualPatterns);
}

void TestScoreChanges(int32 Player, const FTranscriptEvent& WinEvent, FHand Hand, int32 BaseScore,
                      std::vector<FPattern> Patterns, std::vector<int32> ExpectedScoreChanges) {
    SortHand(Hand);
    GameView.GameInfo.PlayerStates[Player].Hand = Hand;

    WinningCombination Win{
        .BaseScore = BaseScore,
        .Patterns = std::move(Patterns),
    };
    auto ScoreChanges = WinMatcher->CalculateScoreChanges(WinEvent, Win);
    CHECK(ScoreChanges == ExpectedScoreChanges);
}

void TestAtoTsuke(int32 Player, FHand Hand, const std::optional<FTile>& LastTile,
                  bool ExpectedResult) {
    SortHand(Hand);
    GameView.GameInfo.PlayerStates[Player].Hand = Hand;

    auto Result = WinMatcher->ScoreWin(Player, Hand, LastTile);
    CHECK(Result.has_value() == ExpectedResult);
}

static FExposure Chow(std::string_view Tiles) {
    return FExposure{.Type = ExposureType::Chow,
                     .Tiles = ParseTilesSpec(Tiles),
                     .OriginalTiles = ParseTilesSpec(Tiles)};
}

static FExposure ConcealedKong(std::string_view Tiles) {
    return FExposure{.Type = ExposureType::ConcealedKong,
                     .Tiles = ParseTilesSpec(Tiles),
                     .OriginalTiles = ParseTilesSpec(Tiles)};
}

static FExposure Pung(std::string_view Tiles, int32 From = -1) {
    return FExposure{.Type = ExposureType::Pung,
                     .Tiles = ParseTilesSpec(Tiles),
                     .OriginalTiles = ParseTilesSpec(Tiles),
                     .FromPlayer = From};
}

void Initialize() {
    std::vector<FTile> AllTiles;
    for (const auto Suit : {TileSuit::Characters, TileSuit::Bamboos, TileSuit::Dots}) {
        for (int32 Rank = 1; Rank <= 9; ++Rank) {
            AllTiles.emplace_back(FTile{.Suit = Suit, .Rank = Rank});
        }
    }
    for (int32 Rank = 1; Rank <= 7; ++Rank) {
        AllTiles.emplace_back(FTile{.Suit = TileSuit::Symbols, .Rank = Rank});
    }
    GameView.mAllTiles = std::move(AllTiles);
    GameView.mWallTiles.clear();
    GameView.mWallTiles.reserve(GameView.mAllTiles.size() * 4);
    for (const auto& Tile : GameView.mAllTiles) {
        for (std::size_t i = 0; i < 4; ++i) {
            GameView.mWallTiles.emplace_back(Tile);
        }
    }
}

TEST_CASE("GetWaitingTilesInForm", "[RiichiWinMatcher]") {
    Initialize();
    WinMatcher =
        std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{}, RiichiWinOptions{});
    SECTION("should parse simple waiting forms") {
        TestWaitingTilesInForm("123456789m3499p", "25p");
    }
    SECTION("should parse slightly more complex waiting forms") {
        TestWaitingTilesInForm("123456789m2333p", "124p");
    }
    SECTION("should parse churen") {
        TestWaitingTilesInForm("1112345678999m", "123456789m");
    }
    SECTION("should parse wild tiles") {
        TestWaitingTilesInForm("123456789m399pWw", "123459p");
    }
    SECTION("should reject wrong seven pairs") {
        TestWaitingTilesInForm("1133557799m111p", "");
    }
    SECTION("should parse fourteen cardinals") {
        TestWaitingTilesInForm("19m11s19p1234567z", "9s");
        TestWaitingTilesInForm("19m19s19p1234567z", "19m19s19p1234567z");
        TestWaitingTilesInForm("19m1s19p1234567zWs", "19m19s19p1234567z");
    }
}

TEST_CASE("ScoreWin", "[RiichiWinMatcher]") {
    Initialize();
    WinMatcher =
        std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{}, RiichiWinOptions{});

    SECTION("should score normal Riichi pattern") {
        PrepareTranscript(1, false);

        GameView.GameInfo.PlayerStates[1].bRiichi = true;

        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = 1});
        GameView.Transcript.emplace_back(FTranscriptEvent{
            .Type = TranscriptEventType::CallFirstPhase,
            .Player = 1,
            .Data = {static_cast<int32>(CallType::Riichi)},
        });
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Discard, .Player = 1});
        GameView.Transcript.emplace_back(FTranscriptEvent{
            .Type = TranscriptEventType::Call,
            .Player = 1,
            .Data = {static_cast<int32>(CallType::Riichi)},
        });

        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = 0});
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Discard, .Player = 0});

        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("111678m234s567p22z")},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 2}, 800, 50, 2,
                     {RiichiPatterns::Riichi, RiichiPatterns::YiPaTsu});

        for (int32 i : {0, 1, 2, 3}) {
            GameView.Transcript.emplace_back(
                FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = i});
            GameView.Transcript.emplace_back(
                FTranscriptEvent{.Type = TranscriptEventType::Discard, .Player = i});
        }
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("111678m234s567p22z")},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 2}, 400, 50, 1,
                     {RiichiPatterns::Riichi});

        // Concealed kong
        TestScoreWin(1,
                     FHand{.PureHand = ParseTilesSpec("678m234s567p22z"),
                           .Exposures = {ConcealedKong("1111m")}},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 2}, 560, 70, 1,
                     {RiichiPatterns::Riichi});
    }

    SECTION("should correctly handle Wikipedia examples") {
        PrepareTranscript(1, true);
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("556677m23466p567s")},
                     FTile{.Suit = TileSuit::Characters, .Rank = 6}, 960, 30, 3,
                     {RiichiPatterns::Tsumo, RiichiPatterns::DanYao, RiichiPatterns::YiPeiKo});

        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("123789p23467899s")},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 2}, 320, 20, 2,
                     {RiichiPatterns::Tsumo, RiichiPatterns::PinHu});

        TestScoreWin(1,
                     FHand{.PureHand = ParseTilesSpec("123p33z"),
                           .Exposures = {Chow("123s"), Chow("456s"), Chow("789s")}},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 3}, 240, 30, 1,
                     {RiichiPatterns::OneSuitStraight});

        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("223344s77p55m1177z")},
                     FTile{.Suit = TileSuit::Characters, .Rank = 5}, 800, 25, 3,
                     {RiichiPatterns::SevenPairs, RiichiPatterns::Tsumo});
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("11223377889999s")},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 9}, 8000, 20, 14,
                     {RiichiPatterns::PinHu, RiichiPatterns::Tsumo,
                      RiichiPatterns::ContainsCardinalsStrong, RiichiPatterns::TwoPeiKo,
                      RiichiPatterns::OneSuitStrong});

        PrepareTranscript(1, false);
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("333m77788p111s777z")},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 7}, 2000, 50, 5,
                     {RiichiPatterns::YakuC, RiichiPatterns::AllPungKong,
                      RiichiPatterns::ThreeConcealedPung});
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("111999s55566677z")},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 9}, 8000, 60, 13,
                     {RiichiPatterns::OneSuitWeak, RiichiPatterns::AllCardinalsWeak,
                      RiichiPatterns::AllPungKong, RiichiPatterns::ThreeConcealedPung,
                      RiichiPatterns::YakuP, RiichiPatterns::YakuF, RiichiPatterns::MinorDragons});
        TestScoreWin(1,
                     FHand{
                         .PureHand = ParseTilesSpec("66z"),
                         .Exposures = {ConcealedKong("1111z"), ConcealedKong("2222z"),
                                       ConcealedKong("3333z"), ConcealedKong("4444z")},
                     },
                     FTile{.Suit = TileSuit::Symbols, .Rank = 6}, 48000, 170, 6000,
                     {RiichiPatterns::AllSymbols, RiichiPatterns::FourKongs,
                      RiichiPatterns::FourConcealedPungsFinalPair, RiichiPatterns::MajorWinds});
    }

    SECTION("should handle special examples (best interpretation rule)") {
        PrepareTranscript(1, true);
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("122334m22s345p777z")},
                     FTile{.Suit = TileSuit::Characters, .Rank = 2}, 640, 40, 2,
                     {RiichiPatterns::Tsumo, RiichiPatterns::YakuC});

        PrepareTranscript(1, false);
        TestScoreWin(
            1, FHand{.PureHand = ParseTilesSpec("22334455m234s234p")},
            FTile{.Suit = TileSuit::Characters, .Rank = 3}, 2000, 40, 4,
            {RiichiPatterns::DanYao, RiichiPatterns::ThreeSuitChows, RiichiPatterns::YiPeiKo});
    }

    SECTION("should disallow same pairs in seven pairs") {
        PrepareTranscript(1, false);
        auto Result = WinMatcher->ScoreWin(1, FHand{.PureHand = ParseTilesSpec("1133557799m3333s")},
                                           FTile{.Suit = TileSuit::Bamboos, .Rank = 3});
        CHECK(!Result.has_value());
    }

    WinMatcher = std::make_unique<RiichiWinMatcher>(GameView,
                                                    RiichiPatternOptions{
                                                        .AllowExposedDanyao = false,
                                                        .AllowPinHuTsumo = false,
                                                    },
                                                    RiichiWinOptions{
                                                        .bPinHuTsumoFix20 = false,
                                                    });

    SECTION("should correctly handle exposed danyao") {
        PrepareTranscript(1, false);
        TestScoreWin(
            1, FHand{.PureHand = ParseTilesSpec("678m234s56788p"), .Exposures = {Pung("222m")}},
            FTile{.Suit = TileSuit::Dots, .Rank = 8}, 0, 0, 0, {});

        PrepareTranscript(1, false);
        TestScoreWin(1,
                     FHand{.PureHand = ParseTilesSpec("678m234s56788p"),
                           .Exposures = {ConcealedKong("2222m")}},
                     FTile{.Suit = TileSuit::Dots, .Rank = 8}, 400, 50, 1,
                     {RiichiPatterns::DanYao});
    }

    SECTION("should correctly handle PinHu Tsumo") {
        PrepareTranscript(1, false);
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("123678m234s56711p")},
                     FTile{.Suit = TileSuit::Characters, .Rank = 8}, 240, 30, 1,
                     {RiichiPatterns::PinHu});

        PrepareTranscript(1, true);
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("123678m234s56711p")},
                     FTile{.Suit = TileSuit::Characters, .Rank = 8}, 240, 30, 1,
                     {RiichiPatterns::Tsumo});
    }
}

TEST_CASE("CalculateScoreChanges", "[RiichiWinMatcher]") {
    Initialize();

    SECTION("should handle simple cases") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{});

        const auto Event = PrepareTranscript(1, true);
        GameView.GameInfo.CommonData.RiichiAmount = 1000;
        GameView.GameInfo.CommonData.GameRepeatIndex = 2;
        TestScoreChanges(1, Event, FHand{.PureHand = ParseTilesSpec("122334m22s345p777z")}, 640, {},
                         {-1500, 4300, -900, -900});

        const auto Event2 = PrepareTranscript(0, false);
        GameView.GameInfo.CommonData.RiichiAmount = 1000;
        GameView.GameInfo.CommonData.GameRepeatIndex = 2;
        TestScoreChanges(0, Event2, FHand{.PureHand = ParseTilesSpec("333m77788p111s777z")}, 2000,
                         {}, {13600, 0, 0, -12600});
    }

    SECTION("should compute tsumo correctly with fewer than 3 payers") {
        const auto TestCalculation = [](RiichiWinOptions::TsumoOptions Option,
                                        std::vector<int32> ExpectedCalculations1,
                                        std::vector<int32> ExpectedCalculations2) {
            WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                            RiichiWinOptions{
                                                                .TsumoCalculation = Option,
                                                            });

            const auto Event = PrepareTranscript(1, true);
            GameView.GameInfo.CommonData.RiichiAmount = 1000;
            GameView.GameInfo.CommonData.GameRepeatIndex = 2;
            GameView.GameInfo.PlayerStates[2].bSkipped = true;
            TestScoreChanges(1, Event, FHand{.PureHand = ParseTilesSpec("122334m22s345p777z")}, 640,
                             {}, ExpectedCalculations1);

            GameView.GameInfo.PlayerStates[0].bSkipped = true;
            TestScoreChanges(1, Event, FHand{.PureHand = ParseTilesSpec("122334m22s345p777z")}, 640,
                             {}, ExpectedCalculations2);
        };

        TestCalculation(RiichiWinOptions::TsumoOptions::DiscardRemainder, {-1500, 3400, 0, -900},
                        {0, 1900, 0, -900});
        TestCalculation(RiichiWinOptions::TsumoOptions::DivideRemainderEqually,
                        {-1800, 4000, 0, -1200}, {0, 3800, 0, -2800});
        TestCalculation(RiichiWinOptions::TsumoOptions::FlatBonus, {-2500, 5400, 0, -1900},
                        {0, 2900, 0, -1900});
        TestCalculation(RiichiWinOptions::TsumoOptions::DivideEqually, {-1500, 4000, 0, -1500},
                        {0, 3800, 0, -2800});
        TestCalculation(RiichiWinOptions::TsumoOptions::DivideProportionally,
                        {-2000, 4100, 0, -1100}, {0, 3800, 0, -2800});
        TestCalculation(RiichiWinOptions::TsumoOptions::ChangeRonValue, {-1500, 3400, 0, -900},
                        {0, 1900, 0, -900});
        TestCalculation(RiichiWinOptions::TsumoOptions::RemainderPaidByOya, {-2200, 4100, 0, -900},
                        {0, 1900, 0, -900});
    }

    SECTION("should handle responsibility payments") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.YakumanResponsibility = {ToPatternID(RiichiPatterns::MajorWinds),
                                                       ToPatternID(RiichiPatterns::MajorDragons)}});
        const auto Event = PrepareTranscript(1, true);
        GameView.GameInfo.CommonData.RiichiAmount = 1000;
        GameView.GameInfo.CommonData.GameRepeatIndex = 2;
        TestScoreChanges(1, Event,
                         FHand{.PureHand = ParseTilesSpec("11z"),
                               .Exposures = {Pung("555z", 0), Pung("666z", 2), Pung("666z", 3),
                                             Pung("777z", 2)}},
                         16000,
                         {{ToPatternID(RiichiPatterns::MajorDragons), 1000},
                          {ToPatternID(RiichiPatterns::AllSymbols), 1000}},
                         {-16200, 65600, -40200, -8200});

        const auto Event2 = PrepareTranscript(1, false);
        GameView.GameInfo.CommonData.RiichiAmount = 1000;
        GameView.GameInfo.CommonData.GameRepeatIndex = 2;
        TestScoreChanges(1, Event2,
                         FHand{.PureHand = ParseTilesSpec("11z"),
                               .Exposures = {Pung("555z", 0), Pung("666z", 2), Pung("666z", 3),
                                             Pung("777z", 2)}},
                         16000,
                         {{ToPatternID(RiichiPatterns::MajorDragons), 1000},
                          {ToPatternID(RiichiPatterns::AllSymbols), 1000}},
                         {0, 65600, -16000, -48600});

        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.YakumanResponsibility = {ToPatternID(RiichiPatterns::MajorWinds),
                                                       ToPatternID(RiichiPatterns::MajorDragons),
                                                       ToPatternID(RiichiPatterns::AllSymbols)}});
        const auto Event3 = PrepareTranscript(1, true);
        GameView.GameInfo.CommonData.RiichiAmount = 1000;
        GameView.GameInfo.CommonData.GameRepeatIndex = 2;
        TestScoreChanges(1, Event3,
                         FHand{.PureHand = ParseTilesSpec("11z"),
                               .Exposures = {Pung("555z", 0), Pung("666z", 2), Pung("666z", 3),
                                             Pung("777z", 2)}},
                         16000,
                         {{ToPatternID(RiichiPatterns::MajorDragons), 1000},
                          {ToPatternID(RiichiPatterns::AllSymbols), 1000}},
                         {0, 65600, -64600, 0});
    }
}

TEST_CASE("GetChonboScoreChanges", "[RiichiWinMatcher]") {
    Initialize();

    WinMatcher = std::make_unique<RiichiWinMatcher>(
        GameView, RiichiPatternOptions{}, RiichiWinOptions{.bChonboScoreForSkippedPlayers = false});

    PrepareTranscript(1, true);
    std::vector<int32> ExpectedScore0{-12000, 4000, 4000, 4000};
    CHECK(WinMatcher->GetChonboScoreChanges(0) == ExpectedScore0);

    std::vector<int32> ExpectedScore1{4000, -8000, 2000, 2000};
    CHECK(WinMatcher->GetChonboScoreChanges(1) == ExpectedScore1);

    GameView.GameInfo.PlayerStates[2].bSkipped = true;
    std::vector<int32> ExpectedScore2{-8000, 4000, 0, 4000};
    CHECK(WinMatcher->GetChonboScoreChanges(0) == ExpectedScore2);

    std::vector<int32> ExpectedScore3{4000, -6000, 0, 2000};
    CHECK(WinMatcher->GetChonboScoreChanges(1) == ExpectedScore3);
}

TEST_CASE("GetWallGameScoreChanges", "[RiichiWinMatcher]") {
    Initialize();

    auto Result = WinMatcher->GetWallGameScoreChanges({});
    CHECK(Result == (std::vector{0, 0, 0, 0}));

    Result = WinMatcher->GetWallGameScoreChanges({2});
    CHECK(Result == (std::vector{-1000, -1000, 3000, -1000}));

    Result = WinMatcher->GetWallGameScoreChanges({3, 2});
    CHECK(Result == (std::vector{-1500, -1500, 1500, 1500}));

    Result = WinMatcher->GetWallGameScoreChanges({3, 1, 2});
    CHECK(Result == (std::vector{-3000, 1000, 1000, 1000}));

    Result = WinMatcher->GetWallGameScoreChanges({3, 1, 2, 0});
    CHECK(Result == (std::vector{0, 0, 0, 0}));
}

TEST_CASE("DoesConcealedKongChangeForm", "[RiichiWinMatcher]") {
    Initialize();
    WinMatcher =
        std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{}, RiichiWinOptions{});
    SECTION("should pass Wikipedia examples") {
        // So long as it's concealed it's fine
        PrepareTranscript(0, true);
        GameView.GameInfo.PlayerStates[0].Hand =
            FHand{.PureHand = ParseTilesSpec("111999s5556677z")};

        auto Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("111999s5556677z")}, ParseTilesSpec("111s"),
            FTile{.Suit = TileSuit::Bamboos, .Rank = 1});
        CHECK(!Result);

        Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("4555m223344p678s")}, ParseTilesSpec("555m"),
            FTile{.Suit = TileSuit::Characters, .Rank = 5});
        CHECK(Result);

        Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("2224555m234p234s")}, ParseTilesSpec("222m"),
            FTile{.Suit = TileSuit::Characters, .Rank = 2});
        CHECK(Result);

        Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("11122333m888p66z")}, ParseTilesSpec("111m"),
            FTile{.Suit = TileSuit::Characters, .Rank = 1});
        CHECK(Result);

        Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("11122333m888p66z")}, ParseTilesSpec("888p"),
            FTile{.Suit = TileSuit::Dots, .Rank = 8});
        CHECK(!Result);

        Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("222333444p77m67s")}, ParseTilesSpec("222p"),
            FTile{.Suit = TileSuit::Dots, .Rank = 2});
        CHECK(Result);

        Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("222333444p77m67s")}, ParseTilesSpec("333p"),
            FTile{.Suit = TileSuit::Dots, .Rank = 3});
        CHECK(Result);
    }

    SECTION("should handle ChuRen") {
        PrepareTranscript(0, true);
        GameView.GameInfo.PlayerStates[0].Hand =
            FHand{.PureHand = ParseTilesSpec("1112455678999m")};

        auto Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("1112455678999m")}, ParseTilesSpec("111m"),
            FTile{.Suit = TileSuit::Characters, .Rank = 1});
        CHECK(!Result);

        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{}, RiichiWinOptions{.bAllowChuRenKong = false});
        Result = WinMatcher->DoesConcealedKongChangeForm(
            0, FHand{.PureHand = ParseTilesSpec("1112455678999m")}, ParseTilesSpec("111m"),
            FTile{.Suit = TileSuit::Characters, .Rank = 1});
        CHECK(Result);
    }
}

TEST_CASE("HuriTen", "[RiichiWinMatcher]") {
    Initialize();
    SECTION("should handle huriten by discards") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{});

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 3,
                                         },
                                         ParseTilesSpec("6s"));
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(WinMatcher->IsRonAllowed(1));
        CHECK(WinMatcher->IsRonAutomaticChonbo(1));
        CHECK(!WinMatcher->IsTsumoAutomaticChonbo(1));

        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p12s777z")};
        CHECK(!WinMatcher->IsRonAutomaticChonbo(1));

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 1,
                                         },
                                         ParseTilesSpec("9s"));
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("19m19s19p1234567z")};
        CHECK(WinMatcher->IsRonAutomaticChonbo(1));

        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{
                                                            .bPartialHuriTen = true,
                                                        });
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(!WinMatcher->IsRonAutomaticChonbo(1));

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 6,
                                         },
                                         ParseTilesSpec("6s"));
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(WinMatcher->IsRonAutomaticChonbo(1));

        WinMatcher =
            std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                               RiichiWinOptions{
                                                   .bPartialHuriTenForPureFourteenCardinals = true,
                                               });
        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 1,
                                         },
                                         ParseTilesSpec("9s"));
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("19m19s19p1234567z")};
        CHECK(!WinMatcher->IsRonAutomaticChonbo(1));
    }

    SECTION("should handle huriten by recent round") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{});

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 3,
                                         },
                                         ParseTilesSpec("12s"), CallType::None,
                                         ParseTilesSpec("6s"));
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(WinMatcher->IsRonAutomaticChonbo(1));

        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p12s777z")};
        CHECK(!WinMatcher->IsRonAutomaticChonbo(1));

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 3,
                                         },
                                         ParseTilesSpec("12s"), CallType::None,
                                         ParseTilesSpec("6s"), CallType::SemiOpenKong);
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(WinMatcher->IsRonAutomaticChonbo(1));

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 3,
                                         },
                                         ParseTilesSpec("12s"), CallType::None,
                                         ParseTilesSpec("6s"), CallType::None, CallType::Pung);
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(WinMatcher->IsRonAutomaticChonbo(1));

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 3,
                                         },
                                         ParseTilesSpec("12s"), CallType::None,
                                         ParseTilesSpec("6s"), CallType::ConcealedKong);
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(!WinMatcher->IsRonAutomaticChonbo(1));
    }

    SECTION("should handle huriten by riichi") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{});

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 3,
                                         },
                                         ParseTilesSpec("12s"), CallType::None,
                                         ParseTilesSpec("6s"), CallType::None, CallType::None,
                                         true);
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p45s777z")};
        CHECK(WinMatcher->IsRonAutomaticChonbo(1));

        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p12s777z")};
        CHECK(!WinMatcher->IsRonAutomaticChonbo(1));
    }

    SECTION("should correctly handle stealing kongs allowed") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bAllowStealConcealedKongFourteenCardinals = true});
        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 1,
                                         },
                                         ParseTilesSpec("6s"), CallType::SemiOpenKong);
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p23s777z")};
        CHECK(WinMatcher->IsRonAllowed(1));

        PrepareTranscriptForHuriTenCheck(1, false,
                                         FTile{
                                             .Suit = TileSuit::Bamboos,
                                             .Rank = 1,
                                         },
                                         ParseTilesSpec("6s"), CallType::ConcealedKong);
        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("333m77788p23s777z")};
        CHECK(!WinMatcher->IsRonAllowed(1));

        GameView.GameInfo.PlayerStates[1].Hand = {.PureHand = ParseTilesSpec("19m9s19p12345677z")};
        CHECK(WinMatcher->IsRonAllowed(1));
    }
}

TEST_CASE("AtoTsuke", "[RiichiWinMatcher]") {
    Initialize();
    SECTION("should correctly require min han for all waits") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{}, RiichiWinOptions{.bRequireMinHanForAllWaits = true});
        PrepareTranscript(1, false);
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("123456m678s55566z")},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 5}, true);
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("123456m678s44555z")},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 5}, false);
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("55m123456789p888s")},
                     FTile{.Suit = TileSuit::Dots, .Rank = 9}, false);
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("55m123456789p888s")},
                     FTile{.Suit = TileSuit::Dots, .Rank = 7}, true);

        // Concealed Tsumo is OK
        PrepareTranscript(1, true);
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("55m123456678p888s")},
                     FTile{.Suit = TileSuit::Dots, .Rank = 8}, true);
    }

    SECTION("should correct identify yaku-hai atotsuke") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bRequireNonAtoTsukeMinHan = true,
                             .bYakuHaiAtoTsukeUnlessInFirstExposure = true});
        PrepareTranscript(1, false);
        TestAtoTsuke(1,
                     FHand{.PureHand = ParseTilesSpec("234m33567s"),
                           .Exposures = {Chow("456p"), Pung("777z")}},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 5}, false);
        TestAtoTsuke(1,
                     FHand{.PureHand = ParseTilesSpec("234m33567s"),
                           .Exposures = {Pung("777z"), Chow("456p")}},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 5}, true);
        TestAtoTsuke(
            1, FHand{.PureHand = ParseTilesSpec("234m33567s777z"), .Exposures = {Chow("456p")}},
            FTile{.Suit = TileSuit::Bamboos, .Rank = 5}, true);
        // This is a very weird one. Because only yaku-hai is considered for ato-tsuke,
        // MinorDragons is not ato-tsuke
        TestAtoTsuke(1,
                     FHand{.PureHand = ParseTilesSpec("234p77z"),
                           .Exposures = {Pung("555s"), Pung("666z"), Pung("555z")}},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 7}, true);

        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bRequireNonAtoTsukeMinHan = true,
                             .bYakuHaiAtoTsukeUnlessInFirstExposure = true,
                             .bYakuCompleteInPureHandIsAtoTsukeIfExposed = true});
        TestAtoTsuke(
            1, FHand{.PureHand = ParseTilesSpec("234m33567s777z"), .Exposures = {Chow("456p")}},
            FTile{.Suit = TileSuit::Bamboos, .Rank = 5}, false);
    }

    SECTION("should correctly handle non-yaku hai ato-tsuke") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bRequireNonAtoTsukeMinHan = true,
                             .bYakuHaiAtoTsukeUnlessInFirstExposure = true,
                             .bExposedYakusAreAtoTsukeUnlessInFirstExposure = true});
        PrepareTranscript(1, false);
        TestAtoTsuke(
            1, FHand{.PureHand = ParseTilesSpec("678m222678p11s"), .Exposures = {Chow("678s")}},
            FTile{.Suit = TileSuit::Dots, .Rank = 2}, true);
        TestAtoTsuke(
            1, FHand{.PureHand = ParseTilesSpec("678m678p11678s"), .Exposures = {Pung("222p")}},
            FTile{.Suit = TileSuit::Bamboos, .Rank = 1}, true);
        TestAtoTsuke(1,
                     FHand{.PureHand = ParseTilesSpec("678m678p11s"),
                           .Exposures = {Pung("222p"), Chow("678s")}},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 1}, false);
        TestAtoTsuke(1,
                     FHand{.PureHand = ParseTilesSpec("11345s"),
                           .Exposures = {Chow("678s"), Pung("444z"), Pung("777z")}},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 4}, true);
        TestAtoTsuke(1,
                     FHand{.PureHand = ParseTilesSpec("11m"),
                           .Exposures = {Chow("678s"), Pung("555z"), Pung("666z"), Pung("777z")}},
                     FTile{.Suit = TileSuit::Characters, .Rank = 1}, false);

        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bRequireNonAtoTsukeMinHan = true,
                             .bYakuHaiAtoTsukeUnlessInFirstExposure = true,
                             .bExposedYakusAreAtoTsukeUnlessInFirstExposure = true,
                             .bLastTileIsExposureForAtoTsuke = true});
        TestAtoTsuke(
            1, FHand{.PureHand = ParseTilesSpec("123456789p11s"), .Exposures = {Pung("111m")}},
            FTile{.Suit = TileSuit::Dots, .Rank = 5}, false);
        TestAtoTsuke(
            1, FHand{.PureHand = ParseTilesSpec("123456789p11s"), .Exposures = {Pung("111m")}},
            FTile{.Suit = TileSuit::Bamboos, .Rank = 1}, true);
    }

    SECTION("should correctly require common yaku") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bRequireCommonYakuForAllWaits = true});
        PrepareTranscript(1, false);
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("234777m789p55666z")},
                     FTile{.Suit = TileSuit::Symbols, .Rank = 6}, false);
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("23477789p345s678m")},
                     FTile{.Suit = TileSuit::Dots, .Rank = 9}, false);
        // Three concealed pungs is the common yaku (even though it is superseded by four
        // concealed pungs)
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("11133p555777888s")},
                     FTile{.Suit = TileSuit::Dots, .Rank = 3}, true);
        // Some argue that there is no common yaku here because with 2p, three concealed pung
        // would not be used as it is worse than PinHu + YiPeiKo + ContainsCardinals. But I
        // don't really agree; I believe that as "ThreeConcealedPung" is attainable also in the
        // other wait, it cannot be said to be atotsuke.
        TestAtoTsuke(1, FHand{.PureHand = ParseTilesSpec("11133p777888999s")},
                     FTile{.Suit = TileSuit::Dots, .Rank = 3}, true);
    }

    SECTION("should correctly score with ato-tsuke") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bRequireNonAtoTsukeMinHan = true,
                             .bYakuHaiAtoTsukeUnlessInFirstExposure = true,
                             .bExposedYakusAreAtoTsukeUnlessInFirstExposure = true,
                             .bLastTileIsExposureForAtoTsuke = true,
                             .bIgnoreAtoTsukeYakuInScoring = true});
        PrepareTranscript(1, false);
        TestScoreWin(1,
                     FHand{.PureHand = ParseTilesSpec("234m234s99s"),
                           .Exposures = {Chow("234p"), Pung("222z")}},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 9}, 240, 30, 1,
                     {RiichiPatterns::ThreeSuitChows});
        TestScoreWin(1,
                     FHand{.PureHand = ParseTilesSpec("234m234s99s"),
                           .Exposures = {Pung("333z"), Chow("234p")}},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 9}, 0, 0, 0, {});
    }

    SECTION("should correctly score with common han requirement") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(
            GameView, RiichiPatternOptions{},
            RiichiWinOptions{.bRequireCommonYakuForAllWaits = true,
                             .bIgnoreNonCommonYakuInScoring = true});
        PrepareTranscript(1, false);
        TestScoreWin(1, FHand{.PureHand = ParseTilesSpec("123789p12378999s")},
                     FTile{.Suit = TileSuit::Bamboos, .Rank = 9}, 240, 30, 1,
                     {RiichiPatterns::PinHu});
    }
}

TEST_CASE("WallGameTenPai", "[RiichiWinMatcher]") {
    Initialize();

    SECTION("should handle regular tenpai") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{});
        PrepareTranscript(1, false);

        GameView.GameInfo.PlayerStates[1].Hand =
            FHand{.PureHand = ParseTilesSpec("123789p7899s"), .Exposures = {Chow("123s")}};
        CHECK(WinMatcher->IsTenPaiAtWallGame(1));

        GameView.GameInfo.PlayerStates[1].Hand =
            FHand{.PureHand = ParseTilesSpec("123789p899s1z"), .Exposures = {Chow("123s")}};
        CHECK(!WinMatcher->IsTenPaiAtWallGame(1));
    }

    SECTION("should handle require yaku tenpai") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{
                                                            .bInsufficientCountsAsTenPai = false,
                                                        });
        PrepareTranscript(1, false);

        // Only 9s has yaku
        GameView.GameInfo.PlayerStates[1].Hand =
            FHand{.PureHand = ParseTilesSpec("123789p7899s"), .Exposures = {Chow("123s")}};
        CHECK(WinMatcher->IsTenPaiAtWallGame(1));

        GameView.GameInfo.PlayerStates[1].Hand =
            FHand{.PureHand = ParseTilesSpec("123789p6899s"), .Exposures = {Chow("123s")}};
        CHECK(!WinMatcher->IsTenPaiAtWallGame(1));
    }

    SECTION("should handle huriten ban") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{
                                                            .bHuriTenCountsAsTenPai = false,
                                                        });
        PrepareTranscript(1, false);

        GameView.GameInfo.PlayerStates[1].Discards =
            FDiscards{.Tiles = ParseTilesSpec("1234567z6s")};
        GameView.GameInfo.PlayerStates[1].Hand =
            FHand{.PureHand = ParseTilesSpec("123789p7899s"), .Exposures = {Chow("123s")}};
        CHECK(!WinMatcher->IsTenPaiAtWallGame(1));
    }

    SECTION("should handle require tenpai tiles remain") {
        WinMatcher = std::make_unique<RiichiWinMatcher>(GameView, RiichiPatternOptions{},
                                                        RiichiWinOptions{
                                                            .bNoRemainingTileCountsAsTenPai = false,
                                                        });
        PrepareTranscript(1, false);

        // 6s is "openly" exhausted, but 9s is not openly exhausted
        GameView.GameInfo.PlayerStates[0].Discards = FDiscards{.Tiles = ParseTilesSpec("9s")};
        GameView.GameInfo.PlayerStates[0].Hand =
            FHand{.PureHand = ParseTilesSpec("9s"), .Exposures = {Chow("666s")}};
        GameView.GameInfo.PlayerStates[1].Hand =
            FHand{.PureHand = ParseTilesSpec("123789p7899s"), .Exposures = {Chow("456s")}};
        CHECK(WinMatcher->IsTenPaiAtWallGame(1));

        // Both 6s and 9s are openly exhausted
        GameView.GameInfo.PlayerStates[0].Discards = FDiscards{.Tiles = ParseTilesSpec("9s")};
        GameView.GameInfo.PlayerStates[0].Hand =
            FHand{.PureHand = ParseTilesSpec("1s"), .Exposures = {Chow("666s"), Chow("789s")}};
        GameView.GameInfo.PlayerStates[1].Hand =
            FHand{.PureHand = ParseTilesSpec("123789p7899s"), .Exposures = {Chow("456s")}};
        CHECK(!WinMatcher->IsTenPaiAtWallGame(1));
    }
}
