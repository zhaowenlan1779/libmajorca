#pragma once

#include <array>
#include <cstdint>
#include "Core/Rules/MCRMahjong.h"
#include "Core/Rules/RiichiMahjong.h"
#include "Core/Rules/SichuanMahjong.h"
#include "Core/Rules/ZungJungMahjong.h"

struct GauntletOptions {
    RiichiMahjongOptions Riichi = StandardRiichiOptions();
    ZungJungMahjongOptions ZungJung;
    SichuanMahjongOptions Sichuan;
    MCRMahjongOptions MCR = MCRMahjongOptions::MIL2025();

    int32 PerHundredRiichi = 1;
    int32 PerZungJung = 1;
    int32 PerSichuan = 10;
    int32 PerMCR = 1;
    std::optional<uint32> Seed;
};

using MatchRules = std::variant<RiichiMahjongOptions, SichuanMahjongOptions, ZungJungMahjongOptions,
                                MCRMahjongOptions, GauntletOptions>;

// A gauntlet owns the schedule and ledger. Each cycle runs an ordinary match
// with its own wall, player models, calls, win matcher and AI.
class Gauntlet {
public:
    explicit Gauntlet(GauntletOptions Options);
    enum class Family { Riichi, ZungJung, Sichuan, MCR };
    Family Current() const {
        return Order[Wind - 1];
    }
    int32 Cycle() const {
        return Wind;
    }
    bool Last() const {
        return Wind == 4;
    }
    int32 Deal(int32 LocalDeal) const {
        return CompletedDeals + LocalDeal;
    }
    std::vector<int32> Seats() const;
    MatchRules Rules() const;
    void Advance(const FGameInfo& Final);

    // Fixed point in hundredths of a global point. Only convert for display.
    std::int64_t Convert(int32 Change) const;
    std::int64_t Score(const FGameInfo& Info, int32 Player, bool Ended) const;
    void Observe(const FTranscriptEvent& Event, int32 Pool);

private:
    GauntletOptions Config;
    std::array<Family, 4> Order{Family::Riichi, Family::ZungJung, Family::Sichuan, Family::MCR};
    std::vector<int32> Opening{0, 1, 2, 3};
    int32 Wind = 1;
    int32 CompletedDeals = 0;
    std::array<std::int64_t, 4> Totals{};
    std::array<int32, 4> Deposits{};
    int32 RiichiOpening(int32 Player) const;
};
