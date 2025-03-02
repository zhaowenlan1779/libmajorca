// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct TsumoOptions {
    bool bOnlyValidWin = true;
    bool bAllowImmediateChonbo = false;
};

class WinMatcher;

class Tsumo final : public MahjongCall {
public:
    explicit Tsumo(MahjongGameView& Parent, WinMatcher& WinMatch, const TsumoOptions& Options);
    virtual ~Tsumo() override;

    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) override;

private:
    bool CheckBasic(int32 Player) const;

    WinMatcher& WinMatch;
    TsumoOptions Options;
};
