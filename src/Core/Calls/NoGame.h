// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct NoGameOptions {
    bool bAllowNineNine = true;
};

class NoGameCall final : public MahjongCall {
public:
    explicit NoGameCall(MahjongGameView& Parent, const NoGameOptions& Options);
    virtual ~NoGameCall() override;

    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game,  const FTranscriptEvent& Event) override;

protected:
    NoGameOptions Options;
};
