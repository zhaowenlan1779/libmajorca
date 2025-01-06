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
        if ((PrevState.PureHandMask & (1 << i)) != 0) {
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
    if (Suit != TileSuit::Characters && Suit != TileSuit::Bamboos && Suit != TileSuit::Dots) {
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
            State.PureHandMask |= 1 << i;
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
                  const CombinationState& PrevState, const FHand& Hand, CombinationType Type,
                  int32 NumTiles) {
    const auto EndIndex =
        std::min(FindEndConsecutiveTiles(PrevState, Hand, StartIndex), StartIndex + NumTiles);

    auto State = PrevState;
    for (int32 i = StartIndex; i < EndIndex; ++i) {
        State.PureHandMask |= 1 << i;
    }
    State.Combinations.emplace_back(Combination{
        .Type = Type,
        .Tiles = {Hand.PureHand.begin() + StartIndex, Hand.PureHand.begin() + EndIndex},
        .OriginalTiles = {Hand.PureHand.begin() + StartIndex, Hand.PureHand.begin() + EndIndex},
    });

    if (EndIndex - StartIndex >= NumTiles) {
        Out.emplace_back(std::move(State));
        return;
    }

    const auto& SelfTile = Hand.PureHand[StartIndex];
    ApplyWilds(State, Hand, SelfTile.Suit, SelfTile.Rank, NumTiles - EndIndex + StartIndex,
               [&Out](const CombinationState& State) { Out.emplace_back(State); });
}

void FindChow(std::vector<CombinationState>& Out, int32 StartIndex,
              const CombinationState& PrevState, const FHand& Hand, CombinationType Type,
              int32 NumTiles = 3) {
    const auto Suit = Hand.PureHand[StartIndex].Suit;
    if (Suit == TileSuit::Symbols || Suit == TileSuit::Flower) {
        // No Chows allowed on symbols or flowers
        return;
    }
    auto State = PrevState;
    State.Combinations.emplace_back(Combination{
        .Type = CombinationType::Chow,
    });

    for (int32 StartRank = std::max(Hand.PureHand[StartIndex].Rank - NumTiles + 1, 1);
         StartRank <= std::min(Hand.PureHand[StartIndex].Rank, 10 - NumTiles); ++StartRank) {

        // Find a tile for the given rank, either as the actual tile or from a wild
        // This is a DFS
        const std::function<void(const CombinationState&, int32, std::size_t)> FindRank =
            [&Out, &Hand, Suit, NumTiles, &FindRank](const CombinationState& CurState,
                                                     int32 CurRank, std::size_t HandIdx) {
                if (CurState.Combinations.back().Tiles.size() >=
                    static_cast<std::size_t>(NumTiles)) {
                    Out.emplace_back(CurState);
                    return;
                }

                if (HandIdx < Hand.PureHand.size() && Hand.PureHand[HandIdx].Suit == Suit &&
                    Hand.PureHand[HandIdx].Rank == CurRank) {
                    auto NxtState = CurState;
                    NxtState.PureHandMask |= 1 << HandIdx;
                    NxtState.Combinations.back().Tiles.emplace_back(Hand.PureHand[HandIdx]);
                    NxtState.Combinations.back().OriginalTiles.emplace_back(Hand.PureHand[HandIdx]);
                    while (HandIdx < Hand.PureHand.size() &&
                           (Hand.PureHand[HandIdx].Rank <= CurRank ||
                            (NxtState.PureHandMask & (1 << HandIdx)))) {
                        ++HandIdx;
                    }
                    FindRank(NxtState, CurRank + 1, HandIdx);
                    return;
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
    case CombinationType::Pair:
        return false;
    default:
        assert(false);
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
        if ((PrevState.ExposureMask & (1 << i)) == 0) {
            if (IsExposureTypeCompatible(Hand.Exposures[i].Type, Type)) {
                auto State = PrevState;
                State.ExposureMask |= 1 << i;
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
    if (State.PureHandMask == (uint32{1} << Hand.PureHand.size()) - 1) {
        FindExposure(Out, State, Hand, Type);
    } else {
        int32 StartIndex = -1;
        for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
            if ((State.PureHandMask & (1 << i)) == 0) {
                StartIndex = i;
                break;
            }
        }

        const auto FindInPureHand = [&](const FHand& NxtHand) {
            switch (Type) {
            case CombinationType::ChowPungKong:
                FindChow(Out, StartIndex, State, NxtHand, CombinationType::Chow);
                FindMultiple(Out, StartIndex, State, NxtHand, CombinationType::Pung, 3);
                break;
            case CombinationType::Chow:
                FindChow(Out, StartIndex, State, NxtHand, Type);
                break;
            case CombinationType::Pung:
            case CombinationType::PungKong:
                FindMultiple(Out, StartIndex, State, NxtHand, CombinationType::Pung, 3);
                break;
            case CombinationType::Pair:
                FindMultiple(Out, StartIndex, State, NxtHand, Type, 2);
                break;
            case CombinationType::Single:
                FindMultiple(Out, StartIndex, State, NxtHand, Type, 1);
                break;
            case CombinationType::Kong:
                FindMultiple(Out, StartIndex, State, NxtHand, Type, 4);
                break;
            case CombinationType::Quint:
                FindMultiple(Out, StartIndex, State, NxtHand, Type, 5);
                break;
            case CombinationType::Sextet:
                FindMultiple(Out, StartIndex, State, NxtHand, Type, 6);
                break;
            default:
                break;
            }
        };

        if (Hand.PureHand[StartIndex].Rank == -1 ||
            Hand.PureHand[StartIndex].Suit == TileSuit::Wild) {
            auto AssignedHand = Hand;
            const auto& Tile = Hand.PureHand[StartIndex];
            for (const auto& AssignTile : AllTiles) {
                if (!CanRepresent(Tile, AssignTile)) {
                    continue;
                }
                AssignedHand.PureHand[StartIndex] = AssignTile;
                AssignedHand.PureHand[StartIndex].Type = TileType::WildAssigned;
                FindInPureHand(AssignedHand);
            }
        } else {
            FindInPureHand(Hand);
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
        if ((CurState.CombinationMask & (1 << i)) == 0) {
            if (!Visited[static_cast<std::size_t>(Pattern[i])]) {
                Visited[static_cast<std::size_t>(Pattern[i])] = 1;

                State.CombinationMask |= 1 << i;
                FindSuccessorStates(Out, State, Hand, AllTiles, Pattern[i]);
                State.CombinationMask ^= 1 << i;
            }
        }
    }

    if (!DisallowIdenticalPairs) {
        return Out;
    }

    // Filter out states with identical pairs
    std::vector<CombinationState> NewOut;
    NewOut.reserve(Out.size());

    for (auto& NxtState : Out) {
        bool HasDuplicatePairs = false;

        std::set<FTile> ExistingPairs;
        std::map<FTile, int32> TileNum;
        std::set<FTile> TilesWithWildAssigned;
        for (const auto& Combination : NxtState.Combinations) {
            for (const auto& Tile : Combination.Tiles) {
                FTile It{.Suit = Tile.Suit, .Rank = Tile.Rank};
                ++TileNum[It];
                if (IsWildAssigned(Tile.Type)) {
                    TilesWithWildAssigned.emplace(It);
                }
            }
            if (Combination.Type != CombinationType::Pair) {
                continue;
            }
            const FTile Tile{
                .Suit = Combination.Tiles[0].Suit,
                .Rank = Combination.Tiles[0].Rank,
            };
            if (ExistingPairs.count(Tile)) {
                HasDuplicatePairs = true;
                break;
            }
            ExistingPairs.emplace(Tile);
        }

        bool ExceedsTileLimit = false;
        for (const auto& [Tile, Num] : TileNum) {
            if (LimitNumSameTiles != -1 && Num > LimitNumSameTiles &&
                TilesWithWildAssigned.count(Tile)) {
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
                      int32 NumTiles, Func AndThen) {
    int32 StartIndex = 0;
    for (; static_cast<std::size_t>(StartIndex) < Hand.PureHand.size(); ++StartIndex) {
        if (IsSameSuitRank(Hand.PureHand[StartIndex], Tile) &&
            (PrevState.PureHandMask & (1 << StartIndex)) == 0) {
            break;
        }
    }
    if (static_cast<std::size_t>(StartIndex) >= Hand.PureHand.size() ||
        !IsSameSuitRank(Hand.PureHand[StartIndex], Tile)) {
        StartIndex = -1;
    }
    const auto EndIndex =
        std::min(FindEndConsecutiveTiles(PrevState, Hand, StartIndex), StartIndex + NumTiles);

    auto State = PrevState;
    for (int32 i = StartIndex; i < EndIndex; ++i) {
        State.PureHandMask |= 1 << i;
    }
    auto& OriginalTiles = State.Combinations.back().OriginalTiles;
    OriginalTiles.insert(OriginalTiles.end(), Hand.PureHand.begin() + StartIndex,
                         Hand.PureHand.begin() + EndIndex);
    if (EndIndex - StartIndex >= NumTiles) {
        return AndThen(State);
    }

    bool ShouldStop = false;
    ApplyWilds(State, Hand, Tile.Suit, Tile.Rank, NumTiles - EndIndex + StartIndex,
               [&ShouldStop, &AndThen](const CombinationState& State) {
                   if (!ShouldStop) {
                       ShouldStop = AndThen(State);
                   }
               });
    return ShouldStop;
}

std::vector<Combination> ReassignPureHandTiles(const std::vector<Combination>& Combinations,
                                               const FHand& Hand) {
    CombinationState State{.Combinations = {Combination{}}};

    std::vector<FTile> TilesToAssign;
    for (const auto& Combination : Combinations) {
        for (std::size_t i = 0; i < Combination.Tiles.size(); ++i) {
            if (i >= Combination.OriginalTiles.size() || Combination.OriginalTiles[i].Rank == 0) {
                TilesToAssign.emplace_back(
                    FTile{.Suit = Combination.Tiles[i].Suit, .Rank = Combination.Tiles[i].Rank});
            } else {
                std::size_t Index = std::find(Hand.PureHand.begin(), Hand.PureHand.end(),
                                              Combination.OriginalTiles[i]) -
                                    Hand.PureHand.begin();
                while (Index < Hand.PureHand.size() && State.PureHandMask & (1 << Index)) {
                    ++Index;
                }
                assert(Index < Hand.PureHand.size());
                State.PureHandMask |= 1 << Index;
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

    std::optional<CombinationState> FinalState = {};
    const std::function<bool(const CombinationState&, std::size_t)> ProcessTileType =
        [&FinalState, &TilesCounts, &Hand, &ProcessTileType](const CombinationState& State,
                                                             std::size_t TileTypeIdx) {
            if (TileTypeIdx >= TilesCounts.size()) {
                FinalState = State;
                return true;
            }
            if (FinalState) {
                return true;
            }

            const auto& [Tile, Count] = TilesCounts[TileTypeIdx];
            return ReassignMultiple(
                State, Tile, Hand, Count,
                [&FinalState, &ProcessTileType, TileTypeIdx](const CombinationState& NxtState) {
                    if (FinalState) {
                        return true;
                    }
                    return ProcessTileType(NxtState, TileTypeIdx + 1);
                });
        };
    ProcessTileType(State, 0);

    if (!FinalState) {
        return {};
    }
    const auto& ReassignedTiles = FinalState->Combinations[0].OriginalTiles;

    auto NewCombinations = Combinations;
    for (auto& Combination : NewCombinations) {
        if (Combination.Exposure != ExposureType::None) {
            continue;
        }

        Combination.OriginalTiles.resize(Combination.Tiles.size());
        for (std::size_t i = 0; i < Combination.Tiles.size(); ++i) {
            if (Combination.OriginalTiles[i].Rank != 0) {
                Combination.Exposure = ExposureType::Win;
                continue;
            }

            const FTile Tile{
                .Suit = Combination.Tiles[i].Suit,
                .Rank = Combination.Tiles[i].Rank,
            };
            Combination.OriginalTiles[i] = ReassignedTiles[TilesIndices[Tile]++];
            if (Combination.OriginalTiles[i].Rank == -1 ||
                Combination.OriginalTiles[i].Suit == TileSuit::Wild) {
                Combination.Tiles[i].Type = ToWildAssignedType(Combination.OriginalTiles[i].Type);
            } else {
                Combination.Tiles[i].Type = Combination.OriginalTiles[i].Type;
            }
        }
    }
    return NewCombinations;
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

            if (auto NewPureCombinations = ReassignPureHandTiles(PureCombinations, PureHand);
                !NewPureCombinations.empty()) {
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
    std::vector<CombinationSearchResult> Result;

    std::queue<CombinationState> Queue;
    std::unordered_set<CombinationState> Visited;
    Queue.emplace();
    while (!Queue.empty()) {
        auto State = std::move(Queue.front());
        Queue.pop();
        if (State.PureHandMask == (uint32{1} << Hand.PureHand.size()) - 1 &&
            State.ExposureMask == (uint32{1} << Hand.Exposures.size()) - 1) {
            if (EarlyReturn) {
                return {{
                    .Combinations = std::move(State.Combinations),
                }};
            }

            FindReassignments(Result, std::move(State.Combinations), LastTile);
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
        EraseSingle(Hand.PureHand, *LastTile);
        auto Result = ReassignPureHandTiles({Combination{
                                                .Type = CombinationType::None,
                                                .Tiles = Cardinals,
                                            }},
                                            Hand);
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
        if (auto Result = ReassignPureHandTiles({std::move(Comb)}, OrigHand); !Result.empty()) {
            return FourteenCardinalResults::Regular;
        }
    }
    return FourteenCardinalResults::None;
}

namespace {

// No need to return combinations because all of them are gonna be the same
bool FindCallsMultipleImpl(const FHand& Hand, const FTile& TileToCall, int32 NumTiles) {
    int32 StartIndex = -1;
    int32 EndIndex = -1;
    for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
        if (IsSameSuitRank(Hand.PureHand[i], TileToCall)) {
            if (StartIndex == -1) {
                StartIndex = i;
            }
        } else {
            if (StartIndex != -1) {
                EndIndex = i;
                break;
            }
        }
    }
    if (StartIndex != -1 && EndIndex == -1) {
        EndIndex = Hand.PureHand.size();
    }
    if (EndIndex - StartIndex >= NumTiles - 1) {
        return true;
    }

    bool Result = false;
    ApplyWilds(CombinationState{}, Hand, TileToCall.Suit, TileToCall.Rank,
               (NumTiles - 1) - EndIndex + StartIndex,
               [&Result](const CombinationState& State) { Result = true; });
    return Result;
}

std::vector<AllowedCall> FindCallsMultiple(const FHand& Hand, const FTile& TileToCall,
                                           int32 NumTiles) {
    if (FindCallsMultipleImpl(Hand, TileToCall, NumTiles)) {
        return {
            {.TilesInHand = std::vector<FTile>(NumTiles - 1, TileToCall), .FirstTile = TileToCall}};
    } else {
        return {};
    }
}

// Extended version where all combination of wilds
std::vector<AllowedCall> FindCallsMultipleExtended(const FHand& Hand, const FTile& TileToCall,
                                                   int32 NumTiles) {
    int32 StartIndex = -1;
    int32 EndIndex = -1;
    for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
        if (IsSameSuitRank(Hand.PureHand[i], TileToCall)) {
            if (StartIndex == -1) {
                StartIndex = i;
            }
        } else {
            if (StartIndex != -1) {
                EndIndex = i;
                break;
            }
        }
    }
    if (StartIndex != -1 && EndIndex == -1) {
        EndIndex = Hand.PureHand.size();
    }

    const int32 NumRealTiles = EndIndex - StartIndex;
    std::vector<AllowedCall> Out;
    for (int32 NumWilds = std::max(NumTiles - 1 - NumRealTiles, 0); NumWilds <= NumTiles - 1;
         ++NumWilds) {
        ApplyWilds(
            {.Combinations = {{
                 .Tiles = std::vector<FTile>(NumTiles - 1 - NumWilds, TileToCall),
             }}},
            Hand, TileToCall.Suit, TileToCall.Rank, NumWilds,
            [&Out, &TileToCall](const CombinationState& State) {
                Out.emplace_back(AllowedCall{.TilesInHand = State.Combinations.back().Tiles,
                                             .FirstTile = TileToCall});
            },
            true);
    }
    return Out;
}

std::vector<AllowedCall> FindCallsChow(const FHand& Hand, const FTile& TileToCall,
                                       std::size_t NumTiles = 3) {
    const auto Suit = TileToCall.Suit;
    if (Suit == TileSuit::Symbols || Suit == TileSuit::Flower) {
        // No Chows allowed on symbols or flowers
        return {};
    }

    // We create this state to take advantage of ApplyWilds
    auto State = CombinationState{.Combinations = {Combination{
                                      .Type = CombinationType::Chow,
                                  }}};

    std::vector<AllowedCall> Out;
    for (int32 StartRank = std::max(TileToCall.Rank - static_cast<int32>(NumTiles) + 1, 1);
         StartRank <= std::min(TileToCall.Rank, 10 - static_cast<int32>(NumTiles)); ++StartRank) {

        const std::size_t StartIndex =
            std::lower_bound(Hand.PureHand.begin(), Hand.PureHand.end(),
                             FTile{.Suit = TileToCall.Suit, .Rank = StartRank}) -
            Hand.PureHand.begin();

        // Find a tile for the given rank, either as the actual tile or from a wild
        // This is a DFS
        const std::function<void(const CombinationState&, int32, std::size_t)> FindRank =
            [&TileToCall, &Out, &Hand, Suit, StartRank, NumTiles,
             &FindRank](const CombinationState& CurState, int32 CurRank, std::size_t HandIdx) {
                if (CurState.Combinations.back().Tiles.size() >= NumTiles - 1) {
                    Out.emplace_back(AllowedCall{.TilesInHand = CurState.Combinations.back().Tiles,
                                                 .FirstTile = {.Suit = Suit, .Rank = StartRank}});
                    return;
                }

                if (TileToCall.Rank == CurRank) {
                    while (HandIdx < Hand.PureHand.size() &&
                           Hand.PureHand[HandIdx].Rank <= CurRank) {
                        ++HandIdx;
                    }
                    FindRank(CurState, CurRank + 1, HandIdx);
                    return;
                }

                if (HandIdx < Hand.PureHand.size() && Hand.PureHand[HandIdx].Suit == Suit &&
                    Hand.PureHand[HandIdx].Rank == CurRank) {
                    auto NxtState = CurState;
                    NxtState.PureHandMask |= 1 << HandIdx;
                    NxtState.Combinations.back().Tiles.emplace_back(Hand.PureHand[HandIdx]);
                    NxtState.Combinations.back().OriginalTiles.emplace_back(Hand.PureHand[HandIdx]);
                    while (HandIdx < Hand.PureHand.size() &&
                           Hand.PureHand[HandIdx].Rank <= CurRank) {
                        ++HandIdx;
                    }
                    FindRank(NxtState, CurRank + 1, HandIdx);
                    return;
                }

                ApplyWilds(CurState, Hand, Suit, CurRank, 1,
                           [&FindRank, CurRank, HandIdx](const CombinationState& NxtState) {
                               FindRank(NxtState, CurRank + 1, HandIdx);
                           });
            };
        FindRank(State, StartRank, StartIndex);
    }
    return Out;
}

} // namespace

std::vector<AllowedCall> FindCalls(const FHand& Hand, const FTile& Tile, ExposureType Type,
                                   const std::vector<FTile>& AllTiles, bool bExtended) {
    const auto FindCallsImpl = [&](const FTile& TileToCall) -> std::vector<AllowedCall> {
        if (Type != ExposureType::ConcealedKong) {
            assert(!bExtended);
        }
        switch (Type) {
        case ExposureType::Chow:
            return FindCallsChow(Hand, TileToCall);
        case ExposureType::Pung:
            return FindCallsMultiple(Hand, TileToCall, 3);
        case ExposureType::OpenKong:
            return FindCallsMultiple(Hand, TileToCall, 4);
        case ExposureType::ConcealedKong:
            if (bExtended) {
                return FindCallsMultipleExtended(Hand, TileToCall, 5);
            } else {
                return FindCallsMultiple(Hand, TileToCall, 5);
            }
        case ExposureType::Quint:
            return FindCallsMultiple(Hand, TileToCall, 5);
        case ExposureType::Sextet:
            return FindCallsMultiple(Hand, TileToCall, 6);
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
    std::sort(Out.begin(), Out.end(), [] (const AllowedCall& A, const AllowedCall& B) {
        if (A.FirstTile < B.FirstTile) {
                return true;
            }
            if (A.FirstTile > B.FirstTile) {
                return false;
            }

            assert(A.TilesInHand.size() == B.TilesInHand.size());
            return std::lexicographical_compare(A.TilesInHand.begin(), A.TilesInHand.end(),
                                                B.TilesInHand.begin(), B.TilesInHand.end());
    });
    Out.erase(std::unique(Out.begin(), Out.end(),
                          [bExtended](const AllowedCall& A, const AllowedCall& B) {
                              if (A.FirstTile != B.FirstTile) {
                                  return false;
                              }
                              if (A.TilesInHand.size() != B.TilesInHand.size()) {
                                  return false;
                              }
                              for (std::size_t i = 0; i < A.TilesInHand.size(); ++i) {
                                  if (bExtended) {
                                      if (A.TilesInHand[i] != B.TilesInHand[i]) {
                                          return false;
                                      }
                                  } else {
                                      if (!IsSameSuitRank(A.TilesInHand[i], B.TilesInHand[i])) {
                                          return false;
                                      }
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
