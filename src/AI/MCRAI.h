#pragma once
#include "Core/CommonMahjongPlayer.h"

struct MCRMahjongOptions;

namespace MCRAI {
struct Weights {
    double Plans = 1;
    double Caution = 1;
    double OpeningCost = 1;
    double Efficiency = 0.8;
    double Value = 1.25;
};

std::optional<FTranscriptEvent> Choose(const CommonMahjongPlayer&, int32, MahjongFrontend::Command,
                                       const MCRMahjongOptions&, const Weights& = {});
} // namespace MCRAI
