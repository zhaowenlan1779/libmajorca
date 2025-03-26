// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/MahjongRule.h"

class Charleston {
public:
    virtual ~Charleston() {}

    virtual void StartCharleston() = 0;
    virtual bool ProcessInput(FTranscriptEvent Event) = 0;
};
