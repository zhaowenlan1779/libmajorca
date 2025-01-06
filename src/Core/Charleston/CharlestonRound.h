// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Charleston/Charleston.h"

struct CharlestonRoundOptions {};

class CommonMahjong;

class CharlestonRound {
public:
    explicit CharlestonRound(CommonMahjong& Parent, const CharlestonRoundOptions& Options);
    virtual ~CharlestonRound();

    virtual bool ProcessInput(const FTranscriptEvent& Event);

protected:
    CommonMahjong& Parent;
    CharlestonRoundOptions Options;
};
