// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <optional>
#include <span>
#include "Core/MahjongRule.h"
#include "Core/SearchCombination.h"

struct WinMatcherOptions {
    // Physical copies by suit and rank before adding a wait. -1 disables either limit.
    int32 LimitNumRealTilesInPureHand = 4;
    int32 LimitNumRealTilesInHand = -1; // Pure hand plus the player's own exposures.

    // Exclude the hypothetical tile from the combination search's assigned-copy
    // limit (which includes wilds). Both physical limits still apply.
    bool bWaitingInFormUsesVirtualTiles = true;

    constexpr bool AllowsAnotherRealTile(int32 Pure, int32 InExposures) const {
        return (LimitNumRealTilesInPureHand <= 0 || Pure < LimitNumRealTilesInPureHand) &&
               (LimitNumRealTilesInHand <= 0 || Pure + InExposures < LimitNumRealTilesInHand);
    }
};

struct Combination;

struct WinningCombination {
    // Winning combinations are sorted in order of BaseScore, Han, Fu
    // (i.e. In case of same base score, higher han is preferred, then higher fu is preferred)
    int32 BaseScore = 0;
    int32 Han = 0;
    int32 Fu = 0;
    std::vector<FPattern> Patterns;

    std::strong_ordering operator<=>(const WinningCombination& Other) const;
};

struct MahjongGameView;

struct WallGameSettlement {
    std::vector<int32> ScoreChanges;
    std::vector<int32> Awardees;
    bool CountsAsWin = false;
};

class WinMatcher {
public:
    explicit WinMatcher(MahjongGameView& InParent, const WinMatcherOptions& Options);
    virtual ~WinMatcher();

    virtual bool IsWinningInForm(const FHand& SortedHand) const = 0;

    virtual std::optional<WinningCombination> ScoreWin(
        int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile,
        bool ExitEarly = false,
        const std::pair<FGameInfo, std::size_t>* WinSnapshot = nullptr) const = 0;

    virtual std::optional<WinningCombination> ScoreWin(
        int32 Player, const std::pair<FGameInfo, std::size_t>* WinSnapshot = nullptr) const;

    bool IsHandConcealed(int32 Player) const;
    virtual std::vector<FTile> GetWaitingTilesInForm(const FHand& Hand) const;

    virtual std::vector<int32> CalculateScoreChanges(const FTranscriptEvent& Event,
                                                     const WinningCombination& Win) const = 0;

    virtual std::vector<int32> GetChonboScoreChanges(int32 Player) const = 0;

    // True when the player's previous discards permit riichi.
    virtual bool CheckHuriTenForRiichi(int32 Player, const FHand& SortedHand,
                                       const std::vector<FTile>& WaitingTiles) const {
        return true;
    }

    // Evaluate the proposed discard before it is added to the river.
    virtual bool CanDeclareRiichi(int32 Player, const FHand& SortedHand,
                                  const std::vector<FTile>& WaitingTiles,
                                  std::span<const FTile> Discards) const {
        return CheckHuriTenForRiichi(Player, SortedHand, WaitingTiles);
    }

    // A ruleset may score completed calls and track missed winning opportunities.
    // Public payments on a winning declaration can depend on the entire accepted batch.
    virtual void ScoreCall(FTranscriptEvent& Event, std::span<const int32> Winners = {}) const {}
    virtual bool AllowsCall(int32, CallType) const { return true; }
    // A variant can settle just part of the hand and keep the winner active.
    virtual bool ApplySettlement(const FTranscriptEvent&, std::optional<int32>) { return false; }
    virtual void BeforeEvent(const FTranscriptEvent& Event, std::optional<int32> Observer) {}
    virtual bool IsRonAllowed(int32 Player) const = 0;

    virtual bool IsRonAutomaticChonbo(int32 Player) const {
        return false;
    }

    virtual bool IsTsumoAllowed(int32 Player) const {
        return true;
    }

    virtual bool IsTsumoAutomaticChonbo(int32 Player) const {
        return false;
    }

    virtual bool DoesConcealedKongChangeForm(int32 Player, const FHand& Hand,
                                             const std::vector<FTile>& KongTiles,
                                             const FTile& TargetTile) const {
        return false;
    }

    virtual bool IsHandDead(const FHand& SortedHand) const {
        return false;
    }

    virtual bool IsTenPaiAtWallGame(int32 Player) const {
        return false;
    }

    virtual std::vector<int32> GetWallGameScoreChanges(std::vector<int32> TenPaiDeclarations) const;
    virtual WallGameSettlement SettleWallGame(const std::vector<int32>& TenPai,
                                              std::span<const int32> Priority,
                                              bool FirstRepeatFeeOnly) const {
        return {GetWallGameScoreChanges(TenPai), {}};
    }

protected:
    FTile TileForFormCheck(FTile Tile) const;
    const std::vector<FTile>& AllTiles() const;
    const std::vector<FTile>& WallTiles() const;
    const FGameInfo& GameInfo() const;
    std::span<const FTranscriptEvent> Transcript() const;
    virtual bool IsTsumo() const;
    bool IsCombinationConcealed(const Combination& Combination) const;
    int32 GetNumRemainingTiles() const;
    int32 GetLastEventIndex() const;

    mutable const std::pair<FGameInfo, std::size_t>* WinSnapshot = nullptr;

private:
    MahjongGameView& Parent;

    friend class PatternMatcher;

public:
    WinMatcherOptions Options;
};
