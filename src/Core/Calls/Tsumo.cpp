// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Tsumo.h"
#include "Core/CommonMahjong.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

Tsumo::Tsumo(MahjongGameView& InParent, WinMatcher& InWinMatcher, const TsumoOptions& InOptions)
    : MahjongCall(InParent), WinMatch(InWinMatcher), Options(InOptions) {}
Tsumo::~Tsumo() = default;

AllowedEvents Tsumo::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    FTranscriptEvent CandidateEvent{.Type = TranscriptEventType::Call,
                                    .Player = Player,
                                    .Data = {static_cast<int32>(CallType::Tsumo)}};
    if (ValidateCall(CandidateEvent)) {
        return std::vector<FTranscriptEvent>{std::move(CandidateEvent)};
    } else {
        return std::vector<FTranscriptEvent>{};
    }
}

bool Tsumo::ValidateCall(const FTranscriptEvent& Event) const {
    if (Parent.GameInfo.PlayerStates[Event.Player].bDisqualified ||
        !WinMatch.IsTsumoAllowed(Event.Player)) {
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
    AddPendingWin(Game, Event);
}
