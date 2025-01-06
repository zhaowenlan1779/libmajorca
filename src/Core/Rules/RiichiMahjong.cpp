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

RiichiMahjong::RiichiMahjong(RiichiMahjongOptions Options, CommonMahjongMatch& Parent, FGameInfo InitGameInfo)
    : CommonMahjong(Parent, std::move(InitGameInfo)),
      RiichiOptions(Options.GeneralOptions) {
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(*this, *WinMatch, Options.RonOptions));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(*this));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering, std::make_unique<Pung>(*this));
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly, std::make_unique<Chow>(*this));
    Calls.emplace_back(CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
                       std::make_unique<SemiOpenKong>(*this, Options.SemiOpenKongOptions));
    Calls.emplace_back(
        CallType::ConcealedKong, CallOrdering::BeforeDiscard,
        std::make_unique<ConcealedKong>(*this, Options.ConcealedKongOptions, *WinMatch));
    Calls.emplace_back(CallType::Riichi, CallOrdering::BeforeDiscard,
                       std::make_unique<Riichi>(*this, *WinMatch, Options.RiichiOptions));
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(*this, *WinMatch, Options.TsumoOptions));
}

RiichiMahjong::~RiichiMahjong() = default;

bool RiichiMahjong::ValidateDiscardsAfterRiichi(int32 Player, const std::vector<FTile>& Tiles) {
    auto Hand = GameInfo.PlayerStates[Player].Hand;
    for (const auto& Tile : Tiles) {
        EraseSingle(Hand.PureHand, Tile);
    }

    const auto WaitingTiles = WinMatch->GetWaitingTilesInForm(Hand);
    if (WaitingTiles.empty()) {
        if (RiichiOptions.NoTenRiichi == RiichiMahjongGeneralOptions::PenaltyType::Disallowed) {
            return false;
        }
        if (RiichiOptions.NoTenRiichi == RiichiMahjongGeneralOptions::PenaltyType::DelayedChonbo) {
            GameInfo.PlayerStates[Player].DelayedChonbo = ChonboReason::NoTenRiichi;
        }
    } else if (WinMatch->CheckHuriTenForRiichi(Player, Hand, WaitingTiles)) {
        if (RiichiOptions.HuriTenRiichi == RiichiMahjongGeneralOptions::PenaltyType::Disallowed) {
            return false;
        }
        if (RiichiOptions.HuriTenRiichi ==
            RiichiMahjongGeneralOptions::PenaltyType::DelayedChonbo) {
            GameInfo.PlayerStates[Player].DelayedChonbo = ChonboReason::HuriTenRiichi;
        }
    }
    return true;
}

bool RiichiMahjong::ValidateDiscardsAfterExposure(int32 Player, const std::vector<FTile>& Tiles) {
    const auto& Hand = GameInfo.PlayerStates[Player].Hand;
    assert(Hand.Exposures.size() != 0);

    const auto& Exposure = Hand.Exposures.back();
    assert(Exposure.CalledTileIndex != -1);

    if (RiichiOptions.DiscardSameTileAsExposure !=
        RiichiMahjongGeneralOptions::PenaltyType::Allowed) {
        const bool bIsSameTile =
            std::find_if(Tiles.begin(), Tiles.end(), [&Exposure](const FTile& Tile) {
                return IsSameSuitRank(Tile, Exposure.Tiles[Exposure.CalledTileIndex]);
            }) != Tiles.end();
        if (bIsSameTile) {
            if (RiichiOptions.DiscardSameTileAsExposure ==
                RiichiMahjongGeneralOptions::PenaltyType::Disallowed) {
                return false;
            } else if (RiichiOptions.DiscardSameTileAsExposure ==
                       RiichiMahjongGeneralOptions::PenaltyType::ImmediateDisqualification) {
                GameInfo.PlayerStates[Player].bDisqualified = true;
            }
        }
    }

    if (RiichiOptions.ChowSlideInExposure != RiichiMahjongGeneralOptions::PenaltyType::Allowed) {
        const bool bIsSlide =
            Exposure.Type == ExposureType::Chow && Exposure.CalledTileIndex != 1 &&
            std::find_if(Tiles.begin(), Tiles.end(), [&Exposure](const FTile& Tile) {
                return IsSameSuitRank(Tile, Exposure.Tiles[2 - Exposure.CalledTileIndex]);
            }) != Tiles.end();
        if (bIsSlide) {
            if (RiichiOptions.ChowSlideInExposure ==
                RiichiMahjongGeneralOptions::PenaltyType::Disallowed) {
                return false;
            } else if (RiichiOptions.ChowSlideInExposure ==
                       RiichiMahjongGeneralOptions::PenaltyType::ImmediateDisqualification) {
                GameInfo.PlayerStates[Player].bDisqualified = true;
            }
        }
    }
    return true;
}

bool RiichiMahjong::ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles) {
    const auto& Event = Transcript.back();
    assert(Event.Player == Player);

    if (Event.Type != TranscriptEventType::Call) {
        return true;
    }
    if (Event.Data[0] == static_cast<int32>(CallType::Riichi)) {
        return ValidateDiscardsAfterRiichi(Player, Tiles);
    } else if (Event.Data[0] == static_cast<int32>(CallType::Chow) ||
               Event.Data[0] == static_cast<int32>(CallType::Pung) ||
               Event.Data[0] == static_cast<int32>(CallType::OpenKong)) {

        return ValidateDiscardsAfterExposure(Player, Tiles);
    }
    return true;
}
