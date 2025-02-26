// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <set>
#include "Core/Calls/Call.h"

struct JokerExchangeOptions {
    bool bAllowAfterRiichi = true;
    bool bAllowExchangeFlowers = true;
    bool bAllowExchangeConcealedKong = false;
};

class JokerExchange final : public MahjongCall {
public:
    explicit JokerExchange(MahjongGameView& Parent, const JokerExchangeOptions& Options);
    virtual ~JokerExchange() override;

    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) override;
    virtual void OnEvent(int32 SelfPlayerIdx, const FTranscriptEvent& Event) override;

    virtual void SetExposureDead(int32 Player, int32 ExposureIdx);

private:
    bool CheckBasic(int32 Player) const;

    std::set<std::pair<int32, int32>> DeadExposures;
    JokerExchangeOptions Options;
};
