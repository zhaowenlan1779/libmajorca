// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Rules/RiichiMahjong.h"

RiichiMahjongCommon::RiichiMahjongCommon(RiichiMahjongOptions Options)
    : CommonMahjongCommon(std::move(Options.CommonOptions)),
      RiichiOptions(std::move(Options.GeneralOptions)) {
    WinMatch =
        std::make_unique<RiichiWinMatcher>(*this, Options.PatternOptions, Options.WinOptions);
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(*this, *WinMatch, Options.RonOptions));
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(*this, *WinMatch, Options.TsumoOptions));
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly, std::make_unique<Chow>(*this));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering, std::make_unique<Pung>(*this));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(*this));
    Calls.emplace_back(CallType::Riichi, CallOrdering::BeforeDiscard,
                       std::make_unique<Riichi>(*this, *WinMatch, Options.RiichiOptions));
    Calls.emplace_back(CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
                       std::make_unique<SemiOpenKong>(*this, Options.SemiOpenKongOptions));
    Calls.emplace_back(
        CallType::ConcealedKong, CallOrdering::BeforeDiscard,
        std::make_unique<ConcealedKong>(*this, Options.ConcealedKongOptions, *WinMatch));
}

RiichiMahjongCommon::~RiichiMahjongCommon() = default;

bool RiichiMahjongCommon::ValidateDiscardsAfterRiichi(int32 Player,
                                                      const std::vector<FTile>& Tiles) {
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

bool RiichiMahjongCommon::ValidateDiscardsAfterExposure(int32 Player,
                                                        const std::vector<FTile>& Tiles) {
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

bool RiichiMahjongCommon::ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles) {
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

RiichiMahjong::RiichiMahjong(RiichiMahjongOptions Options, CommonMahjongMatch& Parent,
                             FGameInfo InitGameInfo)
    : CommonMahjongCommon(Options.CommonOptions), CommonMahjong(Parent, std::move(InitGameInfo)),
      RiichiMahjongCommon(std::move(Options)) {}

RiichiMahjong::~RiichiMahjong() = default;

RiichiMahjongPlayer::RiichiMahjongPlayer(RiichiMahjongOptions Options, MahjongClientSystem& System)
    : CommonMahjongCommon(Options.CommonOptions),
      CommonMahjongPlayer(System, Options.CommonOptions), RiichiMahjongCommon(std::move(Options)) {}

RiichiMahjongPlayer::~RiichiMahjongPlayer() = default;
