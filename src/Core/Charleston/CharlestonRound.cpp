// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <stdexcept>
#include "Core/Charleston/CharlestonRound.h"
#include "Core/CommonMahjong.h"

using Event = TranscriptEventType;

CharlestonRound::CharlestonRound(std::size_t Players, CharlestonRoundOptions Options)
    : Options(Options), Choices(Players), RemainingPicks(Players) {
    if (Players < 2 || Options.ExchangeCount <= 0 || Options.SeatOffset < 0 ||
        static_cast<std::size_t>(Options.SeatOffset) >= Players)
        throw std::invalid_argument("Invalid Charleston exchange");
}

std::optional<CharlestonRoundOptions> CharlestonRound::GetOptions(int32 Player) const {
    if (IsComplete() || Choices.at(Player))
        return {};
    return Options;
}

bool CharlestonRound::ProcessInput(CommonMahjong& Game, FTranscriptEvent E) {
    const auto P = E.Player; // Range checked by CommonMahjong.
    if (IsComplete() || Choices[P] || E.Type != Event::CharlestonDiscard || E.bIsLastPickedTile ||
        !E.Data.empty() || E.Tiles.size() != static_cast<std::size_t>(Options.ExchangeCount))
        return false;
    auto Hand = Game.GameInfo.PlayerStates[P].Hand.PureHand;
    for (const auto& Tile : E.Tiles)
        if ((Options.bSameSuit && Tile.Suit != E.Tiles.front().Suit) || !EraseSingle(Hand, Tile))
            return false;
    Choices[P] = std::move(E);
    if (std::all_of(Choices.begin(), Choices.end(), [](const auto& C) { return C.has_value(); }))
        Exchange(Game);
    return true;
}

void CharlestonRound::Exchange(CommonMahjong& Game) const {
    const int32 N = static_cast<int32>(Choices.size());
    const int32 Offset = Options.SeatOffset
                             ? Options.SeatOffset
                             : std::uniform_int_distribution<int32>(1, N - 1)(Game.Parent.Gen);
    const auto& Seats = Game.GameInfo.CommonData.PlayerSeats;
    auto PublishPrivate = [&](const FTranscriptEvent& E) {
        auto Hidden = E;
        for (auto& Tile : Hidden.Tiles)
            Tile = TileVisibility::ForOpponent(Tile);
        Game.PublishEvent(E, Hidden);
    };
    for (const auto& Choice : Choices)
        PublishPrivate(*Choice);
    for (int32 P = 0; P < N; ++P) {
        const auto Source = std::find(Seats.begin(), Seats.end(), (Seats[P] + N - Offset) % N);
        PublishPrivate({.Type = Event::CharlestonPick,
                        .Player = P,
                        .Tiles = Choices[Source - Seats.begin()]->Tiles,
                        .Data = {Offset}});
    }
}

void CharlestonRound::ApplyEvent(MahjongGameView& View, const FTranscriptEvent& E,
                                 TileVisibility Visibility) {
    auto& Hand = View.GameInfo.PlayerStates[E.Player].Hand;
    if (E.Type == Event::CharlestonDiscard) {
        for (const auto& Tile : E.Tiles)
            Visibility.RemoveFromHand(Hand, E.Player, Tile);
    } else {
        assert(E.Type == Event::CharlestonPick && RemainingPicks > 0);
        Hand.PureHand.insert(Hand.PureHand.end(), E.Tiles.begin(), E.Tiles.end());
        --RemainingPicks;
    }
}
