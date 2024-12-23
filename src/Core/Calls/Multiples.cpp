// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Multiples.h"

Pung::Pung(MahjongGameView& Parent) : ExposureCall(Parent) {}
Pung::~Pung() = default;

ExposureType Pung::GetExposureType() const {
    return ExposureType::Pung;
}

std::vector<FTile> Pung::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile};
}

OpenKong::OpenKong(MahjongGameView& Parent) : ExposureCall(Parent) {}
OpenKong::~OpenKong() = default;

ExposureType OpenKong::GetExposureType() const {
    return ExposureType::OpenKong;
}

std::vector<FTile> OpenKong::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile, FirstTile};
}

Quint::Quint(MahjongGameView& Parent) : ExposureCall(Parent) {}
Quint::~Quint() = default;

ExposureType Quint::GetExposureType() const {
    return ExposureType::Quint;
}

std::vector<FTile> Quint::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile, FirstTile, FirstTile};
}

Sextet::Sextet(MahjongGameView& Parent) : ExposureCall(Parent) {}
Sextet::~Sextet() = default;

ExposureType Sextet::GetExposureType() const {
    return ExposureType::Sextet;
}

std::vector<FTile> Sextet::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile, FirstTile, FirstTile, FirstTile};
}
