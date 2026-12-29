#include <stdexcept>
#include <catch2/generators/catch_generators.hpp>
#include "Tests/CoreTestTable.h"

namespace {
using Timing = NoGameOptions::FourKongsTiming;
using SamePlayer = NoGameOptions::SamePlayerRule;

void CheckEnd(Table& T, GameEndReason Reason) {
    const auto& G = T.Game();
    REQUIRE(G.Transcript.back().Type == Event::GameEnd);
    CHECK(G.Transcript.back().Data.front() == static_cast<int32>(Reason));
    CHECK(G.FullTranscript.back().Type == Event::GameEnd);
    CHECK(std::count_if(G.Transcript.begin(), G.Transcript.end(),
                        [](const auto& E) { return E.Type == Event::GameEnd; }) == 1);
}

bool Offered(Table& T, CallType Type) {
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer Local(T.Match.Rules, Client);
    Local.GameInfo = T.Game().GameInfo;
    Local.Transcript = T.Game().Transcript;
    Local.NextDiscardPlayer = T.Game().NextDiscardPlayer;
    Local.NextPickPlayer = T.Game().NextPickPlayer;
    Local.UpdateAllowedCalls();
    const auto Choices = Local.GetAllowedCalls();
    return std::any_of(Choices.begin(), Choices.end(),
                       [Type](const auto& Choice) { return Choice.first == Type; });
}

void AddKongs(Table& T, int32 Player, int32 Count) {
    T.Hand(Player).PureHand.resize(13 - 3 * Count);
    for (int32 i = 0; i < Count; ++i) {
        const auto Tiles = std::vector<FTile>(4, FTile{TileSuit::Dots, 5 + i});
        T.Hand(Player).Exposures.push_back(
            {.Type = ExposureType::ConcealedKong, .Tiles = Tiles, .OriginalTiles = Tiles});
    }
}

bool Concealed(Table& T) {
    return T.Match.ProcessInput(0, {.Type = Event::Call,
                                    .Player = 0,
                                    .Tiles = ParseTilesSpec("1111m"),
                                    .Data = {static_cast<int32>(CallType::ConcealedKong), 0, 1}});
}

void CheckWindDiscard(Table& T, const std::vector<FTile>& Wind, bool bDraw) {
    auto& G = T.Game();
    G.Transcript.back().Tiles = Wind;
    T.Hand(0).PureHand.back() = Wind.front();
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Discard,
                                     .Player = 0,
                                     .Tiles = Wind,
                                     .Data = {0},
                                     .bIsLastPickedTile = true}));
    if (bDraw) {
        CheckEnd(T, GameEndReason::FourWinds);
    } else {
        CHECK(G.Transcript.back().Type == Event::Pick);
    }
}

bool Pass(Table& T, int32 Player) {
    return T.Match.ProcessInput(Player, {.Type = Event::Pass, .Player = Player});
}
} // namespace

TEST_CASE("Special draws and Chonbos select the next dealer and counter independently",
          "[NoGame][Match]") {
    using Deal = CommonMahjongOptions::DealContinuation;
    const auto Action = GENERATE(Deal::AdvanceReset, Deal::AdvanceIncrement, Deal::RepeatIncrement,
                                 Deal::RepeatUnchanged);
    auto Options = MakeOptions(MultiRon::AllowAll);
    auto& O = Options.CommonOptions;
    O.SeatChange = CommonMahjongOptions::GameSeatChange::FirstWinnerGoesFirst;
    int Offender = -1;
    SECTION("Nine Nines") {
        O.AfterNoGame = Action;
    }
    SECTION("Another player commits Chonbo") {
        Offender = 0;
        O.AfterOtherChonbo = Action;
    }
    SECTION("The dealer is one of two offenders") {
        Offender = 3;
        O.AfterOyaChonbo = Action;
    }
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.CommonData.GameRepeatIndex = 2;
    G.GameInfo.CommonData.PlayerSeats = {1, 2, 3, 0};
    if (Offender == -1) {
        T.Hand(0).PureHand = ParseTilesSpec("19m19s19p123z23456m");
        REQUIRE(T.Call(0, CallType::DeclareNoGame));
        CheckEnd(T, GameEndReason::NineNine);
    } else {
        G.Transcript.push_back({.Type = Event::Chonbo, .Player = 0});
        if (Offender == 3)
            G.Transcript.push_back({.Type = Event::Chonbo, .Player = 3});
        T.Match.OnGameEnd(
            {.Type = Event::GameEnd, .Data = {static_cast<int>(GameEndReason::Chonbo)}});
    }
    T.Acknowledge();
    const auto& Next = T.Game().GameInfo.CommonData;
    const bool Advance = Action == Deal::AdvanceReset || Action == Deal::AdvanceIncrement;
    CHECK(T.Game().GetStartingPlayer() == (Advance ? 0 : 3));
    CHECK(Next.GameIndex == (Advance ? 2 : 1));
    CHECK(Next.TotalGameIndex == 2);
    CHECK(Next.GameRepeatIndex == (Action == Deal::AdvanceReset      ? 0
                                   : Action == Deal::RepeatUnchanged ? 2
                                                                     : 3));
    CHECK(T.Match.MatchTranscript.front().CommonData.GameRepeatIndex == 2);
}

TEST_CASE("A forced dealer change on Chonbo bypasses the optional repeat decision",
          "[NoGame][Match]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.CommonOptions.bIsOyaRepeatOptional = true;
    Options.CommonOptions.bIncrementRepeatOnDecline = true;
    Options.CommonOptions.AfterOyaChonbo = CommonMahjongOptions::DealContinuation::AdvanceReset;
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.CommonData.GameRepeatIndex = 3;
    G.GameInfo.CommonData.GameIndex = 4;
    G.Transcript.push_back({.Type = Event::Chonbo, .Player = 0});
    T.Match.OnGameEnd({.Type = Event::GameEnd, .Data = {static_cast<int>(GameEndReason::Chonbo)}});
    REQUIRE(G.Transcript.back().Data.at(1) == 0);
    T.Acknowledge();
    const auto& Next = T.Game().GameInfo.CommonData;
    CHECK(Next.GameRepeatIndex == 0);
    CHECK(Next.SetIndex == 2);
    CHECK(Next.GameIndex == 1);
    CHECK(T.Game().GetStartingPlayer() == 1);
}

TEST_CASE("Optional unchanged repeats preserve the counter only when accepted", "[NoGame][Match]") {
    const bool Accept = GENERATE(false, true);
    const bool IncrementOnDecline = GENERATE(false, true);
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.CommonOptions.bIsOyaRepeatOptional = true;
    Options.CommonOptions.bIncrementRepeatOnDecline = IncrementOnDecline;
    Options.CommonOptions.AfterNoGame = CommonMahjongOptions::DealContinuation::RepeatUnchanged;
    Table T(Options);
    T.PrepareTurn();
    T.Game().GameInfo.CommonData.GameRepeatIndex = 3;
    T.Hand(0).PureHand = ParseTilesSpec("19m19s19p123z23456m");
    REQUIRE(T.Call(0, CallType::DeclareNoGame));
    REQUIRE(T.Game().Transcript.back().Data.at(1) == 1);
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::GameEndOk, .Player = 0, .Data = {Accept}}));
    for (int P = 1; P < 4; ++P)
        REQUIRE(T.Match.ProcessInput(P, {.Type = Event::GameEndOk, .Player = P}));
    CHECK(T.Game().GetStartingPlayer() == (Accept ? 0 : 1));
    CHECK(T.Game().GameInfo.CommonData.GameIndex == (Accept ? 1 : 2));
    const int DeclinedCount = IncrementOnDecline ? 4 : 0;
    CHECK(T.Game().GameInfo.CommonData.GameRepeatIndex == (Accept ? 3 : DeclinedCount));
}

TEST_CASE("Nine nines is optional on an uninterrupted first turn", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    bool bNonDealer = false;
    SECTION("Nine distinct kinds") {}
    SECTION("Non-dealer after another player's discard") {
        bNonDealer = true;
    }
    SECTION("Disabled") {
        Options.NoGame.bAllowNineNine = false;
    }
    Table T(Options);
    T.PrepareTurn();
    T.Hand(0).PureHand = ParseTilesSpec("19m19s19p123z23456m");
    if (bNonDealer) {
        T.Game().GameInfo.CommonData.PlayerSeats = {1, 2, 3, 0};
        T.Game().GameInfo.PlayerStates[3].Discards.Tiles = ParseTilesSpec("2m");
        T.Game().Transcript.insert(
            T.Game().Transcript.begin(),
            {.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("2m")});
    }
    if (Options.NoGame.bAllowNineNine) {
        REQUIRE(Offered(T, CallType::DeclareNoGame));
        CHECK_FALSE(
            T.Match.ProcessInput(0, {.Type = Event::Call,
                                     .Player = 0,
                                     .Tiles = ParseTilesSpec("1m"),
                                     .Data = {static_cast<int32>(CallType::DeclareNoGame)}}));
        CHECK_FALSE(
            T.Match.ProcessInput(0, {.Type = Event::Call,
                                     .Player = 0,
                                     .Data = {static_cast<int32>(CallType::DeclareNoGame), 1}}));
        REQUIRE(T.Call(0, CallType::DeclareNoGame));
        CheckEnd(T, GameEndReason::NineNine);
        CHECK(T.Game().WinSnapshot.empty());
        const auto& Log = T.Game().FullTranscript;
        REQUIRE(std::count_if(Log.begin(), Log.end(), [](const auto& E) {
            return E.Type == Event::RevealHand;
        }) == 1);
        for (const auto& E : Log) {
            if (E.Type == Event::RevealHand) {
                CHECK(E.Player == 0);
                CHECK(E.Tiles == T.Hand(0).PureHand);
            }
        }
        T.Acknowledge();
        CHECK(T.Game().GameInfo.CommonData.GameRepeatIndex == 1);
    } else {
        CHECK_FALSE(Offered(T, CallType::DeclareNoGame));
        CHECK_FALSE(T.Call(0, CallType::DeclareNoGame));
    }
}

TEST_CASE("Nine nines counts suit and rank and closes after calls or a discard", "[NoGame]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(0).PureHand = ParseTilesSpec("19m19s19p1234z2345m");
    SECTION("Eight kinds with a transparent duplicate") {
        T.Hand(0).PureHand = ParseTilesSpec("119m19s19p12z23456m");
        T.Hand(0).PureHand[0].Type = TileType::Transparent;
    }
    SECTION("Own second turn") {
        G.GameInfo.PlayerStates[0].Discards.Tiles = ParseTilesSpec("2m");
    }
    SECTION("An earlier completed call") {
        G.Transcript.insert(
            G.Transcript.begin(),
            {.Type = Event::Call, .Player = 1, .Data = {static_cast<int32>(CallType::Pung)}});
    }
    CHECK_FALSE(Offered(T, CallType::DeclareNoGame));
    CHECK_FALSE(T.Call(0, CallType::DeclareNoGame));
}

TEST_CASE("First-round draws use their own interruption settings", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    auto& Rules = Options.NoGame.Interruptions;
    const auto Type = GENERATE(CallType::Riichi, CallType::Flower, CallType::JokerExchange,
                               CallType::ConcealedKong, CallType::Tsumo);
    const bool bOverride = GENERATE(false, true);
    CAPTURE(Type, bOverride);
    if (bOverride) {
        Rules.Flower = Type == CallType::Flower;
        Rules.JokerExchange = Type == CallType::JokerExchange;
        Rules.ConcealedKong = Type != CallType::ConcealedKong;
        Rules.TsumoWin = Type == CallType::Tsumo;
    }
    const bool bInterrupted =
        Type != CallType::Riichi && (Type == CallType::ConcealedKong ? !bOverride : bOverride);

    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    const auto Wind = ParseTilesSpec("1z");
    const auto Code = static_cast<int32>(Type);
    std::vector<FTranscriptEvent> History;
    if (Type == CallType::Tsumo) {
        History.push_back({.Type = Event::Pick, .Player = 1});
    } else if (Type == CallType::Riichi) {
        History.push_back({.Type = Event::CallFirstPhase, .Player = 1, .Data = {Code}});
        History.push_back({.Type = Event::Discard, .Player = 1, .Tiles = Wind});
    }
    History.push_back({.Type = Event::Call, .Player = 1, .Data = {Code}});
    if (Type == CallType::Tsumo) {
        History.push_back({.Type = Event::Win, .Player = 1, .WinSourceIndex = 0});
    }
    G.Transcript.insert(G.Transcript.begin(), History.begin(), History.end());

    SECTION("Nine nines") {
        T.Hand(0).PureHand = ParseTilesSpec("19m19s19p1234z2345m");
        CHECK(Offered(T, CallType::DeclareNoGame) == !bInterrupted);
        CHECK(T.Call(0, CallType::DeclareNoGame) == !bInterrupted);
    }
    SECTION("Four winds") {
        for (int32 i = 1; i < 4; ++i) {
            G.GameInfo.PlayerStates[i].Discards.Tiles = Wind;
        }
        CheckWindDiscard(T, Wind, !bInterrupted);
    }
}

TEST_CASE("Heavenly and earthly wins use separate settings from first-round draws",
          "[NoGame][Core]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    const bool bDealer = GENERATE(true, false);
    const bool bBreaksWin = GENERATE(false, true);
    Options.NoGame.Interruptions.Flower = !bBreaksWin;
    if (bBreaksWin) {
        Options.PatternOptions.YakumanInterruptions.Flower = true;
    }
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    if (!bDealer) {
        G.GameInfo.CommonData.PlayerSeats = {1, 2, 3, 0};
        G.Transcript.insert(G.Transcript.begin(),
                            {.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("2m")});
    }
    G.Transcript.insert(
        G.Transcript.end() - 1,
        {.Type = Event::Call, .Player = 0, .Data = {static_cast<int32>(CallType::Flower)}});
    T.Hand(0).PureHand = ParseTilesSpec("123m456s234789p44z");
    const auto Win = G.GetWinMatcher().ScoreWin(0);
    REQUIRE(Win.has_value());
    const auto Pattern = bDealer ? RiichiPatterns::HeavenWin : RiichiPatterns::EarthWin;
    CHECK(std::any_of(Win->Patterns.begin(), Win->Patterns.end(), [Pattern](const FPattern& P) {
              return P.PatternId == ToPatternID(Pattern);
          }) == !bBreaksWin);
}

TEST_CASE("Four winds needs four uninterrupted identical first wind discards", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    bool bDraw = false;
    bool bInterrupted = false;
    bool bSecondRound = false;
    std::string_view Last = "1z";
    SECTION("East") {
        bDraw = true;
    }
    SECTION("Different winds") {
        Last = "2z";
    }
    SECTION("Four dragons") {
        Last = "5z";
    }
    SECTION("Intervening call") {
        bInterrupted = true;
    }
    SECTION("Not the first round") {
        bSecondRound = true;
    }
    SECTION("Disabled") {
        Options.NoGame.bAbortOnFourWinds = false;
    }
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    for (int32 i = 1; i < 4; ++i) {
        G.GameInfo.PlayerStates[i].Discards.Tiles = ParseTilesSpec(Last == "5z" ? "5z" : "1z");
    }
    if (bInterrupted) {
        G.Transcript.insert(
            G.Transcript.begin(),
            {.Type = Event::Call, .Player = 1, .Data = {static_cast<int32>(CallType::Pung)}});
    }
    if (bSecondRound) {
        G.GameInfo.PlayerStates[2].Discards.Tiles = ParseTilesSpec("11z");
    }
    CheckWindDiscard(T, ParseTilesSpec(Last), bDraw);
}

TEST_CASE("Matching winds at a three-player table cannot abort the hand", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.CommonOptions.NumPlayers = 3;
    Table T(Options);
    auto& G = T.Game();
    const auto Wind = ParseTilesSpec("4z");
    const int32 Dealer = G.GetStartingPlayer();
    for (int32 i = 0; i < 3; ++i) {
        if (i != Dealer) {
            G.GameInfo.PlayerStates[i].Discards.Tiles = Wind;
            T.Hand(i).PureHand = ParseTilesSpec("479m14578s1479p1z");
        }
    }
    T.Hand(Dealer).PureHand.back() = Wind.front();
    G.Transcript.back().Tiles = Wind;
    REQUIRE(T.Match.ProcessInput(Dealer, {.Type = Event::Discard,
                                          .Player = Dealer,
                                          .Tiles = Wind,
                                          .Data = {0},
                                          .bIsLastPickedTile = true}));
    CHECK(G.Transcript.back().Type == Event::Pick);
}

TEST_CASE("Four kongs timing and same-player exception", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    bool bImmediate = false;
    bool bAfterDiscard = false;
    bool bSamePlayer = false;
    SECTION("Immediate") {
        Options.NoGame.FourKongs = Timing::Immediately;
        bImmediate = true;
    }
    SECTION("Replacement, discard and no Ron") {
        bAfterDiscard = true;
    }
    SECTION("Disabled") {
        Options.NoGame.FourKongs = Timing::Disabled;
    }
    SECTION("Same player keeps playing") {
        bSamePlayer = true;
    }
    SECTION("No exception for the same player") {
        bSamePlayer = true;
        Options.NoGame.FourKongsBySamePlayer = SamePlayer::NoException;
        bAfterDiscard = true;
    }
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    AddKongs(T, bSamePlayer ? 0 : 3, 3);
    T.Hand(0).PureHand = ParseTilesSpec(bSamePlayer ? "1111m7z" : "1111m147s456p1237z");
    REQUIRE(Concealed(T));
    if (bImmediate) {
        CheckEnd(T, GameEndReason::FourKongs);
        CHECK(G.GameInfo.WallIndexBack == 0);
        CHECK(G.GameInfo.DoraIndicators.empty());
        return;
    }
    REQUIRE(G.GameInfo.WallIndexBack == 1);
    REQUIRE(G.Transcript.back().Type == Event::Pick);
    REQUIRE(T.Match.ProcessInput(
        0, {.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("7z"), .Data = {0}}));
    if (bAfterDiscard) {
        CheckEnd(T, GameEndReason::FourKongs);
    } else {
        CHECK(G.Transcript.back().Type == Event::Pick);
    }
}

TEST_CASE("Four Kongs Tsumo without a pair is limited to the replacement draw",
          "[Calls][RiichiWinMatcher]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.Tsumo.bOnlyValidWin = GENERATE(false, true);
    bool bEnabled = true;
    bool bPair = false;
    bool bLater = false;
    SECTION("Disabled by default") {
        bEnabled = false;
    }
    SECTION("Fourth kong replacement") {}
    SECTION("A completed pair keeps the other yakuman") {
        bPair = true;
    }
    SECTION("Later ordinary draw") {
        bLater = true;
    }
    if (bEnabled) {
        Options.WinOptions.bAllowFourKongsTsumoWithoutPair = true;
    }
    Table T(Options);
    T.PrepareTurn();
    AddKongs(T, 0, 3);
    T.Hand(0).PureHand = ParseTilesSpec("1111m7z");
    REQUIRE(Concealed(T));
    auto& G = T.Game();
    REQUIRE(G.Transcript.back().Type == Event::Pick);
    REQUIRE(G.GameInfo.WallIndexBack == 1);
    REQUIRE(T.Hand(0).PureHand.size() == 2);
    const auto Tile = ParseTilesSpec(bPair ? "7z" : "2z").front();
    G.Transcript.back().Tiles = {Tile};
    T.Hand(0).PureHand.back() = Tile;
    if (bLater) {
        G.Transcript.push_back({.Type = Event::Discard, .Player = 0, .Tiles = {Tile}});
        G.Transcript.push_back({.Type = Event::Pick, .Player = 0, .Tiles = {Tile}});
    }

    const auto& Matcher = G.GetWinMatcher();
    auto Hand = T.Hand(0);
    SortHand(Hand);
    CHECK(Matcher.IsWinningInForm(Hand) == bPair);
    if (!bEnabled || bLater) {
        CHECK_FALSE(Offered(T, CallType::Tsumo));
        CHECK_FALSE(T.Call(0, CallType::Tsumo));
        return;
    }

    CHECK(Offered(T, CallType::Tsumo));
    REQUIRE(T.Call(0, CallType::Tsumo));
    CheckEnd(T, GameEndReason::Normal);
    REQUIRE(G.WinSnapshot.size() == 1);
    const auto Win = Matcher.ScoreWin(0, &G.WinSnapshot.front());
    REQUIRE(Win.has_value());
    CHECK(std::any_of(Win->Patterns.begin(), Win->Patterns.end(), [](const FPattern& P) {
        return P.PatternId == ToPatternID(RiichiPatterns::FourKongs);
    }));
    if (bPair) {
        CHECK(Win->Patterns.size() > 1);
        CHECK(Win->BaseScore > Options.WinOptions.YakumanBaseScore);
    } else {
        CHECK(Win->Patterns.size() == 1);
        CHECK(Win->Han == 1000);
        CHECK(Win->Fu == 0);
        CHECK(Win->BaseScore == Options.WinOptions.YakumanBaseScore);
        CHECK(G.GameInfo.PlayerPersistentStates[0].Score == 25000 + 6 * Win->BaseScore);
    }
}

TEST_CASE("An open or added fourth kong also permits the local Tsumo",
          "[Calls][RiichiWinMatcher]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.WinOptions.bAllowFourKongsTsumoWithoutPair = true;
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    const bool bOpen = GENERATE(false, true);
    const int32 Player = bOpen ? 2 : 0;
    AddKongs(T, Player, 3);
    auto& Hand = T.Hand(Player);
    if (bOpen) {
        Hand.PureHand = ParseTilesSpec("111m7z");
        REQUIRE(T.DiscardOne());
        REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Call,
                                         .Player = 2,
                                         .Tiles = ParseTilesSpec("1111m"),
                                         .Data = {static_cast<int32>(CallType::OpenKong), 0, 1}}));
    } else {
        Hand.Exposures.push_back({.Type = ExposureType::Pung,
                                  .Tiles = ParseTilesSpec("111m"),
                                  .OriginalTiles = ParseTilesSpec("111m")});
        Hand.PureHand = ParseTilesSpec("7z1m");
        REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Call,
                                         .Player = 0,
                                         .Tiles = ParseTilesSpec("1m"),
                                         .Data = {static_cast<int32>(CallType::SemiOpenKong), 3}}));
    }
    REQUIRE(G.Transcript.back().Type == Event::Pick);
    REQUIRE(Hand.PureHand.size() == 2);
    G.Transcript.back().Tiles = ParseTilesSpec("2z");
    Hand.PureHand.back() = G.Transcript.back().Tiles.back();
    REQUIRE(T.Call(Player, CallType::Tsumo));
    CheckEnd(T, GameEndReason::Normal);
    REQUIRE(G.WinSnapshot.size() == 1);
    const auto Win = G.GetWinMatcher().ScoreWin(Player, &G.WinSnapshot.front());
    REQUIRE(Win.has_value());
    REQUIRE(Win->Patterns.size() == 1);
    CHECK(Win->Patterns.front().PatternId == ToPatternID(RiichiPatterns::FourKongs));
}

TEST_CASE("The fifth kong can be forbidden or end play without a draw", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    bool bAllowed = false;
    SECTION("No further kongs") {}
    SECTION("Disabling the abortive draw still caps replacement draws at four") {
        Options.NoGame.FourKongs = Timing::Disabled;
    }
    SECTION("End on fifth") {
        bAllowed = true;
        Options.NoGame.FourKongsBySamePlayer = SamePlayer::AbortOnFifth;
    }
    Table T(Options);
    T.PrepareTurn();
    AddKongs(T, 3, 4);
    T.Hand(0).PureHand = ParseTilesSpec("1111m147s456p1237z");
    CHECK(Offered(T, CallType::ConcealedKong) == bAllowed);
    CHECK(Concealed(T) == bAllowed);
    if (bAllowed) {
        CheckEnd(T, GameEndReason::FourKongs);
    } else {
        CHECK(T.Game().Transcript.back().Type == Event::Pick);
    }
    CHECK(T.Game().GameInfo.WallIndexBack == 0);
}

TEST_CASE("An open fourth kong ends immediately and a forbidden fifth cannot be claimed",
          "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.NoGame.FourKongs = Timing::Immediately;
    const auto Existing = GENERATE(3, 4);
    Table T(Options);
    T.PrepareTurn();
    AddKongs(T, 3, Existing);
    T.Hand(2).PureHand = ParseTilesSpec("111m4789s1479p12z");
    REQUIRE(T.DiscardOne());
    const FTranscriptEvent Kong{.Type = Event::Call,
                                .Player = 2,
                                .Tiles = ParseTilesSpec("1111m"),
                                .Data = {static_cast<int32>(CallType::OpenKong), 0, 1}};
    if (Existing == 3) {
        REQUIRE(T.Match.ProcessInput(2, Kong));
        CheckEnd(T, GameEndReason::FourKongs);
        CHECK(T.Game().GameInfo.WallIndexBack == 0);
    } else {
        CHECK_FALSE(T.Match.ProcessInput(2, Kong));
        CHECK(T.Hand(2).Exposures.empty());
        REQUIRE(Pass(T, 2)); // Pung is still legal.
    }
}

TEST_CASE("A fourth or fifth kong only counts after the Ron window closes", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    const auto Existing = GENERATE(3, 4);
    Options.NoGame.FourKongsBySamePlayer = SamePlayer::AbortOnFifth;
    Options.NoGame.FourKongs = Existing == 3 ? Timing::Immediately : Timing::AfterDiscard;
    const bool bConcealed = GENERATE(false, true);
    Options.WinOptions.bAllowStealConcealedKong = bConcealed;
    Table T(Options);
    T.PrepareTurn();
    AddKongs(T, 3, Existing);
    T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
    if (bConcealed) {
        T.Hand(0).PureHand = ParseTilesSpec("1111m147s456p1237z");
        REQUIRE(Concealed(T));
    } else {
        T.Hand(0).Exposures = {{.Type = ExposureType::Pung,
                                .Tiles = ParseTilesSpec("111m"),
                                .OriginalTiles = ParseTilesSpec("111m")}};
        T.Hand(0).PureHand = ParseTilesSpec("46789m138s26p1m");
        REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Call,
                                         .Player = 0,
                                         .Tiles = ParseTilesSpec("1m"),
                                         .Data = {static_cast<int32>(CallType::SemiOpenKong), 0}}));
    }
    REQUIRE(T.Game().Transcript.back().Type == Event::CallFirstPhase);
    const auto& Exposures = T.Hand(0).Exposures;
    SECTION("Pass") {
        REQUIRE(Pass(T, 2));
        CheckEnd(T, GameEndReason::FourKongs);
        REQUIRE(Exposures.size() == 1);
        CHECK(Exposures.front().Type ==
              (bConcealed ? ExposureType::ConcealedKong : ExposureType::SemiOpenKong));
    }
    SECTION("Ron") {
        REQUIRE(T.Call(2, CallType::Ron));
        CheckEnd(T, GameEndReason::Normal);
        CHECK(T.Game().WinSnapshot.size() == 1);
        if (bConcealed) {
            CHECK(Exposures.empty());
        } else {
            REQUIRE(Exposures.size() == 1);
            CHECK(Exposures.front().Type == ExposureType::Pung);
        }
    }
    CHECK(T.Game().GameInfo.WallIndexBack == 0);
    CHECK(T.Game().GameInfo.DoraIndicators.empty());
}

TEST_CASE("A discard after the fourth kong still offers Ron but no exposures", "[NoGame]") {
    Table T;
    T.PrepareTurn();
    AddKongs(T, 3, 3);
    T.Hand(0).PureHand = ParseTilesSpec("2222m147s456p123z1m");
    T.Hand(1).PureHand = ParseTilesSpec("23m456s234789p44z");
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Call,
                                     .Player = 0,
                                     .Tiles = ParseTilesSpec("2222m"),
                                     .Data = {static_cast<int32>(CallType::ConcealedKong), 0, 2}}));
    REQUIRE(T.Game().Transcript.back().Type == Event::Pick);
    REQUIRE(T.Match.ProcessInput(
        0, {.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m"), .Data = {0}}));
    REQUIRE(T.Game().Transcript.back().Type == Event::Discard);
    CHECK_FALSE(Pass(T, 2));
    SECTION("Ron wins") {
        REQUIRE(T.Call(1, CallType::Ron));
        CheckEnd(T, GameEndReason::Normal);
    }
    SECTION("Pass ends the hand") {
        REQUIRE(Pass(T, 1));
        CheckEnd(T, GameEndReason::FourKongs);
    }
}

TEST_CASE("Fourth Riichi takes effect only after its discard survives Ron", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    bool bRon = false;
    int Invalid = 0;
    SECTION("Successful") {}
    SECTION("One no-ten Riichi") { Invalid = 1; }
    SECTION("Two no-ten Riichis") { Invalid = 2; }
    SECTION("Ron on the declaration tile") {
        bRon = true;
    }
    SECTION("Disabled") {
        Options.NoGame.bAbortOnFourRiichi = false;
    }
    Table T(Options);
    T.PrepareTurn();
    auto& G = T.Game();
    for (int32 Player = 1; Player < 4; ++Player) {
        G.GameInfo.PlayerStates[Player].bRiichi = true;
        G.Transcript.insert(G.Transcript.end() - 1,
                            {.Type = Event::Call,
                             .Player = Player,
                             .Data = {static_cast<int32>(CallType::Riichi)}});
        G.GameInfo.PlayerPersistentStates[Player].Score -= 1000;
        G.GameInfo.CommonData.RiichiAmount += 1000;
    }
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z1m");
    T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p33z");
    if (Invalid < 1)
        T.Hand(1).PureHand = ParseTilesSpec("123m456s345p66z89s");
    if (Invalid < 2)
        T.Hand(3).PureHand = ParseTilesSpec("123s456m345p77z89p");
    REQUIRE(T.Call(0, CallType::Riichi));
    REQUIRE(T.Match.ProcessInput(0, {.Type = Event::Discard,
                                     .Player = 0,
                                     .Tiles = ParseTilesSpec("1m"),
                                     .Data = {static_cast<int32>(TileOrientation::Sideways)},
                                     .bIsLastPickedTile = true}));
    REQUIRE_FALSE(G.GameInfo.PlayerStates[0].bRiichi);
    if (bRon) {
        REQUIRE(T.Call(2, CallType::Ron));
        CheckEnd(T, GameEndReason::Normal);
        CHECK_FALSE(G.GameInfo.PlayerStates[0].bRiichi);
    } else {
        REQUIRE(Pass(T, 2));
        CHECK(G.GameInfo.PlayerStates[0].bRiichi);
        CHECK(G.GameInfo.CommonData.RiichiAmount == 4000);
        if (Options.NoGame.bAbortOnFourRiichi) {
            CheckEnd(T, Invalid ? GameEndReason::Chonbo : GameEndReason::FourRiichi);
            int Reveals = 0, Penalties = 0;
            for (const auto& E : G.FullTranscript) {
                if (E.Type == Event::RevealHand) {
                    CHECK(E.Tiles == T.Hand(E.Player).PureHand);
                    ++Reveals;
                } else if (E.Type == Event::Chonbo) {
                    CHECK(Reveals == 4);
                    CHECK(E.Data.front() == static_cast<int>(ChonboReason::NoTenRiichi));
                    CHECK(E.ScoreChanges[E.Player] < 0);
                    ++Penalties;
                }
            }
            CHECK(Reveals == 4);
            CHECK(Penalties == Invalid);
            for (int P = 0; P < 4; ++P)
                CHECK(G.GameInfo.PlayerStates[P].bHandRevealed);
        } else {
            CHECK(G.Transcript.back().Type == Event::Pick);
        }
    }
}

TEST_CASE("Riichi rejects winner limits that obscure an abortive draw", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::NoGame);
    auto& Common = Options.CommonOptions;
    Common.MaxNumProcessedValidWinners = 1;
    CHECK_THROWS_AS(RiichiNoGameRules{Options}, std::invalid_argument);
    Common.MaxNumProcessedValidWinners = 2;
    CHECK_NOTHROW(RiichiNoGameRules{Options});

    Common.DoubleRon = MultiRon::AllowAll;
    CHECK_THROWS_AS(RiichiNoGameRules{Options}, std::invalid_argument);
    Common.DoubleRon = MultiRon::NoGame;
    Common.TripleRon = MultiRon::AllowAll;
    CHECK_THROWS_AS(RiichiNoGameRules{Options}, std::invalid_argument);

    Common.NumPlayers = 3;
    CHECK_NOTHROW(RiichiNoGameRules{Options});
}

TEST_CASE("Processing stops at the configured number of valid winners", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.CommonOptions.TripleRon = MultiRon::AllowAll;
    Options.CommonOptions.MaxNumProcessedValidWinners = 1;
    Options.Ron.bAllowImmediateChonbo = true;
    Table T(Options);
    const auto InvalidPlayer = GENERATE(2, 3);
    T.Game().GameInfo.PlayerStates[InvalidPlayer].Discards.Tiles = ParseTilesSpec("4m");
    T.DoubleRon();
    CheckEnd(T, GameEndReason::Normal);
    CHECK(T.Game().WinSnapshot.size() == 1);
    // An invalid earlier claim does not consume the limit. A later one is ignored.
    const bool bProcessed = InvalidPlayer == 2;
    CHECK(T.Game().GameInfo.PlayerPersistentStates[InvalidPlayer].Chonbo == (bProcessed ? 1 : 0));
}

TEST_CASE("A win must reference an earlier event even after a Tsumo declaration", "[NoGame]") {
    const auto Source = GENERATE(-1, 2);
    const std::vector<FTranscriptEvent> Events{
        {.Type = Event::Pick, .Player = 0},
        {.Type = Event::Call, .Player = 0, .Data = {static_cast<int32>(CallType::Tsumo)}},
        {.Type = Event::Win, .Player = 0, .WinSourceIndex = Source}};
    CHECK_THROWS_AS(RiichiInterruptionRules{}.HasInterruption(Events), std::out_of_range);
}

TEST_CASE("Only a successful Ron interrupts play", "[NoGame][Calls]") {
    auto Options = MakeOptions(MultiRon::AllowAll);
    Options.Ron.bAllowImmediateChonbo = true;
    Table T(Options);
    auto& G = T.Game();
    const bool bSecondWins = GENERATE(false, true);
    G.GameInfo.PlayerStates[2].Discards.Tiles = ParseTilesSpec("4m");
    if (!bSecondWins) {
        G.GameInfo.PlayerStates[3].Discards.Tiles = ParseTilesSpec("4m");
    }
    T.DoubleRon();

    const auto& Rules = Options.NoGame.Interruptions;
    REQUIRE(G.GameInfo.PlayerPersistentStates[2].Chonbo == 1);
    REQUIRE(G.WinSnapshot.size() == (bSecondWins ? 1u : 0u));
    for (std::size_t i = 0; i < G.Transcript.size(); ++i) {
        CHECK(Rules.IsInterruption(G.Transcript, i) == (G.Transcript[i].Type == Event::Win));
    }
    CHECK(Rules.HasInterruption(G.Transcript) == bSecondWins);
}

TEST_CASE("Multi-Ron draws count valid claims", "[NoGame]") {
    auto Options = MakeOptions(MultiRon::NoGame);
    SECTION("Two valid Ron declarations") {
        Options.CommonOptions.MaxNumProcessedValidWinners = 2;
        Table T(Options);
        T.DoubleRon();
        CheckEnd(T, GameEndReason::MultiRon);
        CHECK(T.Game().WinSnapshot.empty());
        CHECK(T.Game().GameInfo.PlayerPersistentStates[0].Score == 25000);
    }
    SECTION("A furiten claim does not turn a single win into a draw") {
        Options.Ron.bAllowImmediateChonbo = true;
        Table T(Options);
        T.Game().GameInfo.PlayerStates[3].Discards.Tiles = ParseTilesSpec("4m");
        T.DoubleRon();
        CheckEnd(T, GameEndReason::Normal);
        CHECK(T.Game().WinSnapshot.size() == 1);
    }
    SECTION("Three simultaneous claims with independent double and triple rules") {
        const bool bInvalid = GENERATE(false, true);
        Options.Ron.bOnlyValidWin = false;
        Options.CommonOptions.DoubleRon = MultiRon::AllowAll;
        Table T(Options);
        T.PrepareTurn();
        // Each pair must be a non-value wind for that seat to score Pinfu.
        T.Hand(1).PureHand = ParseTilesSpec("23m456s234789p33z");
        T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
        // A seat-wind pair replaces Pinfu with a complete but yaku-less hand.
        T.Hand(3).PureHand = ParseTilesSpec(bInvalid ? "23m456s234789p44z" : "23m456s234789p22z");
        REQUIRE(T.DiscardOne());
        REQUIRE(T.Call(3, CallType::Ron));
        REQUIRE(T.Call(1, CallType::Ron));
        REQUIRE(T.Call(2, CallType::Ron));
        if (bInvalid) {
            CheckEnd(T, GameEndReason::Normal);
            CHECK(T.Game().WinSnapshot.size() == 2);
        } else {
            CheckEnd(T, GameEndReason::MultiRon);
            CHECK(T.Game().WinSnapshot.empty());
        }
    }
}
