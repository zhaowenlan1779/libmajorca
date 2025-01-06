// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

struct FTranscriptEvent;

class Charleston {
public:
    virtual ~Charleston() {}

    virtual void StartCharleston() = 0;
    virtual bool ProcessInput(const FTranscriptEvent& Event) = 0;
};
