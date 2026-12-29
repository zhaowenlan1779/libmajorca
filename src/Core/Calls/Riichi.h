
// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct RiichiOptions {
    // Exposed Riichi normally requires a subsequent draw.
    bool bAllowRiichiAfterExposure = false;
    // Also permit exposed Riichi on the discard required by the exposure.
    bool bAllowRiichiImmediatelyAfterExposure = false;
    int32 Price = 1000;
    bool bAllowNegative = false;
    int32 MinRemainingTiles = 4;
    bool bAllowNoTenRiichiChonbo = false;
    bool bAllowHuriTenRiichiChonbo = false;
    bool bCancelIfRon = false;
};

class CommonMahjongCommon;
class WinMatcher;

class Riichi final : public MahjongCall {
public:
    explicit Riichi(CommonMahjongCommon& Parent, WinMatcher& WinMatch, const RiichiOptions& Options);
    virtual ~Riichi() override;

    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    void ResolveCall(FTranscriptEvent& Event) const override;
    void ApplyCallSecondPhase(TileVisibility Visibility, const FTranscriptEvent& Event) override;

    virtual bool ShouldDelayExecution() const override {
        return true;
    }
    virtual bool IsCancelIfRon() const override {
        return Options.bCancelIfRon;
    }

private:
    const CommonMahjongCommon& Game;
    WinMatcher& WinMatch;
    RiichiOptions Options;
};
