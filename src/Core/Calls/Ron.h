// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

class WinMatcher;

struct RonOptions {
    bool bOnlyValidWin = true;
    bool bAllowImmediateChonbo = false;
};

class Ron final : public MahjongCall {
public:
    explicit Ron(MahjongGameView& Parent, WinMatcher& WinMatcher, const RonOptions& Options);
    virtual ~Ron() override;

    virtual bool CheckCall(int32 Player, const FHand& SortedHand) const override;
    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) override;

    virtual bool HasPriorityOverDelayExecution() const override {
        return true;
    }

private:
    WinMatcher& WinMatch;
    RonOptions Options;
};
