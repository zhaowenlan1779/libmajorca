// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include "Core/Calls/ConcealedKong.h"
#include "Core/Calls/Multiples.h"
#include "Core/Calls/Riichi.h"
#include "Core/Calls/Ron.h"
#include "Core/Calls/SemiOpenKong.h"
#include "Core/Calls/Tsumo.h"
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongPlayer.h"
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
    int32 NumDorasToStart = 1;
    int32 NumUraDorasToStart = 1;
    int32 NumDorasToAddPerKong = 1;
    int32 NumUraDorasToAddPerKong = 1;
    bool bAddDoraImmediatelyForFlower = true;
    bool bAddDoraImmediatelyForOpenKong = true;
    bool bAddDoraImmediatelyForSemiOpenKong = true;
    bool bAddDoraImmediatelyForConcealedKong = true;
    int32 NumMaxDoras = 5;
    int32 NumMaxUraDoras = 5;
    int32 FirstDoraLocationFromBack = 5;
    std::vector<int32> NumFlowersToAddDora{};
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

    RonOptions Ron;
    TsumoOptions Tsumo;
    RiichiOptions Riichi;
    SemiOpenKongOptions SemiOpenKong;
    ConcealedKongOptions ConcealedKong;
};

class RiichiMahjongCommon : public virtual CommonMahjongCommon {
public:
    explicit RiichiMahjongCommon(const RiichiMahjongOptions& Options);
    virtual ~RiichiMahjongCommon() override;

protected:
    Penalty ValidateDiscardsAfterRiichi(int32 Player, const std::vector<FTile>& Tiles);
    Penalty ValidateDiscardsAfterExposure(int32 Player, const std::vector<FTile>& Tiles);
    bool ValidateOrientations(int32 Player, const std::vector<TileOrientation>& Orientations);
    virtual Penalty ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles,
                                     const std::vector<TileOrientation>& Orientations,
                                     bool bIsLastPickedTile) override;

    RiichiMahjongGeneralOptions RiichiOptions;
};

class RiichiMahjong final : public CommonMahjong, public RiichiMahjongCommon {
public:
    explicit RiichiMahjong(const RiichiMahjongOptions& Options, CommonMahjongMatch& Parent,
                           FGameInfo InitGameInfo);
    virtual ~RiichiMahjong() override;

    void AddDoras(int32 NumDoras, int32 NumUraDoras);

private:
    void OnCharlestonEnd() override;
    bool HandleDiscard(int32 Player, FTranscriptEvent Event) override;
    void ExecuteCall(FTranscriptEvent Event, bool bIsSecondPhase) override;

    int32 NumFlowers = 0;
    int32 NumDorasPending = 0;
    int32 NumUrasPending = 0;
};

class RiichiMahjongPlayer final : public CommonMahjongPlayer, public RiichiMahjongCommon {
public:
    explicit RiichiMahjongPlayer(const RiichiMahjongOptions& Options, MahjongClientSystem& System);
    virtual ~RiichiMahjongPlayer() override;
};

class RiichiMahjongMatch final : public CommonMahjongMatch {
public:
    explicit RiichiMahjongMatch(RiichiMahjongOptions Options, MahjongServerSystem& System);
    virtual ~RiichiMahjongMatch() override;

private:
    virtual void CreateGame(FGameInfo InitGameInfo) override;

    RiichiMahjongOptions Options;
};
