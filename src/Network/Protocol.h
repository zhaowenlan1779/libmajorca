#pragma once

#include <boost/json.hpp>
#include "Core/MahjongRule.h"

namespace MajorcaNet {
inline constexpr int Version = 1;

// A full-fidelity event, including unknown tiles in seat-filtered events.
// Only the server sends these. Peers respond with a turn and choice index.
boost::json::object Encode(const FTranscriptEvent& Event);
// Reject malformed wire records. Gameplay semantics still require a trusted host.
FTranscriptEvent Decode(const boost::json::value& Record);
} // namespace MajorcaNet
