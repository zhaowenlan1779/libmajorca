// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Calls/Exposure.h"

class Chow final : public ExposureCall {
public:
    explicit Chow(MahjongGameView& Parent, bool bAllowCallOnLastTile);
    ~Chow() override;

    bool CheckCall(int32 Player, const FHand& SortedHand) const override;
    AllowedEvents GetAllowedEvents(int32 Player, const FHand& SortedHand) const override;
    CallType GetCallType() const override;
    ExposureType GetExposureType() const override;
    std::vector<FTile> GetExpectedTiles(const FTile& FirstTile) const override;
};

class Pung final : public ExposureCall {
public:
    explicit Pung(MahjongGameView& Parent, bool bAllowCallOnLastTile);
    ~Pung() override;

    CallType GetCallType() const override;
    ExposureType GetExposureType() const override;
    std::vector<FTile> GetExpectedTiles(const FTile& FirstTile) const override;
};

class OpenKong final : public ExposureCall {
public:
    explicit OpenKong(MahjongGameView& Parent, bool bAllowCallOnLastTile);
    ~OpenKong() override;

    CallType GetCallType() const override;
    ExposureType GetExposureType() const override;
    std::vector<FTile> GetExpectedTiles(const FTile& FirstTile) const override;
};

class Quint final : public ExposureCall {
public:
    explicit Quint(MahjongGameView& Parent, bool bAllowCallOnLastTile);
    ~Quint() override;

    CallType GetCallType() const override;
    ExposureType GetExposureType() const override;
    std::vector<FTile> GetExpectedTiles(const FTile& FirstTile) const override;
};

class Sextet final : public ExposureCall {
public:
    explicit Sextet(MahjongGameView& Parent, bool bAllowCallOnLastTile);
    ~Sextet() override;

    CallType GetCallType() const override;
    ExposureType GetExposureType() const override;
    std::vector<FTile> GetExpectedTiles(const FTile& FirstTile) const override;
};
