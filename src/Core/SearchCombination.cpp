// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <set>
#include <unordered_set>
#include <queue>
#include "Core/SearchCombination.h"

std::strong_ordering Combination::operator<=>(const Combination& other) const {
    if (const auto Ordering = Type <=> other.Type; std::is_neq(Ordering)) {
        return Ordering;
    }
    if (const auto Ordering = std::lexicographical_compare_three_way(
            Tiles.begin(), Tiles.end(), other.Tiles.begin(), other.Tiles.end());
        std::is_neq(Ordering)) {
        return Ordering;
    }
    return Exposure <=> other.Exposure;
}

namespace {

// Every tile, exposure and pattern slot occupies one bit in its own mask.
constexpr std::size_t MaskBits = 32;
constexpr uint32 FullMask(std::size_t Size) {
    return Size == MaskBits ? ~uint32{0} : (uint32{1} << Size) - 1;
}

struct CombinationState {
    uint32_t PureHandMask = 0;
    uint32_t ExposureMask = 0;
    uint32_t CombinationMask = 0;
    std::vector<Combination> Combinations;

    bool operator==(const CombinationState& other) const {
        if (PureHandMask != other.PureHandMask || ExposureMask != other.ExposureMask ||
            CombinationMask != other.CombinationMask ||
            Combinations.size() != other.Combinations.size()) {
            return false;
        }
        for (std::size_t i = 0; i < Combinations.size(); ++i) {
            if (Combinations[i].Type != other.Combinations[i].Type ||
                Combinations[i].Exposure != other.Combinations[i].Exposure ||
                Combinations[i].Tiles.size() != other.Combinations[i].Tiles.size()) {
                return false;
            }
            for (std::size_t j = 0; j < Combinations[i].Tiles.size(); ++j) {
                if (!IsSameSuitRank(Combinations[i].Tiles[j], other.Combinations[i].Tiles[j])) {
                    return false;
                }
            }
        }
        return true;
    }
};

void HashCombine(std::size_t& Seed, int32 Val) {
    Seed ^= Val + 0x9e3779b9 + (Seed << 6) + (Seed >> 2);
}

} // namespace

template <>
struct std::hash<CombinationState> {
    std::size_t operator()(const CombinationState& Val) const noexcept {
        std::size_t Seed = 0;
        HashCombine(Seed, static_cast<int32>(Val.PureHandMask));
        HashCombine(Seed, static_cast<int32>(Val.ExposureMask));
        HashCombine(Seed, static_cast<int32>(Val.CombinationMask));
        HashCombine(Seed, static_cast<int32>(Val.Combinations.size()));
        for (const auto& Combination : Val.Combinations) {
            HashCombine(Seed, static_cast<int32>(Combination.Type));
            HashCombine(Seed, static_cast<int32>(Combination.Exposure));
            HashCombine(Seed, Combination.Tiles.size());
            for (const auto& Tile : Combination.Tiles) {
                HashCombine(Seed, static_cast<int32>(Tile.Suit));
                HashCombine(Seed, Tile.Rank);
                // Intentionally do not factor in Type
            }
        }
        return Seed;
    }
};

namespace {

int32 FindEndConsecutiveTiles(const CombinationState& NxtState, const FHand& Hand,
                              int32 StartIndex) {
    if (StartIndex == -1) {
        return -1;
    }

    for (std::size_t i = StartIndex; i < Hand.PureHand.size(); ++i) {
        if (!IsSameSuitRank(Hand.PureHand[i], Hand.PureHand[StartIndex])) {
            return i;
        }
    }
    return Hand.PureHand.size();
}

// This is a DFS as it tries all the ways to use the wilds (suited, ranked and full)
template <typename Func>
void ApplyWilds(const CombinationState& PrevState, const FHand& Hand, TileSuit Suit, int32 Rank,
                int32 NumWilds, Func AndThen, bool bAllPossibilities = false) {
    int32 SuitedWildsStart = -1;
    int32 RankedWildsStart = -1;
    int32 FullWildsStart = -1;
    for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
        if ((PrevState.PureHandMask & (uint32{1} << i)) != 0) {
            continue;
        }

        const auto& Tile = Hand.PureHand[i];
        if (Tile.Suit == Suit && Tile.Rank == -1) {
            if (SuitedWildsStart == -1) {
                SuitedWildsStart = i;
            }
        } else if (Tile.Suit == TileSuit::Wild && Tile.Rank == Rank) {
            if (RankedWildsStart == -1) {
                RankedWildsStart = i;
            }
        } else if (Tile.Suit == TileSuit::Wild && Tile.Rank == -1) {
            if (FullWildsStart == -1) {
                FullWildsStart = i;
            }
        }
    }
    // Do not allow ranked wilds for symbols
    if (!IsNumberedSuit(Suit)) {
        RankedWildsStart = -1;
    }

    const int32 NumSuitedWilds =
        FindEndConsecutiveTiles(PrevState, Hand, SuitedWildsStart) - SuitedWildsStart;
    const int32 NumRankedWilds =
        FindEndConsecutiveTiles(PrevState, Hand, RankedWildsStart) - RankedWildsStart;
    const int32 NumFullWilds =
        FindEndConsecutiveTiles(PrevState, Hand, FullWildsStart) - FullWildsStart;
    if (NumSuitedWilds + NumRankedWilds + NumFullWilds < NumWilds) {
        return;
    }

    auto State = PrevState;
    std::vector<FTile>* Tiles = nullptr;
    std::vector<FTile>* OriginalTiles = nullptr;
    if (!State.Combinations.empty()) {
        Tiles = &State.Combinations.back().Tiles;
        OriginalTiles = &State.Combinations.back().OriginalTiles;
    }

    const auto AddWilds = [&Hand, &State, Tiles, OriginalTiles, Suit, Rank](int32 Start,
                                                                            int32 End) {
        for (int32 i = Start; i < End; ++i) {
            State.PureHandMask |= uint32{1} << i;
            if (Tiles) {
                Tiles->emplace_back(FTile{
                    .Suit = Suit,
                    .Rank = Rank,
                    .Type = ToWildAssignedType(Hand.PureHand[i].Type),
                });
                OriginalTiles->emplace_back(Hand.PureHand[i]);
            }
        }
    };

    const auto TryWithNumFullWilds = [&AddWilds, &AndThen, &State, Tiles, OriginalTiles, NumWilds,
                                      FullWildsStart, SuitedWildsStart, RankedWildsStart,
                                      NumRankedWilds, NumSuitedWilds](int32 NumFullWildsToUse) {
        const uint32_t OldMask = State.PureHandMask;
        const int32 OldNumTiles = Tiles ? Tiles->size() : 0;
        const int32 OldNumOriginalTiles = OriginalTiles ? OriginalTiles->size() : 0;

        for (int32 NumSuitedWildsToUse = std::max(NumWilds - NumFullWildsToUse - NumRankedWilds, 0);
             NumSuitedWildsToUse <= std::min(NumSuitedWilds, NumWilds - NumFullWildsToUse);
             ++NumSuitedWildsToUse) {

            AddWilds(FullWildsStart, FullWildsStart + NumFullWildsToUse);
            AddWilds(SuitedWildsStart, SuitedWildsStart + NumSuitedWildsToUse);

            const int32 NumRankedWildsToUse = NumWilds - NumFullWildsToUse - NumSuitedWildsToUse;
            AddWilds(RankedWildsStart, RankedWildsStart + NumRankedWildsToUse);

            AndThen(State);

            State.PureHandMask = OldMask;
            if (Tiles) {
                Tiles->resize(OldNumTiles);
                OriginalTiles->resize(OldNumOriginalTiles);
            }
        }
    };
    const int32 MinNumFullWilds = std::max(NumWilds - NumSuitedWilds - NumRankedWilds, 0);
    if (bAllPossibilities) {
        for (int32 i = MinNumFullWilds; i <= std::min(NumFullWilds, NumWilds); ++i) {
            TryWithNumFullWilds(i);
        }
    } else {
        // It is always better to use specific wilds if possible rather than full wilds
        TryWithNumFullWilds(MinNumFullWilds);
    }
}

void FindMultiple(std::vector<CombinationState>& Out, int32 StartIndex,
                  const CombinationState& PrevState, const FHand& Hand, const FTile& StartTile,
                  CombinationType Type, int32 NumTiles) {
    // StartTile is the assigned value. Additional copies must match it naturally.
    int32 EndIndex = StartIndex + 1;
    while (EndIndex < StartIndex + NumTiles &&
           EndIndex < static_cast<int32>(Hand.PureHand.size()) &&
           IsSameSuitRank(Hand.PureHand[EndIndex], StartTile)) {
        ++EndIndex;
    }

    auto State = PrevState;
    for (int32 i = StartIndex; i < EndIndex; ++i) {
        State.PureHandMask |= uint32{1} << i;
    }
    auto& Meld = State.Combinations.emplace_back(Combination{
        .Type = Type,
        .OriginalTiles = {Hand.PureHand.begin() + StartIndex, Hand.PureHand.begin() + EndIndex},
    });
    Meld.Tiles = Meld.OriginalTiles;
    Meld.Tiles.front() = StartTile;

    if (EndIndex - StartIndex >= NumTiles) {
        Out.emplace_back(std::move(State));
        return;
    }

    ApplyWilds(State, Hand, StartTile.Suit, StartTile.Rank, NumTiles - EndIndex + StartIndex,
               [&Out](const CombinationState& State) { Out.emplace_back(State); });
}

void FindChow(std::vector<CombinationState>& Out, std::size_t StartIndex,
              const CombinationState& PrevState, const FHand& Hand, const FTile& StartTile,
              int32 NumTiles = 3) {
    const auto Suit = StartTile.Suit;
    if (!IsNumberedSuit(Suit)) {
        return;
    }
    auto State = PrevState;
    State.Combinations.emplace_back(Combination{
        .Type = CombinationType::Chow,
    });

    // Reserve the starting tile before filling lower ranks with other wilds.
    State.PureHandMask |= uint32{1} << StartIndex;
    for (int32 StartRank = std::max(StartTile.Rank - NumTiles + 1, 1);
         StartRank <= std::min(StartTile.Rank, 10 - NumTiles); ++StartRank) {

        // Find a tile for the given rank, either as the actual tile or from a wild
        // This is a DFS
        const std::function<void(const CombinationState&, int32, std::size_t)> FindRank =
            [&Out, &Hand, &StartTile, StartIndex, Suit, NumTiles,
             &FindRank](const CombinationState& CurState, int32 CurRank, std::size_t HandIdx) {
                if (CurState.Combinations.back().Tiles.size() >=
                    static_cast<std::size_t>(NumTiles)) {
                    Out.emplace_back(CurState);
                    return;
                }

                if (HandIdx < Hand.PureHand.size()) {
                    const auto& Tile = HandIdx == StartIndex ? StartTile : Hand.PureHand[HandIdx];
                    if (Tile.Suit == Suit && Tile.Rank == CurRank) {
                        auto NxtState = CurState;
                        NxtState.PureHandMask |= uint32{1} << HandIdx;
                        NxtState.Combinations.back().Tiles.emplace_back(Tile);
                        NxtState.Combinations.back().OriginalTiles.emplace_back(
                            Hand.PureHand[HandIdx]);
                        while (HandIdx < Hand.PureHand.size() &&
                               (Hand.PureHand[HandIdx].Rank <= CurRank ||
                                (NxtState.PureHandMask & (uint32{1} << HandIdx)))) {
                            ++HandIdx;
                        }
                        FindRank(NxtState, CurRank + 1, HandIdx);
                        return;
                    }
                }

                ApplyWilds(CurState, Hand, Suit, CurRank, 1,
                           [&FindRank, CurRank, HandIdx](const CombinationState& NxtState) {
                               FindRank(NxtState, CurRank + 1, HandIdx);
                           });
            };
        FindRank(State, StartRank, StartIndex);
    }
}

static bool IsExposureTypeCompatible(ExposureType Exposure, CombinationType Type) {
    switch (Type) {
    case CombinationType::ChowPungKong:
        return Exposure == ExposureType::Chow || Exposure == ExposureType::Pung ||
               Exposure == ExposureType::OpenKong || Exposure == ExposureType::SemiOpenKong ||
               Exposure == ExposureType::ConcealedKong;
    case CombinationType::Chow:
        return Exposure == ExposureType::Chow;
    case CombinationType::Pung:
        return Exposure == ExposureType::Pung;
    case CombinationType::Kong:
        return Exposure == ExposureType::OpenKong || Exposure == ExposureType::SemiOpenKong ||
               Exposure == ExposureType::ConcealedKong;
    case CombinationType::PungKong:
        return Exposure == ExposureType::Pung || Exposure == ExposureType::OpenKong ||
               Exposure == ExposureType::SemiOpenKong || Exposure == ExposureType::ConcealedKong;
    case CombinationType::Quint:
        return Exposure == ExposureType::Quint;
    case CombinationType::Sextet:
        return Exposure == ExposureType::Sextet;
    default:
        return false;
    }
}

static CombinationType GetActualCombinationType(ExposureType Exposure, CombinationType Type) {
    if (Type != CombinationType::PungKong && Type != CombinationType::ChowPungKong) {
        return Type;
    }
    if (Exposure == ExposureType::Chow) {
        return CombinationType::Chow;
    } else if (Exposure == ExposureType::Pung) {
        return CombinationType::Pung;
    } else {
        return CombinationType::Kong;
    }
}

// Try to apply the first exposure to this combination type.
void FindExposure(std::vector<CombinationState>& Out, const CombinationState& PrevState,
                  const FHand& Hand, CombinationType Type) {
    for (std::size_t i = 0; i < Hand.Exposures.size(); ++i) {
        if ((PrevState.ExposureMask & (uint32{1} << i)) == 0) {
            if (IsExposureTypeCompatible(Hand.Exposures[i].Type, Type)) {
                auto State = PrevState;
                State.ExposureMask |= uint32{1} << i;
                State.Combinations.emplace_back(Combination{
                    .Type = GetActualCombinationType(Hand.Exposures[i].Type, Type),
                    .Exposure = Hand.Exposures[i].Type,
                    .ExposureIdx = static_cast<int32>(i),
                    .Tiles = Hand.Exposures[i].Tiles,
                    .OriginalTiles = Hand.Exposures[i].OriginalTiles,
                });
                Out.emplace_back(std::move(State));
            }
            break;
        }
    }
}

void FindSuccessorStates(std::vector<CombinationState>& Out, const CombinationState& State,
                         const FHand& Hand, const std::vector<FTile>& AllTiles,
                         CombinationType Type) {
    if (State.PureHandMask == FullMask(Hand.PureHand.size())) {
        FindExposure(Out, State, Hand, Type);
    } else {
        int32 StartIndex = -1;
        for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
            if ((State.PureHandMask & (uint32{1} << i)) == 0) {
                StartIndex = i;
                break;
            }
        }

        const auto FindInPureHand = [&](const FTile& StartTile) {
            switch (Type) {
            case CombinationType::ChowPungKong:
                FindChow(Out, StartIndex, State, Hand, StartTile);
                FindMultiple(Out, StartIndex, State, Hand, StartTile, CombinationType::Pung, 3);
                break;
            case CombinationType::Chow:
                FindChow(Out, StartIndex, State, Hand, StartTile);
                break;
            case CombinationType::Pung:
            case CombinationType::PungKong:
                FindMultiple(Out, StartIndex, State, Hand, StartTile, CombinationType::Pung, 3);
                break;
            case CombinationType::Pair:
                FindMultiple(Out, StartIndex, State, Hand, StartTile, Type, 2);
                break;
            case CombinationType::Single:
                FindMultiple(Out, StartIndex, State, Hand, StartTile, Type, 1);
                break;
            case CombinationType::Kong:
                FindMultiple(Out, StartIndex, State, Hand, StartTile, Type, 4);
                break;
            case CombinationType::Quint:
                FindMultiple(Out, StartIndex, State, Hand, StartTile, Type, 5);
                break;
            case CombinationType::Sextet:
                FindMultiple(Out, StartIndex, State, Hand, StartTile, Type, 6);
                break;
            default:
                break;
            }
        };

        const auto& Tile = Hand.PureHand[StartIndex];
        if (Tile.Rank == -1 || Tile.Suit == TileSuit::Wild) {
            for (auto Target : AllTiles) {
                if (CanRepresent(Tile, Target)) {
                    Target.Type = ToWildAssignedType(Tile.Type);
                    FindInPureHand(Target);
                }
            }
        } else {
            FindInPureHand(Tile);
        }
    }
}

std::vector<CombinationState> FindSuccessorStates(
    const CombinationState& CurState, const FHand& Hand, const CombinationPattern& Pattern,
    const std::vector<FTile>& AllTiles, bool DisallowIdenticalPairs, int32 LimitNumSameTiles) {
    std::vector<CombinationState> Out;
    std::array<bool, static_cast<std::size_t>(CombinationType::Count)> Visited = {};
    auto State = CurState;
    for (std::size_t i = 0; i < Pattern.size(); ++i) {
        if ((CurState.CombinationMask & (uint32{1} << i)) == 0) {
            if (!Visited[static_cast<std::size_t>(Pattern[i])]) {
                Visited[static_cast<std::size_t>(Pattern[i])] = 1;

                State.CombinationMask |= uint32{1} << i;
                FindSuccessorStates(Out, State, Hand, AllTiles, Pattern[i]);
                State.CombinationMask ^= uint32{1} << i;
            }
        }
    }

    if (!DisallowIdenticalPairs && LimitNumSameTiles == -1) {
        return Out;
    }

    // Filter out states with identical pairs
    std::vector<CombinationState> NewOut;
    NewOut.reserve(Out.size());

    for (auto& NxtState : Out) {
        bool HasDuplicatePairs = false;

        std::set<FTile> ExistingPairs;
        std::map<FTile, int32> TileNum;
        for (const auto& Combination : NxtState.Combinations) {
            for (const auto& Tile : Combination.Tiles) {
                if (Tile.Type == TileType::Virtual) {
                    continue;
                }
                const FTile It{.Suit = Tile.Suit, .Rank = Tile.Rank};
                ++TileNum[It];
            }
            if (Combination.Type == CombinationType::Pair) {
                const FTile Tile{
                    .Suit = Combination.Tiles[0].Suit,
                    .Rank = Combination.Tiles[0].Rank,
                };
                if (DisallowIdenticalPairs && ExistingPairs.count(Tile)) {
                    HasDuplicatePairs = true;
                }
                ExistingPairs.emplace(Tile);
            }
        }

        bool ExceedsTileLimit = false;
        for (const auto& [Tile, Num] : TileNum) {
            if (LimitNumSameTiles != -1 && Num > LimitNumSameTiles) {
                ExceedsTileLimit = true;
                break;
            }
        }

        if (!HasDuplicatePairs && !ExceedsTileLimit) {
            NewOut.emplace_back(std::move(NxtState));
        }
    }
    return NewOut;
}

template <typename Func>
bool ReassignMultiple(const CombinationState& PrevState, const FTile& Tile, const FHand& Hand,
                      int32 NumTiles, bool bAllPossibilities, Func AndThen) {
    int32 StartIndex = 0;
    for (; static_cast<std::size_t>(StartIndex) < Hand.PureHand.size(); ++StartIndex) {
        if (IsSameSuitRank(Hand.PureHand[StartIndex], Tile) &&
            (PrevState.PureHandMask & (uint32{1} << StartIndex)) == 0) {
            break;
        }
    }
    if (static_cast<std::size_t>(StartIndex) >= Hand.PureHand.size() ||
        !IsSameSuitRank(Hand.PureHand[StartIndex], Tile)) {
        StartIndex = -1;
    }
    const auto EndIndex =
        std::min(FindEndConsecutiveTiles(PrevState, Hand, StartIndex), StartIndex + NumTiles);

    bool ShouldStop = false;
    const auto TryWithNumRealTiles = [&](int32 NumRealTiles) {
        auto State = PrevState;
        for (int32 i = StartIndex; i < StartIndex + NumRealTiles; ++i) {
            State.PureHandMask |= uint32{1} << i;
        }
        auto& OriginalTiles = State.Combinations.back().OriginalTiles;
        if (NumRealTiles > 0) {
            const auto Begin = Hand.PureHand.begin() + StartIndex;
            OriginalTiles.insert(OriginalTiles.end(), Begin, Begin + NumRealTiles);
        }
        const int32 NumWilds = NumTiles - NumRealTiles;
        if (NumWilds == 0) {
            ShouldStop = AndThen(State);
        } else {
            ApplyWilds(
                State, Hand, Tile.Suit, Tile.Rank, NumWilds,
                [&ShouldStop, &AndThen](const CombinationState& State) {
                    if (!ShouldStop) {
                        ShouldStop = AndThen(State);
                    }
                },
                bAllPossibilities);
        }
    };
    if (bAllPossibilities) {
        const int32 NumRealTilesPresent = EndIndex - StartIndex;
        for (int32 NumRealTiles = 0; NumRealTiles <= NumRealTilesPresent; ++NumRealTiles) {
            TryWithNumRealTiles(NumRealTiles);
            if (ShouldStop) {
                return true;
            }
        }
    } else {
        TryWithNumRealTiles(EndIndex - StartIndex);
    }
    return ShouldStop;
}

// Hand contains only the tiles still available for assignment. Any prefilled
// OriginalTiles entry already has its physical tile reserved by the caller.
std::vector<std::vector<Combination>> ReassignPureHandTiles(
    const std::vector<Combination>& Combinations, const FHand& Hand, bool bExitEarly,
    bool bAllPossibilities) {
    CombinationState State{.Combinations = {Combination{}}};

    std::vector<FTile> TilesToAssign;
    for (const auto& Combination : Combinations) {
        for (std::size_t i = 0; i < Combination.Tiles.size(); ++i) {
            if (i >= Combination.OriginalTiles.size() || Combination.OriginalTiles[i].Rank == 0) {
                TilesToAssign.emplace_back(
                    FTile{.Suit = Combination.Tiles[i].Suit, .Rank = Combination.Tiles[i].Rank});
            }
        }
    }
    std::sort(TilesToAssign.begin(), TilesToAssign.end());

    std::vector<std::tuple<FTile, std::size_t>> TilesCounts;
    std::map<FTile, std::size_t> TilesIndices;
    std::size_t LastIndex = 0;
    for (std::size_t Index = 1; Index <= TilesToAssign.size(); ++Index) {
        if (Index != TilesToAssign.size() && TilesToAssign[Index] == TilesToAssign[Index - 1]) {
            continue;
        }
        const auto& Tile = TilesToAssign[Index - 1];
        const auto Count = Index - LastIndex;
        TilesCounts.emplace_back(Tile, Count);
        TilesIndices.emplace(Tile, LastIndex);
        LastIndex = Index;
    }

    std::vector<CombinationState> FinalStates = {};
    const std::function<bool(const CombinationState&, std::size_t)> ProcessTileType =
        [bExitEarly, bAllPossibilities, &FinalStates, &TilesCounts, &Hand,
         &ProcessTileType](const CombinationState& State, std::size_t TileTypeIdx) {
            if (TileTypeIdx >= TilesCounts.size()) {
                FinalStates.emplace_back(State);
                return bExitEarly;
            }

            const auto& [Tile, Count] = TilesCounts[TileTypeIdx];
            return ReassignMultiple(State, Tile, Hand, Count, bAllPossibilities,
                                    [bExitEarly, &FinalStates, &ProcessTileType,
                                     TileTypeIdx](const CombinationState& NxtState) {
                                        if (bExitEarly && !FinalStates.empty()) {
                                            return true;
                                        }
                                        return ProcessTileType(NxtState, TileTypeIdx + 1);
                                    });
        };
    ProcessTileType(State, 0);

    if (FinalStates.empty()) {
        return {};
    }
    std::vector<std::vector<Combination>> Out;
    for (const auto& FinalState : FinalStates) {
        auto CurTileIndices = TilesIndices;
        const auto& ReassignedTiles = FinalState.Combinations[0].OriginalTiles;

        auto NewCombinations = Combinations;
        for (auto& Combination : NewCombinations) {
            if (Combination.Exposure != ExposureType::None) {
                continue;
            }

            Combination.OriginalTiles.resize(Combination.Tiles.size());
            for (std::size_t i = 0; i < Combination.Tiles.size(); ++i) {
                if (Combination.OriginalTiles[i].Rank != 0) {
                    Combination.Exposure = ExposureType::Win;
                } else {
                    const FTile Tile{Combination.Tiles[i].Suit, Combination.Tiles[i].Rank};
                    Combination.OriginalTiles[i] = ReassignedTiles[CurTileIndices[Tile]++];
                }
                // The winning tile may have moved between two sets of the
                // same rank. Its red, transparent and wild flags move with it.
                if (Combination.OriginalTiles[i].Rank == -1 ||
                    Combination.OriginalTiles[i].Suit == TileSuit::Wild) {
                    Combination.Tiles[i].Type =
                        ToWildAssignedType(Combination.OriginalTiles[i].Type);
                } else {
                    Combination.Tiles[i].Type = Combination.OriginalTiles[i].Type;
                }
            }
        }
        Out.emplace_back(std::move(NewCombinations));
    }
    return Out;
}

void FindReassignments(std::vector<CombinationSearchResult>& Out,
                       std::vector<Combination> Combinations,
                       const std::optional<FTile>& LastTile) {
    if (!LastTile.has_value()) {
        Out.emplace_back(CombinationSearchResult{
            .Combinations = std::move(Combinations),
        });
        return;
    }

    std::vector<Combination> PureCombinations;
    std::vector<Combination> ExposureCombinations;
    for (const auto& Combination : Combinations) {
        if (Combination.Exposure == ExposureType::None) {
            PureCombinations.emplace_back(Combination);
        } else {
            ExposureCombinations.emplace_back(Combination);
        }
    }

    FHand PureHand;
    for (auto& Combination : PureCombinations) {
        PureHand.PureHand.insert(PureHand.PureHand.end(), Combination.OriginalTiles.begin(),
                                 Combination.OriginalTiles.end());
        Combination.OriginalTiles.clear();
    }
    // Reserve the exact physical winner before matching the rest. Leaving a
    // hole in an equal-rank run could consume that tile a second time.
    if (!EraseSingle(PureHand.PureHand, *LastTile))
        return;
    SortHand(PureHand);

    for (std::size_t CombIdx = 0; CombIdx < PureCombinations.size(); ++CombIdx) {
        if (CombIdx != 0) {
            if (PureCombinations[CombIdx].Type == PureCombinations[CombIdx - 1].Type &&
                PureCombinations[CombIdx].Tiles.size() ==
                    PureCombinations[CombIdx - 1].Tiles.size()) {

                bool SameAsPrevious = true;
                for (std::size_t i = 0; i < PureCombinations[CombIdx].Tiles.size(); ++i) {
                    const auto& Tile = PureCombinations[CombIdx].Tiles[i];
                    const auto& PrevTile = PureCombinations[CombIdx - 1].Tiles[i];
                    if (!IsSameSuitRank(Tile, PrevTile)) {
                        SameAsPrevious = false;
                        break;
                    }
                }
                if (SameAsPrevious) {
                    continue;
                }
            }
        }

        auto& Combination = PureCombinations[CombIdx];
        auto& OriginalTiles = Combination.OriginalTiles;
        for (std::size_t TileIdx = 0; TileIdx < Combination.Tiles.size(); ++TileIdx) {
            // Same as previous tile (i.e. combination is a multiple), does not make sense
            // to try every position
            if (TileIdx != 0 &&
                IsSameSuitRank(Combination.Tiles[TileIdx], Combination.Tiles[TileIdx - 1])) {
                continue;
            }
            if (!CanRepresent(*LastTile, Combination.Tiles[TileIdx])) {
                continue;
            }
            OriginalTiles.clear();
            OriginalTiles.resize(Combination.Tiles.size());
            OriginalTiles[TileIdx] = *LastTile;

            if (auto Result = ReassignPureHandTiles(PureCombinations, PureHand, true, false);
                !Result.empty()) {
                auto& NewPureCombinations = Result[0];
                NewPureCombinations.insert(NewPureCombinations.end(), ExposureCombinations.begin(),
                                           ExposureCombinations.end());
                std::sort(NewPureCombinations.begin(), NewPureCombinations.end());
                Out.emplace_back(CombinationSearchResult{
                    .Combinations = std::move(NewPureCombinations),
                    .LastTileIndexInCombination = static_cast<int32>(TileIdx),
                });
            }
        }
        OriginalTiles.clear();
    }
}

} // namespace

std::vector<CombinationSearchResult> SearchCombinations(
    const FHand& Hand, const CombinationPattern& Pattern, const std::vector<FTile>& AllTiles,
    const std::optional<FTile>& LastTile, bool EarlyReturn, bool DisallowIdenticalPairs,
    int32 LimitNumSameTiles) {
    if (Hand.PureHand.size() > MaskBits || Hand.Exposures.size() > MaskBits ||
        Pattern.size() > MaskBits ||
        std::any_of(Pattern.begin(), Pattern.end(), [](CombinationType T) {
            return !IsValidEnumValue<CombinationType>(static_cast<int32>(T));
        }))
        return {};
    std::vector<CombinationSearchResult> Result;

    std::queue<CombinationState> Queue;
    std::unordered_set<CombinationState> Visited;
    auto& Initial = Queue.emplace();
    for (std::size_t i = 0; i < Hand.Exposures.size(); ++i) {
        if (Hand.Exposures[i].Type == ExposureType::Flowers)
            Initial.ExposureMask |= uint32{1} << i;
    }
    while (!Queue.empty()) {
        auto State = std::move(Queue.front());
        Queue.pop();
        if (State.PureHandMask == FullMask(Hand.PureHand.size()) &&
            State.ExposureMask == FullMask(Hand.Exposures.size())) {
            if (State.CombinationMask != FullMask(Pattern.size())) {
                continue;
            }
            FindReassignments(Result, std::move(State.Combinations), LastTile);
            if (EarlyReturn && !Result.empty()) {
                Result.resize(1);
                return Result;
            }
        } else {
            auto NxtStates = FindSuccessorStates(State, Hand, Pattern, AllTiles,
                                                 DisallowIdenticalPairs, LimitNumSameTiles);
            for (auto& NxtState : NxtStates) {
                std::sort(NxtState.Combinations.begin(), NxtState.Combinations.end());
                if (!Visited.count(NxtState)) {
                    Visited.emplace(NxtState);
                    Queue.emplace(std::move(NxtState));
                }
            }
        }
    }

    return Result;
}

FourteenCardinalResults SearchFourteenCardinals(const FHand& OrigHand,
                                                const std::optional<FTile>& LastTile) {

    if (OrigHand.PureHand.size() != 14 ||
        std::any_of(OrigHand.Exposures.begin(), OrigHand.Exposures.end(),
                    [](const auto& E) { return E.Type != ExposureType::Flowers; }))
        return FourteenCardinalResults::None;
    static const auto Cardinals = ParseTilesSpec("19m19s19p1234567z");
    if (LastTile) {
        // First try to parse it so that it waits on thirteen tiles
        FTile TargetCardinal{};
        // I like the symbol tiles better so prefer to interpret it that way
        int32 Idx = Cardinals.size() - 1;
        for (; Idx >= 0; --Idx) {
            if (CanRepresent(*LastTile, Cardinals[Idx])) {
                TargetCardinal = Cardinals[Idx];
                break;
            }
        }
        if (TargetCardinal.Rank == 0) {
            return FourteenCardinalResults::None;
        }
        if (LastTile->Rank == -1 || LastTile->Suit == TileSuit::Wild) {
            TargetCardinal.Type = ToWildAssignedType(LastTile->Type);
        } else {
            TargetCardinal.Type = LastTile->Type;
        }

        auto Hand = OrigHand;
        if (!EraseSingle(Hand.PureHand, *LastTile))
            return FourteenCardinalResults::None;
        auto Result = ReassignPureHandTiles({Combination{
                                                .Type = CombinationType::None,
                                                .Tiles = Cardinals,
                                            }},
                                            Hand, true, false);
        if (!Result.empty()) {
            return FourteenCardinalResults::Pure;
        }
    }

    // Otherwise, try `normal' fourteen cardinals
    // I like the symbol tiles better so prefer to interpret it that way
    int32 Idx = Cardinals.size() - 1;
    for (; Idx >= 0; --Idx) {
        Combination Comb{
            .Type = CombinationType::None,
            .Tiles = Cardinals,
        };
        Comb.Tiles.insert(Comb.Tiles.begin() + Idx, Cardinals[Idx]);
        if (auto Result = ReassignPureHandTiles({std::move(Comb)}, OrigHand, true, false);
            !Result.empty()) {
            return FourteenCardinalResults::Regular;
        }
    }
    return FourteenCardinalResults::None;
}

namespace {

void FindCallsByTargetTiles(std::vector<AllowedCall>& Out, const FHand& Hand,
                            const std::vector<FTile>& TargetTiles, const FTile& CalledOriginalTile,
                            int32 CalledTileIndex, const FTile& FirstTile) {
    const auto Assignments = ReassignPureHandTiles({Combination{
                                                       .Type = CombinationType::None,
                                                       .Tiles = TargetTiles,
                                                   }},
                                                   Hand, false, true);
    for (auto& Assignment : Assignments) {
        auto Tiles = std::move(Assignment[0].OriginalTiles);
        if (CalledTileIndex != -1) {
            Tiles.insert(Tiles.begin() + CalledTileIndex, CalledOriginalTile);
        }
        Out.emplace_back(AllowedCall{
            .Tiles = std::move(Tiles),
            .CalledTileIndex = CalledTileIndex,
            .FirstTile = FirstTile,
        });
    }
}

std::vector<AllowedCall> FindCallsMultiple(const FHand& Hand, const FTile& TileToCall,
                                           const FTile& OriginalTile, int32 NumTiles,
                                           bool bIncludeTileToCall = true) {
    std::vector<AllowedCall> Out;
    FindCallsByTargetTiles(Out, Hand, std::vector<FTile>(NumTiles - 1, TileToCall), OriginalTile,
                           bIncludeTileToCall ? NumTiles - 1 : -1, TileToCall);
    return Out;
}

std::vector<AllowedCall> FindCallsChow(const FHand& Hand, const FTile& TileToCall,
                                       const FTile& OriginalTile, std::size_t NumTiles = 3) {
    const auto Suit = TileToCall.Suit;
    if (!IsNumberedSuit(Suit)) {
        return {};
    }

    std::vector<AllowedCall> Out;
    for (int32 StartRank = std::max(TileToCall.Rank - static_cast<int32>(NumTiles) + 1, 1);
         StartRank <= std::min(TileToCall.Rank, 10 - static_cast<int32>(NumTiles)); ++StartRank) {

        std::vector<FTile> TargetTiles;
        for (int32 Rank = StartRank; Rank < StartRank + static_cast<int32>(NumTiles); ++Rank) {
            if (Rank != TileToCall.Rank) {
                TargetTiles.emplace_back(FTile{TileToCall.Suit, Rank});
            }
        }
        FindCallsByTargetTiles(Out, Hand, TargetTiles, OriginalTile, TileToCall.Rank - StartRank,
                               FTile{TileToCall.Suit, StartRank});
    }
    return Out;
}

} // namespace

std::vector<AllowedCall> FindCalls(const FHand& Hand, const FTile& Tile, ExposureType Type,
                                   const std::vector<FTile>& AllTiles) {
    if (Hand.PureHand.size() > MaskBits)
        return {};
    const auto FindCallsImpl = [&](const FTile& TileToCall) -> std::vector<AllowedCall> {
        switch (Type) {
        case ExposureType::Chow:
            return FindCallsChow(Hand, TileToCall, Tile);
        case ExposureType::Pung:
            return FindCallsMultiple(Hand, TileToCall, Tile, 3);
        case ExposureType::OpenKong:
            return FindCallsMultiple(Hand, TileToCall, Tile, 4);
        case ExposureType::ConcealedKong:
            return FindCallsMultiple(Hand, TileToCall, Tile, 5, false);
        case ExposureType::Quint:
            return FindCallsMultiple(Hand, TileToCall, Tile, 5);
        case ExposureType::Sextet:
            return FindCallsMultiple(Hand, TileToCall, Tile, 6);
        default:
            return {};
        }
    };

    if (Tile.Rank != -1 && Tile.Suit != TileSuit::Wild) {
        return FindCallsImpl(Tile);
    }

    std::vector<AllowedCall> Out;
    for (const auto& AssignTile : AllTiles) {
        if (!CanRepresent(Tile, AssignTile)) {
            continue;
        }

        auto Calls = FindCallsImpl(AssignTile);
        Out.insert(Out.end(), std::make_move_iterator(Calls.begin()),
                   std::make_move_iterator(Calls.end()));
    }
    std::sort(Out.begin(), Out.end(), [](const AllowedCall& A, const AllowedCall& B) {
        if (A.FirstTile < B.FirstTile) {
            return true;
        }
        if (A.FirstTile > B.FirstTile) {
            return false;
        }
        // Intentionally do not care about CalledTileIndex - if the original tiles
        // are the same, so be it

        assert(A.Tiles.size() == B.Tiles.size());
        return std::lexicographical_compare(A.Tiles.begin(), A.Tiles.end(), B.Tiles.begin(),
                                            B.Tiles.end());
    });
    Out.erase(std::unique(Out.begin(), Out.end(),
                          [](const AllowedCall& A, const AllowedCall& B) {
                              if (A.FirstTile != B.FirstTile) {
                                  return false;
                              }
                              if (A.Tiles.size() != B.Tiles.size()) {
                                  return false;
                              }
                              for (std::size_t i = 0; i < A.Tiles.size(); ++i) {
                                  if (!IsSameSuitRank(A.Tiles[i], B.Tiles[i])) {
                                      return false;
                                  }
                              }
                              return true;
                          }),
              Out.end());
    return Out;
}

void SortHand(FHand& Hand) {
    // This will end up with
    // Normal Tiles - Ranked Wilds (123w, etc) - Suited Wilds (WWmWWs, etc) - Full Wilds (Ww)
    auto SuitedWildsIt = std::partition(Hand.PureHand.begin(), Hand.PureHand.end(),
                                        [](const FTile& Tile) { return Tile.Rank != -1; });
    std::sort(Hand.PureHand.begin(), SuitedWildsIt);
    std::sort(SuitedWildsIt, Hand.PureHand.end());
}
