// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

class ExposureCall : public MahjongCall {
public:
    explicit ExposureCall(MahjongGameView& Parent, bool bAllowCallOnLastTile);
    virtual ~ExposureCall() override;

    virtual CallType GetCallType() const = 0;
    virtual ExposureType GetExposureType() const = 0;
    virtual std::vector<FTile> GetExpectedTiles(const FTile& FirstTile) const = 0;

    virtual bool CheckCall(int32 Player, const FHand& SortedHand) const override;
    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, FTranscriptEvent Event) override;
    virtual void OnEvent(int32 SelfPlayerIdx, const FTranscriptEvent& Event) override;

private:
    void AdvanceTurn(int32 Player);
    FExposure GetExposure(const FTranscriptEvent& Event) const;

    bool bAllowCallOnLastTile = false;
};

AllowedEvents ToAllowedEvents(CallType Type, int32 Player, std::vector<AllowedCall> AllowedCalls,
                              bool bForceSelectLastTile);
