// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Ron.h"
#include "Core/WinMatcher/WinMatcher.h"
#include "Core/CommonMahjong.h"
#include "Core/SearchCombination.h"

Ron::Ron(MahjongGameView& InParent, WinMatcher& InWinMatcher, const RonOptions& InOptions)
    : MahjongCall(InParent), WinMatch(InWinMatcher), Options(InOptions) {}
Ron::~Ron() = default;

bool Ron::CheckCall(int32 Player, const FHand& SortedHand) const {
    if (Parent.GameInfo.PlayerStates[Player].bDisqualified || !WinMatch.IsRonAllowed(Player)) {
        return false;
    }
    if (!Options.bAllowImmediateChonbo && WinMatch.IsRonAutomaticChonbo(Player)) {
        return false;
    }

    const auto Tile = Parent.Transcript.back().Tiles.back();
    auto Hand = SortedHand;
    Hand.PureHand.emplace_back(Tile);
    SortHand(Hand);

    if (Options.bOnlyValidWin) {
        return WinMatch.ScoreWin(Player, Hand, Tile, true).has_value();
    } else {
        return WinMatch.IsWinningInForm(Hand);
    }
}

bool Ron::ValidateCall(const FTranscriptEvent& Event) const {
    // So long as it passes the Check, nothing can be wrong here (no parameter required for vanilla)
    return true;
}

void Ron::ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) {
    const bool bAutoChonbo = WinMatch.IsRonAutomaticChonbo(Event.Player);

    auto EventToSend = Event;
    EventToSend.ScoreChanges.clear();
    EventToSend.ScoreChanges.resize(Parent.GameInfo.PlayerStates.size());
    ApplyEvent(Game, std::move(EventToSend));

    if (bAutoChonbo) {
        OnChonbo(Game, Event.Player, WinMatch.GetChonboScoreChanges(Event.Player));
        return;
    }

    const auto Tile = Parent.Transcript.back().Tiles.back();

    auto Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    Hand.PureHand.emplace_back(Tile);
    SortHand(Hand);

    const auto Win = WinMatch.ScoreWin(Event.Player, Hand, Tile);
    if (Win.has_value()) {
        OnWinningHand(Game, Event.Player, WinMatch.CalculateScoreChanges(Event.Player, *Win));
    } else {
        OnChonbo(Game, Event.Player, WinMatch.GetChonboScoreChanges(Event.Player));
    }
}

void Ron::OnEvent(const FTranscriptEvent& Event) {
    Parent.Transcript.emplace_back(Event);
}
