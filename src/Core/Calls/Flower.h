// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Call.h"

struct FlowerOptions {
    bool bAllowFlowerAfterCall = true;
    bool bAllowWild = true;
    std::vector<FTile> NukiTiles;
    int32 MinRemainingTiles = 1;
};

class Flower final : public MahjongCall {
public:
    explicit Flower(MahjongGameView& Parent, const FlowerOptions& Options);
    virtual ~Flower() override;

    virtual bool ValidateCall(const FTranscriptEvent& Event) const override;
    virtual void ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) override;
    virtual void OnEvent(const FTranscriptEvent& Event) override;

private:
    FTile GetAssignedTile(const FTranscriptEvent& Event) const;

    FlowerOptions Options;
};
