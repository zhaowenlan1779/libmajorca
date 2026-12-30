#pragma once
#include "Core/CommonMahjongPlayer.h"

struct SichuanMahjongOptions;

namespace SichuanAI {
// See SichuanTuning.md for the seat-rotated comparisons.
struct Weights {
    double Caution = 0.5;
    double Pairs = 1;
    double Flush = 1.5;
    double Pung = 2;
    double PassRon = 1;
    double Wait = 3;
    double Clear = 1;
};

std::optional<FTranscriptEvent> Choose(const CommonMahjongPlayer& View, int32 Player,
                                       MahjongFrontend::Command Command,
                                       const SichuanMahjongOptions& Rules,
                                       const Weights& Tuning = {});
} // namespace SichuanAI
