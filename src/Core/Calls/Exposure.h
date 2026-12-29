// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <functional>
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
    void ApplyCall(TileVisibility Visibility, const FTranscriptEvent& Event) override;

    bool RequiresDiscardAfterExposure() const override {
        return GetExposureType() != ExposureType::OpenKong;
    }

    // Some games restrict the discard immediately following an exposure.
    std::function<bool(const FExposure&, const FTile&)> CanDiscardAfter;

private:
    bool HasFollowUp(const FTranscriptEvent& Event) const;
    void AdvanceTurn(int32 Player);
    FExposure GetExposure(const FTranscriptEvent& Event) const;

    bool bAllowCallOnLastTile = false;
};

AllowedEvents ToAllowedEvents(CallType Type, int32 Player, std::vector<AllowedCall> AllowedCalls,
                              bool bForceSelectLastTile);
