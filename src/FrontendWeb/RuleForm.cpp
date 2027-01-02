#include "FrontendWeb/RuleForm.h"
#include "FrontendWeb/WebView.h"

namespace MajorcaWeb {
namespace json = boost::json;

namespace {
struct Preset {
    const char* Id;
    const char* Name;
    std::optional<RiichiPreset> Rules;
};
constexpr Preset Presets[] = {{"soul", "Mahjong Soul", RiichiPreset::MahjongSoul},
                              {"tenhou", "Tenhou", RiichiPreset::Tenhou},
                              {"wrc", "WRC 2025", RiichiPreset::WRC2025},
                              {"house", "House", std::nullopt}};

SichuanMahjongOptions SichuanPreset(std::string_view Id) {
    if (Id == "sichuan")
        return {};
    if (Id == "sichuan2v2")
        return SichuanMahjongOptions::CompetitiveDoubles();
    throw std::invalid_argument("Unknown preset");
}

MCRMahjongOptions MCRPreset(std::string_view Id) {
    if (Id == "twohand")
        return MCRMahjongOptions::TwoHand();
    if (Id == "mcr98")
        return MCRMahjongOptions::China1998();
    if (Id == "mil")
        return MCRMahjongOptions::MIL2025();
    if (Id == "mcr")
        return MCRMahjongOptions::World();
    throw std::invalid_argument("Unknown MCR preset");
}

// One set of field definitions supplies both the editor and the server-side validation.
struct Form {
    const json::object& Changes;
    json::array Fields;
    json::object Values;
    const char* Group = "Match";

    const json::value* Field(const char* Key, const char* Label, json::value Value) {
        Fields.emplace_back(json::object{{"key", Key}, {"label", Label}, {"group", Group}});
        Values[Key] = std::move(Value);
        return Changes.if_contains(Key);
    }
    bool Flag(const char* Key, const char* Label, bool Value) {
        auto V = Field(Key, Label, Value);
        if (V && !V->is_bool())
            throw std::invalid_argument(Label);
        return V ? V->as_bool() : Value;
    }
    int Number(const char* Key, const char* Label, int Value, int Min, int Max, int Step = 1) {
        auto V = Field(Key, Label, Value);
        auto& Spec = Fields.back().as_object();
        Spec["min"] = Min;
        Spec["max"] = Max;
        Spec["step"] = Step;
        if (V && (!V->is_int64() || V->as_int64() < Min || V->as_int64() > Max ||
                  (V->as_int64() - Min) % Step))
            throw std::invalid_argument(Label);
        return V ? static_cast<int>(V->as_int64()) : Value;
    }
    template <typename T>
    T Select(const char* Key, const char* Label, T Value, json::array Choices) {
        auto Result =
            Number(Key, Label, static_cast<int>(Value), 0, static_cast<int>(Choices.size()) - 1);
        Fields.back().as_object()["choices"] = std::move(Choices);
        return static_cast<T>(Result);
    }

    void Disclosure(auto& R) {
        R.bDeferWinScoreDisclosure =
            Flag("deferWinScores", "Hide Ron and Tsumo payments until deal end",
                 R.bDeferWinScoreDisclosure);
        R.bRevealAllHandsAtGameEnd =
            Flag("revealAllHands", "Reveal all hands at deal end", R.bRevealAllHandsAtGameEnd);
    }

    void CallDisclosure(auto& C) {
        C.bDisclosePreemptableCallsImmediately = Flag("immediate", "Show pending calls immediately",
                                                      C.bDisclosePreemptableCallsImmediately);
        C.bDisclosePreemptedCallsAfterResolution =
            Flag("preempted", "Announce preempted calls", C.bDisclosePreemptedCallsAfterResolution);
        C.bDiscloseProposedTiles =
            Flag("proposed", "Include proposed tiles", C.bDiscloseProposedTiles);
    }

    GauntletOptions GauntletRules(const RiichiMahjongOptions& House) {
        Group = "Cycle presets";
        json::array Names;
        for (const auto& P : Presets)
            Names.emplace_back(P.Name);
        const auto Riichi = Select("riichiPreset", "Riichi", 3, std::move(Names));
        GauntletOptions R;
        R.Riichi = Presets[Riichi].Rules ? PresetRiichiOptions(*Presets[Riichi].Rules) : House;
        R.ZungJung.bAllowChickenHand =
            Select("zungPreset", "Zung Jung", 0, {"Standard v3.3", "No Chicken Hand"}) == 0;
        R.Sichuan.bExchangeThree =
            Select("sichuanPreset", "Sichuan", 0, {"Blood Battle", "No exchange"}) == 0;
        const auto MCR = Select("mcrPreset", "MCR", 1, {"China 1998", "1998 + MIL 2025", "WMO"});
        R.MCR = MCRPreset(std::array{"mcr98", "mil", "mcr"}[MCR]);
        Group = "Global points";
        R.PerHundredRiichi = Number("riichiRate", "Per 100 Riichi points", R.PerHundredRiichi, 1, 1000);
        R.PerZungJung = Number("zungRate", "Per Zung Jung point", R.PerZungJung, 1, 1000);
        R.PerSichuan = Number("sichuanRate", "Per Sichuan point", R.PerSichuan, 1, 1000);
        R.PerMCR = Number("mcrRate", "Per MCR point", R.PerMCR, 1, 1000);
        for (const auto& Item : Changes)
            if (!Values.contains(Item.key()))
                throw std::invalid_argument("Unknown setting");
        return R;
    }

    void Apply(MCRMahjongOptions& R) {
        if (R.IsTwoHand())
            R.Seats = Number("seats", "Seats", R.Seats, 2, 3);
        R.Cycles = Number("length", R.IsTwoHand() ? "Rounds" : "Rounds of four deals", R.Cycles, 1, 64);
        R.bDeclarePatterns = Flag("declarePatterns", "Declare patterns after Ron or Tsumo",
                                  R.bDeclarePatterns);
        R.MinimumPoints =
            Number("minimum", "Minimum points before flowers", R.MinimumPoints, 0, 1000);
        R.BasePayment = Number("base", R.IsTwoHand() ? "Base award" : "Base payment from each player",
                               R.BasePayment, 0, 1000);
        if (R.IsTwoHand()) {
            R.bRevealAllHandsAtGameEnd = Flag("revealAllHands", "Reveal all hands at deal end", false);
            R.Patterns.ChickenPoints = Number("chicken", "Chicken Hand", R.Patterns.ChickenPoints, 1, 1000);
            R.Patterns.SevenPairsPoints = Number("seven", "Seven Pairs", R.Patterns.SevenPairsPoints, 1, 1000);
        } else
            Disclosure(R);
        Group = "Calls";
        CallDisclosure(R);
        Group = "Below-minimum win";
        if (R.IsTwoHand()) {
            const int Penalty = Number("penalty", "Chonbo penalty", -R.ChonboChanges.front(), 0, 10000);
            R.ChonboChanges.assign(R.Seats, 0);
            R.ChonboChanges.front() = -Penalty;
        } else {
            int Policy =
                Select("penalty", "Chonbo penalty", R.ChonboChanges[0] == -40 ? 1 : 2,
                       {"Prevent declaration", "-40 / 0 / 0 / 0", "-30 / +10 / +10 / +10", "Custom"});
            std::vector<int32> Custom{Number("offender", "Custom: offender", -40, -10000, 10000),
                                      Number("next", "Custom: next player", 0, -10000, 10000),
                                      Number("opposite", "Custom: opposite player", 0, -10000, 10000),
                                      Number("previous", "Custom: previous player", 0, -10000, 10000)};
            if (Policy == 0)
                R.ChonboChanges.clear();
            if (Policy == 1)
                R.ChonboChanges = {-40, 0, 0, 0};
            if (Policy == 2)
                R.ChonboChanges = {-30, 10, 10, 10};
            if (Policy == 3)
                R.ChonboChanges = Custom;
        }
        auto& O = R.Patterns;
        Group = "Pattern combinations";
        O.MixedKongPoints =
            Number("mixedKongs", "Mixed kongs (0 scores separately)", O.MixedKongPoints, 0, 88);
        O.TwoConcealedKongPoints =
            Number("hiddenKongs", "Two concealed kongs", O.TwoConcealedKongPoints, 1, 88);
        O.bAddConcealedKongBonuses =
            Flag("extraKongs", "Concealed kong bonuses with three or four kongs",
                 O.bAddConcealedKongBonuses);
        O.bGreenHalfFlush = Flag("greenFlush", "All Green with Half Flush", O.bGreenHalfFlush);
        O.bTerminalsDoublePung =
            Flag("double", "All Terminals with Double Pung", O.bTerminalsDoublePung);
        O.bTerminalsTriplePung =
            Flag("triple", "All Terminals with Triple Pung", O.bTerminalsTriplePung);
        O.bNineGatesExtraTerminal =
            Flag("gates", "Nine Gates terminal point on 2, 5 or 8", O.bNineGatesExtraTerminal);
        O.bKnittedAllChows =
            Flag("knitChows", "Knitted Straight with All Chows", O.bKnittedAllChows);
        O.bKnittedWait = Flag("knitWait", "Allow ambiguous knitted wait bonus", O.bKnittedWait);
        using P = MCRPatterns;
        auto Toggle = [&](auto& Fans, P Fan, const char* Prefix) {
            const auto Key = std::string(Prefix) + std::to_string(static_cast<int>(Fan));
            const std::string Label(MCRPatternName(ToPatternID(Fan)));
            if (Flag(Key.c_str(), Label.c_str(), Fans.contains(Fan)))
                Fans.insert(Fan);
            else
                Fans.erase(Fan);
        };
        Group = "Allow with Seven Pairs";
        for (auto Fan : {P::AllGreen, P::AllTerminals, P::AllHonors, P::AllTerminalsAndHonors,
                         P::UpperTiles, P::MiddleTiles, P::LowerTiles, P::UpperFour, P::LowerFour})
            Toggle(O.SevenPairsExtensions, Fan, "pairs");
        Group = "Exclude Fully Concealed Hand";
        for (auto Fan :
             {P::NineGates, P::SevenShiftedPairs, P::ThirteenOrphans, P::FourConcealedPungs,
              P::SevenPairs, P::GreaterHonorsAndKnittedTiles, P::LesserHonorsAndKnittedTiles})
            Toggle(O.ExcludeFullyConcealedHand, Fan, "draw");
        for (const auto& Item : Changes)
            if (!Values.contains(Item.key()))
                throw std::invalid_argument("Unknown setting");
    }

    void Apply(ZungJungMahjongOptions& R) {
        R.Cycles = Number("length", "Cycles of four deals", R.Cycles, 1, 64);
        Group = "Scoring";
        Disclosure(R);
        R.bAllowChickenHand = Flag("chicken", "Allow 1-point chicken hands", R.bAllowChickenHand);
        R.PaymentThreshold =
            Number("threshold", "Shared Ron payment limit per player", R.PaymentThreshold, 0, 480);
        R.bSameTurnImmunity = Flag("immunity", "Same-turn immunity", R.bSameTurnImmunity);
        Group = "Calls";
        CallDisclosure(R);
        for (const auto& Item : Changes)
            if (!Values.contains(Item.key()))
                throw std::invalid_argument("Unknown setting");
    }

    void Apply(SichuanMahjongOptions& R) {
        R.Deals = Number("length", "Deals", R.Deals, 1, 64);
        R.SeatChange = Select("seatChange", "Next dealer", R.SeatChange,
                              {"Next seat", "First winner", "First winner or discarder if tied"});
        R.bExchangeThree = Flag("exchange", "Exchange three tiles", R.bExchangeThree);
        R.bDeclareSuit = Flag("missing", "Declare a missing suit", R.bDeclareSuit);
        R.bRequireExcludedSuitFirst = Flag("missingFirst", "Require discarding the missing suit first",
                                           R.bRequireExcludedSuitFirst);
        Group = "Calls";
        CallDisclosure(R);
        R.HuriTen = Select("passing", "After passing Ron, block", R.HuriTen,
                           {"Nothing", "All Ron", "Equal or lower han"});
        Group = "Scoring";
        Disclosure(R);
        R.MaxHan = Number("cap", "Maximum han", R.MaxHan, 0, 12);
        R.SelfDraw = Select("tsumo", "Tsumo bonus", R.SelfDraw, {"1 point each", "1 han"});
        R.BigHans = Select("big", "Big hans", R.BigHans,
                           {"Off", "Hand patterns", "Include situational patterns"});
        Group = "Optional patterns · 0 disables";
        R.OutsideHand = Number("outside", "Outside hand", R.OutsideHand, 0, 12);
        R.AllPungs258 = Number("pungs", "2-5-8 Pungs", R.AllPungs258, 0, 12);
        R.HeavenlyWin = Number("heaven", "Heavenly win", R.HeavenlyWin, 0, 12);
        R.EarthlyWin = Number("earth", "Earthly win", R.EarthlyWin, 0, 12);
        R.bEarthlyOnFirstDiscard = Flag("earthRon", "Include dealer’s first discard",
                                       R.bEarthlyOnFirstDiscard);
        R.ConcealedHand = Number("closed", "Concealed hand", R.ConcealedHand, 0, 12);
        R.AllSimples = Number("simple", "All simples", R.AllSimples, 0, 12);
        Group = "Kong payments";
        R.OpenKong = Number("open", "Open · from discarder", R.OpenKong, 0, 100);
        R.ConcealedKong = Number("concealed", "Concealed · each", R.ConcealedKong, 0, 100);
        R.AddedKong = Number("added", "Added immediately · each", R.AddedKong, 0, 100);
        R.DelayedAddedKong = Number("later", "Added later · each", R.DelayedAddedKong, 0, 100);
        if (!R.bTeams) {
            R.KongDealIn = Select("dealIn", "Deal-in after a kong", R.KongDealIn,
                                  {"Transfer", "Refund", "Keep"});
            R.TransferRecipients = Select("multiple", "Multiple Ron", R.TransferRecipients,
                                          {"Split, round up", "Nearest winner", "Full amount each"});
        }
        R.bWholeKongChain = Flag("chain", "Include consecutive kongs", R.bWholeKongChain);
        Group = "Wall game";
        R.bRefundNoTenKongs = Flag("refund", "Refund kongs if noten", R.bRefundNoTenKongs);
        if (!R.bTeams)
            R.bReverseTransfersOnRefund =
                Flag("reverse", "Undo transfers on refund", R.bReverseTransfersOnRefund);
        R.WaitOptions.LimitNumRealTilesInHand = Flag("copies", "Count exposures for fifth-tile waits",
            R.WaitOptions.LimitNumRealTilesInHand == 4) ? 4 : -1;
        R.Penalty = Select("pig", "Flower pig penalty", R.Penalty, {"Minimum han", "Double"});
        const int Floor = Number("floor", "Minimum han (−1 uses cap)", R.MinimumHan.value_or(-1), -1, 12);
        if (Floor >= 0)
            R.MinimumHan = Floor;
        R.bPayNoTen = Flag("noten", "Pay noten players too", R.bPayNoTen);
        R.bPayWinners = Flag("winners", "Pay previous winners too", R.bPayWinners);
        R.bExemptUnavoidable = Flag("exempt", "Exempt unavoidable flower pigs", R.bExemptUnavoidable);
        for (const auto& Item : Changes)
            if (!Values.contains(Item.key()))
                throw std::invalid_argument("Unknown setting");
    }

    void Apply(RiichiMahjongOptions& R) {
        auto& C = R.CommonOptions;
        auto& W = R.WinOptions;
        auto& G = R.GeneralOptions;
        auto& P = R.PatternOptions;
        const bool Extension = C.MaxNumSets > C.RegularNumSets;
        C.RegularNumSets = 1 + Select("length", "Match length", C.RegularNumSets - 1,
                                      {"East only", "East & South"});
        C.MaxNumSets = C.RegularNumSets + Flag("extension", "Extra wind below target", Extension);
        C.StartScore.assign(4,
                            Number("start", "Starting points", C.StartScore[0], 1000, 100000, 100));
        C.TopMinScore =
            Number("target", "Target for first place", C.TopMinScore, 1000, 100000, 100);
        C.MinScore = Flag("bankruptcy", "End on a negative score", C.MinScore == 0)
                         ? 0
                         : std::numeric_limits<int32>::min();
        C.ReturnScore = Number("return", "Return points", C.ReturnScore, 1000, 100000, 100);
        const int Uma = Select("uma", "Placement bonus (thousands)",
                               C.PlacementBonus.empty()            ? 0
                               : C.PlacementBonus.front() == 15000 ? 1
                                                                   : 2,
                               {"None", "+15 / +5 / −5 / −15", "+20 / +10 / −10 / −20"});
        C.PlacementBonus = Uma == 1   ? std::vector<int32>{15000, 5000, -5000, -15000}
                           : Uma == 2 ? std::vector<int32>{20000, 10000, -10000, -20000}
                                      : std::vector<int32>(4);
        C.Ties = Select("ties", "Tied scores", C.Ties,
                        {"Earlier opening seat", "Later opening seat", "Split ties"});
        C.bAwardFinalDeposits =
            Flag("sticks", "Give leftover deposits to first place", C.bAwardFinalDeposits);

        Group = "Dealer & draws";
        const json::array Stop{"Never", "Optional", "Automatic in first", "Optional in first"};
        C.OyaEndGameOnLastWin = Select("stopWin", "Last dealer win", C.OyaEndGameOnLastWin, Stop);
        C.OyaEndGameOnLastTenPai =
            Select("stopTenpai", "Last dealer tenpai", C.OyaEndGameOnLastTenPai, Stop);
        C.bRequireTargetForDealerStop =
            Flag("stopTarget", "Require target to stop in first", C.bRequireTargetForDealerStop);
        C.bIsOyaRepeatOptional =
            Flag("optional", "Dealer may decline a repeat", C.bIsOyaRepeatOptional);
        C.bIncrementRepeatOnDecline =
            Flag("increment", "Add honba when declining", C.bIncrementRepeatOnDecline);
        C.bAutoDetermineTenPai =
            Flag("tenpai", "Declare tenpai automatically", C.bAutoDetermineTenPai);
        C.bRevealNoTenAtWallGame = Flag("reveal", "Reveal no-ten hands", C.bRevealNoTenAtWallGame);
        const json::array Next{"Advance, reset honba", "Advance, add honba", "Repeat, add honba",
                               "Repeat, same honba"};
        C.AfterNoGame = Select("abort", "After an abortive draw", C.AfterNoGame, Next);
        C.AfterOyaChonbo = Select("dealerChonbo", "After dealer chonbo", C.AfterOyaChonbo, Next);
        C.AfterOtherChonbo = Select("chonbo", "After other chonbo", C.AfterOtherChonbo, Next);

        Group = "Calls & riichi";
        const json::array Ron{"Nearest winner", "Pay everyone", "Abortive draw"};
        C.DoubleRon = Select("double", "Double Ron", C.DoubleRon, Ron);
        C.TripleRon = Select("triple", "Triple Ron", C.TripleRon, Ron);
        C.WinOrdering = Select("order", "Winner priority", C.WinOrdering,
                               {"Dealer first", "Next seat first", "Last seat first"});
        C.bRepeatGameFeeOnlyOnFirstRon =
            Flag("first", "Only first winner receives honba", C.bRepeatGameFeeOnlyOnFirstRon);
        C.bFirstMeldCallWins =
            Flag("priority", "First meld request takes priority", C.bFirstMeldCallWins);
        CallDisclosure(C);
        R.Riichi.MinRemainingTiles =
            Number("minimum", "Live tiles required for riichi", R.Riichi.MinRemainingTiles, 0, 10);
        R.Riichi.bAllowNegative =
            Flag("negative", "Riichi below 1,000 points", R.Riichi.bAllowNegative);
        R.Riichi.bCancelIfRon = Flag("cancel", "Cancel riichi on Ron", R.Riichi.bCancelIfRon);
        R.Riichi.bAllowRiichiAfterExposure =
            Flag("exposed", "Allow exposed riichi", R.Riichi.bAllowRiichiAfterExposure);
        R.Riichi.bAllowRiichiImmediatelyAfterExposure = Flag(
            "direct", "Allow it just after a call", R.Riichi.bAllowRiichiImmediatelyAfterExposure);
        W.WaitOptions.LimitNumRealTilesInHand = Flag("copies", "Count exposed copies for tenpai",
                                                     W.WaitOptions.LimitNumRealTilesInHand == 4)
                                                    ? 4
                                                    : -1;
        R.ConcealedKong.bAllowAfterRiichi =
            Flag("kong", "Concealed kong in riichi", R.ConcealedKong.bAllowAfterRiichi);
        R.ConcealedKong.bDisallowChangingFormAfterRiichi = Flag(
            "form", "Also preserve hand form", R.ConcealedKong.bDisallowChangingFormAfterRiichi);
        W.bAllowStealConcealedKongFourteenCardinals =
            Flag("orphans", "Thirteen orphans may rob a concealed kong",
                 W.bAllowStealConcealedKongFourteenCardinals);

        Group = "Scoring & dora";
        Disclosure(C);
        P.AllowExposedDanyao = Flag("tanyao", "Open tanyao", P.AllowExposedDanyao);
        W.bRequireMinHanForAllWaits =
            Flag("allWaits", "Require yaku on every wait", W.bRequireMinHanForAllWaits);
        W.RoundUpManKan =
            Flag("kiriage", "Round 1,920 up to mangan", W.RoundUpManKan == 1920) ? 1920 : 2000;
        W.bCountDoubleWindPairs =
            Flag("wind", "Double wind pair worth 4 fu", W.bCountDoubleWindPairs);
        W.bAllowDoubleYakuman =
            Flag("doubleYakuman", "Double yakuman variants", W.bAllowDoubleYakuman);
        W.bAllowYakumanCombination =
            Flag("combine", "Combine multiple yakuman", W.bAllowYakumanCombination);
        const int Renhou = Number("renhou", "Standalone renhou (han, 0 off)",
                                  W.bStandaloneHumanWin ? P.HumanWinHan : 0, 0, 13);
        W.bStandaloneHumanWin = Renhou > 0;
        P.HumanWinHan = Renhou ? Renhou : -1;
        W.bAllowFourKongsTsumoWithoutPair =
            Flag("fourWin", "Fourth kong tsumo without a pair", W.bAllowFourKongsTsumoWithoutPair);
        const int Pao = Select("pao", "Responsibility payments",
                               static_cast<int>(W.YakumanResponsibility.size() > 0) +
                                   (W.YakumanResponsibility.size() == 3),
                               {"Off", "Big dragons & winds", "Also four kongs"});
        W.YakumanResponsibility.clear();
        if (Pao)
            W.YakumanResponsibility = {ToPatternID(RiichiPatterns::MajorDragons),
                                       ToPatternID(RiichiPatterns::MajorWinds)};
        if (Pao == 2)
            W.YakumanResponsibility.push_back(ToPatternID(RiichiPatterns::FourKongs));
        W.bResponsibilityForFullValue =
            Flag("full", "Responsibility covers entire hand", W.bResponsibilityForFullValue);
        const bool Red = Flag("red", "One red five per suit", W.TotalNumAkas == 3);
        if (Red != (W.TotalNumAkas == 3)) {
            if (Red)
                C.WallTiles = StandardRiichiOptions().CommonOptions.WallTiles;
            else
                for (auto& Tile : C.WallTiles)
                    Tile.Type = TileType::Normal;
            W.TotalNumAkas = Red ? 3 : 0;
        }
        W.bUraDoraForRiichi = Flag("ura", "Ura dora", W.bUraDoraForRiichi);
        G.NumUraDorasToStart = W.bUraDoraForRiichi;
        G.NumDorasToAddPerKong = Flag("kanDora", "Kong dora", G.NumDorasToAddPerKong);
        G.NumUraDorasToAddPerKong = W.bUraDoraForRiichi && G.NumDorasToAddPerKong;
        G.bAddDoraImmediatelyForOpenKong = G.bAddDoraImmediatelyForSemiOpenKong =
            Flag("kanNow", "Immediate open and added kong dora", G.bAddDoraImmediatelyForOpenKong);

        Group = "Abortive draws";
        auto& A = R.NoGame;
        A.bAllowNineNine = Flag("nine", "Nine nines", A.bAllowNineNine);
        A.bAbortOnFourWinds = Flag("winds", "Four winds", A.bAbortOnFourWinds);
        A.bAbortOnFourRiichi = Flag("riichi", "Four riichi", A.bAbortOnFourRiichi);
        A.FourKongs =
            Select("four", "Four kongs", A.FourKongs, {"Play on", "Immediately", "After discard"});
        A.FourKongsBySamePlayer = Select("same", "All by one player", A.FourKongsBySamePlayer,
                                         {"Same rule", "Play on, cap at four", "Abort on fifth"});

        Group = "Nagashi mangan";
        auto& N = W.Nagashi;
        N.Enabled = Flag("nagashi", "Award nagashi mangan", N.Enabled);
        N.BaseScore = Number("base", "Base points", N.BaseScore, 100, 32000, 100);
        N.ReplaceWallPayment = Flag("replace", "Replace tenpai payments", N.ReplaceWallPayment);
        N.CountsAsWin = Flag("asWin", "Count as a win for dealer rotation", N.CountsAsWin);
        N.AwardDeposits = Flag("deposits", "Award deposits to first winner", N.AwardDeposits);
        N.AwardRepeatFees = Flag("fees", "Pay honba using the Ron policy", N.AwardRepeatFees);

        Group = "Flowers & nuki";
        json::array Extractable;
        for (const auto& Tile : R.Flower.NukiTiles)
            Extractable.emplace_back(TileName(Tile));
        const auto* Tiles = Field("nuki", "Extractable tiles", std::move(Extractable));
        if (Tiles) {
            R.Flower.NukiTiles.clear();
            if (!Tiles->is_array() || Tiles->as_array().size() > C.AllTiles.size())
                throw std::invalid_argument("Nuki tiles");
            for (const auto& Code : Tiles->as_array()) {
                auto It = std::find_if(C.AllTiles.begin(), C.AllTiles.end(),
                                       [&](auto T) { return Code == json::value(TileName(T)); });
                auto& List = R.Flower.NukiTiles;
                if (It == C.AllTiles.end() ||
                    std::find(List.begin(), List.end(), *It) != List.end())
                    throw std::invalid_argument("Nuki tile");
                List.push_back(*It);
            }
        }
        W.FuPerFlower = Number("fu", "Fu per flower", W.FuPerFlower, 0, 100);
        W.HalfHanPerFlower = Number("halfHan", "Han per flower", W.HalfHanPerFlower, 0, 12);
        P.FlowerCountsAsKongTsumo =
            Flag("rinshan", "Replacement win scores rinshan", P.FlowerCountsAsKongTsumo);
        R.Flower.bAllowAfterRiichi =
            Flag("afterRiichi", "Extract the draw after riichi", R.Flower.bAllowAfterRiichi);
        W.bAllowStealFlower = Flag("rob", "Allow Ron on nuki", W.bAllowStealFlower);
        P.FlowerCountsAsStealKong =
            Flag("robYaku", "Robbing nuki scores chankan", P.FlowerCountsAsStealKong);
        const bool Interrupt = Flag("interrupt", "Interrupt ippatsu and first-turn hands", true);
        P.YiPaTsuInterruptions.Flower = P.DoubleRiichiInterruptions.Flower =
            P.YakumanInterruptions.Flower = A.Interruptions.Flower = Interrupt;

        for (const auto& Item : Changes)
            if (!Values.contains(Item.key()))
                throw std::invalid_argument("Unknown setting");
    }
};
} // namespace

json::object RuleMenu(const RiichiMahjongOptions& House, int Humans) {
    json::array Options;
    json::array Fields;
    const json::object Empty;
    for (auto& Preset : Presets) {
        auto R = Preset.Rules ? PresetRiichiOptions(*Preset.Rules) : House;
        Form F{Empty};
        F.Apply(R);
        Fields = std::move(F.Fields);
        Options.emplace_back(json::object{
            {"id", Preset.Id}, {"group", "Riichi"}, {"name", Preset.Name},
            {"values", std::move(F.Values)}});
    }
    for (auto Id : {"sichuan", "sichuan2v2"}) {
        Form F{Empty};
        auto R = SichuanPreset(Id);
        F.Apply(R);
        Options.emplace_back(json::object{
            {"id", Id}, {"group", "Sichuan"}, {"name", R.bTeams ? "Competitive 2v2" : "Blood Battle"},
            {"fields", std::move(F.Fields)}, {"values", std::move(F.Values)}});
    }
    for (auto Id : {"mcr98", "mil", "mcr", "twohand"}) {
        auto R = MCRPreset(Id);
        Form Editor{Empty};
        Editor.Apply(R);
        const std::string_view Key = Id;
        Options.emplace_back(json::object{{"id", Id},
                                          {"group", "MCR"},
                                          {"name", Key == "twohand" ? "Two-hand MCR"
                                                   : Key == "mcr98" ? "China 1998"
                                                   : Key == "mil" ? "1998 + MIL 2025"
                                                                  : "WMO"},
                                          {"fields", std::move(Editor.Fields)},
                                          {"values", std::move(Editor.Values)}});
    }
    ZungJungMahjongOptions Zung;
    Form F{Empty};
    F.Apply(Zung);
    Options.emplace_back(json::object{
        {"id", "zungjung"}, {"group", "Zung Jung"}, {"name", "Standard v3.3"},
        {"fields", std::move(F.Fields)}, {"values", std::move(F.Values)}});
    Form Series{Empty};
    Series.GauntletRules(House);
    Options.emplace_back(json::object{{"id", "gauntlet"}, {"group", "Mixed rules"}, {"name", "Gauntlet"},
                                      {"fields", std::move(Series.Fields)}, {"values", std::move(Series.Values)}});
    return {{"type", "menu"},
            {"humans", Humans},
            {"presets", std::move(Options)},
            {"fields", std::move(Fields)}};
}

GauntletOptions ConfigureGauntlet(const RiichiMahjongOptions& House, const json::object& Changes) {
    return Form{Changes}.GauntletRules(House);
}

MCRMahjongOptions ConfigureMCR(const json::object& Changes, std::string_view Preset) {
    auto Rules = MCRPreset(Preset);
    Form{Changes}.Apply(Rules);
    return Rules;
}

ZungJungMahjongOptions ConfigureZungJung(const json::object& Changes) {
    ZungJungMahjongOptions Rules;
    Form{Changes}.Apply(Rules);
    return Rules;
}

SichuanMahjongOptions ConfigureSichuan(const json::object& Changes, std::string_view Preset) {
    auto Rules = SichuanPreset(Preset);
    Form{Changes}.Apply(Rules);
    return Rules;
}

RiichiMahjongOptions ConfigureRules(const RiichiMahjongOptions& House, std::string_view Id,
                                    const json::object& Changes) {
    for (auto& Preset : Presets) {
        if (Id == Preset.Id) {
            auto Rules = Preset.Rules ? PresetRiichiOptions(*Preset.Rules) : House;
            Form{Changes}.Apply(Rules);
            return Rules;
        }
    }
    throw std::invalid_argument("Unknown preset");
}
} // namespace MajorcaWeb
