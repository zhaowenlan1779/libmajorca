#pragma once

#include <string>

namespace MajorcaWeb {
// Independent 256-bit bearer secrets for browser identity and seat recovery.
std::string NewSecret();
} // namespace MajorcaWeb
