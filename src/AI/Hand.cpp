#include <algorithm>
#include <cmath>
#include "AI/Analysis.h"

namespace RiichiAI {
Counts Unseen(const FGameInfo& Game, int Self, std::span<const FTile> Wall) {
    auto Left = CountTiles(Wall);
    auto See = [&](FTile T) {
        if (int I = Index(T); I >= 0 && Left[I] > 0)
            --Left[I];
    };
    for (auto T : Game.DoraIndicators)
        See(T);
    for (int P = 0; P < static_cast<int>(Game.PlayerStates.size()); ++P) {
        const auto& State = Game.PlayerStates[P];
        for (auto T : State.Hand.PureHand)
            if (P == Self || IsTransparent(T.Type))
                See(T);
        for (const auto& Exposure : State.Hand.Exposures)
            for (auto T : Exposure.OriginalTiles.empty() ? Exposure.Tiles : Exposure.OriginalTiles)
                See(T);
        const auto& River = State.Discards;
        for (std::size_t I = 0; I < River.Tiles.size(); ++I) {
            if (I >= River.TileOrientations.size() ||
                River.TileOrientations[I] != TileOrientation::Taken)
                See(River.Tiles[I]);
        }
    }
    return Left;
}

int ValueHonorHan(int T, int Seat, int Round) {
    if (T >= 31)
        return 1;
    return (T == 27 + Seat) + (T == 27 + (Round - 1) % 4);
}
int Dora(int I) {
    if (I < 0)
        return -1;
    if (I < 27)
        return I % 9 == 8 ? I - 8 : I + 1;
    return I == 30 ? 27 : I == 33 ? 31 : I + 1;
}

Progress Analyze(Counts Hand, int NumExposures, const Counts& Remaining) {
    Progress Out{Shanten(Hand, NumExposures)};
    for (int I = 0; I < 34; ++I) {
        if (Remaining[I] <= 0 || Hand[I] >= 4)
            continue;
        ++Hand[I];
        if (Shanten(Hand, NumExposures) < Out.Shanten) {
            Out.Improvements[I] = Remaining[I];
            Out.Ukeire += Remaining[I];
        }
        --Hand[I];
    }
    return Out;
}
// Score only the best sanshoku or straight. A fixed chow counts for its
// actual sequence only, and each unrelated exposure leaves less room for the pattern.
double SequencePotential(const FHand& Hand, const Counts& Pure, const Counts& Left) {
    Counts Runs{};
    for (const auto& Exposure : Hand.Exposures) {
        if (Exposure.Type == ExposureType::Chow && !Exposure.Tiles.empty()) {
            const int I = Index(Exposure.Tiles.front());
            if (I >= 0 && I < 27)
                Runs[I] = 1;
        }
    }
    const int NumExposures = ExposureCount(Hand);
    int Best = 0;
    auto Check = [&](int Start, int Stride) {
        int Fixed = 0, Present = 0;
        for (int I : {Start, Start + Stride, Start + 2 * Stride}) {
            if (Runs[I]) {
                ++Fixed;
                Present += 3;
                continue;
            }
            for (int J = I; J < I + 3; ++J) {
                if (!Pure[J] && !Left[J])
                    return;
                Present += Pure[J] > 0;
            }
        }
        if (NumExposures - Fixed <= 1)
            Best = std::max(Best, Present);
    };
    for (int Start = 0; Start < 7; ++Start)
        Check(Start, 9);
    for (int Start : {0, 9, 18})
        Check(Start, 3);
    return std::max(0, Best - 5) * 0.075;
}

double DoraSupport(const Counts& Pure, const Counts& Left, const Counts& Bonus) {
    double Value = 0;
    for (int I = 0; I < 27; ++I) {
        if (!Bonus[I] || !Left[I])
            continue;
        for (int D : {-2, -1, 1, 2}) {
            const int J = I + D;
            if (J < 0 || J / 9 != I / 9 || !Pure[J])
                continue;
            const int Middle = I + D / 2;
            if (std::abs(D) == 2 && !Pure[Middle] && !Left[Middle])
                continue;
            Value += (std::abs(D) == 1 ? 0.14 : 0.07) * std::min(Left[I], 3) / 3;
        }
    }
    return std::min(0.35, Value);
}

// Count bonuses known to be out of opponents' hands. A called discard
// belongs to the exposure, so it no longer counts as a discarded bonus.
int UnavailableDora(const FGameInfo& Game, int Self, const Counts& Bonus) {
    int Total = 0;
    auto Add = [&](FTile T) {
        if (const int I = Index(T); I >= 0)
            Total += Bonus[I] + IsAka(T.Type);
    };
    for (auto T : Game.PlayerStates[Self].Hand.PureHand)
        Add(T);
    for (const auto& Exposure : Game.PlayerStates[Self].Hand.Exposures)
        for (auto T : Exposure.Tiles)
            Add(T);
    for (const auto& P : Game.PlayerStates) {
        const auto& River = P.Discards;
        for (std::size_t I = 0; I < River.Tiles.size(); ++I)
            if (I >= River.TileOrientations.size() ||
                River.TileOrientations[I] != TileOrientation::Taken)
                Add(River.Tiles[I]);
    }
    return Total;
}

// Is there any sequence an opponent could still build with this tile?
// Both companion tiles must be unseen and in the same suit.
static bool CanUseInSequence(int I, const Counts& Left) {
    const int Suit = I / 9 * 9;
    for (int Start = std::max(Suit, I - 2); Start <= std::min(Suit + 6, I); ++Start) {
        if ((Start == I || Left[Start]) && (Start + 1 == I || Left[Start + 1]) &&
            (Start + 2 == I || Left[Start + 2]))
            return true;
    }
    return false;
}

double WaitQuality(const Counts& Waits, const Counts& Left, int DeclarationDiscard) {
    double Copies = 0;
    for (int I = 0; I < 34; ++I) {
        if (!Waits[I])
            continue;
        const int Rank = I % 9;
        double Ease = I >= 27                  ? 1.35
                      : Rank == 0 || Rank == 8 ? 1.15
                      : Rank >= 3 && Rank <= 5 ? 0.85
                                               : 1.0;
        // Pairs and concealed pungs can still absorb these copies.
        if (I < 27 && !CanUseInSequence(I, Left))
            Ease += 0.10;
        // A declaration discard can make an outside wait look safe by suji.
        if (I < 27 && DeclarationDiscard >= 0 && DeclarationDiscard / 9 == I / 9 &&
            std::abs(I - DeclarationDiscard) == 3 && (Rank < 3 || Rank > 5))
            Ease += 0.25;
        Copies += Ease * Waits[I];
    }
    return Copies;
}
} // namespace RiichiAI
