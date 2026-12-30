#include "Core/Charleston/SingleRoundCharleston.h"
#include "Core/CommonMahjong.h"

using Event = TranscriptEventType;

SingleRoundCharleston::SingleRoundCharleston(CharlestonRoundOptions Exchange, bool DeclareSuit)
    : Exchange(Exchange), DeclareSuit(DeclareSuit) {}

void SingleRoundCharleston::StartCharleston(std::size_t Players) {
    Complete = false;
    if (DeclareSuit)
        Suits.assign(Players, -1);
    if (Exchange.ExchangeCount) {
        Round.emplace(Players, Exchange);
        Prompt = Command::ReadyForExchange;
    } else {
        AfterExchange();
    }
}

void SingleRoundCharleston::AfterExchange() {
    Complete = !DeclareSuit;
    Prompt = DeclareSuit ? Command::ReadyForSuit : Command::None;
}

std::optional<CharlestonRoundOptions> SingleRoundCharleston::GetExchangeOptions(int32 P) const {
    return Round ? Round->GetOptions(P) : std::nullopt;
}

std::vector<FTranscriptEvent> SingleRoundCharleston::GetChoices(int32 P) const {
    std::vector<FTranscriptEvent> Out;
    if (Prompt == Command::ReadyForSuit && Suits.at(P) == -1) {
        for (auto Suit : {TileSuit::Characters, TileSuit::Bamboos, TileSuit::Dots})
            Out.push_back(
                {.Type = Event::CharlestonOption, .Player = P, .Data = {static_cast<int32>(Suit)}});
    }
    return Out;
}

bool SingleRoundCharleston::ProcessInput(CommonMahjong& Game, FTranscriptEvent E) {
    if (Exchanging())
        return Round->ProcessInput(Game, std::move(E));

    if (Complete || Suits[E.Player] != -1 || E.Type != Event::CharlestonOption ||
        E.bIsLastPickedTile || !E.Tiles.empty() || E.Data.size() != 1 ||
        !IsValidEnumValue<TileSuit>(E.Data[0]) || !IsNumberedSuit(static_cast<TileSuit>(E.Data[0])))
        return false;
    Suits[E.Player] = E.Data[0];
    if (std::find(Suits.begin(), Suits.end(), -1) == Suits.end())
        Game.PublishEvent({.Type = Event::CharlestonOption, .Data = Suits});
    return true;
}

void SingleRoundCharleston::ApplyEvent(MahjongGameView& View, const FTranscriptEvent& E,
                                       TileVisibility Visibility) {
    Prompt = Command::None;
    if (Exchanging()) {
        Round->ApplyEvent(View, E, Visibility);
        if (Round->IsComplete())
            AfterExchange();
        return;
    }
    assert(E.Type == Event::CharlestonOption && DeclareSuit && E.Data.size() == Suits.size());
    for (std::size_t P = 0; P < Suits.size(); ++P)
        View.GameInfo.PlayerStates[P].ExcludeSuit = E.Data[P];
    Complete = true;
}
