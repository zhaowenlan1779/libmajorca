// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct ConcealedKongOptions {
    bool bAllowKongAfterCall = false;
    bool bScoreOnlyIfImmediate = false;
    bool bTilesHidden = false;
    int32 MinRemainingTiles = 1;
    
    bool bAllowAfterRiichi = true;
    // e.g. 555567m, draw 8m, kong 5m
    bool bAllowSlideAfterRiichi = false;
    bool bDisallowChangingWaitAfterRiichi = true;
    // Preserving every winning form also requires preserving the wait set.
    bool bDisallowChangingFormAfterRiichi = true;
};

class WinMatcher;

class ConcealedKong final : public MahjongCall {
public:
    explicit ConcealedKong(MahjongGameView& Parent, const ConcealedKongOptions& Options,
                           WinMatcher& WinMatch, bool bCanBeStolen = false);
    virtual ~ConcealedKong() override;

    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    void ResolveCall(FTranscriptEvent& Event) const override;
    std::optional<FTranscriptEvent> FilterCall(const FTranscriptEvent& Event) const override;
    void ApplyCall(TileVisibility Visibility, const FTranscriptEvent& Event) override;
    void ApplyCallSecondPhase(TileVisibility Visibility, const FTranscriptEvent& Event) override;
    bool ShouldDelayExecution() const override {
        return bCanBeStolen;
    }
    bool IsCancelIfRon() const override {
        return true;
    }

    virtual std::vector<int32> GetScoreChange(int32 Player, const FTranscriptEvent& Event) const;

private:
    bool CheckBasic(int32 Player) const;
    FExposure GetExposure(const FTranscriptEvent& Event) const;

    ConcealedKongOptions Options;
    WinMatcher& WinMatch;
    bool bCanBeStolen;
};
