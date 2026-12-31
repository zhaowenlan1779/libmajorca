#pragma once
#include "Core/CommonMahjongPlayer.h"

struct ZungJungMahjongOptions;

namespace ZungJungAI {
// See ZungJungTuning.md for the seat-rotated comparisons.
struct Weights {
    double Caution = 1;
    double Closed = 1;
    double Value = 1;
    double Flush = 1;
    double Speed = 1;
    double Chows = 0.65;
    double Groups = 1;
    double Read = 1;
    double Simples = 1;
    double OpenCredit = 1;
};

std::optional<FTranscriptEvent> Choose(const CommonMahjongPlayer&, int32 Player,
                                       MahjongFrontend::Command, const ZungJungMahjongOptions&,
                                       const Weights& W = {});
} // namespace ZungJungAI
