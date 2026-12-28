#pragma once

#include <span>
#include "Core/MahjongRule.h"

struct RiichiInterruptionRules {
    bool Flower = false;
    bool JokerExchange = false;
    bool ConcealedKong = true;
    bool TsumoWin = false;

    bool IsInterruption(std::span<const FTranscriptEvent> Events, std::size_t Index) const {
        const auto& Event = Events[Index];
        if (Event.Type == TranscriptEventType::Win) {
            // A successful Ron interrupts play. Its declaration alone may result in Chonbo.
            // Simultaneous claims are all published before any of their outcomes.
            const auto& Source = Events[Event.CheckedWinSourceIndex(Index)];
            return Source.Type != TranscriptEventType::Pick || TsumoWin;
        }

        // Declarations and first phases do not interrupt play by themselves.
        if (Event.Type != TranscriptEventType::Call) {
            return false;
        }
        switch (static_cast<CallType>(Event.Data.front())) {
        case CallType::Riichi:
        case CallType::Ron:
        case CallType::Tsumo:
            return false;
        case CallType::Flower:
            return Flower;
        case CallType::JokerExchange:
            return JokerExchange;
        case CallType::ConcealedKong:
            return ConcealedKong;
        default:
            return true;
        }
    }

    bool HasInterruption(std::span<const FTranscriptEvent> Events) const {
        for (std::size_t i = 0; i < Events.size(); ++i) {
            if (IsInterruption(Events, i)) {
                return true;
            }
        }
        return false;
    }
};
