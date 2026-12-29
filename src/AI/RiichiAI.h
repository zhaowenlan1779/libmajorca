#pragma once

#include <string_view>
#include "AI/Analysis.h"

namespace RiichiAI {
enum class Style { Efficiency, Attack, Balanced };

// Parameters shared by the named profiles and custom arena entrants.
struct Weights {
    double Caution = 1.0;
    double Value = 1.0;
    double Ukeire = 1.0;
    double Wait = 1.0;
    bool PreferDama = false;
};

// All three profiles use the same opponent estimates and responsibility penalty.
namespace Profiles {
inline constexpr Weights Aggressive{.Caution = 0.55};
inline constexpr Weights Balanced{};
inline constexpr Weights Defensive{.Caution = 1.45, .PreferDama = true};

constexpr std::optional<Weights> Find(std::string_view Name) {
    if (Name == "aggressive")
        return Aggressive;
    if (Name == "balanced")
        return Balanced;
    if (Name == "defensive")
        return Defensive;
    return std::nullopt;
}
} // namespace Profiles

struct Evaluation {
    FTranscriptEvent Discard;
    Progress Hand;
    double Value = 0;
    double Shape = 0;
    double EarlyHonor = 0;
    double FutureValue = 0;
    double ReserveCost = 0;
    double WaitQuality = 0;
    Threat Danger;
    double Utility = 0;
    bool Furiten = false;
    bool HasYaku = false;
    double MeanRonPoints = 0;
};

// The policy only consumes a player's local view. Both frontends and
// benchmarks can inspect the ordered alternatives without taking an action.
std::vector<Evaluation> RankDiscards(CommonMahjongPlayer& View, int Self,
                                     const RiichiMahjongOptions& Rules, Style Policy,
                                     Weights Tuning = {});
FTranscriptEvent Decide(CommonMahjongPlayer& View, int Self, const RiichiMahjongOptions& Rules,
                        Style Policy, MahjongFrontend::Command Command, Weights Tuning = {});

// Pull decisions after all clients have received the event. A newer command
// supersedes an outstanding response (e.g. a higher-priority Ron).
class Frontend final : public MahjongFrontend {
public:
    Frontend(CommonMahjongPlayer& Player, int Seat, const RiichiMahjongOptions& Rules,
             Style Policy = Style::Balanced, Weights Tuning = {});
    void ProcessEvent(const FTranscriptEvent& Event) override;
    void ProcessCommand(Command Next) override;
    // Resolve a pass immediately, leaving a real call pending for TakeAction.
    std::optional<FTranscriptEvent> TakePass();
    std::optional<FTranscriptEvent> TakeAction();
    Command Pending() const {
        return Ready;
    }

private:
    CommonMahjongPlayer& View;
    int Self;
    RiichiMahjongOptions Options;
    Style Strategy;
    Weights Parameters;
    Command Ready = Command::None;
    std::optional<FTranscriptEvent> PreparedCall;
};
} // namespace RiichiAI
