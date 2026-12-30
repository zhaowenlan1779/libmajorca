#pragma once

#include "Core/Charleston/Charleston.h"

// A single optional tile exchange followed by an optional suit declaration.
// The two stages are independent in Sichuan Mahjong.
class SingleRoundCharleston final : public Charleston {
public:
    SingleRoundCharleston(CharlestonRoundOptions Exchange, bool DeclareSuit);
    void StartCharleston(std::size_t Players) override;
    bool ProcessInput(CommonMahjong& Game, FTranscriptEvent Event) override;
    void ApplyEvent(MahjongGameView& View, const FTranscriptEvent& Event,
                    TileVisibility Visibility) override;
    std::optional<CharlestonRoundOptions> GetExchangeOptions(int32 Player) const override;
    std::vector<FTranscriptEvent> GetChoices(int32 Player) const override;

private:
    void AfterExchange();
    bool Exchanging() const {
        return Round && !Round->IsComplete();
    }

    CharlestonRoundOptions Exchange;
    bool DeclareSuit;
    std::optional<CharlestonRound> Round;
    std::vector<int32> Suits;
};
