// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Exposure.h"

class Chow final : public ExposureCall {
public:
    explicit Chow(MahjongGameView& Parent);
    ~Chow() override;

    ExposureType GetExposureType() const override;
    std::vector<FTile> GetExpectedTiles(const FTile& FirstTile) const override;

    bool CheckCall(int32 Player, const FHand& SortedHand) const override;
    bool ValidateCall(const FTranscriptEvent& Event) const override;
};
