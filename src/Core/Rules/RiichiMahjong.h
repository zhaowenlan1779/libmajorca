// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongPlayer.h"
#include "Core/Calls/ConcealedKong.h"
#include "Core/Calls/Multiples.h"
#include "Core/Calls/Riichi.h"
#include "Core/Calls/Ron.h"
#include "Core/Calls/SemiOpenKong.h"
#include "Core/Calls/Tsumo.h"
#include "Core/WinMatcher/Patterns/RiichiPatterns.h"
#include "Core/WinMatcher/RiichiWinMatcher.h"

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
    CommonMahjongOptions CommonOptions;
    RiichiMahjongGeneralOptions GeneralOptions;

    RiichiPatternOptions PatternOptions;
    RiichiWinOptions WinOptions;

    RonOptions RonOptions;
    TsumoOptions TsumoOptions;
    RiichiOptions RiichiOptions;
    SemiOpenKongOptions SemiOpenKongOptions;
    ConcealedKongOptions ConcealedKongOptions;
};

class RiichiMahjongCommon : public virtual CommonMahjongCommon {
public:
    explicit RiichiMahjongCommon(RiichiMahjongOptions Options);
    virtual ~RiichiMahjongCommon() override;

protected:
    bool ValidateDiscardsAfterRiichi(int32 Player, const std::vector<FTile>& Tiles);
    bool ValidateDiscardsAfterExposure(int32 Player, const std::vector<FTile>& Tiles);
    virtual bool ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles) override;

    RiichiMahjongGeneralOptions RiichiOptions;
};

class RiichiMahjong final : public CommonMahjong, public RiichiMahjongCommon {
public:
    explicit RiichiMahjong(RiichiMahjongOptions Options, CommonMahjongMatch& Parent,
                           FGameInfo InitGameInfo);
    virtual ~RiichiMahjong() override;
};

class RiichiMahjongPlayer final : public CommonMahjongPlayer, public RiichiMahjongCommon {
public:
    explicit RiichiMahjongPlayer(RiichiMahjongOptions Options, MahjongClientSystem& System);
    virtual ~RiichiMahjongPlayer() override;
};
