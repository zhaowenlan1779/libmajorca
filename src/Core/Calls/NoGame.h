// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

class NoGameRules;

class NoGameCall final : public MahjongCall {
public:
    NoGameCall(MahjongGameView& View, const NoGameRules& Validator);

    bool CheckCall(int32 Player, const FHand& SortedHand) const override;
    AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    bool ValidateCall(const FTranscriptEvent& Event) const override;

private:
    const NoGameRules& Validator;
};
