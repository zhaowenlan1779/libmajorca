// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Call.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/WinMatcher/WinMatcher.h"

CommonMahjongCommon::CommonMahjongCommon(CommonMahjongOptions InOptions)
    : Options(std::move(InOptions)) {}
CommonMahjongCommon::~CommonMahjongCommon() = default;

const std::vector<FTile>& CommonMahjongCommon::AllTiles() const {
    return Options.AllTiles;
}
