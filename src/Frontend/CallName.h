#pragma once

#include <map>
#include <string_view>
#include "Core/MahjongRule.h"

inline std::string_view CallShortName(CallType Type) {
    static const std::map<CallType, std::string_view> CallShortNames{{
        {CallType::Chow, "Chow"},
        {CallType::Pung, "Pung"},
        {CallType::OpenKong, "Kong"},
        {CallType::Quint, "Quint"},
        {CallType::Sextet, "Sextet"},
        {CallType::Ron, "Ron"},
        {CallType::Tsumo, "Tsumo"},
        {CallType::SemiOpenKong, "Kong"},
        {CallType::ConcealedKong, "Kong"},
        {CallType::Flower, "Flower"},
        {CallType::Riichi, "Riichi"},
        {CallType::JokerExchange, "Joker"},
        {CallType::DeclareNoGame, "NoGame"},
        {CallType::DeadHand, "Dead"},
    }};
    return CallShortNames.at(Type);
}
