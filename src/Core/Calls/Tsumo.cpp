// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Tsumo.h"
#include "Core/CommonMahjong.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

Tsumo::Tsumo(MahjongGameView& InParent, WinMatcher& InWinMatcher, const TsumoOptions& InOptions)
    : MahjongCall(InParent), WinMatch(InWinMatcher), Options(InOptions) {}
Tsumo::~Tsumo() = default;

bool Tsumo::ValidateCall(const FTranscriptEvent& Event) const {
    if (Parent.GameInfo.PlayerStates[Event.Player].bDisqualified || !WinMatch.IsTsumoAllowed(Event.Player)) {
        return false;
    }

    auto Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    SortHand(Hand);
    if (Options.bOnlyValidWin) {
        const auto Tiles = Parent.GetLastPickedTiles();
        if (Tiles.empty()) {
            return WinMatch.ScoreWin(Event.Player, Hand, {}, true).has_value();
        } else {
            return WinMatch.ScoreWin(Event.Player, Hand, Tiles.back(), true).has_value();
        }
    } else {
        return WinMatch.IsWinningInForm(Hand);
    }
}

void Tsumo::ExecuteCall(CommonMahjong& Game, const FTranscriptEvent& Event) {
    const bool bAutoChonbo = WinMatch.IsTsumoAutomaticChonbo(Event.Player);

    auto EventToSend = Event;
    EventToSend.ScoreChanges.clear();
    EventToSend.ScoreChanges.resize(Parent.GameInfo.PlayerStates.size());
    ApplyEvent(Game, std::move(EventToSend));

    if (bAutoChonbo) {
        OnChonbo(Game, Event.Player, WinMatch.GetChonboScoreChanges(Event.Player));
        return;
    }

    const auto Tiles = Parent.GetLastPickedTiles();

    auto Hand = Parent.GameInfo.PlayerStates[Event.Player].Hand;
    SortHand(Hand);

    const auto Win = Tiles.empty() ? WinMatch.ScoreWin(Event.Player, Hand, {})
                                   : WinMatch.ScoreWin(Event.Player, Hand, Tiles.back());
    if (Win.has_value()) {
        OnWinningHand(Game, Event.Player, WinMatch.CalculateScoreChanges(Event.Player, *Win));
    } else {
        OnChonbo(Game, Event.Player, WinMatch.GetChonboScoreChanges(Event.Player));
    }
}

void Tsumo::OnEvent(const FTranscriptEvent& Event) {
    Parent.Transcript.emplace_back(Event);
}
