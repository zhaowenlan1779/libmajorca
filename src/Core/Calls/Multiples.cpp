// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Multiples.h"
#include "Core/CommonMahjongCommon.h"

Chow::Chow(MahjongGameView& Parent, bool bAllowCallOnLastTile)
    : ExposureCall(Parent, bAllowCallOnLastTile) {}
Chow::~Chow() = default;

CallType Chow::GetCallType() const {
    return CallType::Chow;
}

ExposureType Chow::GetExposureType() const {
    return ExposureType::Chow;
}

bool Chow::CheckCall(int32 Player, const FHand& SortedHand) const {
    if (Player != Parent.NextPickPlayer) {
        return false;
    }
    return ExposureCall::CheckCall(Player, SortedHand);
}

AllowedEvents Chow::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (Player != Parent.NextPickPlayer) {
        return {};
    }
    return ExposureCall::GetAllowedEvents(Player, SortedHand);
}

std::vector<FTile> Chow::GetExpectedTiles(const FTile& FirstTile) const {
    std::vector<FTile> Tiles;
    auto CurTile = FirstTile;
    for (int32 i = 0; i < 3; ++i) {
        Tiles.emplace_back(CurTile);
        ++CurTile.Rank;
    }
    return Tiles;
}

Pung::Pung(MahjongGameView& Parent, bool bAllowCallOnLastTile)
    : ExposureCall(Parent, bAllowCallOnLastTile) {}
Pung::~Pung() = default;

CallType Pung::GetCallType() const {
    return CallType::Pung;
}

ExposureType Pung::GetExposureType() const {
    return ExposureType::Pung;
}

std::vector<FTile> Pung::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile};
}

OpenKong::OpenKong(MahjongGameView& Parent, bool bAllowCallOnLastTile)
    : ExposureCall(Parent, bAllowCallOnLastTile) {}
OpenKong::~OpenKong() = default;

CallType OpenKong::GetCallType() const {
    return CallType::OpenKong;
}

ExposureType OpenKong::GetExposureType() const {
    return ExposureType::OpenKong;
}

std::vector<FTile> OpenKong::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile, FirstTile};
}

Quint::Quint(MahjongGameView& Parent, bool bAllowCallOnLastTile)
    : ExposureCall(Parent, bAllowCallOnLastTile) {}
Quint::~Quint() = default;

CallType Quint::GetCallType() const {
    return CallType::Quint;
}

ExposureType Quint::GetExposureType() const {
    return ExposureType::Quint;
}

std::vector<FTile> Quint::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile, FirstTile, FirstTile};
}

Sextet::Sextet(MahjongGameView& Parent, bool bAllowCallOnLastTile)
    : ExposureCall(Parent, bAllowCallOnLastTile) {}
Sextet::~Sextet() = default;

CallType Sextet::GetCallType() const {
    return CallType::Sextet;
}

ExposureType Sextet::GetExposureType() const {
    return ExposureType::Sextet;
}

std::vector<FTile> Sextet::GetExpectedTiles(const FTile& FirstTile) const {
    return {FirstTile, FirstTile, FirstTile, FirstTile, FirstTile, FirstTile};
}
