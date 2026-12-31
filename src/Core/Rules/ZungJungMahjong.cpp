#include <stdexcept>
#include "Core/Calls/ConcealedKong.h"
#include "Core/Calls/Multiples.h"
#include "Core/Calls/Ron.h"
#include "Core/Calls/SemiOpenKong.h"
#include "Core/Calls/Tsumo.h"
#include "Core/Rules/ZungJungMahjong.h"
#include "Core/WinMatcher/ZungJungWinMatcher.h"

CommonMahjongOptions ZungJungMahjongOptions::Common() const {
    if (Cycles < 1 || Cycles > 64 || PaymentThreshold < 0)
        throw std::invalid_argument("Invalid Zung Jung match length or payment threshold");
    CommonMahjongOptions C;
    C.AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z");
    for (auto T : C.AllTiles)
        C.WallTiles.insert(C.WallTiles.end(), 4, T);
    C.StartScore.assign(4, 0);
    C.MinScore = std::numeric_limits<int32>::min();
    C.ReturnScore = 0;
    C.ScoreResolution = 1;
    C.RegularNumSets = C.MaxNumSets = Cycles;
    C.OyaRepeat.assign(Cycles, CommonMahjongOptions::OyaRepeatOption::NoRepeat);
    C.Ties = CommonMahjongOptions::TiePolicy::SplitTies;
    C.DoubleRon = C.TripleRon = CommonMahjongOptions::MultiRonOption::AllowOne;
    C.MaxNumProcessedValidWinners = 1;
    C.bDeferWinScoreDisclosure = bDeferWinScoreDisclosure;
    C.bRevealAllHandsAtGameEnd = bRevealAllHandsAtGameEnd;
    C.bDisclosePreemptableCallsImmediately = bDisclosePreemptableCallsImmediately;
    C.bDisclosePreemptedCallsAfterResolution = bDisclosePreemptedCallsAfterResolution;
    C.bDiscloseProposedTiles = bDiscloseProposedTiles;
    C.Seed = Seed;
    return C;
}

namespace {
MahjongRules MakeRules(CommonMahjongCommon& View, const ZungJungMahjongOptions& Config) {
    MahjongRules Rules;
    Rules.Matcher = std::make_unique<ZungJungWinMatcher>(View, Config);
    auto& Matcher = *Rules.Matcher;
    auto& Calls = Rules.Calls;
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(View, Matcher, RonOptions{}));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering,
                       std::make_unique<Pung>(View, false));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(View, false), true);
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly,
                       std::make_unique<Chow>(View, false));
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(View, Matcher, TsumoOptions{}));
    Calls.emplace_back(CallType::ConcealedKong, CallOrdering::BeforeDiscard,
                       std::make_unique<ConcealedKong>(
                           View, ConcealedKongOptions{.bAllowKongAfterCall = true}, Matcher));
    Calls.emplace_back(
        CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
        std::make_unique<SemiOpenKong>(View, SemiOpenKongOptions{.bAllowKongAfterCall = true}));
    return Rules;
}

Penalty CheckDiscard(const std::vector<FTile>& Tiles,
                     const std::vector<TileOrientation>& Orientations) {
    return Tiles.size() == 1 && Orientations.size() == 1 &&
                   Orientations[0] == TileOrientation::Normal
               ? PenaltyType::Allowed
               : PenaltyType::Disallowed;
}
} // namespace

ZungJungMahjong::ZungJungMahjong(const ZungJungMahjongOptions& Config, CommonMahjongMatch& Match,
                                 FGameInfo Info)
    : CommonMahjong(Match, std::move(Info)) {
    Rules = MakeRules(*this, Config);
}

ZungJungMahjongPlayer::ZungJungMahjongPlayer(const ZungJungMahjongOptions& Config,
                                             MahjongClientSystem& Client)
    : CommonMahjongPlayer(Client, Config.Common()) {
    Rules = MakeRules(*this, Config);
}

Penalty ZungJungMahjong::ValidateDiscards(int32, const std::vector<FTile>& Tiles,
                                          const std::vector<TileOrientation>& Orientations,
                                          bool) const {
    return CheckDiscard(Tiles, Orientations);
}

Penalty ZungJungMahjongPlayer::ValidateDiscards(int32, const std::vector<FTile>& Tiles,
                                                const std::vector<TileOrientation>& Orientations,
                                                bool) const {
    return CheckDiscard(Tiles, Orientations);
}

void ZungJungMahjong::OnWallGame() {
    PublishEvent({.Type = TranscriptEventType::WallGame});
    Parent.OnGameEnd({.Type = TranscriptEventType::GameEnd,
                      .Data = {static_cast<int32>(GameEndReason::WallGame)},
                      .ScoreChanges = std::vector<int32>(4)});
}

ZungJungMahjongMatch::ZungJungMahjongMatch(ZungJungMahjongOptions Rules,
                                           MahjongServerSystem& System)
    : CommonMahjongMatch(System, Rules.Common()), Config(std::move(Rules)) {}

void ZungJungMahjongMatch::CreateGame(FGameInfo Info) {
    Game = std::make_unique<ZungJungMahjong>(Config, *this, std::move(Info));
}
