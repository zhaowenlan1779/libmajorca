#pragma once

#include "Core/CommonMahjongPlayer.h"

namespace MajorcaWeb {
struct Choice {
    FTranscriptEvent Event;
    std::string_view Label;
    int32 Discard = -1;

    std::string_view Kind() const;
};

std::vector<Choice> Choices(const CommonMahjongPlayer& View, int32 Self,
                            MahjongFrontend::Command Command);
} // namespace MajorcaWeb
