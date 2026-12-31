#pragma once

#include "Core/Rules/MCRMahjong.h"
#include "Core/WinMatcher/CombinationWinMatcher.h"
#include "Core/WinMatcher/Patterns/Pattern.h"

class MCRWinMatcher final : public CombinationWinMatcher {
public:
    MCRWinMatcher(MahjongGameView&, const MCRMahjongOptions&);
    using CombinationWinMatcher::IsWinningInForm;
    using WinMatcher::ScoreWin;
    std::optional<WinningCombination> ScoreWin(
        int32, const FHand&, const std::optional<FTile>&, bool = false,
        const std::pair<FGameInfo, std::size_t>* = nullptr) const override;
    bool IsRonAllowed(int32) const override;
    bool IsTsumoAllowed(int32) const override;
    std::vector<int32> CalculateScoreChanges(const FTranscriptEvent&,
                                             const WinningCombination&) const override;
    std::vector<int32> GetChonboScoreChanges(int32) const override;

private:
    std::vector<CombinationSearchResult> SearchSpecial(const FHand&,
                                                       const std::optional<FTile>&) const override;
    std::optional<WinningCombination> ScoreCombinations(
        int32, const CombinationSearchResult&) const override;
    MahjongGameView& View;
    MCRMahjongOptions Config;
    std::vector<std::tuple<int32, std::unique_ptr<PatternMatcher>, std::vector<int32>>> Patterns;
};
