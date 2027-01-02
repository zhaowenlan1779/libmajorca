#include <algorithm>
#include <cmath>
#include <stdexcept>
#include "Core/Rules/Gauntlet.h"

Gauntlet::Gauntlet(GauntletOptions Options) : Config(std::move(Options)) {
    if (Config.Riichi.CommonOptions.NumPlayers != 4 || Config.MCR.IsTwoHand() ||
        Config.Sichuan.bTeams)
        throw std::invalid_argument("Gauntlet requires four individual players");
    for (auto Rate :
         {Config.PerHundredRiichi, Config.PerZungJung, Config.PerSichuan, Config.PerMCR})
        if (Rate < 1 || Rate > 1000)
            throw std::invalid_argument("Invalid global point rate");

    std::mt19937 Random(Config.Seed ? *Config.Seed : std::random_device{}());
    std::shuffle(Order.begin(), Order.end(), Random);
    std::shuffle(Opening.begin(), Opening.end(), Random);

    Config.Sichuan.Deals = 4;
    Config.Sichuan.SeatChange = CommonMahjongOptions::GameSeatChange::Rotation;
    Config.ZungJung.Cycles = Config.MCR.Cycles = 4;
    auto& C = Config.Riichi.CommonOptions;
    C.NumGamesPerSet = C.RegularNumSets = C.MaxNumSets = 4;
    C.MinScore = std::numeric_limits<int32>::min();
    C.MaxScore = std::numeric_limits<int32>::max();
    C.PlacementBonus.clear();
    C.bAwardFinalDeposits = false;
    C.OyaEndGameOnLastTenPai = C.OyaEndGameOnLastWin = CommonMahjongOptions::OyaOption::Never;
    Config.Riichi.Riichi.bAllowNegative = true;
}

std::vector<int32> Gauntlet::Seats() const {
    return MCRMahjongMatch::CycleSeats(Opening, Wind);
}

// Give the Riichi AI the overall gaps in its own units. The opening projection
// cancels out of the ledger, so a non-integral conversion never changes scores.
int32 Gauntlet::RiichiOpening(int32 Player) const {
    return static_cast<int32>(std::round(double(Totals[Player]) / Config.PerHundredRiichi));
}

MatchRules Gauntlet::Rules() const {
    switch (Current()) {
    case Family::Riichi: {
        auto R = Config.Riichi;
        for (int32 P = 0; P < 4; ++P)
            R.CommonOptions.StartScore[P] = RiichiOpening(P);
        return R;
    }
    case Family::ZungJung:
        return Config.ZungJung;
    case Family::Sichuan:
        return Config.Sichuan;
    case Family::MCR:
        return Config.MCR;
    }
    throw std::logic_error("Unknown gauntlet rules");
}

std::int64_t Gauntlet::Convert(int32 Change) const {
    const std::int64_t Amount = Change;
    switch (Current()) {
    case Family::Riichi:
        return Amount * Config.PerHundredRiichi;
    case Family::ZungJung:
        return Amount * 100 * Config.PerZungJung;
    case Family::Sichuan:
        return Amount * 100 * Config.PerSichuan;
    case Family::MCR:
        return Amount * 100 * Config.PerMCR;
    }
    throw std::logic_error("Unknown gauntlet rules");
}

void Gauntlet::Observe(const FTranscriptEvent& Event, int32 Pool) {
    if (Current() != Family::Riichi || Event.ScoreChanges.empty())
        return;
    if (!Pool)
        Deposits.fill(0);
    else if (Event.Type == TranscriptEventType::Call &&
             Event.Data.front() == static_cast<int32>(CallType::Riichi))
        Deposits[Event.Player] -= Event.ScoreChanges[Event.Player];
}

std::int64_t Gauntlet::Score(const FGameInfo& Info, int32 Player, bool Ended) const {
    auto Change = Info.PlayerPersistentStates[Player].Score;
    if (Current() == Family::Riichi) {
        Change -= RiichiOpening(Player);
        if (Ended)
            Change += Deposits[Player];
    }
    return Totals[Player] + Convert(Change);
}

void Gauntlet::Advance(const FGameInfo& Final) {
    if (Last())
        throw std::logic_error("Gauntlet already complete");
    for (int32 P = 0; P < 4; ++P)
        Totals[P] = Score(Final, P, true);
    CompletedDeals += Final.CommonData.TotalGameIndex;
    ++Wind;
}
