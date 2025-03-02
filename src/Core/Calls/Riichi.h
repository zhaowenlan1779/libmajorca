
// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct RiichiOptions {
    bool bAllowRiichiAfterExposure = false;
    int32 Price = 1000;
    bool bAllowNegative = false;
    int32 MinRemainingTiles = 4;
    bool bAllowNoTenRiichiChonbo = false;
    bool bAllowHuriTenRiichiChonbo = false;
    bool bCancelIfRon = false;
};

class WinMatcher;

class Riichi final : public MahjongCall {
public:
    explicit Riichi(MahjongGameView& Parent, WinMatcher& WinMatch, const RiichiOptions& Options);
    virtual ~Riichi() override;

    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) override;
    virtual void ExecuteCallSecondPhase(CommonMahjong& Game,
                                        const FTranscriptEvent& Event) override;
    virtual void OnEventSecondPhase(int32 SelfPlayerIdx, const FTranscriptEvent& Event) override;

    virtual bool ShouldDelayExecution() const override {
        return true;
    }
    virtual bool IsCancelIfRon() const override {
        return Options.bCancelIfRon;
    }

private:
    WinMatcher& WinMatch;
    RiichiOptions Options;
};
