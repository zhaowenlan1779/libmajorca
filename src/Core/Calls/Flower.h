// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct FlowerOptions {
    bool bAllowFlowerAfterCall = true;
    bool bAllowAfterRiichi = true;
    bool bAllowWild = true;
    bool bCancelIfRon = true;
    std::vector<FTile> NukiTiles;
    int32 MinRemainingTiles = 1;
};

class Flower final : public MahjongCall {
public:
    explicit Flower(MahjongGameView& Parent, const FlowerOptions& Options);
    virtual ~Flower() override;

    virtual AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    void ResolveCall(FTranscriptEvent& Event) const override;
    void ApplyCall(TileVisibility Visibility, const FTranscriptEvent& Event) override;
    void ApplyCallSecondPhase(TileVisibility Visibility, const FTranscriptEvent& Event) override;

    virtual bool ShouldDelayExecution() const override {
        return true;
    }
    virtual bool IsCancelIfRon() const override {
        return Options.bCancelIfRon;
    }

private:
    bool CheckBasic(int32 Player) const;
    FTile GetAssignedTile(const FTranscriptEvent& Event) const;

    FlowerOptions Options;
};
