// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Calls/ConcealedKong.h"
#include "Core/Calls/Multiples.h"
#include "Core/Calls/Riichi.h"
#include "Core/Calls/Ron.h"
#include "Core/Calls/SemiOpenKong.h"
#include "Core/Calls/Tsumo.h"
#include "Core/Rules/RiichiMahjong.h"
#include "Core/WinMatcher/RiichiWinMatcher.h"

RiichiMahjong::RiichiMahjong(RiichiMahjongOptions Options)
    : CommonMahjong({}, std::move(Options.AllTiles), std::move(Options.TileWall)) {
    WinMatcher =
        std::make_unique<RiichiWinMatcher>(*this, Options.PatternOptions, Options.WinOptions);
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(*this, *WinMatcher, Options.RonOptions));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(*this));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering, std::make_unique<Pung>(*this));
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly, std::make_unique<Chow>(*this));
    Calls.emplace_back(CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
                       std::make_unique<SemiOpenKong>(*this, Options.SemiOpenKongOptions));
    Calls.emplace_back(
        CallType::ConcealedKong, CallOrdering::BeforeDiscard,
        std::make_unique<ConcealedKong>(*this, Options.ConcealedKongOptions, *WinMatcher));
    Calls.emplace_back(CallType::Riichi, CallOrdering::BeforeDiscard,
                       std::make_unique<Riichi>(*this, *WinMatcher, Options.RiichiOptions));
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(*this, *WinMatcher, Options.TsumoOptions));
}

RiichiMahjong::~RiichiMahjong() = default;
