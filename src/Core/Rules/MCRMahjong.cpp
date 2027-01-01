#include <stdexcept>
#include "Core/Calls/ConcealedKong.h"
#include "Core/Calls/Flower.h"
#include "Core/Calls/Multiples.h"
#include "Core/Calls/Ron.h"
#include "Core/Calls/SemiOpenKong.h"
#include "Core/Calls/Tsumo.h"
#include "Core/Rules/MCRMahjong.h"
#include "Core/WinMatcher/MCRWinMatcher.h"

MCRMahjongOptions MCRMahjongOptions::China1998() {
    return {.Patterns = MCRPatternOptions::China1998()};
}
MCRMahjongOptions MCRMahjongOptions::MIL2025() {
    return {.Patterns = MCRPatternOptions::MIL2025(), .ChonboChanges = {-40, 0, 0, 0}};
}
MCRMahjongOptions MCRMahjongOptions::World() {
    return {};
}

CommonMahjongOptions MCRMahjongOptions::Common() const {
    if (Patterns.MixedKongPoints < 0 || Patterns.MixedKongPoints > 88 ||
        Patterns.TwoConcealedKongPoints < 1 || Patterns.TwoConcealedKongPoints > 88)
        throw std::invalid_argument("Invalid MCR kong points");
    if (Cycles < 1 || Cycles > 64 || MinimumPoints < 0 || MinimumPoints > 1000 || BasePayment < 0 ||
        BasePayment > 1000 || (!ChonboChanges.empty() && ChonboChanges.size() != 4) ||
        std::any_of(ChonboChanges.begin(), ChonboChanges.end(),
                    [](int32 v) { return v < -10000 || v > 10000; }))
        throw std::invalid_argument("Invalid MCR settings");
    CommonMahjongOptions C;
    C.AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z");
    for (auto T : C.AllTiles)
        C.WallTiles.insert(C.WallTiles.end(), 4, T);
    for (auto T : ParseTilesSpec("12345678f"))
        C.WallTiles.push_back(T);
    C.RetainTiles = 0;
    C.bOfferOpeningFlowers = true;
    C.NumDisqualifiedPlayersToEndGame = 4;
    C.AfterOtherChonbo = C.AfterOyaChonbo = CommonMahjongOptions::DealContinuation::AdvanceReset;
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
MahjongRules MakeRules(CommonMahjongCommon& View, const MCRMahjongOptions& Config) {
    MahjongRules Rules;
    Rules.Matcher = std::make_unique<MCRWinMatcher>(View, Config);
    auto& Matcher = *Rules.Matcher;
    auto& Calls = Rules.Calls;
    Calls.emplace_back(
        CallType::Ron, CallOrdering::AllowSimultaneous,
        std::make_unique<Ron>(View, Matcher,
                              RonOptions{.bOnlyValidWin = Config.ChonboChanges.empty()}));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering,
                       std::make_unique<Pung>(View, false));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(View, false), true);
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly,
                       std::make_unique<Chow>(View, false));
    Calls.emplace_back(
        CallType::Tsumo, CallOrdering::BeforeDiscard,
        std::make_unique<Tsumo>(View, Matcher,
                                TsumoOptions{.bOnlyValidWin = Config.ChonboChanges.empty()}));
    Calls.emplace_back(
        CallType::ConcealedKong, CallOrdering::BeforeDiscard,
        std::make_unique<ConcealedKong>(View, ConcealedKongOptions{.bTilesHidden = true}, Matcher));
    Calls.emplace_back(CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
                       std::make_unique<SemiOpenKong>(View, SemiOpenKongOptions{}));
    Calls.emplace_back(
        CallType::Flower, CallOrdering::BeforeDiscard,
        std::make_unique<Flower>(View, FlowerOptions{.bAllowFlowerAfterCall = false,
                                                     .NukiTiles = ParseTilesSpec("12345678f")}));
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

MCRMahjong::MCRMahjong(const MCRMahjongOptions& Config, CommonMahjongMatch& Match, FGameInfo Info)
    : CommonMahjong(Match, std::move(Info)) {
    Rules = MakeRules(*this, Config);
}

MCRMahjongPlayer::MCRMahjongPlayer(const MCRMahjongOptions& Config, MahjongClientSystem& Client)
    : CommonMahjongPlayer(Client, Config.Common()) {
    Rules = MakeRules(*this, Config);
}

Penalty MCRMahjong::ValidateDiscards(int32, const std::vector<FTile>& Tiles,
                                     const std::vector<TileOrientation>& Orientations, bool) const {
    return CheckDiscard(Tiles, Orientations);
}

Penalty MCRMahjongPlayer::ValidateDiscards(int32, const std::vector<FTile>& Tiles,
                                           const std::vector<TileOrientation>& Orientations,
                                           bool) const {
    return CheckDiscard(Tiles, Orientations);
}

void MCRMahjong::ProcessPendingWins() {
    const auto& Matcher = static_cast<const MCRWinMatcher&>(GetWinMatcher());
    if (!Matcher.RequiresDeclaration())
        return CommonMahjong::ProcessPendingWins();

    // MCR pays only the first valid winner. Keep later claims until the
    // current claimant either qualifies or incurs a penalty.
    if (PendingWins.front().WinSourceIndex < 0) {
        std::sort(PendingWins.begin(), PendingWins.end(), [this](const auto& A, const auto& B) {
            return WinPrecedes(A.Player, B.Player);
        });
        for (auto& Call : PendingWins)
            Call.WinSourceIndex = static_cast<int32>(Transcript.size()) - 1;
    }
    PublishEvent(PendingWins.front());
}

bool MCRMahjong::ProcessInput(int32 Player, FTranscriptEvent Event) {
    if (PendingWins.empty())
        return CommonMahjong::ProcessInput(Player, std::move(Event));

    const auto Call = PendingWins.front();
    if (Event.Type != TranscriptEventType::DeclarePatterns || Event.Player != Player ||
        Player != Call.Player || !Event.Tiles.empty() || Event.bIsLastPickedTile)
        return false;
    const auto& Matcher = static_cast<const MCRWinMatcher&>(GetWinMatcher());
    const auto Win = Matcher.ScoreDeclaration(Event.Data);
    if (!Win)
        return false;
    if (!Matcher.MeetsMinimum(*Win)) {
        if (!Matcher.AllowsChonbo())
            return false;
        PendingWins.erase(PendingWins.begin());
        PlayerChonbo(Player, ChonboReason::InvalidWin);
        if (CheckGameEnd())
            return true;
        if (!PendingWins.empty())
            ProcessPendingWins();
        else {
            PublishPreemptedCalls();
            ContinueTurn();
        }
        return true;
    }

    if (Options.ShouldDiscloseAfterResolution())
        for (std::size_t i = 1; i < PendingWins.size(); ++i)
            PreemptedCalls.push_back(PendingWins[i]);
    PendingWins.clear();
    PublishPreemptedCalls();
    PublishEvent({.Type = TranscriptEventType::Win, .Player = Player,
                  .Data = std::move(Event.Data),
                  .ScoreChanges = Matcher.CalculateScoreChanges(Call, *Win),
                  .WinSourceIndex = Call.WinSourceIndex});
    CheckGameEnd();
    return true;
}

void MCRMahjongPlayer::ProcessEvent(FTranscriptEvent Event) {
    const bool Declare = Event.Type == TranscriptEventType::Call &&
                         Event.Player == System.SelfPlayerIdx &&
                         IsWinDeclaration(static_cast<CallType>(Event.Data.front())) &&
                         static_cast<const MCRWinMatcher&>(GetWinMatcher()).RequiresDeclaration();
    CommonMahjongPlayer::ProcessEvent(std::move(Event));
    if (Declare)
        System.Frontend->ProcessCommand(MahjongFrontend::Command::ReadyForPatterns);
}

void MCRMahjong::OnWallGame() {
    PublishEvent({.Type = TranscriptEventType::WallGame});
    Parent.OnGameEnd({.Type = TranscriptEventType::GameEnd,
                      .Data = {static_cast<int32>(GameEndReason::WallGame)},
                      .ScoreChanges = std::vector<int32>(4)});
}

MCRMahjongMatch::MCRMahjongMatch(MCRMahjongOptions Rules, MahjongServerSystem& System)
    : CommonMahjongMatch(System, Rules.Common()), Config(std::move(Rules)) {}

void MCRMahjongMatch::OnGameEnd(FTranscriptEvent Event) {
    // All four copies are identical in MCR. Send one tile per concealed kong
    // in player and exposure order, without exposing the rest of the hand.
    for (const auto& Player : Game->GameInfo.PlayerStates)
        for (const auto& Exposure : Player.Hand.Exposures)
            if (Exposure.Type == ExposureType::ConcealedKong)
                Event.Tiles.push_back(Exposure.Tiles.front());
    CommonMahjongMatch::OnGameEnd(std::move(Event));
}

void MCRMahjongMatch::CreateGame(FGameInfo Info) {
    Game = std::make_unique<MCRMahjong>(Config, *this, std::move(Info));
}

void MCRMahjongMatch::RotatePlayerSeats(std::vector<int32>& Seats) const {
    const auto& Common = MatchTranscript.back().CommonData;
    CommonMahjongMatch::RotatePlayerSeats(Seats);
    if (Common.GameIndex != 4)
        return;
    // Original player -> seat in each round (Green Book, appendix 4).
    static constexpr int32 Position[][4] = {{0, 1, 2, 3}, {1, 0, 3, 2}, {3, 2, 0, 1}, {2, 3, 1, 0}};
    const int32 Round = (Common.SetIndex - 1) % 4;
    for (auto& Seat : Seats) {
        const auto& Old = Position[Round];
        Seat = Position[(Round + 1) % 4][std::find(Old, Old + 4, Seat) - Old];
    }
}
