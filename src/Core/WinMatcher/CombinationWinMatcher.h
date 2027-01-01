// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <functional>
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"


struct CombinationWinOptions {
    std::vector<CombinationPattern> Combinations;
    bool DisallowIdenticalPairs = false;
    int32 LimitNumAssignedTiles = -1;
};

class PatternMatcher;

class CombinationWinMatcher : public WinMatcher {
public:
    explicit CombinationWinMatcher(MahjongGameView& InParent, const WinMatcherOptions& Options,
                                   const CombinationWinOptions& CombOptions);
    virtual ~CombinationWinMatcher() override;

protected:
    virtual bool IsWinningInForm(const FHand& SortedHand) const override;
    virtual std::optional<WinningCombination> ScoreWin(
        int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile, bool ExitEarly,
        const std::pair<FGameInfo, std::size_t>* WinSnapshot) const override;

    virtual std::optional<CombinationSearchResult> ValidateSpecial(
        const FHand& SortedHand, const std::optional<FTile>& LastTile) const {
        return {};
    }
    virtual std::vector<CombinationSearchResult> SearchSpecial(
        const FHand& Hand, const std::optional<FTile>& Tile) const {
        if (auto Result = ValidateSpecial(Hand, Tile))
            return {std::move(*Result)};
        return {};
    }
    using Scorer = std::function<std::optional<WinningCombination>(const CombinationSearchResult&)>;
    std::optional<WinningCombination> FindBestCombination(
        int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile,
        bool ExitEarly, const Scorer& Score = {}) const;
    virtual std::optional<WinningCombination> ScoreCombinations(
        int32 Player, const CombinationSearchResult& Combinations) const {
        return {};
    }
    virtual std::vector<std::vector<int32>> RunPatternMatcher(
        int32 Player, const PatternMatcher& Pattern, const CombinationSearchResult& Combinations,
        bool bExitEarly = true) const;
    CombinationWinOptions CombOptions;
};
