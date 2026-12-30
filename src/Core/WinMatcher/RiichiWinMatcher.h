// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <map>
#include "Core/WinMatcher/CombinationWinMatcher.h"

struct RiichiPatternOptions;

struct RiichiWinOptions {
    // Set LimitNumRealTilesInHand to -1 to count only the pure hand.
    WinMatcherOptions WaitOptions{.LimitNumRealTilesInHand = 4};

    // ====== Riichi

    // Always true when partial huri-ten is on.
    bool bAllowHuriTenRiichi = true;

    // ====== Kong after Riichi

    // The only way to reduce the number of hans in hand without changing the combinations
    // Prohibited by one league
    bool bAllowChuRenKong = true;

    // ====== Winning conditions

    int32 MinRequiredHan = 1;

    bool bAllowStealSemiOpenKong = true;
    bool bAllowStealConcealedKongFourteenCardinals = false;
    bool bAllowStealConcealedKong = false;
    bool bAllowStealFlower = false;
    bool bAllowRonOnWild = false;

    // Only on the fourth kong's replacement draw. A completed pair scores normally.
    bool bAllowFourKongsTsumoWithoutPair = false;

    // === Ato-tsuke related

    // Ato-tsuke prohibition
    bool bRequireMinHanForAllWaits = false;
    bool bRequireCommonYakuForAllWaits = false;
    bool bDisallowSituationalYakusOnly = false;

    // Chuu-tsuke prohibition (pure saki-tsuke)

    // This is extremely complicated, but I tried to make it understandable
    //
    // A yaku may be marked AtoTsuke depending on the following conditions.
    // A yaku that is marked AtoTsuke does not count towards the minimum han requirement.
    // As such, if minimum han is required for all waits, the whole hand is unwinnable if
    // any wait has only AtoTsuke hans.
    // However, yakus marked AtoTsuke are still scored if the hand is winnable, unless the latter
    // options say otherwise

    bool bRequireNonAtoTsukeMinHan = false;

    // Yaku-Hai AtoTsuke does not count as winning yaku
    bool bYakuHaiAtoTsukeUnlessInFirstExposure = false;

    // In addition to Yaku-Hai, Yakus that are not related to the first exposure are AtoTsuke
    bool bExposedYakusAreAtoTsukeUnlessInFirstExposure = false;
    // Yakus that are completely in hand are AtoTsuke if the whole hand is exposed
    bool bYakuCompleteInPureHandIsAtoTsukeIfExposed = false;
    // Combination with the last tile is considered an exposure
    bool bLastTileIsExposureForAtoTsuke = false;

    // If there are two exposures for the same yaku, count it as Ato-Tsuke
    bool bLimitOneExposurePerYaku = false;

    bool bIgnoreAtoTsukeYakuInScoring = false;
    bool bIgnoreNonCommonYakuInScoring = false;

    // === Huri-ten related

    // Huriten only applies to the specific tiles that triggered huriten
    bool bPartialHuriTen = false;
    bool bPartialHuriTenForPureFourteenCardinals = false;

    bool bFlowerCountsAsDiscardForHuriTen = false;
    bool bSemiOpenKongCountsAsDiscardForHuriTen = false;

    // Any wild tile will never trigger huri-ten
    bool bIgnoreWildSelfDiscardForHuriTen = true;

    bool bHuriTenByDiscard = true;
    bool bHuriTenByRecentRound = true;
    bool bHuriTenByRiichi = true;

    bool bTsumoHuriTenByDiscard = false;
    bool bTsumoHuriTenByRecentRound = false;
    bool bTsumoHuriTenByRiichi = false;

    // ====== Scoring

    // Bazoro
    int32 DefaultHan = 2;

    int32 YakumanBaseScore = 8000;

    std::vector<std::pair<int32, int32>> ScoreLimitHans{
        {0, 2000}, {6, 3000}, {8, 4000}, {11, 6000}, {13, 8000},
    };
    int32 RoundUpManKan = 1920;

    int32 ScoreResolution = 100;

    bool bAllowYakumanCombination = true;
    bool bAllowDoubleYakuman = true;
    bool bStandaloneHumanWin = false;
    bool bBestTileOnOpeningWin = false;
    bool bCountDoubleWindPairs = true;
    bool bPinHuTsumoFix20 = true;

    bool bUraDoraForRiichi = true;
    bool bUraDoraForNonRiichi = false;
    bool HasUraDora(bool Riichi) const {
        return Riichi ? bUraDoraForRiichi : bUraDoraForNonRiichi;
    }

    int32 TotalNumAkas = 3;
    int32 AllAkaBonus = 0;
    int32 FuPerFlower = 0;
    int32 HalfHanPerFlower = 2;
    bool bAllowWildDora = true;
    bool bAllowWildUraDora = true;

    // Some places round them both up to 1000, so a Tsumo is worth slightly more with repeat
    int32 RepeatFeeTsumo = 100;
    int32 RepeatFeeRon = 300;

    bool bNoScoreForSkippedPlayers = true;
    bool bNoResponsibilityForSkippedPlayers = false;

    // Whether or not, on Tsumo with 2 or 1 player remaining, the winner should
    // get full score (the remainder of the payment being divided evenly)

    enum class TsumoOptions {
        DiscardRemainder,
        FlatBonus,
        DivideEqually,
        DivideProportionally,
        DivideRemainderEqually,
        RemainderPaidByOya,
        ChangeRonValue
    };
    TsumoOptions TsumoCalculation = TsumoOptions::DiscardRemainder;

    // Only used when TsumoCalculation uses FlatBonus
    int32 FlatBonus = 1000;

    // Should contain pattern IDs. Supports major dragons and winds, four kongs, all symbols,
    // all cardinals strong and all greens.
    std::vector<int32> YakumanResponsibility{};

    bool bFourKongResponsibilitySemiOpenKong = false;

    bool bResponsibilityForFullValue = false;

    // This is very complicated because the "Japan Professional Mahjong League" for some reason
    // uses exactly opposite rules depending on whether there is a combination of yakumans
    // See https://www.ma-jan.or.jp/guide/game_rule.html
    bool bResponsibilityPaysRepeatFeeForRon = false;
    bool bResponsibilityPaysRepeatFeeForTsumo = false;
    bool bResponsibilityPaysRepeatFeeForRonOnCombineYakuman = false;
    bool bResponsibilityPaysRepeatFeeForTsumoOnCombineYakuman = false;

    // This is a heuristic rule that "just makes sense", so I made it as an option
    bool bResponsibilityForcePayRepeatFeeWhenFullyCovered = true;

    bool bOpenKongTsumoTakenAsRon = false;

    // Chonbo
    int32 ChonboBaseScore = 2000;
    bool bChonboScoreForSkippedPlayers = true;

    // Wall Game
    struct NagashiOptions {
        bool Enabled = false;
        int32 BaseScore = 2000;
        bool ReplaceWallPayment = true;
        bool CountsAsWin = false;
        bool AwardDeposits = false;
        bool AwardRepeatFees = false;
    } Nagashi;

    bool bHuriTenCountsAsTenPai = true;
    bool bInsufficientCountsAsTenPai = true;
    bool bNoRemainingTileCountsAsTenPai = true;

    std::vector<std::vector<int32>> WallGameScoreChanges{
        {0, 0, 0, 0},
        {3000, -1000, -1000, -1000},
        {1500, 1500, -1500, -1500},
        {1000, 1000, 1000, -3000},
        {0, 0, 0, 0},
    };
};

class RiichiWinMatcher final : public CombinationWinMatcher {
public:
    explicit RiichiWinMatcher(MahjongGameView& InParent,
                              const RiichiPatternOptions& RiichiPatternOptions,
                              const RiichiWinOptions& RiichiOptions);
    virtual ~RiichiWinMatcher() override;
    std::vector<FTile> GetWaitingTilesInForm(const FHand& Hand) const override;

private:
    virtual bool DoesConcealedKongChangeForm(int32 Player, const FHand& Hand,
                                             const std::vector<FTile>& KongTiles,
                                             const FTile& TargetTile) const override;

    // Huri-ten related
    bool IsHuriTenByDiscard(int32 Player, const std::vector<FTile>& WaitingTiles,
                            std::span<const FTile> Discards = {}) const;
    bool HasRonOpportunitySince(int32 Player, const std::vector<FTile>& WaitingTiles,
                                int32 Idx) const;
    bool IsHuriTenByRecentRound(int32 Player, const std::vector<FTile>& WaitingTiles) const;
    bool IsHuriTenByRiichi(int32 Player, const std::vector<FTile>& WaitingTiles) const;

    bool IsRonAllowed(int32 Player, int32 Idx) const;
    virtual bool IsRonAllowed(int32 Player) const override;
    bool IsTsumoAllowed(int32 Player) const override;
    bool HasPureFourteenCardinalsWait(const FHand& SortedHand,
                                      const std::vector<FTile>& WaitingTiles) const;
    bool IsHuriTen(int32 Player, bool bIsTsumo, const FTile& LastTile) const;
    virtual bool IsRonAutomaticChonbo(int32 Player) const override;
    virtual bool IsTsumoAutomaticChonbo(int32 Player) const override;

    virtual bool CheckHuriTenForRiichi(int32 Player, const FHand& SortedHand,
                                       const std::vector<FTile>& WaitingTiles) const override;

    bool CanDeclareRiichi(int32 Player, const FHand& SortedHand,
                          const std::vector<FTile>& WaitingTiles,
                          std::span<const FTile> Discards) const override;

    bool IsTileExhausted(const FTile& Tile, int32 Player) const;
    virtual bool IsTenPaiAtWallGame(int32 Player) const override;

    // Winning condition related
    bool IsFourKongsTsumoWithoutPair(int32 Player, const FHand& SortedHand) const;
    std::optional<FPattern> FindPattern(int32 Player, const FHand& SortedHand,
                                        const CombinationSearchResult& Combinations,
                                        const PatternMatcher& Pattern,
                                        bool IgnoreAtoTsuke = false) const;
    std::vector<FPattern> FindPatterns(int32 Player, const FHand& SortedHand,
                                       const CombinationSearchResult& Combinations,
                                       bool IgnoreAtoTsuke = false) const;
    std::optional<WinningCombination> ScoreWinCommonPatternsOnly(int32 Player,
                                                                 const FHand& SortedHand,
                                                                 const FTile& LastTile,
                                                                 bool IgnoreAtoTsuke = false) const;
    bool IsAtoTsuke(int32 Player, const FHand& SortedHand,
                    const CombinationSearchResult& Combinations, const FPattern& Pattern,
                    const std::vector<int32>& Match) const;
    bool CheckMinimumHan(const std::vector<FPattern>& Patterns) const;
    bool CheckMinimumHan(int32 Player, const FHand& SortedHand,
                         const std::optional<FTile>& LastTile) const;
    virtual std::optional<CombinationSearchResult> ValidateSpecial(
        const FHand& SortedHand, const std::optional<FTile>& LastTile) const override;

    // Scoring related
    int32 GetBaseValue(int32 Player, const Combination& Combination) const;
    int32 ComputeBase(int32 Player, const CombinationSearchResult& Combinations,
                      int32 Flowers) const;
    WinningCombination ScorePatterns(int32 Player, const CombinationSearchResult& Combinations,
                                     std::vector<FPattern> Patterns) const;
    WinningCombination ScorePatternSet(int32 Player, const CombinationSearchResult& Combinations,
                                       std::vector<FPattern> Patterns, bool IncludeBonuses) const;

    std::vector<FTile> GetDoras(const std::vector<FTile>& DoraIndicators, bool bAllowWild,
                                const CombinationSearchResult& Combinations) const;

    virtual std::optional<WinningCombination> ScoreWin(
        int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile, bool ExitEarly,
        const std::pair<FGameInfo, std::size_t>* WinSnapshot) const override;

    // Point value related
    std::optional<WinningCombination> ScoreWithLastTile(int32 Player, const FHand& SortedHand,
            const std::optional<FTile>& LastTile, bool ExitEarly) const;

    std::map<int32, int32> ComputeResponsibility(int32 Player,
                                                const WinningCombination& Win) const;
    virtual std::vector<int32> CalculateScoreChanges(const FTranscriptEvent& Event,
                                                     const WinningCombination& Win) const override;
    virtual std::vector<int32> GetChonboScoreChanges(int32 Player) const override;
    virtual std::vector<int32> GetWallGameScoreChanges(
        std::vector<int32> TenPaiDeclarations) const override;
    WallGameSettlement SettleWallGame(const std::vector<int32>& TenPai,
                                      std::span<const int32> Priority,
                                      bool FirstRepeatFeeOnly) const override;
    std::vector<int32> Payment(int32 Player, int32 Thrower, const WinningCombination& Win,
                               int32 RepeatCount, int32 Deposits) const;

    std::vector<std::tuple<int32, std::unique_ptr<PatternMatcher>, std::vector<int32>>> Patterns;

    RiichiWinOptions RiichiOptions;
};
