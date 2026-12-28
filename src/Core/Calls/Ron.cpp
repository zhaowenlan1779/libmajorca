// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/Ron.h"
#include "Core/CommonMahjong.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

Ron::Ron(MahjongGameView& InParent, WinMatcher& InWinMatcher, const RonOptions& InOptions)
    : MahjongCall(InParent), WinMatch(InWinMatcher), Options(InOptions) {}
Ron::~Ron() = default;

AllowedEvents Ron::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (CheckCall(Player, SortedHand)) {
        return {{{.Event = {.Type = TranscriptEventType::Call,
                            .Player = Player,
                            .Data = {static_cast<int32>(CallType::Ron)}}}}};
    } else {
        return {};
    }
}

bool Ron::CheckCall(int32 Player, const FHand& SortedHand) const {
    const auto& LastEvent = Parent.Transcript.back();
    if (LastEvent.Type == TranscriptEventType::Call &&
        (LastEvent.Data[0] == static_cast<int32>(CallType::Ron) ||
         LastEvent.Data[0] == static_cast<int32>(CallType::Tsumo))) {

        return false;
    }
    if (Parent.GameInfo.PlayerStates[Player].bDisqualified || !WinMatch.IsRonAllowed(Player)) {
        return false;
    }
    if (!Options.bAllowImmediateChonbo && WinMatch.IsRonAutomaticChonbo(Player)) {
        return false;
    }

    const auto Tile = LastEvent.Tiles.back();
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
    return Event.Data.size() == 1 && Event.Data.front() == static_cast<int32>(CallType::Ron) &&
           Event.Tiles.empty();
}

void Ron::ExecuteCall(CommonMahjong& Game, FTranscriptEvent Event) {
    AddPendingWin(Game, std::move(Event));
}
