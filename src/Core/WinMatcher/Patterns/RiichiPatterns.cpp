// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <array>
#include "Core/WinMatcher/Patterns/Pattern.h"
#include "Core/WinMatcher/Patterns/RiichiPatterns.h"

bool IsTwoSidedWait(const Combination& Meld, int32 LastTileIndex) {
    if (Meld.Type != CombinationType::Chow) {
        return false;
    }
    const int32 Start = Meld.Tiles.front().Rank;
    return (LastTileIndex == 0 && Start != 7) || (LastTileIndex == 2 && Start != 1);
}

namespace {

int32 GetEffectiveSetIndex(int32 SetIndex) {
    return (SetIndex - 1) % 4 + 1;
}

enum RiichiPatternFlags : uint32 {
    RP_None = 0,
    RP_ReducedIfExposed = 1,
    RP_ConcealedOnly = 1 << 1,
};

class RiichiPattern : public PatternMatcher {
public:
    explicit RiichiPattern(WinMatcher& Parent, int32 InBaseValue, int32 InFlags,
                           const RiichiPatternOptions& InOptions)
        : PatternMatcher(Parent), BaseValue(InBaseValue), Flags(InFlags), Options(InOptions) {}
    virtual ~RiichiPattern() override = default;

    virtual bool FindPatternImpl(int32 Player, const std::vector<Combination>& Combinations,
                                 int32 LastTileIndexInCombination) const = 0;

    virtual bool FindPattern(int32 Player, const std::vector<Combination>& Combinations,
                             int32 LastTileIndexInCombination) const override {
        if (Flags & RP_ConcealedOnly) {
            if (!IsHandConcealed(Player)) {
                return false;
            }
        }
        return FindPatternImpl(Player, Combinations, LastTileIndexInCombination);
    }

    virtual int32 GetBaseScore(int32 Player) const override {
        if (Flags & RP_ReducedIfExposed) {
            if (IsHandConcealed(Player)) {
                return BaseValue;
            } else {
                return BaseValue - 1;
            }
        }
        return BaseValue;
    }

protected:
    int32 BaseValue;
    uint32 Flags;
    RiichiPatternOptions Options;
};

#define BEGIN_DEFINE_PATTERN(ClassName, DefBaseValue, DefFlags, ...)                               \
    class ClassName final : public RiichiPattern {                                                 \
    public:                                                                                        \
        explicit ClassName(WinMatcher& Parent, const RiichiPatternOptions& Options,                \
                           int32 BaseValue = DefBaseValue, uint32 Flags = DefFlags)                \
            : RiichiPattern(Parent, BaseValue, Flags, Options) {}                                  \
        virtual std::vector<CombinationType> GetTargetCombinations() const override {              \
            return __VA_ARGS__;                                                                    \
        }                                                                                          \
        virtual int32 GetPatternID() const override {                                              \
            return ToPatternID(RiichiPatterns::ClassName);                                         \
        }                                                                                          \
        virtual bool FindPatternImpl(int32 Player, const std::vector<Combination>& Combinations,   \
                                     int32 LastTileIndexInCombination) const override {

#define END_DEFINE_PATTERN()                                                                       \
    }                                                                                              \
    }                                                                                              \
    ;

bool DoesEventBreakYiPaTsu(const RiichiPatternOptions& Options,
                           std::span<const FTranscriptEvent> Events, std::size_t Idx) {
    const auto& Event = Events[Idx];
    if (Event.Type == TranscriptEventType::Win) {
        if (!Options.TsumoWinBreaksYiPaTsu && Idx != 0 &&
            Events[Idx - 1].Type == TranscriptEventType::Call &&
            Events[Idx - 1].Data[0] == static_cast<int32>(CallType::Tsumo)) {
            return false;
        }
        return true;
    }
    if (Event.Type != TranscriptEventType::Call) {
        return false;
    }
    if (!Options.FlowerBreaksYiPaTsu && Event.Data[0] == static_cast<int32>(CallType::Flower)) {
        return false;
    }
    if (!Options.JokerExchangeBreaksYiPaTsu &&
        Event.Data[0] == static_cast<int32>(CallType::JokerExchange)) {
        return false;
    }
    if (!Options.ConcealedKongBreaksYiPaTsu &&
        Event.Data[0] == static_cast<int32>(CallType::ConcealedKong)) {
        return false;
    }

    if (Event.Data[0] != static_cast<int32>(CallType::Riichi) &&
        Event.Data[0] != static_cast<int32>(CallType::Ron) &&
        Event.Data[0] != static_cast<int32>(CallType::Tsumo)) {
        return true;
    }
    return false;
}

bool DoesEventBreakDoubleRiichi(const RiichiPatternOptions& Options,
                                std::span<const FTranscriptEvent> Events, std::size_t Idx) {
    const auto& Event = Events[Idx];
    if (Event.Type == TranscriptEventType::Win) {
        if (!Options.TsumoWinBreaksDoubleRiichi && Idx != 0 &&
            Events[Idx - 1].Type == TranscriptEventType::Call &&
            Events[Idx - 1].Data[0] == static_cast<int32>(CallType::Tsumo)) {
            return false;
        }
        return true;
    }
    if (Event.Type != TranscriptEventType::Call) {
        return false;
    }
    if (!Options.FlowerBreaksDoubleRiichi &&
        Event.Data[0] == static_cast<int32>(CallType::Flower)) {
        return false;
    }
    if (!Options.JokerExchangeBreaksDoubleRiichi &&
        Event.Data[0] == static_cast<int32>(CallType::JokerExchange)) {
        return false;
    }
    if (!Options.ConcealedKongBreaksDoubleRiichi &&
        Event.Data[0] == static_cast<int32>(CallType::ConcealedKong)) {
        return false;
    }

    if (Event.Data[0] != static_cast<int32>(CallType::Riichi) &&
        Event.Data[0] != static_cast<int32>(CallType::Ron) &&
        Event.Data[0] != static_cast<int32>(CallType::Tsumo)) {
        return true;
    }
    return false;
}

bool DoesEventBreakYakuman(const RiichiPatternOptions& Options,
                           std::span<const FTranscriptEvent> Events, std::size_t Idx) {
    const auto& Event = Events[Idx];
    if (Event.Type == TranscriptEventType::Win) {
        if (!Options.TsumoWinBreaksYakuman && Idx != 0 &&
            Events[Idx - 1].Type == TranscriptEventType::Call &&
            Events[Idx - 1].Data[0] == static_cast<int32>(CallType::Tsumo)) {
            return false;
        }
        return true;
    }
    if (Event.Type != TranscriptEventType::Call) {
        return false;
    }
    if (!Options.FlowerBreaksYakuman && Event.Data[0] == static_cast<int32>(CallType::Flower)) {
        return false;
    }
    if (!Options.JokerExchangeBreaksYakuman &&
        Event.Data[0] == static_cast<int32>(CallType::JokerExchange)) {
        return false;
    }
    if (!Options.ConcealedKongBreaksYakuman &&
        Event.Data[0] == static_cast<int32>(CallType::ConcealedKong)) {
        return false;
    }

    if (Event.Data[0] != static_cast<int32>(CallType::Riichi) &&
        Event.Data[0] != static_cast<int32>(CallType::Ron) &&
        Event.Data[0] != static_cast<int32>(CallType::Tsumo)) {
        return true;
    }
    return false;
}

// 1 Han Yakus

BEGIN_DEFINE_PATTERN(Riichi, 1, RP_None, {})
return GameInfo().PlayerStates[Player].bRiichi;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(YiPaTsu, 1, RP_None, {})

if (!GameInfo().PlayerStates[Player].bRiichi) {
    return false;
}

const auto& mTranscript = Transcript();
bool bHasDiscard = false;
for (int32 i = mTranscript.size() - 2; i >= 0; --i) {
    if (mTranscript[i].Type == TranscriptEventType::Call && mTranscript[i].Player == Player &&
        mTranscript[i].Data[0] == static_cast<int32>(CallType::Riichi)) {
        return true;
    }
    if (DoesEventBreakYiPaTsu(Options, mTranscript, i)) {
        return false;
    }
    if (mTranscript[i].Type == TranscriptEventType::Discard && mTranscript[i].Player == Player) {
        return false;
    }
}
assert(false);
return false;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(Tsumo, 1, RP_ConcealedOnly, {})

return IsTsumo();

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(PinHu, 1, RP_ConcealedOnly,
                     {CombinationType::Chow, CombinationType::Chow, CombinationType::Chow,
                      CombinationType::Chow, CombinationType::Pair})

if (!Options.AllowPinHuTsumo && IsTsumo()) {
    return false;
}
const auto Win = std::find_if(Combinations.begin(), Combinations.end(), [](const auto& Meld) {
    return Meld.Exposure == ExposureType::Win;
});
if (Win == Combinations.end() || !IsTwoSidedWait(*Win, LastTileIndexInCombination)) {
    return false;
}

const std::array<int32, 5> DisallowedRanks{{5, 6, 7,
                                            GetEffectiveSetIndex(GameInfo().CommonData.SetIndex),
                                            GameInfo().CommonData.PlayerSeats[Player] + 1}};
if (Combinations[4].Tiles[0].Suit == TileSuit::Symbols &&
    std::find(DisallowedRanks.begin(), DisallowedRanks.end(), Combinations[4].Tiles[0].Rank) !=
        DisallowedRanks.end()) {
    return false;
}
return true;

END_DEFINE_PATTERN()

bool IsCardinal(const FTile& Tile) {
    return Tile.Suit == TileSuit::Symbols || Tile.Rank == 1 || Tile.Rank == 9;
}

BEGIN_DEFINE_PATTERN(DanYao, 1, RP_None, {})

if (!Options.AllowExposedDanyao && !IsHandConcealed(Player)) {
    return false;
}
for (const auto& Combination : Combinations) {
    for (const auto& Tile : Combination.Tiles) {
        if (IsCardinal(Tile)) {
            return false;
        }
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(YiPeiKo, 1, RP_ConcealedOnly, {CombinationType::Chow, CombinationType::Chow})

if (!IsHandConcealed(Player)) {
    return false;
}

return Combinations[0].Tiles[0].Rank == Combinations[1].Tiles[0].Rank &&
       Combinations[0].Tiles[0].Suit == Combinations[1].Tiles[0].Suit;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(YakuP, 1, RP_None, {CombinationType::PungKong})

return Combinations[0].Tiles[0].Rank == 5 && Combinations[0].Tiles[0].Suit == TileSuit::Symbols;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(YakuF, 1, RP_None, {CombinationType::PungKong})

return Combinations[0].Tiles[0].Rank == 6 && Combinations[0].Tiles[0].Suit == TileSuit::Symbols;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(YakuC, 1, RP_None, {CombinationType::PungKong})

return Combinations[0].Tiles[0].Rank == 7 && Combinations[0].Tiles[0].Suit == TileSuit::Symbols;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(YakuSelfWind, 1, RP_None, {CombinationType::PungKong})

return Combinations[0].Tiles[0].Rank == GameInfo().CommonData.PlayerSeats[Player] + 1 &&
       Combinations[0].Tiles[0].Suit == TileSuit::Symbols;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(YakuRoundWind, 1, RP_None, {CombinationType::PungKong})

return Combinations[0].Tiles[0].Rank == GetEffectiveSetIndex(GameInfo().CommonData.SetIndex) &&
       Combinations[0].Tiles[0].Suit == TileSuit::Symbols;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(KongTsumo, 1, RP_None, {})

// Special case for double hand play (if you declare a kong and then tsumo on a hand without
// using the drawn tile, it is not a kong tsumo)
if (LastTileIndexInCombination == -1) {
    return false;
}

const auto& mTranscript = Transcript();
if (mTranscript.size() < 2) {
    return false;
}

const auto& LastEvent = mTranscript.back();
const auto& SecondLastEvent = mTranscript[mTranscript.size() - 2];
if (LastEvent.Type != TranscriptEventType::Pick || LastEvent.Player != Player ||
    SecondLastEvent.Type != TranscriptEventType::Call || SecondLastEvent.Player != Player) {
    return false;
}

if (SecondLastEvent.Data[0] == static_cast<int32>(CallType::Flower) &&
    !Options.FlowerCountsAsKongTsumo) {
    return false;
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(StealKong, 1, RP_None, {})

const auto& LastEvent = Transcript().back();
return LastEvent.Type == TranscriptEventType::CallFirstPhase && LastEvent.Player != Player &&
       (Options.FlowerCountsAsStealKong ||
        LastEvent.Data[0] != static_cast<int32>(CallType::Flower));

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LastTsumo, 1, RP_None, {})

// Special case for double hand play
if (LastTileIndexInCombination == -1) {
    return false;
}

if (GetNumRemainingTiles() > 0 || !IsTsumo()) {
    return false;
}

const auto& mTranscript = Transcript();
if (mTranscript.size() < 2) {
    return false;
}

// KongTsumo cannot combine with LastTsumo
return mTranscript[mTranscript.size() - 2].Type != TranscriptEventType::Call;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(LastRon, 1, RP_None, {})

// It is not allowed to make a kong on the last tile, so this must be a discard
// (and not a stolen kong)
return GetNumRemainingTiles() <= 0 && !IsTsumo();

END_DEFINE_PATTERN()

// 2 Han Yakus

BEGIN_DEFINE_PATTERN(ThreeSuitChows, 2, RP_ReducedIfExposed,
                     {CombinationType::Chow, CombinationType::Chow, CombinationType::Chow})

const int32 StartRank = Combinations[0].Tiles[0].Rank;
for (const auto& Combination : Combinations) {
    if (Combination.Tiles[0].Rank != StartRank) {
        return false;
    }
}
return Combinations[0].Tiles[0].Suit == TileSuit::Characters &&
       Combinations[1].Tiles[0].Suit == TileSuit::Bamboos &&
       Combinations[2].Tiles[0].Suit == TileSuit::Dots;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(OneSuitStraight, 2, RP_ReducedIfExposed,
                     {CombinationType::Chow, CombinationType::Chow, CombinationType::Chow})

const TileSuit Suit = Combinations[0].Tiles[0].Suit;
for (const auto& Combination : Combinations) {
    if (Combination.Tiles[0].Suit != Suit) {
        return false;
    }
}
return Combinations[0].Tiles[0].Rank == 1 && Combinations[1].Tiles[0].Rank == 4 &&
       Combinations[2].Tiles[0].Rank == 7;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ContainsCardinalsWeak, 2, RP_ReducedIfExposed, {})

for (const auto& Combination : Combinations) {
    bool HasCardinal = false;
    for (const auto& Tile : Combination.Tiles) {
        if (IsCardinal(Tile)) {
            HasCardinal = true;
            break;
        }
    }
    if (!HasCardinal) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(SevenPairs, 2, RP_None,
                     {CombinationType::Pair, CombinationType::Pair, CombinationType::Pair,
                      CombinationType::Pair, CombinationType::Pair, CombinationType::Pair,
                      CombinationType::Pair})

// The constraint that no two pairs can be the same is not enforced here
// as that is a requirement on the `form'
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllPungKong, 2, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong, CombinationType::PungKong})
return true;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ThreeConcealedPung, 2, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong})

for (const auto& Combination : Combinations) {
    if (!IsCombinationConcealed(Combination)) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ThreeKongs, 2, RP_None,
                     {CombinationType::Kong, CombinationType::Kong, CombinationType::Kong})
return true;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ThreeSuitPungs, 2, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong})

const int32 StartRank = Combinations[0].Tiles[0].Rank;
for (const auto& Combination : Combinations) {
    if (Combination.Tiles[0].Rank != StartRank) {
        return false;
    }
}
return Combinations[0].Tiles[0].Suit == TileSuit::Characters &&
       Combinations[1].Tiles[0].Suit == TileSuit::Bamboos &&
       Combinations[2].Tiles[0].Suit == TileSuit::Dots;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllCardinalsWeak, 2, RP_None, {})

for (const auto& Combination : Combinations) {
    for (const auto& Tile : Combination.Tiles) {
        if (!IsCardinal(Tile)) {
            return false;
        }
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MinorDragons, 2, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong, CombinationType::Pair})

bool Has5 = false;
bool Has6 = false;
bool Has7 = false;
for (const auto& Combination : Combinations) {
    if (Combination.Tiles[0].Suit != TileSuit::Symbols) {
        return false;
    }
    if (Combination.Tiles[0].Rank == 5) {
        Has5 = true;
    } else if (Combination.Tiles[0].Rank == 6) {
        Has6 = true;
    } else if (Combination.Tiles[0].Rank == 7) {
        Has7 = true;
    } else {
        return false;
    }
}
return Has5 && Has6 && Has7;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(DoubleRiichi, 2, RP_None, {})

if (!GameInfo().PlayerStates[Player].bRiichi) {
    return false;
}

const auto& mTranscript = Transcript();
for (std::size_t i = 0; i < mTranscript.size(); ++i) {
    const auto& Event = mTranscript[i];
    // bRiichi confirms that the declaration completed. Its first phase precedes
    // the sideways discard, while the payment follows it.
    if ((Event.Type == TranscriptEventType::CallFirstPhase ||
         Event.Type == TranscriptEventType::Call) &&
        Event.Player == Player && Event.Data[0] == static_cast<int32>(CallType::Riichi)) {
        return true;
    }
    if (DoesEventBreakDoubleRiichi(Options, mTranscript, i)) {
        return false;
    }
    if (Event.Type == TranscriptEventType::Discard && Event.Player == Player) {
        return false;
    }
}
assert(false);
return false;

END_DEFINE_PATTERN()

// 3 Han Yakus

BEGIN_DEFINE_PATTERN(OneSuitWeak, 3, RP_ReducedIfExposed, {})

auto Suit = TileSuit::Wild;
for (const auto& Combination : Combinations) {
    for (const auto& Tile : Combination.Tiles) {
        if (Suit == TileSuit::Wild) {
            if (Tile.Suit != TileSuit::Symbols) {
                Suit = Tile.Suit;
            }
        } else {
            if (Tile.Suit != Suit && Tile.Suit != TileSuit::Symbols) {
                return false;
            }
        }
    }
}
return true;

END_DEFINE_PATTERN()

bool IsOneNine(const FTile& Tile) {
    return Tile.Suit != TileSuit::Symbols && (Tile.Rank == 1 || Tile.Rank == 9);
}

BEGIN_DEFINE_PATTERN(ContainsCardinalsStrong, 3, RP_ReducedIfExposed, {})

for (const auto& Combination : Combinations) {
    bool HasOneNine = false;
    for (const auto& Tile : Combination.Tiles) {
        if (IsOneNine(Tile)) {
            HasOneNine = true;
            break;
        }
    }
    if (!HasOneNine) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(TwoPeiKo, 3, RP_ConcealedOnly,
                     {CombinationType::Chow, CombinationType::Chow, CombinationType::Chow,
                      CombinationType::Chow})

if (!IsHandConcealed(Player)) {
    return false;
}

return IsSameSuitRank(Combinations[0].Tiles[0], Combinations[1].Tiles[0]) &&
       IsSameSuitRank(Combinations[2].Tiles[0], Combinations[3].Tiles[0]);

END_DEFINE_PATTERN()

// 6 Han Yaku

BEGIN_DEFINE_PATTERN(OneSuitStrong, 6, RP_ReducedIfExposed, {})

if (Combinations[0].Tiles[0].Suit == TileSuit::Symbols) {
    return false;
}

const auto Suit = Combinations[0].Tiles[0].Suit;
for (const auto& Combination : Combinations) {
    for (const auto& Tile : Combination.Tiles) {
        if (Tile.Suit != Suit) {
            return false;
        }
    }
}
return true;

END_DEFINE_PATTERN()

// Yakuman

BEGIN_DEFINE_PATTERN(FourteenCardinals, 1000, RP_None,
                     {CombinationType::Special_FourteenCardinalsRegular})
return true;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourteenCardinalsPure, 2000, RP_None,
                     {CombinationType::Special_FourteenCardinalsPure})
return true;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourConcealedPungs, 1000, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong, CombinationType::PungKong})

for (const auto& Combination : Combinations) {
    if (!IsCombinationConcealed(Combination)) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourConcealedPungsFinalPair, 2000, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong, CombinationType::PungKong, CombinationType::Pair})

if (LastTileIndexInCombination == -1) {
    return false;
}
if (Combinations[4].Exposure != ExposureType::Win) {
    return false;
}

for (const auto& Combination : Combinations) {
    if (Combination.Type != CombinationType::Pair && !IsCombinationConcealed(Combination)) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MajorDragons, 1000, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong})

for (const auto& Combination : Combinations) {
    if (Combination.Tiles[0].Suit != TileSuit::Symbols) {
        return false;
    }
}
return Combinations[0].Tiles[0].Rank == 5 && Combinations[1].Tiles[0].Rank == 6 &&
       Combinations[2].Tiles[0].Rank == 7;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MinorWinds, 1000, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong, CombinationType::Pair})

std::array<bool, 4> HasWinds{{}};
for (const auto& Combination : Combinations) {
    if (Combination.Tiles[0].Suit != TileSuit::Symbols) {
        return false;
    }
    if (Combination.Tiles[0].Rank >= 5) {
        return false;
    }
    HasWinds[Combination.Tiles[0].Rank - 1] = true;
}
return HasWinds[0] && HasWinds[1] && HasWinds[2] && HasWinds[3];

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(MajorWinds, 2000, RP_None,
                     {CombinationType::PungKong, CombinationType::PungKong,
                      CombinationType::PungKong, CombinationType::PungKong})

for (const auto& Combination : Combinations) {
    if (Combination.Tiles[0].Suit != TileSuit::Symbols) {
        return false;
    }
}
return Combinations[0].Tiles[0].Rank == 1 && Combinations[1].Tiles[0].Rank == 2 &&
       Combinations[2].Tiles[0].Rank == 3 && Combinations[3].Tiles[0].Rank == 4;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllSymbols, 1000, RP_None, {})

for (const auto& Combination : Combinations) {
    for (const auto& Tile : Combination.Tiles) {
        if (Tile.Suit != TileSuit::Symbols) {
            return false;
        }
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllGreen, 1000, RP_None, {})

bool ContainsF = false;
for (const auto& Combination : Combinations) {
    for (const auto& Tile : Combination.Tiles) {
        const bool IsF = Tile.Rank == 6 && Tile.Suit == TileSuit::Symbols;
        static constexpr std::array<int32, 5> AllowedBambooRanks{2, 3, 4, 6, 8};
        const bool IsAllowedBamboo = Tile.Suit == TileSuit::Bamboos &&
                                     std::find(AllowedBambooRanks.begin(), AllowedBambooRanks.end(),
                                               Tile.Rank) != AllowedBambooRanks.end();
        if (!IsF && !IsAllowedBamboo) {
            return false;
        }
        if (IsF) {
            ContainsF = true;
        }
    }
}
if (Options.AllGreenRequiresDragon && !ContainsF) {
    return false;
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllCardinalsStrong, 1000, RP_None, {})

for (const auto& Combination : Combinations) {
    for (const auto& Tile : Combination.Tiles) {
        if (!IsOneNine(Tile)) {
            return false;
        }
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ChuRen, 1000, RP_ConcealedOnly, {})

std::vector<FTile> HandTiles;
for (const auto& Combination : Combinations) {
    HandTiles.insert(HandTiles.end(), Combination.Tiles.begin(), Combination.Tiles.end());
}
if (HandTiles.size() != 14) {
    // Exists Kongs
    return false;
}
const auto Suit = HandTiles[0].Suit;
if (Suit == TileSuit::Symbols) {
    return false;
}
std::array<int32, 9> Counts{};
static constexpr std::array<int32, 9> ExpectedCounts{{3, 1, 1, 1, 1, 1, 1, 1, 3}};
for (const auto& Tile : HandTiles) {
    if (Tile.Suit != Suit) {
        return false;
    }
    if (Tile.Rank < 1 || Tile.Rank > 9) {
        return false;
    }
    ++Counts[Tile.Rank - 1];
}
for (int32 Rank = 0; Rank < 9; ++Rank) {
    if (Counts[Rank] < ExpectedCounts[Rank]) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(ChuRenPure, 2000, RP_ConcealedOnly, {})

if (LastTileIndexInCombination == -1) {
    return false;
}

const auto Suit = Combinations[0].Tiles[0].Suit;
if (Suit == TileSuit::Symbols) {
    return false;
}

std::vector<FTile> HandTiles;
for (const auto& Combination : Combinations) {
    if (Combination.Exposure == ExposureType::Win) {
        const auto& LastTile = Combination.Tiles[LastTileIndexInCombination];
        if (LastTile.Suit != Suit || LastTile.Rank < 1 || LastTile.Rank > 9) {
            return false;
        }
        for (std::size_t i = 0; i < Combination.Tiles.size(); ++i) {
            if (static_cast<int32>(i) != LastTileIndexInCombination) {
                HandTiles.emplace_back(Combination.Tiles[i]);
            }
        }
    } else {
        HandTiles.insert(HandTiles.end(), Combination.Tiles.begin(), Combination.Tiles.end());
    }
}
if (HandTiles.size() != 13) {
    // Exists Kongs
    return false;
}

std::array<int32, 9> Counts{};
static constexpr std::array<int32, 9> ExpectedCounts{{3, 1, 1, 1, 1, 1, 1, 1, 3}};
for (const auto& Tile : HandTiles) {
    if (Tile.Suit != Suit) {
        return false;
    }
    if (Tile.Rank < 1 || Tile.Rank > 9) {
        return false;
    }
    ++Counts[Tile.Rank - 1];
}
for (int32 Rank = 0; Rank < 9; ++Rank) {
    if (Counts[Rank] != ExpectedCounts[Rank]) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(FourKongs, 1000, RP_None,
                     {CombinationType::Kong, CombinationType::Kong, CombinationType::Kong,
                      CombinationType::Kong})
return true;
END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(HeavenWin, 1000, RP_None, {})

if (GameInfo().CommonData.PlayerSeats[Player] != 0) {
    return false;
}

const auto& mTranscript = Transcript();
for (std::size_t i = 0; i < mTranscript.size(); ++i) {
    const auto& Event = mTranscript[i];
    if (DoesEventBreakYakuman(Options, mTranscript, i)) {
        return false;
    }
    if (Event.Type == TranscriptEventType::Discard) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(EarthWin, 1000, RP_None, {})

if (GameInfo().CommonData.PlayerSeats[Player] == 0 || !IsTsumo()) {
    return false;
}

const auto& mTranscript = Transcript();
for (std::size_t i = 0; i < mTranscript.size(); ++i) {
    const auto& Event = mTranscript[i];
    if (DoesEventBreakYakuman(Options, mTranscript, i)) {
        return false;
    }
    if (Event.Type == TranscriptEventType::Discard && Event.Player == Player) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

// Local Rule patterns

// 1 Han

BEGIN_DEFINE_PATTERN(StealRiichi, 1, RP_None, {})

const auto& mTranscript = Transcript();
if (mTranscript.size() < 2) {
    return false;
}

const auto& LastEvent = mTranscript.back();
const auto& SecondLastEvent = mTranscript[mTranscript.size() - 2];
return LastEvent.Type == TranscriptEventType::Discard &&
       SecondLastEvent.Type == TranscriptEventType::CallFirstPhase &&
       SecondLastEvent.Data[0] == static_cast<int32>(CallType::Riichi);

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(AllBorrow, 1, RP_None, {})

if (IsTsumo()) {
    return false;
}
for (const auto& Combination : Combinations) {
    if (IsCombinationConcealed(Combination)) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

BEGIN_DEFINE_PATTERN(HumanWin, 1000, RP_None, {})

if (IsTsumo()) {
    return false;
}

const auto& mTranscript = Transcript();
for (std::size_t i = 0; i < mTranscript.size(); ++i) {
    const auto& Event = mTranscript[i];
    if (DoesEventBreakYakuman(Options, mTranscript, i)) {
        return false;
    }
    if (Event.Type == TranscriptEventType::Discard && Event.Player == Player) {
        return false;
    }
}
return true;

END_DEFINE_PATTERN()

} // namespace

std::map<int32, std::unique_ptr<PatternMatcher>> CreateRiichiPatterns(
    WinMatcher& Parent, const RiichiPatternOptions& Options) {

    auto Out =
        MakeMany<RiichiPatternOptions, Riichi, YiPaTsu, Tsumo, PinHu, DanYao, YiPeiKo, YakuP, YakuF,
                 YakuC, YakuRoundWind, YakuSelfWind, KongTsumo, StealKong, LastTsumo, LastRon,
                 ThreeSuitChows, OneSuitStraight, ContainsCardinalsWeak, SevenPairs, AllPungKong,
                 ThreeConcealedPung, ThreeKongs, ThreeSuitPungs, AllCardinalsWeak, MinorDragons,
                 DoubleRiichi, OneSuitWeak, ContainsCardinalsStrong, TwoPeiKo, OneSuitStrong,
                 FourteenCardinals, FourteenCardinalsPure, FourConcealedPungs,
                 FourConcealedPungsFinalPair, MajorDragons, MinorWinds, MajorWinds, AllSymbols,
                 AllGreen, AllCardinalsStrong, ChuRen, ChuRenPure, FourKongs, HeavenWin, EarthWin>(
            Parent, Options);

    if (Options.HumanWinHan != -1) {
        Out.emplace(ToPatternID(RiichiPatterns::HumanWin),
                    std::make_unique<HumanWin>(Parent, Options, Options.HumanWinHan));
    }

    if (Options.UseLocalPatterns) {
        auto Local = MakeMany<RiichiPatternOptions, StealRiichi, AllBorrow>(Parent, Options);
        Out.merge(std::move(Local));
    }
    return Out;
}

std::map<int32, std::vector<int32>> GetRiichiPatternRelations(const RiichiPatternOptions& Options) {

    using enum RiichiPatterns;
    static const std::array<std::pair<RiichiPatterns, std::vector<RiichiPatterns>>, 14> Relations{{
        {AllCardinalsWeak, {ContainsCardinalsWeak}},
        {DoubleRiichi, {Riichi}},
        {ContainsCardinalsStrong, {ContainsCardinalsWeak}},
        {TwoPeiKo, {YiPeiKo}},
        {OneSuitStrong, {OneSuitWeak}},
        // No need to include Yakuman vs regular yakus here, but we do anyways for uncapped rules
        {FourConcealedPungs, {ThreeConcealedPung, AllPungKong}},
        {FourConcealedPungsFinalPair, {FourConcealedPungs, ThreeConcealedPung, AllPungKong}},
        {FourKongs, {ThreeKongs, AllPungKong}},
        {AllSymbols, {OneSuitWeak, AllCardinalsWeak}},
        {AllCardinalsStrong, {AllCardinalsWeak, ContainsCardinalsStrong, ContainsCardinalsWeak}},
        {MajorDragons, {MinorDragons, YakuP, YakuF, YakuC}},
        {MajorWinds, {MinorWinds, YakuSelfWind, YakuRoundWind}},
        {ChuRenPure, {ChuRen, OneSuitStrong}},
        {ChuRen, {OneSuitStrong}},
    }};

    std::map<int32, std::vector<int32>> Out;
    for (const auto& [Pattern, Children] : Relations) {
        std::vector<int32> ChildrenValues(Children.size());
        for (std::size_t i = 0; i < Children.size(); ++i) {
            ChildrenValues[i] = ToPatternID(Children[i]);
        }
        Out.emplace(ToPatternID(Pattern), std::move(ChildrenValues));
    }
    return Out;
}
