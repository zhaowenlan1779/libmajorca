// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Tsumo.h"
#include "Core/CommonMahjong.h"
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

void Tsumo::ExecuteCall(CommonMahjong& Game, FTranscriptEvent Event) {
    AddPendingWin(Game, std::move(Event));
}
