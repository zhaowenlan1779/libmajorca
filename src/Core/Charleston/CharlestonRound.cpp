// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Charleston/CharlestonRound.h"

CharlestonRound::CharlestonRound(CommonMahjong& InParent, const CharlestonRoundOptions& InOptions)
    : Parent(InParent), Options(InOptions) {}

CharlestonRound::~CharlestonRound() = default;

bool CharlestonRound::ProcessInput(const FTranscriptEvent& Event) {
    return false;
}
