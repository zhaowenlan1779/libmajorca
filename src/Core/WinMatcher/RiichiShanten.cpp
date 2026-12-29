#include <algorithm>
#include <unordered_map>
#include "Core/WinMatcher/RiichiShanten.h"

namespace RiichiHand {
int Index(FTile Tile) {
    if (Tile.Rank <= 0 || Tile.Rank > 9)
        return -1;
    if (IsNumberedSuit(Tile.Suit))
        return static_cast<int>(Tile.Suit) * 9 + Tile.Rank - 1;
    return Tile.Suit == TileSuit::Symbols && Tile.Rank <= 7 ? 26 + Tile.Rank : -1;
}
FTile TileAt(int I) {
    return {static_cast<TileSuit>(I / 9), I % 9 + 1};
}
Counts CountTiles(std::span<const FTile> Tiles) {
    Counts Result{};
    for (auto T : Tiles) {
        if (int I = Index(T); I >= 0)
            ++Result[I];
    }
    return Result;
}

int ExposureCount(const FHand& Hand) {
    return static_cast<int>(
        std::count_if(Hand.Exposures.begin(), Hand.Exposures.end(),
                      [](const auto& Exposure) { return Exposure.Type != ExposureType::Flowers; }));
}

namespace {
// For each (number of complete groups, has pair), retain the largest number
// of disjoint incomplete groups. The pair can belong to only one suit.
struct Shapes {
    int Partial[5][2];
    Shapes() {
        for (auto& Row : Partial)
            Row[0] = Row[1] = -1;
    }
    void Add(const Shapes& Other, int Groups, int Pair, int Incomplete) {
        for (int M = 0; M + Groups <= 4; ++M) {
            for (int P = 0; P + Pair <= 1; ++P) {
                if (Other.Partial[M][P] < 0)
                    continue;
                auto& Slot = Partial[M + Groups][P + Pair];
                Slot = std::max(Slot, Other.Partial[M][P] + Incomplete);
            }
        }
    }
};

// Each suit has at most nine base-five digits. Distinguish honors because
// consecutive honors do not make a sequence.
Shapes AnalyzeSuit(int Key, bool Honor) {
    static thread_local std::unordered_map<int, Shapes> Cache;
    if (!Key) {
        Shapes Empty;
        Empty.Partial[0][0] = 0;
        return Empty;
    }
    const int Id = Honor ? -Key : Key;
    if (auto It = Cache.find(Id); It != Cache.end())
        return It->second;
    int Unit = 1;
    while ((Key / Unit) % 5 == 0)
        Unit *= 5;
    const int N = (Key / Unit) % 5;
    Shapes Out = AnalyzeSuit(Key - Unit, Honor);
    if (N >= 3)
        Out.Add(AnalyzeSuit(Key - 3 * Unit, Honor), 1, 0, 0);
    // Four identical tiles cannot supply both the head and a live pair
    // waiting for a fifth copy. Consume a sequence or a triplet first.
    if (N >= 2 && N != 4) {
        auto Rest = AnalyzeSuit(Key - 2 * Unit, Honor);
        Out.Add(Rest, 0, 1, 0);
        Out.Add(Rest, 0, 0, 1);
    }
    if (!Honor) {
        const bool Near = (Key / Unit / 5) % 5;
        const bool Far = (Key / Unit / 25) % 5;
        if (Near)
            Out.Add(AnalyzeSuit(Key - 6 * Unit, false), 0, 0, 1);
        if (Far)
            Out.Add(AnalyzeSuit(Key - 26 * Unit, false), 0, 0, 1);
        if (Near && Far)
            Out.Add(AnalyzeSuit(Key - 31 * Unit, false), 1, 0, 0);
    }
    Cache.emplace(Id, Out);
    return Out;
}
} // namespace

int Shanten(const Counts& Hand, int NumExposures) {
    assert(NumExposures >= 0 && NumExposures <= 4);
    Shapes Total;
    Total.Partial[NumExposures][0] = 0;
    int Pairs = 0, Kinds = 0, Cardinals = 0;
    bool CardinalPair = false;
    for (int Suit = 0; Suit < 4; ++Suit) {
        int Key = 0;
        for (int Rank = Suit == 3 ? 6 : 8; Rank >= 0; --Rank) {
            const int N = Hand[9 * Suit + Rank];
            Key = 5 * Key + N;
            if (N) {
                ++Kinds;
                Pairs += N >= 2;
                if (Suit == 3 || Rank == 0 || Rank == 8) {
                    ++Cardinals;
                    CardinalPair |= N >= 2;
                }
            }
        }
        if (!Key)
            continue;
        auto Block = AnalyzeSuit(Key, Suit == 3);
        Shapes Combined;
        for (int M = 0; M <= 4 - NumExposures; ++M) {
            for (int P = 0; P <= 1; ++P) {
                if (Block.Partial[M][P] >= 0)
                    Combined.Add(Total, M, P, Block.Partial[M][P]);
            }
        }
        Total = Combined;
    }
    int Best = 8;
    if (!NumExposures)
        Best = std::min(6 - Pairs + std::max(0, 7 - Kinds), 13 - Cardinals - CardinalPair);
    for (int M = NumExposures; M <= 4; ++M) {
        for (int P = 0; P <= 1; ++P) {
            if (Total.Partial[M][P] >= 0)
                Best = std::min(Best, 8 - 2 * M - P - std::min(4 - M, Total.Partial[M][P]));
        }
    }
    return Best;
}

} // namespace RiichiHand
