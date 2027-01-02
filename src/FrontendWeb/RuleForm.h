#pragma once

#include <boost/json.hpp>
#include "Core/Rules/Gauntlet.h"

namespace MajorcaWeb {
GauntletOptions ConfigureGauntlet(const RiichiMahjongOptions& House, const boost::json::object& Changes);
MCRMahjongOptions ConfigureMCR(const boost::json::object&, std::string_view);
ZungJungMahjongOptions ConfigureZungJung(const boost::json::object& Changes);
SichuanMahjongOptions ConfigureSichuan(const boost::json::object& Changes,
                                       std::string_view Preset = "sichuan");
boost::json::object RuleMenu(const RiichiMahjongOptions& House, int Humans);
RiichiMahjongOptions ConfigureRules(const RiichiMahjongOptions& House, std::string_view Preset,
                                    const boost::json::object& Changes);
} // namespace MajorcaWeb
