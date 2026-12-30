#pragma once

#include "Core/CommonMahjongPlayer.h"

namespace MajorcaWeb {
std::string_view CallLabel(CallType Type);

struct Choice {
    FTranscriptEvent Event;
    std::string_view Label;
    int32 Discard = -1;
    std::optional<CharlestonRoundOptions> Exchange;

    std::string_view Kind() const;
};

std::vector<Choice> Choices(const CommonMahjongPlayer& View, int32 Self,
                            MahjongFrontend::Command Command);
} // namespace MajorcaWeb
