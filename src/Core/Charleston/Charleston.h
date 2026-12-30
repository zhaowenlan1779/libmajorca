// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include "Core/Charleston/CharlestonRound.h"

class CommonMahjong;
struct MahjongGameView;

// The same controller runs on the server and every player. Only the server
// collects private submissions. Published events advance every controller.
class Charleston {
public:
    using Command = MahjongFrontend::Command;
    virtual ~Charleston() = default;

    virtual void StartCharleston(std::size_t Players) = 0;
    virtual bool ProcessInput(CommonMahjong& Game, FTranscriptEvent Event) = 0;
    virtual void ApplyEvent(MahjongGameView& View, const FTranscriptEvent& Event,
                            TileVisibility Visibility) = 0;
    // An exchange is a tile selection. Only discrete decisions (e.g. suit)
    // need a list of candidate events.
    virtual std::optional<CharlestonRoundOptions> GetExchangeOptions(int32 Player) const = 0;
    virtual std::vector<FTranscriptEvent> GetChoices(int32 Player) const { return {}; }

    Command GetPrompt() const { return Prompt; }
    bool IsComplete() const { return Complete; }

protected:
    // Intermediate events in a batch do not prompt the player again.
    Command Prompt = Command::None;
    bool Complete = false;
};
