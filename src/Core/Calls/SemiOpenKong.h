// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct SemiOpenKongOptions {
    bool bAllowKongAfterCall = false;
    bool bScoreOnlyIfImmediate = true;
    int32 MinRemainingTiles = 1;
    bool bAllowAfterRiichi = true;
    bool bCancelIfRon = true;
};

class SemiOpenKong final : public MahjongCall {
public:
    explicit SemiOpenKong(MahjongGameView& Parent, const SemiOpenKongOptions& Options);
    virtual ~SemiOpenKong() override;

    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) override;
    virtual void OnEvent(int32 SelfPlayerIdx, const FTranscriptEvent& Event) override;
    virtual void ExecuteCallSecondPhase(CommonMahjong& Game,
                                        const FTranscriptEvent& Event) override;
    virtual void OnEventSecondPhase(int32 SelfPlayerIdx, const FTranscriptEvent& Event) override;

    virtual std::vector<int32> GetScoreChange(int32 Player, const FTranscriptEvent& Event) const;

    virtual bool ShouldDelayExecution() const override {
        return true;
    }
    virtual bool IsCancelIfRon() const override {
        return Options.bCancelIfRon;
    }

private:
    bool CheckBasic(int32 Player) const;

    SemiOpenKongOptions Options;
};
