#include <stdexcept>
#include "Core/Charleston/SingleRoundCharleston.h"
#include "Core/Calls/ConcealedKong.h"
#include "Core/Calls/Multiples.h"
#include "Core/Calls/Ron.h"
#include "Core/Calls/SemiOpenKong.h"
#include "Core/Calls/Tsumo.h"
#include "Core/Rules/SichuanMahjong.h"
#include "Core/WinMatcher/SichuanWinMatcher.h"

SichuanMahjongOptions SichuanMahjongOptions::CompetitiveDoubles() {
    SichuanMahjongOptions R;
    R.bTeams = true;
    R.bDeferWinScoreDisclosure = true;
    R.bRevealAllHandsAtGameEnd = true;
    R.SeatChange = CommonMahjongOptions::GameSeatChange::Rotation;
    R.bExchangeThree = R.bDeclareSuit = false;
    R.HuriTen = RecentRound::Disabled;
    R.OutsideHand = R.AllPungs258 = R.HeavenlyWin = R.EarthlyWin = 0;
    R.KongDealIn = DealIn::Refund;
    R.bWholeKongChain = false;
    R.bExemptUnavoidable = true;
    return R;
}

int32 SichuanMahjongOptions::Partner(const FGameCommonData& Common, int32 Player) const {
    if (!bTeams)
        return -1;
    const auto& Seats = Common.PlayerSeats;
    const auto Opposite = (Seats[Player] + 2) % 4;
    return static_cast<int32>(std::find(Seats.begin(), Seats.end(), Opposite) - Seats.begin());
}

CommonMahjongOptions SichuanMahjongOptions::Common() const {
    if (Deals < 1 || MaxHan < 0 || MaxHan > 24 || MinimumHan.value_or(0) < 0)
        throw std::invalid_argument("Invalid Sichuan match length or han limit");
    for (int32 Value : {OpenKong, ConcealedKong, AddedKong, DelayedAddedKong, OutsideHand,
                        AllPungs258, HeavenlyWin, EarthlyWin, ConcealedHand, AllSimples})
        if (Value < 0 || Value > 10000)
            throw std::invalid_argument("Invalid Sichuan score");
    CommonMahjongOptions C;
    C.AllTiles = ParseTilesSpec("123456789m123456789s123456789p");
    for (auto T : C.AllTiles)
        C.WallTiles.insert(C.WallTiles.end(), 4, T);
    C.StartScore.assign(4, 0);
    C.ReturnScore = 0;
    C.ScoreResolution = 1;
    C.NumSkippedPlayersToEndGame = 3;
    C.TripleRon = CommonMahjongOptions::MultiRonOption::AllowAll;
    C.bRevealNoTenAtWallGame = true;
    C.bDeferWinScoreDisclosure = bDeferWinScoreDisclosure;
    C.bRevealAllHandsAtGameEnd = bRevealAllHandsAtGameEnd;
    C.bDisclosePreemptableCallsImmediately = bDisclosePreemptableCallsImmediately;
    C.bDisclosePreemptedCallsAfterResolution = bDisclosePreemptedCallsAfterResolution;
    C.bDiscloseProposedTiles = bDiscloseProposedTiles;
    C.Seed = Seed;
    C.RetainTiles = 0;
    C.NumGamesPerSet = Deals;
    C.RegularNumSets = C.MaxNumSets = 1;
    C.SeatChange = SeatChange;
    C.Ties = CommonMahjongOptions::TiePolicy::SplitTies;
    return C;
}

namespace {
MahjongRules MakeRules(CommonMahjongCommon& View, const SichuanMahjongOptions& Config) {
    MahjongRules Rules;
    Rules.Opening = std::make_unique<SingleRoundCharleston>(
        CharlestonRoundOptions{.ExchangeCount = Config.bExchangeThree ? 3 : 0, .bSameSuit = true},
        Config.bDeclareSuit);
    View.MaxBackDraws = 0;
    Rules.Matcher = std::make_unique<SichuanWinMatcher>(View, Config);
    auto& Calls = Rules.Calls;
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(View, *Rules.Matcher, RonOptions{}));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering,
                       std::make_unique<Pung>(View, true));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(View, false), true);
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(View, *Rules.Matcher, TsumoOptions{}));
    Calls.emplace_back(
        CallType::ConcealedKong, CallOrdering::BeforeDiscard,
        std::make_unique<ConcealedKong>(View, ConcealedKongOptions{}, *Rules.Matcher));
    Calls.emplace_back(CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
                       std::make_unique<SemiOpenKong>(View, SemiOpenKongOptions{}));
    return Rules;
}

Penalty CheckDiscard(const FPlayerInfo& State, bool RequireExcludedSuitFirst,
                     const std::vector<FTile>& Tiles,
                     const std::vector<TileOrientation>& Orientations) {
    if (Tiles.size() != 1 || Orientations.size() != 1 || Orientations[0] != TileOrientation::Normal)
        return PenaltyType::Disallowed;
    const auto Missing = [&](auto T) { return static_cast<int32>(T.Suit) == State.ExcludeSuit; };
    const auto& Hand = State.Hand.PureHand;
    if (RequireExcludedSuitFirst && !Missing(Tiles[0]) && std::any_of(Hand.begin(), Hand.end(), Missing))
        return PenaltyType::Disallowed;
    return PenaltyType::Allowed;
}
} // namespace

SichuanMahjong::SichuanMahjong(const SichuanMahjongOptions& Config, CommonMahjongMatch& Match,
                               FGameInfo Info)
    : CommonMahjong(Match, std::move(Info), Config.Common()), Config(Config) {
    Rules = MakeRules(*this, Config);
}

bool SichuanMahjong::CheckGameEnd() {
    // Called after the entire batch of simultaneous wins has been settled.
    if (Config.bTeams) {
        const auto& Players = GameInfo.PlayerStates;
        for (int32 P = 0; P < 4; ++P) {
            if (Players[P].bSkipped && Players[Config.Partner(GameInfo.CommonData, P)].bSkipped) {
                Parent.OnGameEnd({.Type = TranscriptEventType::GameEnd,
                                  .Data = {static_cast<int32>(GameEndReason::Normal)}});
                return true;
            }
        }
    }
    return CommonMahjong::CheckGameEnd();
}

SichuanMahjongPlayer::SichuanMahjongPlayer(const SichuanMahjongOptions& Config,
                                           MahjongClientSystem& Client)
    : CommonMahjongPlayer(Client, Config.Common()),
      bRequireExcludedSuitFirst(Config.bRequireExcludedSuitFirst) {
    Rules = MakeRules(*this, Config);
}

Penalty SichuanMahjong::ValidateDiscards(int32 P, const std::vector<FTile>& Tiles,
                                         const std::vector<TileOrientation>& Orientations,
                                         bool) const {
    return CheckDiscard(GameInfo.PlayerStates[P], Config.bRequireExcludedSuitFirst, Tiles, Orientations);
}

Penalty SichuanMahjongPlayer::ValidateDiscards(int32 P, const std::vector<FTile>& Tiles,
                                               const std::vector<TileOrientation>& Orientations,
                                               bool) const {
    return CheckDiscard(GameInfo.PlayerStates[P], bRequireExcludedSuitFirst, Tiles, Orientations);
}

SichuanMahjongMatch::SichuanMahjongMatch(SichuanMahjongOptions Rules, MahjongServerSystem& System)
    : CommonMahjongMatch(System, Rules.Common()), Config(std::move(Rules)) {}

void SichuanMahjongMatch::CreateGame(FGameInfo Info) {
    Game = std::make_unique<SichuanMahjong>(Config, *this, std::move(Info));
}

CommonMahjongMatch::OyaDecision SichuanMahjongMatch::CheckOyaRepeat(const FTranscriptEvent&) const {
    return {Deal::AdvanceReset};
}

CommonMahjongMatch::MatchEnd SichuanMahjongMatch::ShouldMatchEnd() const {
    return Game->GameInfo.CommonData.TotalGameIndex >= Config.Deals ? MatchEnd::Always
                                                                    : MatchEnd::Never;
}
