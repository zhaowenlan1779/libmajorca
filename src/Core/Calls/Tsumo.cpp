// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Tsumo.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

Tsumo::Tsumo(MahjongGameView& InParent, WinMatcher& InWinMatcher, const TsumoOptions& InOptions)
    : MahjongCall(InParent), WinMatch(InWinMatcher), Options(InOptions) {}
Tsumo::~Tsumo() = default;

bool Tsumo::CheckBasic(int32 Player) const {
    return Player == Parent.NextDiscardPlayer;
}

AllowedEvents Tsumo::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (!CheckBasic(Player)) {
        return {};
    }
    FTranscriptEvent CandidateEvent{.Type = TranscriptEventType::Call,
                                    .Player = Player,
                                    .Data = {static_cast<int32>(CallType::Tsumo)}};
    if (ValidateCall(CandidateEvent)) {
        return {{{.Event = std::move(CandidateEvent)}}};
    } else {
        return {};
    }
}

bool Tsumo::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Data.size() != 1 || Event.Data.front() != static_cast<int32>(CallType::Tsumo) ||
        !Event.Tiles.empty()) {
        return false;
    }
    if (!CheckBasic(Event.Player)) {
        return false;
    }

    const auto& PlayerState = Parent.GameInfo.PlayerStates[Event.Player];
    if (PlayerState.bDisqualified || !WinMatch.IsTsumoAllowed(Event.Player)) {
        return false;
    }
    if (!Options.bAllowImmediateChonbo && WinMatch.IsTsumoAutomaticChonbo(Event.Player)) {
        return false;
    }

    auto Hand = PlayerState.Hand;
    SortHand(Hand);
    // A ruleset can award a situational win even without a standard hand shape.
    if (!Options.bOnlyValidWin && WinMatch.IsWinningInForm(Hand)) {
        return true;
    }
    const auto Tiles = Parent.GetLastPickedTiles();
    const auto LastTile = Tiles.empty() ? std::nullopt : std::optional{Tiles.back()};
    return WinMatch.ScoreWin(Event.Player, Hand, LastTile, true).has_value();
}
