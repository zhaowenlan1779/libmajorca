// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/NoGame.h"
#include "Core/CommonMahjongCommon.h"
#include "Core/Rules/NoGameRules.h"

NoGameCall::NoGameCall(MahjongGameView& View, const NoGameRules& InValidator)
    : MahjongCall(View), Validator(InValidator) {}

bool NoGameCall::CheckCall(int32 Player, const FHand& Hand) const {
    return Validator.CanDeclare(Parent, Player, Hand);
}

AllowedEvents NoGameCall::GetAllowedEvents(int32 Player, const FHand& SortedHand) const {
    if (!CheckCall(Player, SortedHand)) {
        return {};
    }
    return {{{.Event = {.Type = TranscriptEventType::Call,
                        .Player = Player,
                        .Data = {static_cast<int32>(CallType::DeclareNoGame)}}}}};
}

bool NoGameCall::ValidateCall(const FTranscriptEvent& Event) const {
    return Event.Type == TranscriptEventType::Call && Event.Data.size() == 1 &&
           Event.Data.front() == static_cast<int32>(CallType::DeclareNoGame) &&
           Event.Tiles.empty() && Event.Player >= 0 &&
           static_cast<std::size_t>(Event.Player) < Parent.GameInfo.PlayerStates.size() &&
           CheckCall(Event.Player, Parent.GameInfo.PlayerStates[Event.Player].Hand);
}
