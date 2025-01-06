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

struct RiichiMahjongGeneralOptions {
    enum class PenaltyType {
        Disallowed,
        Allowed,
        ImmediateDisqualification,
        DelayedChonbo,
    };
    PenaltyType NoTenRiichi = PenaltyType::Disallowed;
    PenaltyType HuriTenRiichi = PenaltyType::Allowed;
    PenaltyType DiscardSameTileAsExposure = PenaltyType::Disallowed;
    PenaltyType ChowSlideInExposure = PenaltyType::Disallowed;
};

struct RiichiMahjongOptions {
    std::vector<FTile> AllTiles;
    std::vector<FTile> TileWall;

    RiichiMahjongGeneralOptions GeneralOptions;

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
    explicit RiichiMahjong(RiichiMahjongOptions Options, CommonMahjongMatch& Parent, FGameInfo InitGameInfo);
    virtual ~RiichiMahjong() override;

private:
    bool ValidateDiscardsAfterRiichi(int32 Player, const std::vector<FTile>& Tiles);
    bool ValidateDiscardsAfterExposure(int32 Player, const std::vector<FTile>& Tiles);
    virtual bool ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles) override;

    RiichiMahjongGeneralOptions RiichiOptions;
};
