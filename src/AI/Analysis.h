#pragma once

#include <array>
#include <span>
#include "Core/Rules/RiichiMahjong.h"
#include "Core/WinMatcher/RiichiShanten.h"

namespace RiichiAI {
using RiichiHand::Counts;
using RiichiHand::CountTiles;
using RiichiHand::Index;
using RiichiHand::ExposureCount;
using RiichiHand::Shanten;
using RiichiHand::TileAt;
Counts Unseen(const FGameInfo& Game, int Self, std::span<const FTile> Wall);
int ValueHonorHan(int Tile, int Seat, int Round);
inline bool ValueHonor(int Tile, int Seat, int Round) {
    return ValueHonorHan(Tile, Seat, Round) != 0;
}
int Dora(int Indicator);

struct Progress {
    int Shanten;
    int Ukeire = 0;
    Counts Improvements{};
};

Progress Analyze(Counts Hand, int NumExposures, const Counts& Remaining);

// Small shape preferences, measured separately from physical ukeire.
double SequencePotential(const FHand& Hand, const Counts& Pure, const Counts& Left);
double DoraSupport(const Counts& Pure, const Counts& Left, const Counts& Bonus);
int UnavailableDora(const FGameInfo& Game, int Self, const Counts& Bonus);
double WaitQuality(const Counts& Waits, const Counts& Left, int DeclarationDiscard = -1);

// All quantities are heuristic scores. A safe discard may still incur responsibility.
struct Threat {
    double Ron = 0;
    double Call = 0;
    double Responsibility = 0;
    double Total() const {
        return Ron + Call + Responsibility;
    }
};

struct Opponent {
    double Readiness = 0;
    int FlushSuit = -1;
    bool Tanyao = false;
    bool Cardinals = false;
    bool YakuhaiBack = false;
    bool AllPungs = false;
    bool Folding = false;
    Counts Genbutsu{};
    std::array<Threat, 34> Danger{};
};

Opponent Estimate(const MahjongGameView& View, const RiichiMahjongOptions& Options,
                  const Counts& Remaining, int Self, int Other);
} // namespace RiichiAI
