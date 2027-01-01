#pragma once

#include "Core/Rules/MCRMahjong.h"
#include "Core/WinMatcher/CombinationWinMatcher.h"
#include "Core/WinMatcher/Patterns/Pattern.h"

class MCRWinMatcher : public CombinationWinMatcher {
public:
    MCRWinMatcher(MahjongGameView&, const MCRMahjongOptions&);
    using CombinationWinMatcher::IsWinningInForm;
    using WinMatcher::ScoreWin;
    std::optional<WinningCombination> ScoreWin(
        int32, const FHand&, const std::optional<FTile>&, bool = false,
        const std::pair<FGameInfo, std::size_t>* = nullptr) const override;
    bool RequiresDeclaration() const { return Config.bDeclarePatterns; }
    std::vector<FPattern> PatternMenu() const;
    int MaxDeclarations(int32 PatternId) const;
    // No value means the names are incompatible. A valid list can still fall below minimum.
    virtual std::optional<WinningCombination> ScoreDeclaration(std::span<const int32> Names) const;
    // Positions in the submitted list, so a rejected duplicate is distinguishable.
    std::vector<int32> RejectedDeclarations(std::span<const int32> Names) const;
    virtual std::vector<int32> BestDeclaration() const;
    bool MeetsMinimum(const WinningCombination&) const;
    bool AllowsChonbo() const { return Config.MinimumPoints > 0 && !Config.ChonboChanges.empty(); }
    virtual int VisibleCopies(const FTile&) const;
    bool IsRonAllowed(int32) const override;
    bool IsTsumoAllowed(int32) const override;
    std::vector<int32> CalculateScoreChanges(const FTranscriptEvent&,
                                             const WinningCombination&) const override;
    std::vector<int32> GetChonboScoreChanges(int32) const override;

protected:
    static int VisibleCopies(const FGameInfo&, const FTile&);
    static int VisibleSets(const FHand&, const FTile&);
    std::vector<CombinationSearchResult> SearchSpecial(const FHand&,
                                                       const std::optional<FTile>&) const override;
    std::optional<WinningCombination> ScoreCombinations(
        int32, const CombinationSearchResult&) const override;
    std::optional<WinningCombination> MatchForm(
        int32, const CombinationSearchResult&, const std::map<int32, int>* Requested) const;
    std::optional<WinningCombination> MatchDeclaration(
        int32, const FHand&, std::optional<FTile>, std::span<const int32>) const;
    std::vector<int32> DeclarationNames(const WinningCombination& Win) const;
    MahjongGameView& View;
    MCRMahjongOptions Config;
    std::vector<std::tuple<int32, std::unique_ptr<PatternMatcher>, std::vector<int32>>> Patterns;
};
