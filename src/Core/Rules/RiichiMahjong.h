// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include "Core/CommonMahjong.h"

class RiichiWinMatcher;

struct RiichiPatternOptions;
struct RiichiWinOptions;
struct RiichiOptions;
struct RonOptions;
struct TsumoOptions;
struct SemiOpenKongOptions;
struct ConcealedKongOptions;

struct RiichiMahjongOptions {
    std::vector<FTile> AllTiles;
    std::vector<FTile> TileWall;

    const RiichiPatternOptions& PatternOptions;
    const RiichiWinOptions& WinOptions;

    const RonOptions& RonOptions;
    const TsumoOptions& TsumoOptions;
    const RiichiOptions& RiichiOptions;
    const SemiOpenKongOptions& SemiOpenKongOptions;
    const ConcealedKongOptions& ConcealedKongOptions;
};

class RiichiMahjong final : public CommonMahjong {
public:
    explicit RiichiMahjong(RiichiMahjongOptions Options);
    virtual ~RiichiMahjong() override;

private:
    std::unique_ptr<RiichiWinMatcher> WinMatcher;
};
