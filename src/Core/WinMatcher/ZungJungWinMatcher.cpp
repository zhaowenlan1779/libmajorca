#include <algorithm>
#include "Core/WinMatcher/ZungJungWinMatcher.h"

namespace {
using C = CombinationType;
using Event = TranscriptEventType;
const CombinationPattern Standard{C::ChowPungKong, C::ChowPungKong, C::ChowPungKong,
                                  C::ChowPungKong, C::Pair};
const CombinationPattern Pairs(7, C::Pair);

bool AddedKong(const FTranscriptEvent& E) {
    return E.Type == Event::CallFirstPhase && !E.Data.empty() &&
           E.Data.front() == static_cast<int32>(CallType::SemiOpenKong);
}
} // namespace

ZungJungWinMatcher::ZungJungWinMatcher(MahjongGameView& Parent, const ZungJungMahjongOptions& Rules)
    : CombinationWinMatcher(Parent, {.LimitNumRealTilesInHand = 4},
                            {.Combinations = {Standard, Pairs}, .LimitNumAssignedTiles = 4}),
      View(Parent), Config(Rules) {}

bool ZungJungWinMatcher::IsRonAllowed(int32 Player) const {
    if (View.Transcript.empty())
        return false;
    const auto& E = View.Transcript.back();
    return E.Player != Player && (E.Type == Event::Discard || AddedKong(E));
}

bool ZungJungWinMatcher::IsTsumoAllowed(int32 Player) const {
    return !View.Transcript.empty() && View.Transcript.back().Type == Event::Pick &&
           View.Transcript.back().Player == Player;
}

std::optional<CombinationSearchResult> ZungJungWinMatcher::ValidateSpecial(
    const FHand& Hand, const std::optional<FTile>& LastTile) const {
    const auto Result = SearchFourteenCardinals(Hand, LastTile);
    if (Result == FourteenCardinalResults::None)
        return {};
    const auto Type = Result == FourteenCardinalResults::Pure ? C::Special_FourteenCardinalsPure
                                                              : C::Special_FourteenCardinalsRegular;
    return CombinationSearchResult{.Combinations = {{.Type = Type, .Tiles = Hand.PureHand}}};
}

std::optional<WinningCombination> ZungJungWinMatcher::ScoreCombinations(
    int32 Player, const CombinationSearchResult& Result) const {
    const auto Events = Transcript();
    const auto Seat = GameInfo().CommonData.PlayerSeats[Player];
    // The opening deal is four Picks with East's fourteen-tile Pick last.
    const bool OpeningDraw = !Events.empty() && Events.back().Type == Event::Pick &&
                             Events.back().Tiles.size() == 14 && Seat == 0;
    const auto* Prior = Events.size() >= 2 ? &Events[Events.size() - 2] : nullptr;
    const bool OpeningDiscard = Prior && Prior->Type == Event::Pick && Prior->Tiles.size() == 14 &&
                                Events.back().Type == Event::Discard && Seat != 0;
    const bool Replacement = Prior && Prior->Type == Event::Call && !Prior->Data.empty() &&
                             IsKongCall(static_cast<CallType>(Prior->Data.front())) && IsTsumo();
    const bool Rob = !Events.empty() && AddedKong(Events.back());
    auto Win =
        ZungJung::Score(Result, {.Seat = Seat,
                                 .Tsumo = IsTsumo(),
                                 .Opening = OpeningDraw || OpeningDiscard,
                                 .Last = !Events.empty() && !Rob && GetNumRemainingTiles() == 0,
                                 .KongDraw = Replacement,
                                 .RobbingKong = Rob});
    if (!Config.bAllowChickenHand && Win.BaseScore < 5)
        return {};
    return Win;
}

int32 ZungJungWinMatcher::ResponsiblePlayer(std::span<const FTranscriptEvent> History, int32 Winner,
                                            int32 Supplier, FTile Tile) const {
    if (!Config.bSameTurnImmunity)
        return Supplier;
    // Scan backwards to the winner's own discard inclusive. Every earlier
    // match replaces the later payer, including discards taken by a call.
    int32 Payer = Supplier;
    for (auto It = History.rbegin(); It != History.rend(); ++It) {
        if (It->Type != Event::Discard)
            continue;
        if (IsSameSuitRank(It->Tiles.front(), Tile))
            Payer = It->Player;
        if (It->Player == Winner)
            break;
    }
    return Payer == Winner ? -1 : Payer;
}

int32 ZungJungWinMatcher::ResponsiblePlayer(const FTranscriptEvent& Win) const {
    const auto Index = Win.CheckedWinSourceIndex(View.Transcript.size());
    const auto& Source = View.Transcript[Index];
    if (Source.Type == Event::Pick)
        return -1;
    return ResponsiblePlayer(std::span{View.Transcript}.first(Index), Win.Player, Source.Player,
                             Source.Tiles.back());
}

std::vector<int32> ZungJungWinMatcher::CalculateScoreChanges(const FTranscriptEvent& E,
                                                             const WinningCombination& Win) const {
    const auto Payer = ResponsiblePlayer(E);
    const int32 Share =
        Payer < 0 ? Win.BaseScore : std::min(Win.BaseScore, Config.PaymentThreshold);
    std::vector<int32> Delta(4, -Share);
    if (Payer >= 0)
        Delta[Payer] -= 3 * (Win.BaseScore - Share);
    Delta[E.Player] = 3 * Win.BaseScore;
    return Delta;
}
