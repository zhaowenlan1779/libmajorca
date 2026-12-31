#pragma once

#include <boost/json.hpp>
#include "Core/Rules/MCRMahjong.h"
#include "Core/Rules/RiichiMahjong.h"
#include "Core/Rules/SichuanMahjong.h"
#include "Core/Rules/ZungJungMahjong.h"

namespace MajorcaWeb {
MCRMahjongOptions ConfigureMCR(const boost::json::object&, std::string_view);
ZungJungMahjongOptions ConfigureZungJung(const boost::json::object& Changes);
SichuanMahjongOptions ConfigureSichuan(const boost::json::object& Changes,
                                       std::string_view Preset = "sichuan");
boost::json::object RuleMenu(const RiichiMahjongOptions& House, int Humans);
RiichiMahjongOptions ConfigureRules(const RiichiMahjongOptions& House, std::string_view Preset,
                                    const boost::json::object& Changes);
} // namespace MajorcaWeb
