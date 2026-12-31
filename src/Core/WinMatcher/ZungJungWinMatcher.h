#pragma once

#include "Core/Rules/ZungJungMahjong.h"
#include "Core/WinMatcher/CombinationWinMatcher.h"
#include "Core/WinMatcher/Patterns/ZungJungPatterns.h"

class ZungJungWinMatcher final : public CombinationWinMatcher {
public:
    ZungJungWinMatcher(MahjongGameView&, const ZungJungMahjongOptions&);
    using CombinationWinMatcher::IsWinningInForm;
    using WinMatcher::ScoreWin;
    bool IsRonAllowed(int32 Player) const override;
    bool IsTsumoAllowed(int32 Player) const override;
    std::vector<int32> CalculateScoreChanges(const FTranscriptEvent&,
                                             const WinningCombination&) const override;
    std::vector<int32> GetChonboScoreChanges(int32) const override {
        return std::vector<int32>(4);
    }

    int32 PaymentThreshold() const {
        return Config.PaymentThreshold;
    }

    // Also used for projected discards. History ends just before the source.
    int32 ResponsiblePlayer(std::span<const FTranscriptEvent> History, int32 Winner, int32 Supplier,
                            FTile Tile) const;
    int32 ResponsiblePlayer(const FTranscriptEvent& Win) const;

private:
    std::optional<CombinationSearchResult> ValidateSpecial(
        const FHand&, const std::optional<FTile>& LastTile) const override;
    std::optional<WinningCombination> ScoreCombinations(
        int32 Player, const CombinationSearchResult&) const override;
    MahjongGameView& View;
    ZungJungMahjongOptions Config;
};
