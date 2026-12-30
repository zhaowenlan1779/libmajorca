#pragma once

#include <boost/json.hpp>
#include "Core/Rules/RiichiMahjong.h"

namespace MajorcaWeb {
boost::json::object RuleMenu(const RiichiMahjongOptions& House, int Humans);
RiichiMahjongOptions ConfigureRules(const RiichiMahjongOptions& House, std::string_view Preset,
                                    const boost::json::object& Changes);
} // namespace MajorcaWeb
