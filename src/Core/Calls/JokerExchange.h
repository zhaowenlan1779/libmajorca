// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <set>
#include "Core/Calls/Call.h"

struct JokerExchangeOptions {
    bool bAllowExchangeFlowers = true;
    bool bAllowExchangeConcealedKong = true;
};

class JokerExchange final : public MahjongCall {
public:
    explicit JokerExchange(MahjongGameView& Parent, const JokerExchangeOptions& Options);
    virtual ~JokerExchange() override;

    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) override;
    virtual void OnEvent(const FTranscriptEvent& Event) override;

    virtual void SetExposureDead(int32 Player, int32 ExposureIdx);

protected:
    std::set<std::pair<int32, int32>> DeadExposures;
    JokerExchangeOptions Options;
};
