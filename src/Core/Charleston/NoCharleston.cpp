// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Charleston/NoCharleston.h"
#include "Core/CommonMahjong.h"

NoCharleston::NoCharleston(CommonMahjong& InParent) : Parent(InParent) {}

NoCharleston::~NoCharleston() = default;

void NoCharleston::StartCharleston() {
    Parent.OnCharlestonEnd();
}

bool NoCharleston::ProcessInput(const FTranscriptEvent& Event) {
    return false;
}
