#pragma once

#include "Core/Rules/NoGameRules.h"
#include "Core/Rules/RiichiInterruption.h"

struct RiichiMahjongOptions;

struct NoGameOptions {
    bool bAllowNineNine = true;
    bool bAbortOnFourWinds = true;
    bool bAbortOnFourRiichi = true;

    // Nine Nines and Four Winds share the first-round interruption rules.
    RiichiInterruptionRules Interruptions;

    // AfterDiscard gives the declarer a replacement draw and allows Ron on the discard.
    enum class FourKongsTiming { Disabled, Immediately, AfterDiscard };
    FourKongsTiming FourKongs = FourKongsTiming::AfterDiscard;

    // NoException applies the selected timing even if one player owns all four.
    enum class SamePlayerRule { NoException, ForbidFurtherKongs, AbortOnFifth };
    SamePlayerRule FourKongsBySamePlayer = SamePlayerRule::ForbidFurtherKongs;

    // Pass a player to evaluate a prospective successful kong.
    FourKongsTiming KongDrawTiming(const FGameInfo& Game, int32 NextPlayer = -1) const;
};

class RiichiNoGameRules final : public NoGameRules {
public:
    explicit RiichiNoGameRules(const RiichiMahjongOptions& Options);

    bool CanDeclare(const MahjongGameView& View, int32 Player, const FHand& Hand) const override;
    bool CanOfferCall(const MahjongGameView& View, CallType Type, bool bPending) const override;
    std::optional<GameEndReason> CheckEvent(const MahjongGameView& View,
                                            const FTranscriptEvent& Event) const override;
    std::vector<Reveal> GetReveals(const MahjongGameView& View, GameEndReason Reason,
                                   const WinMatcher& Matcher) const override;
    std::optional<GameEndReason> CheckRon(int32 ValidRons) const override;

private:
    NoGameOptions Options;
    bool bAbortOnDoubleRon;
    bool bAbortOnTripleRon;
};
