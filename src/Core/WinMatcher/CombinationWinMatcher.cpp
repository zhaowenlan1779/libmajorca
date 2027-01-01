// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <functional>
#include "Core/WinMatcher/CombinationWinMatcher.h"
#include "Core/WinMatcher/Patterns/Pattern.h"

CombinationWinMatcher::CombinationWinMatcher(MahjongGameView& InParent,
                                             const WinMatcherOptions& Options,
                                             const CombinationWinOptions& InCombOptions)
    : WinMatcher(InParent, Options), CombOptions(InCombOptions) {}
CombinationWinMatcher::~CombinationWinMatcher() = default;

bool CombinationWinMatcher::IsWinningInForm(const FHand& SortedHand) const {
    if (!SearchSpecial(SortedHand, {}).empty()) {
        return true;
    }

    const auto& mAllTiles = AllTiles();
    for (const auto& Combinations : CombOptions.Combinations) {
        const auto Combs = SearchCombinations(SortedHand, Combinations, mAllTiles, {}, true,
                                              CombOptions.DisallowIdenticalPairs,
                                              CombOptions.LimitNumAssignedTiles);
        if (!Combs.empty()) {
            return true;
        }
    }
    return false;
}

std::optional<WinningCombination> CombinationWinMatcher::ScoreWin(
    int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile, bool ExitEarly,
    const std::pair<FGameInfo, std::size_t>* InWinSnapshot) const {

    WinSnapshot = InWinSnapshot;
    SCOPE_EXIT({ WinSnapshot = nullptr; });
    return FindBestCombination(Player, SortedHand, LastTile, ExitEarly);
}

std::optional<WinningCombination> CombinationWinMatcher::FindBestCombination(
    int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile,
    bool ExitEarly, const Scorer& Score) const {
    const auto& mAllTiles = AllTiles();

    std::optional<WinningCombination> BestWin{};
    // Try score as special
    for (const auto& Result : SearchSpecial(SortedHand, LastTile)) {
        if (auto Win = Score ? Score(Result) : ScoreCombinations(Player, Result)) {
            if (!BestWin.has_value() || BestWin < Win) {
                BestWin = std::move(Win);
                if (ExitEarly) {
                    return BestWin;
                }
            }
        }
    }
    for (const auto& Combinations : CombOptions.Combinations) {
        const auto Combs = SearchCombinations(SortedHand, Combinations, mAllTiles, LastTile, false,
                                              CombOptions.DisallowIdenticalPairs,
                                              CombOptions.LimitNumAssignedTiles);
        for (const auto& Result : Combs) {
            if (auto Win = Score ? Score(Result) : ScoreCombinations(Player, Result)) {
                if (!BestWin.has_value() || BestWin < Win) {
                    BestWin = std::move(Win);
                    if (ExitEarly) {
                        return BestWin;
                    }
                }
            }
        }
    }
    return BestWin;
}

static constexpr bool IsPatternCompatible(CombinationType Expected, CombinationType Actual) {
    if (Expected == CombinationType::PungKong) {
        return Actual == CombinationType::Pung || Actual == CombinationType::Kong;
    }
    return Actual == Expected;
}

std::vector<std::vector<int32>> CombinationWinMatcher::RunPatternMatcher(
    int32 Player, const PatternMatcher& Pattern, const CombinationSearchResult& Combinations,
    bool bExitEarly) const {

    const auto ExpectedCombination = Pattern.GetTargetCombinations();
    if (ExpectedCombination.empty()) {
        if (Pattern.FindPattern(Player, Combinations.Combinations,
                                Combinations.LastTileIndexInCombination)) {
            return {{}};
        } else {
            return {};
        }
    }

    std::vector<std::vector<int32>> Out;
    const std::function<void(std::size_t, std::size_t, uint32)> Search =
        [Player, &Pattern, &Combinations, bExitEarly, &ExpectedCombination, &Out,
         &Search](std::size_t ExpectedIdx, std::size_t ActualIdx, uint32 Mask) {
            if (bExitEarly && !Out.empty()) {
                return;
            }
            if (ExpectedIdx >= ExpectedCombination.size()) {
                std::vector<Combination> MatchedCombinations;
                std::vector<int32> Indices;
                for (std::size_t i = 0; i < Combinations.Combinations.size(); ++i) {
                    if (Mask & (1 << i)) {
                        MatchedCombinations.emplace_back(Combinations.Combinations[i]);
                        Indices.emplace_back(i);
                    }
                }

                if (Pattern.FindPattern(Player, MatchedCombinations,
                                        Combinations.LastTileIndexInCombination)) {
                    Out.emplace_back(std::move(Indices));
                }
                return;
            }
            while (ActualIdx < Combinations.Combinations.size() &&
                   !IsPatternCompatible(ExpectedCombination[ExpectedIdx],
                                        Combinations.Combinations[ActualIdx].Type)) {
                ++ActualIdx;
            }
            if (ActualIdx >= Combinations.Combinations.size()) {
                return;
            }
            Search(ExpectedIdx + 1, ActualIdx + 1, Mask | (1 << ActualIdx));
            Search(ExpectedIdx, ActualIdx + 1, Mask);
        };
    Search(0, 0, 0);
    return Out;
}
