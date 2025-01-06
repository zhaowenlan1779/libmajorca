// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Charleston/Charleston.h"

class CommonMahjong;

class NoCharleston final : public Charleston {
public:
    explicit NoCharleston(CommonMahjong& Parent);
    virtual ~NoCharleston() override;

    virtual void StartCharleston() override;
    virtual bool ProcessInput(const FTranscriptEvent& Event) override;

private:
    CommonMahjong& Parent;
};
