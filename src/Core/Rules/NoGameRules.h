#pragma once

#include <optional>
#include "Core/MahjongRule.h"

struct MahjongGameView;
class WinMatcher;

// A ruleset can support declarations, automatic draws, or both.
class NoGameRules {
public:
    virtual ~NoGameRules() = default;

    virtual bool CanDeclare(const MahjongGameView& View, int32 Player, const FHand& Hand) const {
        return false;
    }

    virtual bool CanOfferCall(const MahjongGameView& View, CallType Type, bool bPending) const {
        return !bPending;
    }

    // Called after each resolved event has been applied to this view.
    virtual std::optional<GameEndReason> CheckEvent(const MahjongGameView& View,
                                                    const FTranscriptEvent& Event) const {
        return {};
    }

    struct Reveal {
        int32 Player;
        ChonboReason Penalty = ChonboReason::None;
    };

    // Server only. Resolve all checks before publishing any hands or penalties.
    virtual std::vector<Reveal> GetReveals(const MahjongGameView& View, GameEndReason Reason,
                                           const WinMatcher& Matcher) const {
        return {};
    }

    virtual std::optional<GameEndReason> CheckRon(int32 ValidRons) const {
        return {};
    }
};
