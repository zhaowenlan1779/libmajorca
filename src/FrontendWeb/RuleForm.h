#pragma once

#include <boost/json.hpp>
#include "Core/Rules/RiichiMahjong.h"
#include "Core/Rules/SichuanMahjong.h"

namespace MajorcaWeb {
SichuanMahjongOptions ConfigureSichuan(const boost::json::object& Changes,
                                       std::string_view Preset = "sichuan");
boost::json::object RuleMenu(const RiichiMahjongOptions& House, int Humans);
RiichiMahjongOptions ConfigureRules(const RiichiMahjongOptions& House, std::string_view Preset,
                                    const boost::json::object& Changes);
} // namespace MajorcaWeb
