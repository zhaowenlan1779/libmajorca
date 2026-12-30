#include <array>
#include <catch2/generators/catch_generators.hpp>
#include "Tests/CoreTestTable.h"

TEST_CASE("Each untouched terminal and honor river earns an independent tsumo", "[Nagashi]") {
    auto O = StandardRiichiOptions();
    auto& N = O.WinOptions.Nagashi;
    std::vector<int32> Expected{8000, -6000, 4000, -6000};
    bool First = false;
    SECTION("Replace tenpai payments") {}
    SECTION("Add tenpai payments at a different base") {
        N.BaseScore = 1000;
        N.ReplaceWallPayment = false;
        Expected = {3000, 0, 1000, -4000};
    }
    SECTION("First gets deposits and honba") {
        N.AwardDeposits = N.AwardRepeatFees = First = true;
        Expected = {7800, -6200, 6600, -6200};
    }
    SECTION("All get honba and only first gets deposits") {
        N.AwardDeposits = N.AwardRepeatFees = true;
        Expected = {8400, -6400, 6400, -6400};
    }
    Table T(O);
    T.PrepareTurn();
    auto& Info = T.Game().GameInfo;
    Info.CommonData.GameRepeatIndex = 2;
    Info.CommonData.RiichiAmount = 2000;
    Info.PlayerStates[0].Discards.Tiles = ParseTilesSpec("19s19p1z");
    Info.PlayerStates[1].Discards.Tiles = ParseTilesSpec("195p");
    Info.PlayerStates[2].Discards.Tiles = ParseTilesSpec("19m7z");
    Info.PlayerStates[3].Discards.Tiles = ParseTilesSpec("9s");
    Info.PlayerStates[3].Discards.TileOrientations = {TileOrientation::Taken};
    const auto Result = T.Game().GetWinMatcher().SettleWallGame({1}, std::array{1, 2, 3, 0}, First);
    CHECK(Result.Awardees == std::vector<int32>{2, 0});
    CHECK(Result.ScoreChanges == Expected);
}

TEST_CASE("Nagashi can change dealer continuation independently of tenpai", "[Nagashi]") {
    auto O = StandardRiichiOptions();
    const bool Win = GENERATE(false, true);
    O.WinOptions.Nagashi.CountsAsWin = Win;
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(2).PureHand = ParseTilesSpec("479m14578s1479p4z");
    G.GameInfo.WallIndex += G.GetNumRemainingTiles();
    REQUIRE(T.DiscardOne());
    REQUIRE(G.Transcript.back().Type == Event::GameEnd);
    CHECK(G.Transcript.back().Data ==
          std::vector<int32>{static_cast<int32>(GameEndReason::WallGame), 0, 0});
    CHECK(G.GameInfo.PlayerPersistentStates[0].Score == 37000);
    T.Acknowledge();
    CHECK((T.Game().GameInfo.CommonData.PlayerSeats[0] == 0) == Win);
}

TEST_CASE("Extracting a configured tile takes one replacement, preserving a closed hand",
          "[Nuki]") {
    auto O = StandardRiichiOptions();
    O.Flower.NukiTiles = ParseTilesSpec("4z1m1f");
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    auto& H = T.Hand(0);
    H.PureHand = ParseTilesSpec("123456m123s4444z1f");
    const auto Remaining = G.GetNumRemainingTiles();
    auto Extract = [&](FTile Tile) {
        return T.Match.ProcessInput(0, {.Type = Event::Call,
                                        .Player = 0,
                                        .Tiles = {Tile},
                                        .Data = {static_cast<int32>(CallType::Flower),
                                                 static_cast<int32>(Tile.Suit), Tile.Rank}});
    };
    CHECK_FALSE(Extract(ParseTilesSpec("2m")[0]));
    for (const auto Tile : ParseTilesSpec("4444z1f1m")) {
        REQUIRE(Extract(Tile));
        REQUIRE(G.Transcript.back().Type == Event::Pick);
        CHECK(G.Transcript.back().Player == 0);
        CHECK(H.PureHand.size() == 14);
        CHECK(G.GetWinMatcher().IsHandConcealed(0));
    }
    REQUIRE(H.Exposures.size() == 1);
    CHECK(H.Exposures[0].Tiles.size() == 6);
    CHECK(G.GetNumRemainingTiles() == Remaining - 6);
    CHECK(G.GameInfo.WallIndexBack == 4);
}

TEST_CASE("Nuki bonus is rounded once and rinshan is optional", "[Nuki]") {
    auto O = StandardRiichiOptions();
    const bool Rinshan = GENERATE(false, true);
    const int Count = GENERATE(1, 2, 3, 4);
    O.PatternOptions.FlowerCountsAsKongTsumo = Rinshan;
    O.WinOptions.HalfHanPerFlower = 1;
    O.WinOptions.FuPerFlower = 4;
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    auto Flowers = std::vector<FTile>(Count, ParseTilesSpec("4z")[0]);
    T.Hand(0) = {
        .PureHand = ParseTilesSpec("234678m234p44s56s7s"),
        .Exposures = {{.Type = ExposureType::Flowers, .Tiles = Flowers, .OriginalTiles = Flowers}}};
    G.Transcript = {{.Type = Event::Discard, .Player = 0},
                    {.Type = Event::Call,
                     .Player = 0,
                     .Tiles = {Flowers[0]},
                     .Data = {static_cast<int32>(CallType::Flower)}},
                    {.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("7s")}};
    const auto Win = G.GetWinMatcher().ScoreWin(0);
    REQUIRE(Win);
    CHECK(Win->Fu == (20 + 4 * Count + 9) / 10 * 10);
    CHECK(Win->Han == 3 + Count / 2 + Rinshan);
}

TEST_CASE("WRC renhou gives a standalone mangan or the better ordinary score", "[Presets]") {
    Table T(PresetRiichiOptions(RiichiPreset::WRC2025));
    T.PrepareTurn();
    auto& G = T.Game();
    bool Flush = false;
    SECTION("Dora do not combine with renhou") {
        T.Hand(1).PureHand = ParseTilesSpec("23m456s234789p44z");
        G.GameInfo.DoraIndicators = ParseTilesSpec("3z");
    }
    SECTION("An ordinary higher score wins") {
        T.Hand(1).PureHand = ParseTilesSpec("2345678945699m");
        Flush = true;
    }
    G.Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m")}};
    const auto Win = G.GetWinMatcher().ScoreWin(1);
    REQUIRE(Win);
    if (Flush) {
        CHECK(Win->BaseScore > 2000);
    } else {
        CHECK(Win->BaseScore == 2000);
        REQUIRE(Win->Patterns.size() == 1);
        CHECK(Win->Patterns.front().PatternId == ToPatternID(RiichiPatterns::HumanWin));
    }
}

TEST_CASE("Standalone Human Win uses the configured han and scoring table", "[Renhou]") {
    auto O = PresetRiichiOptions(RiichiPreset::WRC2025);
    O.PatternOptions.HumanWinHan = 2;
    auto Hand = ParseTilesSpec("23m456s234789p55z");
    auto Indicators = ParseTilesSpec("4z");
    int Han = 2;
    int Base = 640; // 40 fu, 2 han
    bool Human = true;
    SECTION("Dora alone cannot qualify the ordinary hand") {
        Indicators = ParseTilesSpec("444z");
    }
    SECTION("Standalone score uses the configured limit") {
        O.PatternOptions.HumanWinHan = Han = 6;
        O.WinOptions.ScoreLimitHans = {{0, 2000}, {6, 3500}};
        Base = 3500;
    }
    SECTION("A yakuman displaces non-yakuman Human Win in either pattern search") {
        const bool CommonOnly = GENERATE(false, true);
        O.WinOptions.bRequireCommonYakuForAllWaits = CommonOnly;
        O.WinOptions.bIgnoreNonCommonYakuInScoring = CommonOnly;
        Hand = ParseTilesSpec("555666777z23m44p");
        Han = 1000;
        Base = O.WinOptions.YakumanBaseScore;
        Human = false;
    }
    SECTION("Human Win can itself be a yakuman") {
        O.PatternOptions.HumanWinHan = Han = 1000;
        Base = O.WinOptions.YakumanBaseScore;
    }
    SECTION("Pinfu and dora win below mangan") {
        Hand = ParseTilesSpec("23m456s234789p33z");
        Indicators = ParseTilesSpec("2z");
        Han = 3;
        Base = 960; // 30 fu, 3 han
        Human = false;
    }
    SECTION("The two alternatives cannot pool han to meet a minimum") {
        Hand = ParseTilesSpec("23m456s234789p33z");
        O.WinOptions.MinRequiredHan = 3;
        Han = 0;
    }
    Table T(O);
    T.PrepareTurn();
    T.Hand(1).PureHand = Hand;
    T.Game().GameInfo.DoraIndicators = Indicators;
    T.Game().Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m")}};
    const auto Win = T.Game().GetWinMatcher().ScoreWin(1);
    if (!Han) {
        CHECK_FALSE(Win);
        return;
    }
    REQUIRE(Win);
    CHECK(Win->Han == Han);
    CHECK(Win->BaseScore == Base);
    if (Human) {
        REQUIRE(Win->Patterns.size() == 1);
        CHECK(Win->Patterns.front().PatternId == ToPatternID(RiichiPatterns::HumanWin));
        CHECK(Win->Patterns.front().BaseScore == Han);
    } else {
        CHECK(std::none_of(Win->Patterns.begin(), Win->Patterns.end(), [](const auto& Pattern) {
            return Pattern.PatternId == ToPatternID(RiichiPatterns::HumanWin);
        }));
    }
}

TEST_CASE("Dealer can extract from the opening hand and be robbed", "[Nuki]") {
    auto O = StandardRiichiOptions();
    O.Flower.NukiTiles = ParseTilesSpec("1m");
    O.WinOptions.bAllowStealFlower = true;
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    G.Transcript.back().Tiles = T.Hand(0).PureHand;
    T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
    const auto Left = G.GetNumRemainingTiles();
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Call,
                                     .Player = 0,
                                     .Tiles = ParseTilesSpec("1m"),
                                     .Data = {static_cast<int32>(CallType::Flower),
                                              static_cast<int32>(TileSuit::Characters), 1}}));
    REQUIRE(T.Call(2, CallType::Ron));
    CHECK(T.Hand(0).Exposures.empty());
    CHECK(G.GetNumRemainingTiles() == Left);
    CHECK(G.GameInfo.PlayerPersistentStates[2].Score > 25000);
}

TEST_CASE("Nagashi priority follows the final discard, even though East declares first",
          "[Nagashi]") {
    auto O = StandardRiichiOptions();
    O.WinOptions.Nagashi.AwardDeposits = true;
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(2).PureHand = ParseTilesSpec("479m14578s1479p4z");
    G.GameInfo.PlayerStates[2].Discards.Tiles = ParseTilesSpec("9p");
    G.GameInfo.CommonData.RiichiAmount = 2000;
    G.GameInfo.WallIndex += G.GetNumRemainingTiles();
    REQUIRE(T.DiscardOne());
    REQUIRE(G.Transcript.back().Data ==
            std::vector<int32>{static_cast<int32>(GameEndReason::WallGame), 0, 2, 0});
    CHECK(G.Transcript.back().ScoreChanges == std::vector<int32>{8000, -6000, 6000, -6000});
    CHECK(G.GameInfo.CommonData.RiichiAmount == 0);
}

TEST_CASE("Mahjong Soul chooses the highest value winning tile for tenhou", "[Presets]") {
    Table T(PresetRiichiOptions(RiichiPreset::MahjongSoul));
    auto& G = T.Game();
    const auto P = G.GetStartingPlayer();
    T.Hand(P).PureHand = ParseTilesSpec("111m222p333s444z55s");
    G.Transcript.back().Tiles = T.Hand(P).PureHand;
    std::swap(G.Transcript.back().Tiles.front(), G.Transcript.back().Tiles.back());
    auto Win = G.GetWinMatcher().ScoreWin(P);
    REQUIRE(Win);
    CHECK(Win->Han == 3000);
}

TEST_CASE("Final deposits, oka and tied uma follow the preset", "[Presets]") {
    const bool WRC = GENERATE(true, false);
    auto O = PresetRiichiOptions(WRC ? RiichiPreset::WRC2025 : RiichiPreset::Tenhou);
    O.CommonOptions.Seed = 42;
    Table T(O);
    auto& G = T.Game();
    auto& Common = G.GameInfo.CommonData;
    const auto First = G.GetStartingPlayer();
    Common.SetIndex = O.CommonOptions.MaxNumSets;
    Common.GameIndex = 4;
    Common.RiichiAmount = 1000;
    T.Match.OnGameEnd(
        {.Type = Event::GameEnd, .Data = {static_cast<int32>(GameEndReason::WallGame)}});
    T.Acknowledge();
    auto& End = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents.back();
    REQUIRE(End.Type == Event::MatchEnd);
    REQUIRE(End.Data.size() == 8);
    CHECK(End.Data[0] == First);
    if (WRC) {
        CHECK(End.ScoreChanges.empty());
        for (std::size_t I = 1; I < End.Data.size(); I += 2)
            CHECK(End.Data[I] == 0);
    } else {
        CHECK(End.ScoreChanges[First] == 1000);
        CHECK(End.Data[1] == 36000);
        CHECK(End.Data[7] == -25000);
    }
}

TEST_CASE("Tied leaders use opening seats for dealer stop and settlement", "[Presets][Ties]") {
    using Policy = CommonMahjongOptions::TiePolicy;
    const auto Ties = GENERATE(Policy::PreferFirstPlayer, Policy::PreferLastPlayer, Policy::SplitTies);
    const bool DealerMayRepeat = GENERATE(false, true);
    auto O = PresetRiichiOptions(RiichiPreset::Tenhou);
    auto& C = O.CommonOptions;
    C.Ties = Ties;
    if (DealerMayRepeat)
        C.OyaRepeat.assign(4, CommonMahjongOptions::OyaRepeatOption::NoTen);
    C.Seed = 42;
    Table T(O);
    auto& Info = T.Game().GameInfo;
    const int32 First = T.Game().GetStartingPlayer();
    auto& Seats = Info.CommonData.PlayerSeats;
    const int32 Last = std::find(Seats.begin(), Seats.end(), 3) - Seats.begin();
    // The opening North is now the dealer. Both leaders reach the target.
    for (auto& Seat : Seats)
        Seat = (Seat + 1) % 4;
    Info.CommonData.SetIndex = C.RegularNumSets;
    Info.CommonData.GameIndex = C.NumGamesPerSet;
    Info.CommonData.RiichiAmount = 2000;
    for (auto& P : Info.PlayerPersistentStates)
        P.Score = 19000;
    Info.PlayerPersistentStates[First].Score = 31000;
    Info.PlayerPersistentStates[Last].Score = 29000;
    std::vector<int32> Payment(4);
    Payment[First] = -1000;
    Payment[Last] = 1000;

    T.Match.OnGameEnd({.Type = Event::GameEnd,
                       .Data = {static_cast<int32>(GameEndReason::WallGame)},
                       .ScoreChanges = Payment});
    T.Acknowledge();
    const auto& End = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents.back();
    if (DealerMayRepeat && Ties == Policy::PreferFirstPlayer) {
        CHECK(End.Type != Event::MatchEnd);
        CHECK(T.Game().GameInfo.CommonData.GameRepeatIndex == 1);
        return;
    }
    REQUIRE(End.Type == Event::MatchEnd);
    REQUIRE(End.Data.size() == 8);
    REQUIRE(End.ScoreChanges.size() == 4);
    CHECK(End.Data[0] == (Ties == Policy::PreferLastPlayer ? Last : First));
    const bool Split = Ties == Policy::SplitTies;
    CHECK(End.ScoreChanges[End.Data[0]] == (Split ? 1000 : 2000));
    CHECK(End.ScoreChanges[End.Data[2]] == (Split ? 1000 : 0));
    CHECK(End.Data[1] == (Split ? 26000 : 42000));
    CHECK(End.Data[3] == (Split ? 26000 : 10000));
}

TEST_CASE("An uneven deposit split preserves the original tied places", "[Ties]") {
    auto O = PresetRiichiOptions(RiichiPreset::WRC2025);
    O.CommonOptions.bAwardFinalDeposits = true;
    Table T(O);
    auto& Info = T.Game().GameInfo;
    Info.CommonData.SetIndex = 2;
    Info.CommonData.GameIndex = 4;
    Info.CommonData.RiichiAmount = 1000;
    for (int32 P = 0; P < 4; ++P)
        Info.PlayerPersistentStates[P].Score = Info.CommonData.PlayerSeats[P] == 3 ? 26000 : 31000;
    T.Match.OnGameEnd(
        {.Type = Event::GameEnd, .Data = {static_cast<int32>(GameEndReason::WallGame)}});
    T.Acknowledge();
    const auto& End = static_cast<RecordingServer&>(*T.System.Server).SeatZeroEvents.back();
    REQUIRE(End.Type == Event::MatchEnd);
    REQUIRE(End.Data.size() == 8);
    CHECK(End.Data[1] == 6334);
    CHECK(End.Data[3] == 6333);
    CHECK(End.Data[5] == 6333);
    CHECK(End.Data[7] == -19000);
    CHECK(Info.CommonData.RiichiAmount == 0);
}

TEST_CASE("WRC assigns each fed yakuman to its own payer", "[Presets]") {
    Table T(PresetRiichiOptions(RiichiPreset::WRC2025));
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.CommonData.GameRepeatIndex = 1;
    auto Kong = [](std::string_view Spec, int From) {
        const auto Tiles = ParseTilesSpec(Spec);
        return FExposure{.Type = ExposureType::OpenKong,
                         .Tiles = Tiles,
                         .OriginalTiles = Tiles,
                         .CalledTileIndex = 0,
                         .FromPlayer = From};
    };
    T.Hand(1).Exposures = {Kong("5555z", 3), Kong("6666z", 0), Kong("7777z", 2), Kong("1111s", 3)};
    const WinningCombination Win{
        .BaseScore = 16000,
        .Patterns = {{.PatternId = ToPatternID(RiichiPatterns::MajorDragons), .BaseScore = 1000},
                     {.PatternId = ToPatternID(RiichiPatterns::FourKongs), .BaseScore = 1000}}};
    FTranscriptEvent Call{
        .Type = Event::Call, .Player = 1, .Data = {static_cast<int32>(CallType::Tsumo)}};
    SECTION("Each player pays their share of honba on tsumo") {
        CHECK(G.GetWinMatcher().CalculateScoreChanges(Call, Win) ==
              std::vector<int32>{-100, 64300, -32100, -32100});
    }
    SECTION("The discarder pays all honba and half of each yakuman") {
        G.Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m")}};
        Call.Data.front() = static_cast<int32>(CallType::Ron);
        Call.WinSourceIndex = 0;
        CHECK(G.GetWinMatcher().CalculateScoreChanges(Call, Win) ==
              std::vector<int32>{-32300, 64300, -16000, -16000});
    }
}

TEST_CASE("Only the draw can be extracted in riichi and a replacement must exist", "[Nuki]") {
    auto O = StandardRiichiOptions();
    O.Flower.NukiTiles = ParseTilesSpec("12m");
    Table T(O);
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.PlayerStates[0].bRiichi = true;
    auto Extract = [&](int Rank) {
        return T.Match.ProcessInput(0, {.Type = Event::Call,
                                        .Player = 0,
                                        .Tiles = {{TileSuit::Characters, Rank}},
                                        .Data = {static_cast<int32>(CallType::Flower),
                                                 static_cast<int32>(TileSuit::Characters), Rank}});
    };
    CHECK_FALSE(Extract(2));
    SECTION("No replacement on an empty wall") {
        G.GameInfo.WallIndex += G.GetNumRemainingTiles();
        CHECK_FALSE(Extract(1));
    }
    SECTION("The actual draw is legal") {
        CHECK(Extract(1));
        REQUIRE(G.Transcript.back().Type == Event::Pick);
        CHECK(G.Transcript.back().Player == 0);
    }
}

TEST_CASE("Nuki cannot supply the missing yaku on Ron", "[Nuki]") {
    Table T;
    T.PrepareTurn();
    auto& H = T.Hand(1);
    H.PureHand = ParseTilesSpec("23m456s234789p55z");
    const auto North = ParseTilesSpec("44z");
    H.Exposures = {{.Type = ExposureType::Flowers, .Tiles = North, .OriginalTiles = North}};
    T.Game().Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m")}};
    CHECK_FALSE(T.Game().GetWinMatcher().ScoreWin(1));
    // A non-value pair gives pinfu on the same two-sided wait.
    H.PureHand = ParseTilesSpec("23m456s234789p33z");
    const auto Win = T.Game().GetWinMatcher().ScoreWin(1);
    REQUIRE(Win);
    CHECK(Win->Han == 3);
}
