#pragma once

#include <array>
#include "Core/Rules/SichuanMahjong.h"
#include "Core/WinMatcher/CombinationWinMatcher.h"
#include "Core/WinMatcher/Patterns/SichuanPatterns.h"

class SichuanWinMatcher final : public CombinationWinMatcher {
public:
    SichuanWinMatcher(MahjongGameView&, const SichuanMahjongOptions&);
    using WinMatcher::ScoreWin;
    bool IsWinningInForm(const FHand&) const override;
    std::optional<WinningCombination> ScoreWin(
        int32 Player, const FHand&, const std::optional<FTile>&, bool = false,
        const std::pair<FGameInfo, std::size_t>* Snapshot = nullptr) const override;
    void BeforeEvent(const FTranscriptEvent&, std::optional<int32>) override;
    bool IsRonAllowed(int32 Player) const override;
    bool IsTsumoAllowed(int32 Player) const override;
    bool IsTenPaiAtWallGame(int32 Player) const override;
    std::optional<WinningCombination> ScoreHand(int32 Player, const FHand&, int32 Excluded) const;
    // Situational bonuses are public even when the composition of the hand is hidden.
    WinningCombination ScoreWithWinBonuses(int32 Player, WinningCombination HandScore,
                                           const std::pair<FGameInfo, std::size_t>* Snapshot) const;
    bool IsFlowerPig(int32 Player) const;
    int32 Partner(int32 Player) const;
    void ScoreCall(FTranscriptEvent&, std::span<const int32> Winners = {}) const override;
    std::vector<int32> CalculateScoreChanges(const FTranscriptEvent&,
                                             const WinningCombination&) const override;
    std::vector<int32> GetChonboScoreChanges(int32) const override {
        return std::vector<int32>(4);
    }
    std::vector<int32> GetWallGameScoreChanges(std::vector<int32> TenPai) const override;

private:
    std::optional<WinningCombination> ScoreCombinations(
        int32 Player, const CombinationSearchResult& Result) const override;
    int32 BestWait(int32 Player) const;
    int32 Points(int32 Han) const;
    void Pay(std::vector<int32>& Delta, int32 From, int32 To, int32 Amount) const;
    MahjongGameView& View;
    SichuanMahjongOptions Config;
    std::vector<std::tuple<int32, std::unique_ptr<PatternMatcher>, std::vector<int32>>>
        HandPatterns;
    std::map<int32, std::unique_ptr<PatternMatcher>> WinPatterns;
    std::array<int32, 4> Missed;
};
