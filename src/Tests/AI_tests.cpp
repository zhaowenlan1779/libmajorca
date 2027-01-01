#include <algorithm>
#include <cmath>
#include <random>
#include <catch2/generators/catch_generators.hpp>
#include "AI/MCRAI.h"
#include "AI/RiichiAI.h"
#include "Core/Rules/MCRMahjong.h"
#include "Tests/CoreTestTable.h"

namespace {
using namespace RiichiAI;
int Id(std::string_view Text) {
    return Index(ParseTilesSpec(Text).front());
}
int Distance(std::string_view Text, int NumExposures = 0) {
    return Shanten(CountTiles(ParseTilesSpec(Text)), NumExposures);
}
FExposure MakeExposure(ExposureType Type, std::string_view Text) {
    auto Tiles = ParseTilesSpec(Text);
    return {.Type = Type, .Tiles = Tiles, .OriginalTiles = Tiles};
}
Opponent ReadThreat(Table& T) {
    auto& G = T.Game();
    auto& O = T.Match.Rules;
    return Estimate(G, O, Unseen(G.GameInfo, 0, O.CommonOptions.WallTiles), 0, 1);
}
} // namespace

namespace {
struct MCRPosition {
    MahjongClientSystem Client;
    MCRMahjongOptions Options;
    MCRMahjongPlayer Player{Options, Client};

    MCRPosition() {
        Client.SelfPlayerIdx = 0;
        Player.GameInfo.CommonData.PlayerSeats = {0, 1, 2, 3};
        Player.GameInfo.PlayerStates.resize(4);
        Player.GameInfo.TotalRetainTiles = 0;
    }

    void River(std::string_view Tiles) {
        auto& Discards = Player.GameInfo.PlayerStates[1].Discards;
        Discards.Tiles = ParseTilesSpec(Tiles);
        Discards.TileOrientations.resize(Discards.Tiles.size());
    }

    FTile Discard(std::string_view Tiles, int Wall = 70) {
        auto& Info = Player.GameInfo;
        Info.WallIndex = Info.TotalNumTiles - Wall;
        auto& Hand = Info.PlayerStates[0].Hand;
        Hand.PureHand = ParseTilesSpec(Tiles);
        REQUIRE(Hand.PureHand.size() + 3 * Hand.Exposures.size() == 14);
        Player.NextDiscardPlayer = 0;
        Player.Transcript = {{.Type = Event::Pick, .Player = 0, .Tiles = {Hand.PureHand.back()}}};
        Player.UpdateAllowedCalls();
        auto Action = MCRAI::Choose(Player, 0, MahjongFrontend::Command::ReadyForDiscard, Options);
        REQUIRE(Action);
        REQUIRE(Action->Type == Event::Discard);
        return Action->Tiles.front();
    }

    FTranscriptEvent Respond(std::string_view Tiles, std::string_view Discard) {
        Player.GameInfo.PlayerStates[0].Hand.PureHand = ParseTilesSpec(Tiles);
        auto& River = Player.GameInfo.PlayerStates[3].Discards;
        River = {ParseTilesSpec(Discard), {TileOrientation::Normal}};
        Player.NextPickPlayer = 0;
        Player.Transcript = {{.Type = Event::Discard, .Player = 3, .Tiles = River.Tiles}};
        Player.UpdateAllowedCalls();
        auto Action = MCRAI::Choose(Player, 0, MahjongFrontend::Command::ReadyForCall, Options);
        REQUIRE(Action);
        return *Action;
    }
};
} // namespace

TEST_CASE("MCR preserves distant scoring routes while their missing tiles are live", "[AI][MCR]") {
    MCRPosition T;
    SECTION("Mixed Shifted Chows 123m 234p 345s") {
        CHECK(Index(T.Discard("12238m23458p3569s")) != Id("5s"));
        T.River("4444s");
        CHECK(Index(T.Discard("12238m23458p3569s")) == Id("5s"));
    }
    SECTION("Mixed Straight 123m 456p 789s") {
        CHECK(Index(T.Discard("12239m45569p1479s")) != Id("9s"));
        T.River("8888s");
        CHECK(Index(T.Discard("12239m45569p1479s")) == Id("9s"));
    }
    SECTION("All Types needs a dragon as well as a wind") {
        CHECK(Index(T.Discard("12m56689p789s1145z")) == Id("4z"));
        T.River("555z");
        CHECK(Index(T.Discard("12m56689p789s1145z")) == Id("5z"));
    }
    SECTION("Pure Straight") {
        CHECK(Index(T.Discard("1245689m79p233s11z")) >= 9);
        T.River("3333m");
        CHECK(Index(T.Discard("1245689m79p233s11z")) < 9);
    }
    SECTION("Flush") {
        CHECK(Index(T.Discard("122333455669m4p8s")) >= 9);
    }
    SECTION("Honors and Knitted Tiles") {
        CHECK(Index(T.Discard("147m258p369s12344z")) == Id("4z"));
    }
}

TEST_CASE("MCR opens for scoring combinations and compares legal waits", "[AI][MCR]") {
    MCRPosition T;
    SECTION("A distant mixed straight and a dragon pung for All Types") {
        CHECK(T.Respond("126m458p789s1155z", "3m").Tiles == ParseTilesSpec("123m"));
        CHECK(T.Respond("124m457p238s1155z", "5z").Tiles == ParseTilesSpec("555z"));
    }
    SECTION("Mixed Shifted Chows plus All Chows reaches the minimum") {
        T.Player.GameInfo.PlayerStates[0].Hand.Exposures = {
            MakeExposure(ExposureType::Chow, "123m"), MakeExposure(ExposureType::Chow, "234p")};
        CHECK(Index(T.Discard("358s55m123p")) == Id("8s"));
        T.River("4444s");
        CHECK(Index(T.Discard("358s55m123p")) != Id("8s"));
    }
    SECTION("Mixed Straight beats a wait that cannot score enough") {
        T.Player.GameInfo.PlayerStates[0].Hand.Exposures = {
            MakeExposure(ExposureType::Chow, "123m"), MakeExposure(ExposureType::Chow, "456p")};
        CHECK(Index(T.Discard("578s55m123p")) == Id("5s"));
        T.River("9999s");
        CHECK(Index(T.Discard("578s55m123p")) != Id("5s"));
    }
}

TEST_CASE("MCR defends late with a poor hand but pushes a scoring wait", "[AI][MCR]") {
    MCRPosition T;
    T.Player.GameInfo.PlayerStates[1].Hand.Exposures = {
        MakeExposure(ExposureType::Chow, "123m"), MakeExposure(ExposureType::Chow, "456m"),
        MakeExposure(ExposureType::Chow, "789m"), MakeExposure(ExposureType::Pung, "555z")};
    // Four sets leave a pair wait. All four 1m are accounted for.
    T.River("11m");
    CHECK(Index(T.Discard("124m457p238s1167z9m", 8)) == Id("1m"));
    CHECK(Index(T.Discard("123m456p789s666p1z9m", 8)) == Id("9m"));
    CHECK(Index(T.Discard("123m456p789s666p1z9m", 0)) == Id("1m"));
}

namespace {
struct TwoHandPosition {
    struct Frontend final : MahjongFrontend {
        void ProcessCommand(Command) override {}
        void ProcessEvent(const FTranscriptEvent&) override {}
    };
    MahjongClientSystem Client;
    MCRMahjongOptions Rules;
    MCRMahjongPlayer View{Rules, Client};

    explicit TwoHandPosition(int Minimum = 12) : Rules([&] {
        auto Options = MCRMahjongOptions::TwoHand();
        Options.MinimumPoints = Minimum;
        return Options;
    }()) {
        Client.SelfPlayerIdx = 0;
        Client.Frontend = std::make_unique<Frontend>();
        View.GameInfo.PlayerStates.resize(3);
        View.GameInfo.CommonData.PlayerSeats = {0, 1, 2};
        View.GameInfo.WallIndex = View.GameInfo.TotalNumTiles - View.GameInfo.TotalRetainTiles - 53;
    }

    void Threat() {
        // West has publicly won once and has only a pair wait left.
        View.Transcript.push_back({.Type = Event::Pick, .Player = 2, .Tiles = {FTile{}}});
        auto& Other = View.GameInfo.PlayerStates[2].Hand;
        Other.PureHand.resize(28);
        static_cast<MahjongPlayer&>(View).ProcessEvent({
            .Type = Event::Win, .Player = 2, .Tiles = ParseTilesSpec("123456789s456p44z"),
            .Data = {static_cast<int>(CallType::Tsumo), 0, 14},
            .ScoreChanges = {0, 0, 42}, .bIsLastPickedTile = true, .WinSourceIndex = 0});
        Other.PureHand.resize(1);
        Other.Exposures = {MakeExposure(ExposureType::Chow, "123p"),
                           MakeExposure(ExposureType::Chow, "456p"),
                           MakeExposure(ExposureType::Chow, "789p"),
                           MakeExposure(ExposureType::Pung, "777z")};
    }

    FTranscriptEvent Choose(std::string_view Tiles, std::string_view Offered = {}) {
        auto& H = View.GameInfo.PlayerStates[0].Hand;
        H.PureHand = ParseTilesSpec(Tiles);
        const bool Draw = Offered.empty();
        REQUIRE(H.PureHand.size() == (Draw ? 28 : 27));
        View.NextDiscardPlayer = Draw ? 0 : -1;
        View.NextPickPlayer = Draw ? -1 : 0;
        if (Draw)
            View.Transcript.push_back({.Type = Event::Pick, .Player = 0, .Tiles = {H.PureHand.back()}});
        else {
            auto& River = View.GameInfo.PlayerStates[2].Discards;
            River = {ParseTilesSpec(Offered), {TileOrientation::Normal}};
            View.Transcript.push_back({.Type = Event::Discard, .Player = 2, .Tiles = River.Tiles});
        }
        View.UpdateAllowedCalls();
        using Command = MahjongFrontend::Command;
        auto Move = MCRAI::Choose(View, 0, Draw ? Command::ReadyForDiscard : Command::ReadyForCall, Rules);
        REQUIRE(Move);
        return *Move;
    }
};
} // namespace

TEST_CASE("Two-hand MCR saves a valuable complete hand until the race becomes urgent", "[AI][MCR][TwoHand]") {
    TwoHandPosition T;
    const auto Pool = "11122233344455m1479p1479s123456z";
    SECTION("Preserve the whole flush while improving the scattered remainder") {
        auto Move = T.Choose(Pool);
        REQUIRE(Move.Type == Event::Discard);
        CHECK(Move.Tiles.front().Suit != TileSuit::Characters);
    }
    SECTION("Take the guaranteed points against an opponent showing four sets after a win") {
        T.Threat();
        auto Move = T.Choose(Pool);
        REQUIRE(Move.Type == Event::Call);
        CHECK(Move.Data.front() == static_cast<int>(CallType::Tsumo));
    }
    SECTION("Do not run out the wall waiting for a second hand") {
        T.View.GameInfo.WallIndex += 51;
        auto Move = T.Choose(Pool);
        REQUIRE(Move.Type == Event::Call);
        CHECK(Move.Data.front() == static_cast<int>(CallType::Tsumo));
    }
    SECTION("Take the win if postponing loses the single wait needed for the minimum") {
        // Pure Straight, Fully Concealed Hand, Mixed Double Chow and One
        // Voided Suit give 22 fan. Only the real draw adds Single Wait.
        const auto SingleWait = "123456789m123p5z468p124679s12346z5z";
        TwoHandPosition LowerMinimum(22);
        CHECK(LowerMinimum.Choose(SingleWait).Type == Event::Discard);
        TwoHandPosition HighMinimum(23);
        auto Move = HighMinimum.Choose(SingleWait);
        REQUIRE(Move.Type == Event::Call);
        CHECK(Move.Data.front() == static_cast<int>(CallType::Tsumo));
    }
    SECTION("With two completed hands the smaller one scores first") {
        auto Move = T.Choose("11122233344455m123456789p123s11z");
        REQUIRE(Move.Type == Event::Call);
        CHECK(Move.Data[1] == ((1 << 14) - 1) << 14);
    }
}

TEST_CASE("Two-hand MCR distinguishes a replaceable Ron from a scarce win", "[AI][MCR][TwoHand]") {
    TwoHandPosition T;
    SECTION("Secure a pure straight by Chow and keep the rest flexible") {
        auto Move = T.Choose("12345678m123p55z25889p14589s1167z", "9m");
        REQUIRE(Move.Type == Event::Call);
        REQUIRE(Move.Data.front() == static_cast<int>(CallType::Chow));
        static_cast<MahjongPlayer&>(T.View).ProcessEvent(Move);
        auto Discard = MCRAI::Choose(T.View, 0, MahjongFrontend::Command::ReadyForDiscard, T.Rules);
        REQUIRE(Discard);
        REQUIRE(Discard->Type == Event::Discard);
        CHECK(Discard->Tiles.front().Suit != TileSuit::Characters);
    }
    SECTION("Take a Ron immediately when the saved flush can score second") {
        auto Move = T.Choose("11122233344455m12345678p123s11z", "9p");
        REQUIRE(Move.Type == Event::Call);
        REQUIRE(Move.Data.front() == static_cast<int>(CallType::Ron));
        CHECK(Move.Data[1] == ((1 << 13) - 1) << 14);
    }
    SECTION("Do not take a smaller Ron that breaks a completed flush") {
        auto Move = T.Choose("11122233344455m1479p1479s12345z", "6m");
        CHECK(Move.Type == Event::Pass);
    }
    SECTION("Take a scarce Thirteen Orphans wait with no exposure available") {
        auto Move = T.Choose("19m19s19p1123456z224488m335779p24s", "7z");
        REQUIRE(Move.Type == Event::Call);
        CHECK(Move.Data.front() == static_cast<int>(CallType::Ron));
    }
}

TEST_CASE("Riichi hand distance includes exposures and special forms", "[AI]") {
    // Open-hand positions from the original ComputeShanTen tests.
    CHECK(Distance("23m407s", 3) == 1);
    CHECK(Distance("238m13s16z", 2) == 2);
    CHECK(Distance("123456789m111s22p") == -1);
    CHECK(Distance("112233p44s1155z1m") == 0);
    CHECK(Distance("112233p44s1155z11m") == -1);
    CHECK(Distance("19m19p19s1234567z") == 0);
    CHECK(Distance("119m19p19s1234567z") == -1);
    CHECK(Distance("1111m234p456s77z8s") == 1);
    CHECK(Distance("11223344556677z") == -1);
    CHECK(Distance("1111z2233445566z") == 1);
    Counts Left{};
    Left.fill(4);
    Left[Id("1m")] = 0;
    const auto P = Analyze(CountTiles(ParseTilesSpec("23m456s234789p44z")), 0, Left);
    CHECK(P.Shanten == 0);
    CHECK(P.Ukeire == 4);
    CHECK(P.Improvements[Id("4m")] == 4);
}

TEST_CASE("Shanten completion agrees with the core matcher on seeded hands", "[AI]") {
    Table T;
    auto Wall = T.Match.Rules.CommonOptions.WallTiles;
    std::mt19937 Rng(109);
    for (int I = 0; I < 120; ++I) {
        std::shuffle(Wall.begin(), Wall.end(), Rng);
        FHand H;
        if (I % 2 == 0) {
            H.PureHand = ParseTilesSpec("123345m456s234p22z");
            H.PureHand[I % 14] = Wall.front();
        } else {
            H.PureHand.assign(Wall.begin(), Wall.begin() + 14);
        }
        SortHand(H);
        CHECK((Shanten(CountTiles(H.PureHand)) == -1) ==
              T.Game().GetWinMatcher().IsWinningInForm(H));
    }
}

TEST_CASE("The shanten prefilter preserves exact waits", "[AI]") {
    Table T;
    const auto& Matcher = T.Game().GetWinMatcher();
    auto Wall = T.Match.Rules.CommonOptions.WallTiles;
    std::mt19937 Gen(417);
    for (int I = 0; I < 80; ++I) {
        std::shuffle(Wall.begin(), Wall.end(), Gen);
        FHand H;
        H.PureHand.assign(Wall.begin(), Wall.begin() + 13);
        if (I % 2 == 0) {
            H.PureHand = ParseTilesSpec("123m456s234789p44z");
            H.PureHand.erase(H.PureHand.begin() + I % 14);
        }
        if (I % 5 == 0)
            H.PureHand = ParseTilesSpec("19m19s19p1234567z");
        if (I % 7 == 0)
            H.PureHand = ParseTilesSpec("112233p44s1155z1m");
        if (I % 9 == 0) {
            H.Exposures = {MakeExposure(ExposureType::Chow, "123m")};
            H.PureHand = ParseTilesSpec("456s234789p4z");
        }
        SortHand(H);
        CHECK(Matcher.GetWaitingTilesInForm(H) == Matcher.WinMatcher::GetWaitingTilesInForm(H));
    }
}

TEST_CASE("AI counts physical tiles once and ignores private information", "[AI]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game().GameInfo;
    T.Hand(0).PureHand = ParseTilesSpec("0m");
    T.Hand(1).PureHand = ParseTilesSpec("555m");
    G.UraDoraIndicators = ParseTilesSpec("5m");
    G.DoraIndicators = ParseTilesSpec("2m");
    G.PlayerStates[2].Discards = {ParseTilesSpec("2m"), {TileOrientation::Taken}};
    T.Hand(3).Exposures = {MakeExposure(ExposureType::Chow, "123m")};
    auto Left = Unseen(G, 0, T.Match.Rules.CommonOptions.WallTiles);
    CHECK(Left[Id("2m")] == 2);
    CHECK(Left[Id("5m")] == 3);
    T.Hand(1).PureHand.clear();
    G.UraDoraIndicators.clear();
    CHECK(Left == Unseen(G, 0, T.Match.Rules.CommonOptions.WallTiles));
}

TEST_CASE("Suji and kabe remove particular waits, genbutsu removes Ron", "[AI]") {
    Table T;
    T.PrepareTurn();
    T.Hand(0).PureHand.clear();
    auto& Other = T.Game().GameInfo.PlayerStates[1];
    Other.bRiichi = true;
    auto Before = ReadThreat(T);
    Other.Discards.Tiles = ParseTilesSpec("4s");
    auto Suji = ReadThreat(T);
    CHECK(Suji.Danger[Id("4s")].Ron == 0);
    CHECK(Suji.Danger[Id("7s")].Ron < Before.Danger[Id("7s")].Ron);
    CHECK(Suji.Danger[Id("7s")].Ron > 0);
    T.Hand(0).PureHand = ParseTilesSpec("888s");
    auto One = ReadThreat(T);
    T.Hand(0).PureHand = ParseTilesSpec("8888s");
    auto Wall = ReadThreat(T);
    CHECK(One.Danger[Id("9s")].Ron < Before.Danger[Id("9s")].Ron);
    CHECK(Wall.Danger[Id("9s")].Ron < One.Danger[Id("9s")].Ron);
    CHECK(Wall.Danger[Id("9s")].Ron > 0);
}

TEST_CASE("Genbutsu can still incur responsibility", "[AI]") {
    Table T;
    T.PrepareTurn();
    T.Hand(0).PureHand = ParseTilesSpec("7z");
    T.Hand(1).Exposures = {MakeExposure(ExposureType::Pung, "555z"),
                           MakeExposure(ExposureType::Pung, "666z")};
    T.Game().GameInfo.PlayerStates[1].Discards.Tiles = ParseTilesSpec("7z");
    REQUIRE(ReadThreat(T).Danger[Id("7z")].Responsibility == 0);
    T.Match.Rules.WinOptions.YakumanResponsibility = {ToPatternID(RiichiPatterns::MajorDragons)};
    auto Risk = ReadThreat(T).Danger[Id("7z")];
    CHECK(Risk.Ron == 0);
    CHECK(Risk.Call > 0);
    CHECK(Risk.Responsibility > 0);
    T.Hand(0).PureHand = ParseTilesSpec("77z");
    CHECK(ReadThreat(T).Danger[Id("7z")].Responsibility == 0);
}

TEST_CASE("Exposures constrain the opponent's possible yaku", "[AI]") {
    Table T;
    T.PrepareTurn();
    T.Hand(0).PureHand.clear();
    auto& Sets = T.Hand(1).Exposures;
    SECTION("Four simple sets require a simple pair") {
        Sets = {MakeExposure(ExposureType::Chow, "234m"), MakeExposure(ExposureType::Chow, "456p"),
                MakeExposure(ExposureType::Chow, "678s"), MakeExposure(ExposureType::Chow, "345m")};
        auto O = ReadThreat(T);
        CHECK(O.Tanyao);
        CHECK(O.Danger[Id("1m")].Ron == 0);
        CHECK(O.Danger[Id("5p")].Ron > 0);
        T.Match.Rules.PatternOptions.AllowExposedDanyao = false;
        CHECK(ReadThreat(T).Danger[Id("5p")].Ron == 0);
    }
    SECTION("Outside sets") {
        Sets = {MakeExposure(ExposureType::Chow, "123m"), MakeExposure(ExposureType::Chow, "789p"),
                MakeExposure(ExposureType::Pung, "999s")};
        auto O = ReadThreat(T);
        CHECK(O.Cardinals);
        CHECK(O.Danger[Id("5s")].Ron < O.Danger[Id("2s")].Ron);
    }
    SECTION("Flush") {
        Sets = {MakeExposure(ExposureType::Chow, "123p"), MakeExposure(ExposureType::Chow, "789p")};
        auto O = ReadThreat(T);
        CHECK(O.FlushSuit == 2);
        CHECK(O.Danger[Id("2p")].Ron > O.Danger[Id("2s")].Ron);
    }
    SECTION("Only yakuhai back is plausible") {
        Sets = {MakeExposure(ExposureType::Chow, "123m"), MakeExposure(ExposureType::Chow, "456p"),
                MakeExposure(ExposureType::Chow, "678s")};
        T.Hand(0).PureHand = ParseTilesSpec("1122556677z");
        auto O = ReadThreat(T);
        CHECK(O.YakuhaiBack);
        CHECK(O.Danger[Id("7z")].Ron > 0);
        CHECK(O.Danger[Id("5s")].Ron == 0);
        T.Match.Rules.WinOptions.bRequireNonAtoTsukeMinHan = true;
        T.Match.Rules.WinOptions.bYakuHaiAtoTsukeUnlessInFirstExposure = true;
        T.Match.Rules.WinOptions.bLastTileIsExposureForAtoTsuke = true;
        CHECK(ReadThreat(T).Danger[Id("7z")].Ron == 0);
    }
}

TEST_CASE("A riichi player cannot Ron a tile they have passed", "[AI]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.PlayerStates[1].bRiichi = true;
    G.Transcript = {
        {.Type = Event::Discard, .Player = 3, .Tiles = ParseTilesSpec("4m")},
        {.Type = Event::Call, .Player = 1, .Data = {static_cast<int>(CallType::Riichi)}},
        {.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("5s")},
        {.Type = Event::Pick, .Player = 1},
        {.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("4z")},
        {.Type = Event::Pick, .Player = 0}};
    const auto O = ReadThreat(T);
    CHECK(O.Danger[Id("5s")].Ron == 0);
    CHECK(O.Danger[Id("4m")].Ron > 0);
}

TEST_CASE("Bots can pass immediately without consuming a real call", "[AI]") {
    using Command = MahjongFrontend::Command;
    Table T;
    T.PrepareTurn();
    const bool Win = GENERATE(false, true);
    if (Win)
        T.Hand(2).PureHand = ParseTilesSpec("23m456s234789p44z");
    REQUIRE(T.DiscardOne());

    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 2;
    RiichiMahjongPlayer V(T.Match.Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.NextPickPlayer = T.Game().NextPickPlayer;
    V.UpdateAllowedCalls();
    REQUIRE_FALSE(V.GetAllowedCalls().empty());
    Frontend AI(V, 2, T.Match.Rules);
    AI.ProcessCommand(Command::ReadyForCall);
    if (!Win) {
        const auto Pass = AI.TakePass();
        REQUIRE(Pass);
        CHECK(Pass->Type == Event::Pass);
        REQUIRE(T.Match.ProcessInput(2, *Pass));
        CHECK(T.Game().NextDiscardPlayer == 1);
        CHECK_FALSE(AI.TakeAction());
        return;
    }

    CHECK_FALSE(AI.TakePass());
    CHECK_FALSE(AI.TakePass());
    SECTION("Ron remains available exactly once") {
        const auto Ron = AI.TakeAction();
        REQUIRE(Ron);
        REQUIRE(Ron->Type == Event::Call);
        CHECK(Ron->Data.front() == static_cast<int>(CallType::Ron));
        REQUIRE(T.Match.ProcessInput(2, *Ron));
        CHECK_FALSE(AI.TakeAction());
    }
    SECTION("A cancellation supersedes a prepared call") {
        AI.ProcessCommand(Command::CancelReady);
        CHECK_FALSE(AI.TakeAction());
    }
}

TEST_CASE("A call announcement leaves a bot's prepared Ron and the discard intact", "[AI][Calls]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.CommonOptions.bDisclosePreemptableCallsImmediately = true;
    Table T(O);
    T.PrepareTurn();
    T.Hand(3).PureHand = ParseTilesSpec("23m456s234789p33z");
    REQUIRE(T.DiscardOne());
    auto& G = T.Game();
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 3;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = G.GameInfo;
    V.Transcript = G.Transcript;
    V.NextPickPlayer = G.NextPickPlayer;
    V.UpdateAllowedCalls();
    Client.Frontend = std::make_unique<Frontend>(V, 3, O);
    auto& AI = static_cast<Frontend&>(*Client.Frontend);
    AI.ProcessCommand(MahjongFrontend::Command::ReadyForCall);
    REQUIRE_FALSE(AI.TakePass());
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Call,
                                     .Player = 2,
                                     .Tiles = ParseTilesSpec("111m"),
                                     .Data = {static_cast<int32>(CallType::Pung), 0, 1}}));
    const auto Notice = G.FullTranscript.back();
    REQUIRE(Notice.Type == Event::CallAnnouncement);
    static_cast<MahjongPlayer&>(V).ProcessEvent(Notice);
    CHECK(V.FullTranscript.back() == Notice);
    CHECK(V.Transcript == G.Transcript);
    CHECK(V.GameInfo.PlayerStates[2].Hand.Exposures.empty());
    CHECK_FALSE(AI.TakePass());
    auto Action = AI.TakeAction();
    REQUIRE(Action);
    REQUIRE(Action->Data.front() == static_cast<int32>(CallType::Ron));
    REQUIRE(T.Match.ProcessInput(3, *Action));
    CHECK(G.WinSnapshot.size() == 1);
    CHECK(T.Hand(2).Exposures.empty());
}

TEST_CASE("The AI follows Riichi with a legal sideways tenpai discard", "[AI]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    T.Hand(0).PureHand = ParseTilesSpec("23m456s234789p44z7z");
    G.Transcript.back().Tiles = ParseTilesSpec("7z");
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    const auto& Rules = T.Match.Rules;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = G.GameInfo;
    V.Transcript = G.Transcript;
    V.NextDiscardPlayer = 0;
    V.UpdateAllowedCalls();
    auto& Front = Client.Frontend;
    Front = std::make_unique<Frontend>(V, 0, Rules);
    auto& AI = static_cast<Frontend&>(*Front);
    Front->ProcessCommand(MahjongFrontend::Command::ReadyForDiscard);
    auto Action = AI.TakeAction();
    REQUIRE(Action.has_value());
    REQUIRE(Action->Type == Event::Call);
    REQUIRE(Action->Data.front() == static_cast<int>(CallType::Riichi));
    REQUIRE(T.Match.ProcessInput(0, *Action));
    static_cast<MahjongPlayer&>(V).ProcessEvent(G.Transcript.back());
    auto Discard = AI.TakeAction();
    REQUIRE(Discard.has_value());
    REQUIRE(Discard->Type == Event::Discard);
    CHECK(Discard->Data.front() == static_cast<int>(TileOrientation::Sideways));
    CHECK(Discard->Tiles == ParseTilesSpec("7z"));
    CHECK(T.Match.ProcessInput(0, *Discard));
    CHECK_FALSE(AI.TakeAction().has_value());
}

TEST_CASE("The AI can discard the last tile in hand after immediate exposed Riichi", "[AI]") {
    auto O = MakeOptions(MultiRon::AllowAll);
    O.Riichi.bAllowRiichiAfterExposure = true;
    O.Riichi.bAllowRiichiImmediatelyAfterExposure = true;
    Table T(O);
    T.PrepareTurn();
    T.Hand(1).PureHand = ParseTilesSpec("23m444m77s23466p7z");
    REQUIRE(T.DiscardOne());
    REQUIRE(T.Match.ProcessInput(2, {.Type = Event::Pass, .Player = 2}));
    REQUIRE(T.Match.ProcessInput(1, {.Type = Event::Call,
                                     .Player = 1,
                                     .Tiles = ParseTilesSpec("123m"),
                                     .Data = {static_cast<int>(CallType::Chow), 0, 1}}));
    auto& G = T.Game();
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 1;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = G.GameInfo;
    V.Transcript = G.Transcript;
    V.NextDiscardPlayer = 1;
    Client.Frontend = std::make_unique<Frontend>(V, 1, O);
    REQUIRE(T.Call(1, CallType::Riichi));
    static_cast<MahjongPlayer&>(V).ProcessEvent(G.Transcript.back());
    const auto Discard = static_cast<Frontend&>(*Client.Frontend).TakeAction();
    REQUIRE(Discard);
    REQUIRE(Discard->Type == Event::Discard);
    CHECK(Discard->Tiles == ParseTilesSpec("7z"));
    CHECK_FALSE(Discard->bIsLastPickedTile);
    CHECK(Discard->Data.front() == static_cast<int>(TileOrientation::Sideways));
    CHECK(T.Match.ProcessInput(1, *Discard));
}

TEST_CASE("Dora support and three-run patterns only use attainable tiles", "[AI]") {
    Counts Left{}, Bonus{};
    Left.fill(4);
    Bonus[Id("5s")] = 1;
    const auto Support = [&](std::string_view Hand) {
        return DoraSupport(CountTiles(ParseTilesSpec(Hand)), Left, Bonus);
    };
    CHECK(Support("4s") > Support("3s"));
    CHECK(Support("3s") > Support("2s"));
    CHECK(Support("5p") == 0);
    Left[Id("5s")] = 0;
    CHECK(Support("4s") == 0);
    Left.fill(4);
    const auto Runs = [&](std::string_view Spec) {
        FHand H{.PureHand = ParseTilesSpec(Spec)};
        return SequencePotential(H, CountTiles(H.PureHand), Left);
    };
    CHECK(Runs("345m34s34p") > Runs("345m34s3p"));
    CHECK(Runs("12345678p") > Runs("1234567p"));
    Left[Id("5s")] = 0;
    CHECK(Runs("345m34s34p") > 0); // 234 is still possible.
    Left[Id("2s")] = 0;
    CHECK(Runs("345m34s34p") == 0);
}

TEST_CASE("Dora in our hand and untaken discards reduce hidden value", "[AI]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game().GameInfo;
    Counts Bonus{};
    Bonus[Id("5s")] = 1;
    T.Hand(0).PureHand = ParseTilesSpec("05s");
    T.Hand(1).PureHand = ParseTilesSpec("55s");
    CHECK(UnavailableDora(G, 0, Bonus) == 3);
    G.PlayerStates[2].Discards.Tiles = ParseTilesSpec("5s");
    CHECK(UnavailableDora(G, 0, Bonus) == 4);
    G.PlayerStates[2].Discards.TileOrientations = {TileOrientation::Taken};
    CHECK(UnavailableDora(G, 0, Bonus) == 3);
}

TEST_CASE("Wait quality accounts for honors and a declaration suji trap", "[AI]") {
    Counts Left{};
    Left.fill(4);
    const auto Wait = CountTiles(ParseTilesSpec("333s"));
    CHECK(WaitQuality(Wait, Left) < WaitQuality(Wait, Left, Id("6s")));
    CHECK(WaitQuality(Wait, Left) == WaitQuality(Wait, Left, Id("6m")));
    CHECK(WaitQuality(CountTiles(ParseTilesSpec("111z")), Left) >
          WaitQuality(CountTiles(ParseTilesSpec("555p")), Left));
}

TEST_CASE("A blocked sequence improves ease without adding copies", "[AI]") {
    Counts Left{};
    Left.fill(4);
    auto Wait = CountTiles(ParseTilesSpec("8888s"));
    const double Normal = WaitQuality(Wait, Left);
    Left[Id("7s")] = 1;
    CHECK(WaitQuality(Wait, Left) == Normal);
    Left[Id("7s")] = 0;
    CHECK(WaitQuality(Wait, Left) > Normal);
    CHECK(WaitQuality(CountTiles(ParseTilesSpec("8888p")), Left) == Normal);
    // 6s can still go into 456 even with no 7s.
    auto Six = CountTiles(ParseTilesSpec("6666s"));
    const auto With456 = WaitQuality(Six, Left);
    Left[Id("5s")] = 0;
    CHECK(WaitQuality(Six, Left) > With456);
    Left[Id("8s")] = 2;
    const auto Hand = CountTiles(ParseTilesSpec("123m456p789m79s22z"));
    const auto P = Analyze(Hand, 0, Left);
    CHECK(P.Ukeire == 2);
    CHECK(WaitQuality(P.Improvements, Left) < Normal);
    Left[Id("8s")] = 0;
    CHECK(Analyze(Hand, 0, Left).Ukeire == 0);
}

TEST_CASE("Projected Ron waits use the table's furiten rules", "[AI][Variants]") {
    Table T;
    T.PrepareTurn();
    auto& O = T.Match.Rules;
    bool BlockAll = false, BlockOne = false;
    SECTION("A discard blocks the whole wait") { BlockAll = true; }
    SECTION("Only one side is blocked") {
        O.WinOptions.bPartialHuriTen = true;
        BlockOne = true;
    }
    SECTION("Discards do not create furiten") { O.WinOptions.bHuriTenByDiscard = false; }
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.Transcript.back().Tiles = ParseTilesSpec("7z");
    V.NextDiscardPlayer = 0;
    auto& Mine = V.GameInfo.PlayerStates[0];
    Mine.Hand.PureHand = ParseTilesSpec("23m456s234789p44z7z");
    Mine.Discards.Tiles = ParseTilesSpec("1m");
    const auto Ranked = RankDiscards(V, 0, O, Style::Balanced);
    const auto It = std::find_if(Ranked.begin(), Ranked.end(), [](const auto& Move) {
        return Move.Discard.Tiles == ParseTilesSpec("7z");
    });
    REQUIRE(It != Ranked.end());
    CHECK(It->Furiten == BlockAll);
    CHECK(It->HasYaku == !BlockAll);
    CHECK(It->WaitQuality == (BlockAll ? 0. : BlockOne ? 3.4 : 3.4 + 3 * 1.15));
    CHECK(Mine.Discards.Tiles == ParseTilesSpec("1m"));
}

TEST_CASE("Bots consider declaration costs and winning requirements", "[AI][Variants]") {
    Table T;
    T.PrepareTurn();
    auto& O = T.Match.Rules;
    std::string_view Hand = "123m24s234789p44z7z";
    bool Declare = false;
    SECTION("Ordinary riichi supplies the missing yaku") { Declare = true; }
    SECTION("One han is insufficient") { O.WinOptions.MinRequiredHan = 2; }
    SECTION("A costly riichi on an already scoring hand") {
        Hand = "23m456s234789p44z7z";
        O.Riichi.Price = 5000;
    }
    SECTION("A fourth riichi ends the hand") {
        for (int i : {1, 2, 3})
            T.Game().GameInfo.PlayerStates[i].bRiichi = true;
    }
    SECTION("The same fourth riichi can continue") {
        O.NoGame.bAbortOnFourRiichi = false;
        for (int i : {1, 2, 3})
            T.Game().GameInfo.PlayerStates[i].bRiichi = true;
        Declare = true;
    }
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("9s")},
                    {.Type = Event::Pick, .Player = 0, .Tiles = ParseTilesSpec("7z")}};
    V.NextDiscardPlayer = 0;
    V.GameInfo.PlayerStates[0].Hand.PureHand = ParseTilesSpec(Hand);
    V.UpdateAllowedCalls();
    const auto Move = Decide(V, 0, O, Style::Attack, MahjongFrontend::Command::ReadyForDiscard);
    CHECK(Move.Type == (Declare ? Event::Call : Event::Discard));
    if (Declare)
        CHECK(Move.Data.front() == static_cast<int>(CallType::Riichi));
}

TEST_CASE("Four kongs tactics and responsibility depend on a replacement draw",
          "[AI][Variants]") {
    Table T;
    T.PrepareTurn();
    auto& O = T.Match.Rules;
    O.WinOptions.bAllowFourKongsTsumoWithoutPair = true;
    O.WinOptions.YakumanResponsibility = {ToPatternID(RiichiPatterns::FourKongs)};
    O.NoGame.FourKongs = NoGameOptions::FourKongsTiming::Immediately;
    bool Draw = false;
    SECTION("Same-player exception") { Draw = true; }
    SECTION("Even one player's four kongs abort") {
        O.NoGame.FourKongsBySamePlayer = NoGameOptions::SamePlayerRule::NoException;
    }
    SECTION("Fourth kong replacement before the draw") {
        O.NoGame.FourKongsBySamePlayer = NoGameOptions::SamePlayerRule::NoException;
        O.NoGame.FourKongs = NoGameOptions::FourKongsTiming::AfterDiscard;
        Draw = true;
    }
    auto& H = T.Hand(1);
    H.Exposures = {MakeExposure(ExposureType::OpenKong, "1111p"),
                   MakeExposure(ExposureType::OpenKong, "2222p"),
                   MakeExposure(ExposureType::OpenKong, "3333p")};
    H.PureHand = ParseTilesSpec("111m7z");
    T.Hand(0).PureHand = ParseTilesSpec("1m");
    const auto Danger = ReadThreat(T).Danger[Id("1m")];
    CHECK((Danger.Responsibility > 0) == Draw);
    CHECK((Danger.Call >= 3) == Draw);

    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 1;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = {{.Type = Event::Discard, .Player = 0, .Tiles = ParseTilesSpec("1m")}};
    V.NextPickPlayer = 1;
    V.GameInfo.PlayerStates[3].bRiichi = true;
    V.UpdateAllowedCalls();
    const auto Move = Decide(V, 1, O, Style::Balanced, MahjongFrontend::Command::ReadyForCall);
    CHECK(Move.Type == (Draw ? Event::Call : Event::Pass));
    if (Draw)
        CHECK(Move.Data.front() == static_cast<int>(CallType::OpenKong));
}

TEST_CASE("A tied dealer evaluates placement by opening seat after rotation", "[AI][Ties]") {
    using Policy = CommonMahjongOptions::TiePolicy;
    const auto Ties = GENERATE(Policy::PreferFirstPlayer, Policy::PreferLastPlayer, Policy::SplitTies);
    auto O = StandardRiichiOptions();
    O.CommonOptions.Ties = Ties;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    Client.Frontend = std::make_unique<RecordingFrontend>();
    Client.Player = std::make_unique<RiichiMahjongPlayer>(O, Client);
    auto& View = static_cast<RiichiMahjongPlayer&>(*Client.Player);
    Client.Player->ProcessEvent({.Type = Event::GameStart, .Data = {1, 1, 0, 3, 0, 1, 2}});
    Client.Player->ProcessEvent({.Type = Event::GameEnd,
                                 .Data = {static_cast<int32>(GameEndReason::WallGame), 0}});
    Client.Player->ProcessEvent({.Type = Event::GameStart, .Data = {2, 4, 0, 0, 1, 2, 3}});
    View.GameInfo.PlayerPersistentStates[0].Score = View.GameInfo.PlayerPersistentStates[1].Score = 30000;
    const auto Move = Decide(View, 0, O, Style::Balanced, MahjongFrontend::Command::ReadyForGameEnd);
    CHECK(Move.Data[0] == (Ties == Policy::PreferFirstPlayer));
}

TEST_CASE("An optional dealer repeat accounts for extensions", "[AI][Variants]") {
    Table T;
    T.PrepareTurn();
    auto& O = T.Match.Rules;
    O.CommonOptions.bIsOyaRepeatOptional = true;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(O, Client);
    V.GameInfo = T.Game().GameInfo;
    auto& G = V.GameInfo;
    auto Repeat = [&] {
        return Decide(V, 0, O, Style::Balanced, MahjongFrontend::Command::ReadyForGameEnd).Data[0];
    };
    G.CommonData.SetIndex = O.CommonOptions.RegularNumSets;
    G.CommonData.GameIndex = O.CommonOptions.NumGamesPerSet;
    G.PlayerPersistentStates[0].Score = 28000;
    CHECK(Repeat() == 1);
    G.PlayerPersistentStates[0].Score = 31000;
    CHECK(Repeat() == 0);
    G.PlayerPersistentStates[0].Score = 28000;
    G.CommonData.SetIndex = O.CommonOptions.MaxNumSets;
    CHECK(Repeat() == 0);
    G.PlayerPersistentStates[1].Score = 29000;
    CHECK(Repeat() == 1);
}

TEST_CASE("Riichi weighs improving draws against winning now", "[AI]") {
    Table T;
    T.PrepareTurn();
    const auto& Rules = T.Match.Rules;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.Transcript.back().Tiles = ParseTilesSpec("7z");
    V.NextDiscardPlayer = 0;
    auto& G = V.GameInfo;
    auto Declare = [&](std::string_view Hand) {
        G.PlayerStates[0].Hand.PureHand = ParseTilesSpec(Hand);
        V.UpdateAllowedCalls();
        const auto Action =
            Decide(V, 0, Rules, Style::Balanced, MahjongFrontend::Command::ReadyForDiscard);
        REQUIRE_FALSE(G.PlayerStates[0].bRiichi);
        if (Action.Type == Event::Discard) {
            REQUIRE(Action.Tiles == ParseTilesSpec("7z"));
            return false;
        }
        REQUIRE(Action.Type == Event::Call);
        REQUIRE(Action.Data.front() == static_cast<int>(CallType::Riichi));
        return true;
    };
    const auto Middle = "123m46s234789p44z7z";
    SECTION("Two ways to widen the wait versus one") {
        CHECK_FALSE(Declare(Middle));
        CHECK(Declare("123m24s234789p44z7z"));
        CHECK_FALSE(Declare("123m46s234789p11z7z"));
    }
    SECTION("A single upgrade can beat an almost exhausted current wait") {
        G.PlayerStates[1].Discards.Tiles = ParseTilesSpec("333s");
        CHECK_FALSE(Declare("123m24s234789p44z7z"));
    }
    SECTION("A Riichi threat discourages waiting for upgrades") {
        G.PlayerStates[1].bRiichi = true;
        G.PlayerStates[1].Discards.Tiles = ParseTilesSpec("7z");
        CHECK(Declare(Middle));
    }
    SECTION("One improvement is exhausted") {
        G.PlayerStates[1].Discards.Tiles = ParseTilesSpec("3333s");
        CHECK(Declare(Middle));
    }
    SECTION("An earlier discard makes both upgrades furiten") {
        G.PlayerStates[0].Discards.Tiles = ParseTilesSpec("28s");
        CHECK(Declare(Middle));
    }
    SECTION("PinHu can tip a close decision") {
        G.PlayerStates[1].Discards.Tiles = ParseTilesSpec("337s");
        CHECK(Declare("123m46s234789p11z7z"));
        CHECK_FALSE(Declare(Middle));
    }
    SECTION("Dora can tip a close decision") {
        G.PlayerStates[1].Discards.Tiles = ParseTilesSpec("337s");
        G.WallIndex += G.GetNumRemainingTiles() - 31;
        CHECK(Declare(Middle));
        G.DoraIndicators = ParseTilesSpec("2s");
        CHECK_FALSE(Declare(Middle));
    }
    SECTION("Little time to improve") {
        G.WallIndex += G.GetNumRemainingTiles() - 12;
        CHECK(Declare(Middle));
    }
}

TEST_CASE("Riichi danger distinguishes declaration tiles from ordinary discards", "[AI]") {
    Table T;
    T.PrepareTurn();
    T.Hand(0).PureHand.clear();
    auto& Other = T.Game().GameInfo.PlayerStates[1];
    Other.bRiichi = true;
    auto& River = Other.Discards;
    River.Tiles = ParseTilesSpec("6s1m");
    River.TileOrientations = {TileOrientation::Normal, TileOrientation::Sideways};
    const auto Ordinary = ReadThreat(T);
    River.TileOrientations = {TileOrientation::Sideways, TileOrientation::Normal};
    const auto Riichi = ReadThreat(T);
    CHECK(Riichi.Danger[Id("3s")].Ron > Ordinary.Danger[Id("3s")].Ron);
    CHECK(Riichi.Danger[Id("6s")].Ron == 0);
    CHECK(Riichi.Danger[Id("3p")].Ron == Ordinary.Danger[Id("3p")].Ron);
    River.Tiles = ParseTilesSpec("8s1m");
    const auto Nearby = ReadThreat(T);
    River.TileOrientations = {TileOrientation::Normal, TileOrientation::Sideways};
    const auto Normal = ReadThreat(T);
    for (auto Tile : {"6s", "9s"})
        CHECK(Nearby.Danger[Id(Tile)].Ron > Normal.Danger[Id(Tile)].Ron);
    // After a call, the original sideways tile in the river is marked Taken.
    River.TileOrientations.front() = TileOrientation::Taken;
    T.Game().Transcript = {{.Type = Event::Discard,
                            .Player = 1,
                            .Tiles = ParseTilesSpec("8s"),
                            .Data = {static_cast<int>(TileOrientation::Sideways)}}};
    CHECK(ReadThreat(T).Danger[Id("9s")].Ron == Nearby.Danger[Id("9s")].Ron);
}

TEST_CASE("River order gives soft evidence on the outside tile and a developing flush", "[AI]") {
    Table T;
    T.PrepareTurn();
    auto& P = T.Game().GameInfo.PlayerStates[1];
    P.Discards.Tiles = ParseTilesSpec("147m258p");
    const auto Building = ReadThreat(T);
    CHECK(Building.FlushSuit == 1);
    P.Discards.Tiles.push_back(ParseTilesSpec("4s").front());
    const auto Turn = ReadThreat(T);
    CHECK(Turn.FlushSuit == 1);
    CHECK(Turn.Readiness > Building.Readiness);
    P.bRiichi = true;
    P.Discards.Tiles = ParseTilesSpec("8s1234567z");
    P.Discards.TileOrientations.assign(8, TileOrientation::Normal);
    P.Discards.TileOrientations.back() = TileOrientation::Sideways;
    const auto Early = ReadThreat(T);
    std::swap(P.Discards.Tiles[0], P.Discards.Tiles[6]);
    CHECK(Early.Danger[Id("9s")].Ron > 0);
    CHECK(Early.Danger[Id("9s")].Ron < ReadThreat(T).Danger[Id("9s")].Ron);
}

TEST_CASE("Inferred folding ends when a player pushes again", "[AI]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    G.GameInfo.PlayerStates[2].bRiichi = true;
    G.Transcript = {
        {.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("4m")},
        {.Type = Event::Discard, .Player = 2, .Tiles = ParseTilesSpec("6s")},
        {.Type = Event::Call, .Player = 2, .Data = {static_cast<int>(CallType::Riichi)}},
        {.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("4m")},
        {.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("6s")}};
    const auto Fold = ReadThreat(T);
    CHECK(Fold.Folding);
    G.Transcript.push_back({.Type = Event::Discard, .Player = 1, .Tiles = ParseTilesSpec("5p")});
    CHECK_FALSE(ReadThreat(T).Folding);
    CHECK(ReadThreat(T).Readiness > Fold.Readiness);
}

TEST_CASE("Release lone honors early before they become dangerous", "[AI]") {
    Table T;
    T.PrepareTurn();
    const auto& Rules = T.Match.Rules;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.NextDiscardPlayer = 0;
    auto& G = V.GameInfo;
    G.PlayerStates[0].Hand.PureHand = ParseTilesSpec("147m258s369p11257z");
    V.Transcript.back().Tiles = ParseTilesSpec("7z");
    G.DoraIndicators = ParseTilesSpec("6z");
    auto Score = [&](std::string_view Name) {
        const auto Ranked = RankDiscards(V, 0, Rules, Style::Balanced);
        const auto Tile = ParseTilesSpec(Name);
        auto It = std::find_if(Ranked.begin(), Ranked.end(),
                               [&](const auto& E) { return E.Discard.Tiles == Tile; });
        REQUIRE(It != Ranked.end());
        return *It;
    };
    const auto Dragon = Score("5z");
    CHECK(Dragon.EarlyHonor > 0);
    CHECK(Dragon.Danger.Call == 0);
    CHECK(Dragon.Danger.Ron > 0);
    CHECK(Score("2z").EarlyHonor > Dragon.EarlyHonor);
    CHECK(Score("1z").EarlyHonor == 0); // Pair
    CHECK(Score("7z").EarlyHonor == 0); // Dora
    CHECK(Score("1m").EarlyHonor == 0);
    SECTION("An exposed opponent or Riichi ends the opening") {
        G.PlayerStates[1].bRiichi = true;
        CHECK(Score("5z").EarlyHonor == 0);
        G.PlayerStates[1].bRiichi = false;
        G.PlayerStates[1].Hand.Exposures = {MakeExposure(ExposureType::Pung, "999m")};
        CHECK(Score("5z").EarlyHonor == 0);
    }
    SECTION("Pung risk returns over the first five discards") {
        auto& River = G.PlayerStates[0].Discards.Tiles;
        River = ParseTilesSpec("236s");
        auto Middle = Score("5z");
        River = ParseTilesSpec("23678s");
        auto Later = Score("5z");
        CHECK(Middle.Danger.Call > 0);
        CHECK(Middle.Danger.Call < Later.Danger.Call);
        CHECK(Later.EarlyHonor == 0);
    }
    SECTION("The bonus cannot override a Fourteen Cardinals wait") {
        G.PlayerStates[0].Hand.PureHand = ParseTilesSpec("19m19s19p1234567z5m");
        V.Transcript.back().Tiles = ParseTilesSpec("5m");
        const auto Ranked = RankDiscards(V, 0, Rules, Style::Balanced);
        REQUIRE_FALSE(Ranked.empty());
        CHECK(Ranked.front().Discard.Tiles == ParseTilesSpec("5m"));
    }
}

TEST_CASE("Good cheap waits and dealer status reduce the cost of pushing", "[AI]") {
    Table T;
    T.PrepareTurn();
    const auto& Rules = T.Match.Rules;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.Transcript.back().Tiles = ParseTilesSpec("5s");
    V.NextDiscardPlayer = 0;
    auto& G = V.GameInfo;
    G.PlayerStates[1].bRiichi = true;
    G.PlayerStates[1].Discards.Tiles = ParseTilesSpec("7z");
    auto PushCost = [&](std::string_view Hand) {
        G.PlayerStates[0].Hand.PureHand = ParseTilesSpec(Hand);
        auto Discard = [&](double Caution) {
            const auto Choices = RankDiscards(V, 0, Rules, Style::Balanced, {.Caution = Caution});
            const auto It = std::find_if(Choices.begin(), Choices.end(), [&](const auto& E) {
                return E.Discard.Tiles == V.Transcript.back().Tiles;
            });
            REQUIRE(It != Choices.end());
            REQUIRE(It->Hand.Shanten == 0);
            REQUIRE(It->Danger.Ron > 0);
            return It->Utility;
        };
        return Discard(0) - Discard(1);
    };
    const auto Wide = "34m456s234789p11z5s";
    const auto Dealer = PushCost(Wide);
    CHECK(Dealer > 0);
    CHECK(Dealer < PushCost("46m456s234789p11z5s"));
    std::swap(G.CommonData.PlayerSeats[0], G.CommonData.PlayerSeats[3]);
    CHECK(Dealer < PushCost(Wide));
}

TEST_CASE("Aggressive and defensive bots weigh the same Riichi threat differently", "[AI]") {
    Table T;
    T.PrepareTurn();
    const auto& Rules = T.Match.Rules;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.NextDiscardPlayer = 0;
    V.GameInfo.PlayerStates[0].Hand.PureHand = ParseTilesSpec("46m456s234789p44z5s");
    V.Transcript.back().Tiles = ParseTilesSpec("5s");
    auto& Opponent = V.GameInfo.PlayerStates[1];
    Opponent.bRiichi = true;
    Opponent.Discards.Tiles = ParseTilesSpec("4z");
    auto Best = [&](std::string_view Name) {
        const auto Profile = Profiles::Find(Name);
        REQUIRE(Profile.has_value());
        const auto Choices = RankDiscards(V, 0, Rules, Style::Balanced, *Profile);
        REQUIRE_FALSE(Choices.empty());
        return Choices.front();
    };
    const auto Push = Best("aggressive");
    const auto Fold = Best("defensive");
    CAPTURE(Push.Discard.Tiles.front().ToString(), Fold.Discard.Tiles.front().ToString(),
            Push.Danger.Ron, Fold.Danger.Ron);
    CHECK(Push.Hand.Shanten == 0);
    CHECK(Push.Danger.Ron > Fold.Danger.Ron);
    CHECK(Fold.Discard.Tiles == ParseTilesSpec("4z"));
    CHECK_FALSE(Profiles::Find("attack"));
}

TEST_CASE("A defensive bot can stay dama on a late yaku hand", "[AI]") {
    Table T;
    T.PrepareTurn();
    const auto& Rules = T.Match.Rules;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.NextDiscardPlayer = 0;
    auto& G = V.GameInfo;
    G.WallIndex += G.GetNumRemainingTiles() - 12;
    G.PlayerStates[0].Hand.PureHand = ParseTilesSpec("23m456s234678p55s7z");
    V.Transcript.back().Tiles = ParseTilesSpec("7z");
    auto Move = [&](Weights Profile) {
        return Decide(V, 0, Rules, Style::Balanced, MahjongFrontend::Command::ReadyForDiscard,
                      Profile);
    };
    SECTION("Dama keeps a scoring wait and the option to fold") {
        V.UpdateAllowedCalls();
        REQUIRE(Move(Profiles::Balanced).Type == Event::Call);
        const auto Dama = Move(Profiles::Defensive);
        CHECK(Dama.Type == Event::Discard);
        CHECK(Dama.Tiles == ParseTilesSpec("7z"));
    }
    SECTION("Riichi supplies a missing yaku") {
        G.PlayerStates[0].Hand.PureHand = ParseTilesSpec("13m456s234789p44z7z");
        V.UpdateAllowedCalls();
        const auto Action = Move(Profiles::Defensive);
        REQUIRE(Action.Type == Event::Call);
        CHECK(Action.Data.front() == static_cast<int>(CallType::Riichi));
    }
    SECTION("Last place can still chase a comeback") {
        G.CommonData.SetIndex = Rules.CommonOptions.RegularNumSets;
        G.CommonData.GameIndex = Rules.CommonOptions.NumGamesPerSet;
        G.PlayerPersistentStates[0].Score -= 8000;
        V.UpdateAllowedCalls();
        CHECK(Move(Profiles::Defensive).Type == Event::Call);
    }
    SECTION("Only non-furiten tenpai earns the extra wait bonus") {
        auto Gain = [&] {
            auto Score = [&](double Wait) {
                const auto Ranked = RankDiscards(V, 0, Rules, Style::Balanced, {.Wait = Wait});
                const auto It = std::find_if(Ranked.begin(), Ranked.end(), [](const auto& E) {
                    return E.Discard.Tiles == ParseTilesSpec("7z");
                });
                REQUIRE(It != Ranked.end());
                REQUIRE(It->Hand.Shanten == 0);
                return It->Utility;
            };
            return Score(1) - Score(0);
        };
        CHECK(std::abs(Gain() - 8 * 0.16) < 1e-9);
        G.PlayerStates[0].Discards.Tiles = ParseTilesSpec("1m");
        CHECK(Gain() == 0);
    }
}

TEST_CASE("Discard weights apply independently to each player", "[AI]") {
    Table T;
    T.PrepareTurn();
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    const auto& Rules = T.Match.Rules;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = T.Game().GameInfo;
    V.Transcript = T.Game().Transcript;
    V.NextDiscardPlayer = 0;
    V.GameInfo.PlayerStates[0].Hand.PureHand = ParseTilesSpec("147m258s369p12345z");
    V.Transcript.back().Tiles = ParseTilesSpec("5z");
    auto& Other = V.GameInfo.PlayerStates[1];
    Other.Discards.Tiles = ParseTilesSpec("4m");
    auto Reserve = [&](Weights W) {
        const auto Ranked = RankDiscards(V, 0, Rules, Style::Balanced, W);
        const auto It = std::find_if(Ranked.begin(), Ranked.end(), [](const auto& E) {
            return E.Discard.Tiles == ParseTilesSpec("4m");
        });
        REQUIRE(It != Ranked.end());
        return It->ReserveCost;
    };
    CHECK(Reserve(Profiles::Defensive) > Reserve(Profiles::Aggressive));
    Other.bRiichi = true;
    CHECK(Reserve(Profiles::Defensive) == 0);
    const auto Base = RankDiscards(V, 0, Rules, Style::Balanced);
    REQUIRE_FALSE(Base.empty());
    const auto Adjusted = RankDiscards(V, 0, Rules, Style::Balanced, {.Ukeire = 0.55});
    const auto Again = RankDiscards(V, 0, Rules, Style::Balanced);
    REQUIRE(Adjusted.size() == Base.size());
    REQUIRE(Again.size() == Base.size());
    for (size_t I = 0; I < Base.size(); ++I) {
        const auto& E = Base[I];
        REQUIRE(E.Hand.Shanten > 1); // No second draw lookahead to change the ordering.
        REQUIRE(E.Hand.Ukeire > 0);
        const auto It = std::find_if(Adjusted.begin(), Adjusted.end(), [&](const Evaluation& A) {
            return A.Discard.Tiles == E.Discard.Tiles;
        });
        REQUIRE(It != Adjusted.end());
        const double Expected = E.Utility - 0.45 * 0.075 * std::min(E.Hand.Ukeire, 40);
        CHECK(std::abs(It->Utility - Expected) < 1e-9);
        CHECK(Again[I].Utility == E.Utility);
        CHECK(Again[I].Discard.Tiles == E.Discard.Tiles);
    }
}

TEST_CASE("Policy takes wins and favors safety with a poor hand", "[AI]") {
    Table T;
    T.PrepareTurn();
    auto& G = T.Game();
    const auto& Rules = T.Match.Rules;
    MahjongClientSystem Client;
    Client.SelfPlayerIdx = 0;
    RiichiMahjongPlayer V(Rules, Client);
    V.GameInfo = G.GameInfo;
    V.Transcript = G.Transcript;
    V.NextDiscardPlayer = 0;
    auto& Self = V.GameInfo.PlayerStates[0];
    Self.Hand.PureHand = ParseTilesSpec("123456789m234s55p");
    V.Transcript.back().Tiles = Self.Hand.PureHand;
    V.UpdateAllowedCalls();
    auto Win = Decide(V, 0, Rules, Style::Balanced, MahjongFrontend::Command::ReadyForDiscard);
    REQUIRE(Win.Type == Event::Call);
    CHECK(Win.Data.front() == static_cast<int>(CallType::Tsumo));
    Self.Hand.PureHand = ParseTilesSpec("147m258s369p12345z");
    V.Transcript.back().Tiles = ParseTilesSpec("5z");
    auto& Other = V.GameInfo.PlayerStates[1];
    Other.bRiichi = true;
    Other.Discards.Tiles = ParseTilesSpec("4m");
    auto Ranked = RankDiscards(V, 0, Rules, Style::Balanced);
    REQUIRE_FALSE(Ranked.empty());
    CHECK(Ranked.front().Discard.Tiles == ParseTilesSpec("4m"));
}
