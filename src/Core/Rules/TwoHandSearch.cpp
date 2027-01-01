#include <algorithm>
#include <array>
#include <bit>
#include <set>
#include "Core/Rules/TwoHandMCR.h"

namespace {
// Each bit names a physical occurrence in the unsorted pool. Spend identical
// copies in a fixed order, preferring the offered tile. Keep both versions
// when a held copy could be used instead of the actual draw.
struct PoolSearch {
    const std::function<bool(MCRSelection)>& Visit;
    std::array<unsigned, 34> Copies{};
    unsigned Offered = 0, Draw = 0, Twins = 0, Used = 0;
    int32 Exposed = 0;
    std::set<std::pair<unsigned, int32>> Seen;

    static int Index(FTile T) { return 9 * static_cast<int>(T.Suit) + T.Rank - 1; }

    bool Emit() {
        if (Offered && !(Used & Offered))
            return false;
        const auto Mask = Used & ~Offered;
        if (!Seen.emplace(Mask, Exposed).second)
            return false;
        if (Visit({static_cast<int32>(Mask), Exposed}))
            return true;
        const unsigned Spare = Twins & ~Mask;
        return (Mask & Draw) && Spare &&
               Visit({static_cast<int32>((Mask ^ Draw) | std::bit_floor(Spare)), Exposed});
    }

    template<class F>
    bool Take(int I, int Count, F Next) {
        const unsigned Old = Used;
        for (int N = 0; N < Count; ++N) {
            const unsigned Bit = std::bit_floor(Copies[I] & ~Used);
            if (!Bit) {
                Used = Old;
                return false;
            }
            Used |= Bit;
        }
        const bool Stop = Next();
        Used = Old;
        return Stop;
    }

    bool Sets(int Left, int Start = 0) {
        if (!Left)
            return Emit();
        for (int I = Start; I < 34; ++I) {
            if (!(Copies[I] & ~Used))
                continue;
            if (Take(I, 3, [&] { return Sets(Left - 1, I); }))
                return true;
            if (I < 27 && I % 9 < 7 && Take(I, 1, [&] {
                    return Take(I + 1, 1, [&] {
                        return Take(I + 2, 1, [&] { return Sets(Left - 1, I); });
                    });
                }))
                return true;
        }
        return false;
    }

    bool Regular(int Melds) {
        for (int I = 0; I < 34; ++I)
            if (Take(I, 2, [&] { return Sets(Melds); }))
                return true;
        return false;
    }

    bool Pairs(int Left, int Start = 0) {
        if (!Left)
            return Emit();
        for (int I = Start; I < 34; ++I)
            if (Take(I, 2, [&] { return Pairs(Left - 1, I); }))
                return true;
        return false;
    }

    bool Unique(std::span<const int> Types, int Left) {
        if (!Left)
            return Emit();
        while (static_cast<int>(Types.size()) >= Left) {
            int I = Types.front();
            Types = Types.subspan(1);
            if (Take(I, 1, [&] { return Unique(Types, Left - 1); }))
                return true;
        }
        return false;
    }

    bool Special(int Open) {
        if (Open > 1)
            return false;
        if (!Open) {
            if (Pairs(7))
                return true;
            constexpr int Terminals[]{0, 8, 9, 17, 18, 26, 27, 28, 29, 30, 31, 32, 33};
            for (int I : Terminals)
                if (Take(I, 1, [&] { return Unique(Terminals, 13); }))
                    return true;
        }
        std::array<int, 3> Suits{0, 9, 18};
        do {
            std::array<int, 16> Types{};
            for (int I = 0; I < 9; ++I)
                Types[I] = Suits[I % 3] + I;
            for (int I = 9; I < 16; ++I)
                Types[I] = 27 + I - 9;
            if (!Open && Unique(Types, 14))
                return true;
            bool Complete = true;
            for (int I = 0; I < 9; ++I) {
                const unsigned Bit = std::bit_floor(Copies[Types[I]]);
                Complete &= Bit != 0;
                Used |= Bit;
            }
            if (Complete && Regular(1 - Open))
                return true;
            Used = 0;
        } while (std::next_permutation(Suits.begin(), Suits.end()));
        return false;
    }
};
} // namespace

void TwoHandMatcher::Search(const FHand& Pool, std::optional<FTile> Ron, bool Draw,
                            const std::function<bool(MCRSelection)>& Visit) {
    if (Pool.PureHand.size() > 28 || Pool.Exposures.size() > 9)
        return;
    PoolSearch S{Visit};
    for (std::size_t I = 0; I < Pool.PureHand.size(); ++I) {
        const auto T = Pool.PureHand[I];
        if (T.Suit == TileSuit::Flower)
            continue;
        const auto Index = PoolSearch::Index(T);
        if (Index < 0 || Index >= 34)
            return;
        auto& Copies = S.Copies[Index];
        if (Draw && I + 1 == Pool.PureHand.size()) {
            S.Draw = 1u << I;
            S.Twins = Copies;
        }
        Copies |= 1u << I;
    }
    if (Ron) {
        S.Offered = 1u << Pool.PureHand.size();
        const auto Index = PoolSearch::Index(*Ron);
        if (Index < 0 || Index >= 34)
            return;
        S.Copies[Index] |= S.Offered;
    }
    int Available = 0;
    for (std::size_t I = 0; I < Pool.Exposures.size(); ++I)
        if (Pool.Exposures[I].Type != ExposureType::Flowers)
            Available |= 1 << I;
    for (int Mask = Available;; Mask = (Mask - 1) & Available) {
        const int Open = std::popcount(static_cast<unsigned>(Mask));
        S.Exposed = Mask;
        if (Open <= 4 && (S.Regular(4 - Open) || S.Special(Open)))
            return;
        if (!Mask)
            break;
    }
}
