#include "Core/Rules/SichuanMahjong.h"
#include "Core/WinMatcher/Patterns/SichuanPatterns.h"

#include <algorithm>
#include <array>

namespace {
using Rules = SichuanMahjongOptions;
using Pattern = SichuanPattern;
using Event = TranscriptEventType;
using Sets = std::vector<Combination>;

class ScoredPattern : public PatternMatcher {
public:
    ScoredPattern(WinMatcher& Parent, Pattern Id, int32 Value, bool BigHan)
        : PatternMatcher(Parent), Id(Id), Han(Value && BigHan ? Value + 1 : Value) {}

    int32 GetPatternID() const override {
        return ToPatternID(Id);
    }
    int32 GetBaseScore(int32) const override {
        return Han;
    }
    CombinationPattern GetTargetCombinations() const override {
        return {};
    }

private:
    Pattern Id;
    int32 Han;
};

class HandPattern : public ScoredPattern {
public:
    HandPattern(WinMatcher& Parent, const Rules& Options, Pattern Id, int32 Han)
        : ScoredPattern(Parent, Id, Han, Options.BigHans != Rules::BigHan::Disabled) {}
};

class AllPungs final : public HandPattern {
public:
    AllPungs(WinMatcher& Parent, const Rules& O) : HandPattern(Parent, O, Pattern::AllPungs, 1) {}
    CombinationPattern GetTargetCombinations() const override {
        return CombinationPattern(4, CombinationType::PungKong);
    }
    bool FindPattern(int32, const Sets&, int32) const override {
        return true;
    }
};

class AllPungs258 final : public HandPattern {
public:
    AllPungs258(WinMatcher& Parent, const Rules& O)
        : HandPattern(Parent, O, Pattern::AllPungs258, O.AllPungs258) {}

    bool FindPattern(int32, const Sets& Combinations, int32) const override {
        // The pair must also be a two, five or eight.
        return Combinations.size() == 5 && std::ranges::all_of(Combinations, [](const auto& Set) {
                   return Set.Type != CombinationType::Chow && Set.Tiles.front().Rank % 3 == 2;
               });
    }
};

class GoldenHook final : public HandPattern {
public:
    GoldenHook(WinMatcher& Parent, const Rules& O)
        : HandPattern(Parent, O, Pattern::GoldenHook, 2) {}
    CombinationPattern GetTargetCombinations() const override {
        return CombinationPattern(4, CombinationType::PungKong);
    }
    bool FindPattern(int32, const Sets& Combinations, int32) const override {
        return std::ranges::all_of(Combinations,
                                   [](const auto& Set) { return Set.ExposureIdx >= 0; });
    }
};

class FullFlush final : public HandPattern {
public:
    FullFlush(WinMatcher& Parent, const Rules& O) : HandPattern(Parent, O, Pattern::FullFlush, 2) {}
    bool FindPattern(int32, const Sets& Combinations, int32) const override {
        const auto Suit = Combinations.front().Tiles.front().Suit;
        return std::ranges::all_of(
            Combinations, [Suit](const auto& Set) { return Set.Tiles.front().Suit == Suit; });
    }
};

class SevenPairs final : public HandPattern {
public:
    SevenPairs(WinMatcher& Parent, const Rules& O)
        : HandPattern(Parent, O, Pattern::SevenPairs, 2) {}
    CombinationPattern GetTargetCombinations() const override {
        return CombinationPattern(7, CombinationType::Pair);
    }
    bool FindPattern(int32, const Sets&, int32) const override {
        return true;
    }
};

bool IsTerminal(FTile Tile) {
    return Tile.Rank == 1 || Tile.Rank == 9;
}

class OutsideHand final : public HandPattern {
public:
    OutsideHand(WinMatcher& Parent, const Rules& O)
        : HandPattern(Parent, O, Pattern::OutsideHand, O.OutsideHand) {}
    bool FindPattern(int32, const Sets& Combinations, int32) const override {
        return Combinations.size() == 5 && std::ranges::all_of(Combinations, [](const auto& Set) {
                   return std::ranges::any_of(Set.Tiles, IsTerminal);
               });
    }
};

class ConcealedHand final : public HandPattern {
public:
    ConcealedHand(WinMatcher& Parent, const Rules& O)
        : HandPattern(Parent, O, Pattern::ConcealedHand, O.ConcealedHand) {}
    bool FindPattern(int32, const Sets& Combinations, int32) const override {
        return std::ranges::all_of(Combinations, [](const auto& Set) {
            return Set.Exposure == ExposureType::None ||
                   Set.Exposure == ExposureType::ConcealedKong;
        });
    }
};

class AllSimples final : public HandPattern {
public:
    AllSimples(WinMatcher& Parent, const Rules& O)
        : HandPattern(Parent, O, Pattern::AllSimples, O.AllSimples) {}
    bool FindPattern(int32, const Sets& Combinations, int32) const override {
        return std::ranges::all_of(Combinations, [](const auto& Set) {
            return std::ranges::none_of(Set.Tiles, IsTerminal);
        });
    }
};

// These patterns depend only on the winning event. Never apply them to
// hypothetical wins when valuing waits at wall exhaustion.
class WinPattern : public ScoredPattern {
public:
    WinPattern(WinMatcher& Parent, const Rules& O, Pattern Id, int32 Han = 1)
        : ScoredPattern(Parent, Id, Han,
                        Id != Pattern::SelfDraw && O.BigHans == Rules::BigHan::IncludeSituational) {
    }

    bool FindPattern(int32 Player, const Sets&, int32) const override {
        const auto Log = Transcript();
        return !Log.empty() && Matches(Player, Log);
    }

protected:
    using Events = std::span<const FTranscriptEvent>;
    virtual bool Matches(int32 Player, Events Log) const = 0;

    bool FirstTurn(int32 Player, Events Log) const {
        return GameInfo().PlayerStates[Player].Discards.Tiles.empty() &&
               std::ranges::none_of(Log, [](const auto& E) {
                   return E.Type == Event::Call || E.Type == Event::CallFirstPhase;
               });
    }

    static bool IsKong(const FTranscriptEvent& E) {
        return E.Type == Event::Call && IsKongCall(static_cast<CallType>(E.Data.front()));
    }
};

class HeavenlyWin final : public WinPattern {
public:
    HeavenlyWin(WinMatcher& Parent, const Rules& O)
        : WinPattern(Parent, O, Pattern::HeavenlyWin, O.HeavenlyWin) {}
    bool Matches(int32 Player, Events Log) const override {
        return IsTsumo() && GameInfo().CommonData.PlayerSeats[Player] == 0 &&
               Log.back().Tiles.size() == 14 && FirstTurn(Player, Log);
    }
};

class EarthlyWin final : public WinPattern {
public:
    EarthlyWin(WinMatcher& Parent, const Rules& O)
        : WinPattern(Parent, O, Pattern::EarthlyWin, O.EarthlyWin),
          AllowFirstDiscard(O.bEarthlyOnFirstDiscard) {}
    bool Matches(int32 Player, Events Log) const override {
        const auto& Seats = GameInfo().CommonData.PlayerSeats;
        if (Seats[Player] == 0 || !FirstTurn(Player, Log))
            return false;
        const auto& Source = Log.back();
        return IsTsumo() ||
               (AllowFirstDiscard && Source.Type == Event::Discard && Seats[Source.Player] == 0 &&
                GameInfo().PlayerStates[Source.Player].Discards.Tiles.size() == 1);
    }

private:
    bool AllowFirstDiscard;
};

class KongTsumo final : public WinPattern {
public:
    KongTsumo(WinMatcher& Parent, const Rules& O) : WinPattern(Parent, O, Pattern::KongTsumo) {}
    bool Matches(int32, Events Log) const override {
        return IsTsumo() && Log.size() >= 2 && IsKong(Log[Log.size() - 2]);
    }
};

class KongDealIn final : public WinPattern {
public:
    KongDealIn(WinMatcher& Parent, const Rules& O) : WinPattern(Parent, O, Pattern::KongDealIn) {}
    bool Matches(int32, Events Log) const override {
        return Log.back().Type == Event::Discard && Log.size() >= 3 &&
               Log[Log.size() - 2].Type == Event::Pick && IsKong(Log[Log.size() - 3]);
    }
};

class RobbingKong final : public WinPattern {
public:
    RobbingKong(WinMatcher& Parent, const Rules& O) : WinPattern(Parent, O, Pattern::RobbingKong) {}
    bool Matches(int32, Events Log) const override {
        return Log.back().Type == Event::CallFirstPhase;
    }
};

class LastTile final : public WinPattern {
public:
    LastTile(WinMatcher& Parent, const Rules& O) : WinPattern(Parent, O, Pattern::LastTile) {}
    bool Matches(int32, Events) const override {
        return GetNumRemainingTiles() == 0;
    }
};

class SelfDraw final : public WinPattern {
public:
    SelfDraw(WinMatcher& Parent, const Rules& O)
        : WinPattern(Parent, O, Pattern::SelfDraw, O.SelfDraw == Rules::Tsumo::ExtraHan ? 1 : 0) {}
    bool Matches(int32, Events) const override {
        return IsTsumo();
    }
};
} // namespace

std::map<int32, std::unique_ptr<PatternMatcher>> CreateSichuanHandPatterns(
    WinMatcher& Parent, const SichuanMahjongOptions& Options) {
    return MakeMany<Rules, AllPungs, GoldenHook, FullFlush, SevenPairs, OutsideHand, AllPungs258,
                    ConcealedHand, AllSimples>(Parent, Options);
}

std::map<int32, std::unique_ptr<PatternMatcher>> CreateSichuanWinPatterns(
    WinMatcher& Parent, const SichuanMahjongOptions& Options) {
    return MakeMany<Rules, HeavenlyWin, EarthlyWin, KongTsumo, KongDealIn, RobbingKong, LastTile,
                    SelfDraw>(Parent, Options);
}

std::map<int32, std::vector<int32>> GetSichuanPatternRelations() {
    return {{ToPatternID(Pattern::GoldenHook), {ToPatternID(Pattern::AllPungs)}},
            {ToPatternID(Pattern::AllPungs258), {ToPatternID(Pattern::AllPungs)}}};
}

std::string_view SichuanPatternName(int32 Id) {
    static constexpr std::array Names{
        "Root",           "All Pungs",      "Golden Hook", "Full Flush",
        "Seven Pairs",    "Outside Hand",   "2-5-8 Pungs", "Concealed Hand",
        "All Simples",    "Heavenly Win",   "Earthly Win", "Kong Tsumo",
        "Ron after Kong", "Robbing a Kong", "Last Tile",   "Tsumo"};
    static_assert(Names.size() == ToPatternID(Pattern::Count));
    return IsValidEnumValue<Pattern>(Id) ? Names[Id] : "Unknown";
}
