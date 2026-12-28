// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Rules/RiichiMahjong.h"

RiichiMahjongCommon::RiichiMahjongCommon(const RiichiMahjongOptions& Options)
    : CommonMahjongCommon(Options.CommonOptions), RiichiOptions(Options.GeneralOptions) {
    auto WinOptions = Options.WinOptions;
    if (RiichiOptions.HuriTenRiichi != PenaltyType::Allowed) {
        WinOptions.bAllowHuriTenRiichi = false;
    } else if (!WinOptions.bAllowHuriTenRiichi) {
        RiichiOptions.HuriTenRiichi = PenaltyType::Disallowed;
    }
    WinMatch = std::make_unique<RiichiWinMatcher>(*this, Options.PatternOptions, WinOptions);
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(*this, *WinMatch, Options.Ron));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering,
                       std::make_unique<Pung>(*this, false));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(*this, false));
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly,
                       std::make_unique<Chow>(*this, false));
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(*this, *WinMatch, Options.Tsumo));
    Calls.emplace_back(CallType::Riichi, CallOrdering::BeforeDiscard,
                       std::make_unique<Riichi>(*this, *WinMatch, Options.Riichi));
    Calls.emplace_back(CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
                       std::make_unique<SemiOpenKong>(*this, Options.SemiOpenKong));
    Calls.emplace_back(CallType::ConcealedKong, CallOrdering::BeforeDiscard,
                       std::make_unique<ConcealedKong>(*this, Options.ConcealedKong, *WinMatch));
}

RiichiMahjongCommon::~RiichiMahjongCommon() = default;

Penalty RiichiMahjongCommon::ValidateDiscardsAfterRiichi(int32 Player,
                                                         const std::vector<FTile>& Tiles) {
    auto Hand = GameInfo.PlayerStates[Player].Hand;
    for (const auto& Tile : Tiles) {
        EraseSingle(Hand.PureHand, Tile);
    }

    SortHand(Hand);
    const auto WaitingTiles = WinMatch->GetWaitingTilesInForm(Hand);
    const auto PenaltyFor = [](PenaltyType Type, ChonboReason Reason) -> Penalty {
        if (Type == PenaltyType::ImmediateChonbo || Type == PenaltyType::DelayedChonbo) {
            return std::pair{Type, Reason};
        }
        return Type;
    };
    if (WaitingTiles.empty()) {
        return PenaltyFor(RiichiOptions.NoTenRiichi, ChonboReason::NoTenRiichi);
    }
    if (!WinMatch->CanDeclareRiichi(Player, Hand, WaitingTiles, Tiles)) {
        return PenaltyFor(RiichiOptions.HuriTenRiichi, ChonboReason::HuriTenRiichi);
    }
    return PenaltyType::Allowed;
}

Penalty RiichiMahjongCommon::ValidateDiscardsAfterExposure(int32 Player,
                                                           const std::vector<FTile>& Tiles) {
    const auto& Hand = GameInfo.PlayerStates[Player].Hand;
    assert(Hand.Exposures.size() != 0);

    const auto& Exposure = Hand.Exposures.back();
    assert(Exposure.CalledTileIndex != -1);

    if (RiichiOptions.DiscardSameTileAsExposure != PenaltyType::Allowed) {
        const bool bIsSameTile =
            std::find_if(Tiles.begin(), Tiles.end(), [&Exposure](const FTile& Tile) {
                return IsSameSuitRank(Tile, Exposure.Tiles[Exposure.CalledTileIndex]);
            }) != Tiles.end();
        if (bIsSameTile) {
            if (RiichiOptions.DiscardSameTileAsExposure == PenaltyType::Disallowed) {
                return PenaltyType::Disallowed;
            } else if (RiichiOptions.DiscardSameTileAsExposure ==
                       PenaltyType::ImmediateDisqualification) {
                return PenaltyType::ImmediateDisqualification;
            }
        }
    }

    if (RiichiOptions.ChowSlideInExposure != PenaltyType::Allowed &&
        Exposure.Type == ExposureType::Chow && Exposure.CalledTileIndex != 1) {

        const FTile TargetTile = Exposure.CalledTileIndex == 0 ? FTile{
            .Suit = Exposure.Tiles[2].Suit,
            .Rank = Exposure.Tiles[2].Rank + 1,
        } : FTile {
            .Suit = Exposure.Tiles[0].Suit,
            .Rank = Exposure.Tiles[0].Rank - 1,
        };
        const bool bIsSlide =
            std::find_if(Tiles.begin(), Tiles.end(), [&TargetTile](const FTile& Tile) {
                return IsSameSuitRank(Tile, TargetTile);
            }) != Tiles.end();
        if (bIsSlide) {
            if (RiichiOptions.ChowSlideInExposure == PenaltyType::Disallowed) {
                return PenaltyType::Disallowed;
            } else if (RiichiOptions.ChowSlideInExposure ==
                       PenaltyType::ImmediateDisqualification) {
                return PenaltyType::ImmediateDisqualification;
            }
        }
    }
    return PenaltyType::Allowed;
}

bool RiichiMahjongCommon::ValidateOrientations(int32 Player,
                                               const std::vector<TileOrientation>& Orientations) {
    if (std::any_of(Orientations.begin(), Orientations.end(), [](TileOrientation Orien) {
            return !IsValid(Orien) || IsConcealed(Orien) || Orien == TileOrientation::Taken;
        })) {
        return false;
    }
    const auto& Event = Transcript.back();
    const bool bWasJustRiichi = Event.Type == TranscriptEventType::CallFirstPhase &&
                                Event.Player == Player &&
                                Event.Data[0] == static_cast<int32>(CallType::Riichi);
    if (bWasJustRiichi || GameInfo.PlayerStates[Player].bRiichi) {
        const auto& TileOrientations = GameInfo.PlayerStates[Player].Discards.TileOrientations;
        const bool bHasSideway =
            std::any_of(TileOrientations.begin(), TileOrientations.end(),
                        [](TileOrientation Orien) { return IsSideways(Orien); });
        if (!bHasSideway && !IsSideways(Orientations[0])) {
            return false;
        }
        if (std::any_of(Orientations.begin() + 1, Orientations.end(),
                        [](TileOrientation Orien) { return IsSideways(Orien); })) {
            return false;
        }
    } else {
        if (std::any_of(Orientations.begin(), Orientations.end(),
                        [](TileOrientation Orien) { return IsSideways(Orien); })) {
            return false;
        }
    }
    return true;
}

Penalty RiichiMahjongCommon::ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles,
                                              const std::vector<TileOrientation>& Orientations,
                                              bool bIsLastPickedTile) {
    if (!ValidateOrientations(Player, Orientations)) {
        return PenaltyType::Disallowed;
    }

    // Require discard after riichi
    if (GameInfo.PlayerStates[Player].bRiichi) {
        if (!bIsLastPickedTile) {
            return PenaltyType::Disallowed;
        }
    }

    // Special case for discards after a riichi call / exposure call
    const auto& Event = Transcript.back();
    if (Event.Type != TranscriptEventType::Call &&
        Event.Type != TranscriptEventType::CallFirstPhase) {
        return PenaltyType::Allowed;
    }
    assert(Event.Player == Player);

    if (Event.Data[0] == static_cast<int32>(CallType::Riichi)) {
        return ValidateDiscardsAfterRiichi(Player, Tiles);
    } else if (Event.Data[0] == static_cast<int32>(CallType::Chow) ||
               Event.Data[0] == static_cast<int32>(CallType::Pung) ||
               Event.Data[0] == static_cast<int32>(CallType::OpenKong)) {

        return ValidateDiscardsAfterExposure(Player, Tiles);
    }
    return PenaltyType::Allowed;
}

RiichiMahjong::RiichiMahjong(const RiichiMahjongOptions& Options, CommonMahjongMatch& Parent,
                             FGameInfo InitGameInfo)
    : CommonMahjongCommon(Options.CommonOptions), CommonMahjong(Parent, std::move(InitGameInfo)),
      RiichiMahjongCommon(Options) {}

RiichiMahjong::~RiichiMahjong() = default;

void RiichiMahjong::AddDoras(int32 NumDoras, int32 NumUraDoras) {
    const int32 NumDorasToAdd = std::min(
        RiichiOptions.NumMaxDoras - static_cast<int32>(GameInfo.DoraIndicators.size()), NumDoras);
    const int32 NumUrasToAdd = std::min(RiichiOptions.NumMaxUraDoras -
                                            static_cast<int32>(GameInfo.UraDoraIndicators.size()),
                                        NumUraDoras);
    if (NumDorasToAdd > 0 || NumUrasToAdd > 0) {
        std::vector<FTile> NewDoraIndicators;
        for (int32 i = 0; i < NumDorasToAdd; ++i) {
            const int32 IndexFromBack =
                RiichiOptions.FirstDoraLocationFromBack + 2 * GameInfo.DoraIndicators.size();

            const auto& Tile = WallData[WallData.size() - 1 - IndexFromBack];
            GameInfo.DoraIndicators.emplace_back(Tile);
            NewDoraIndicators.emplace_back(Tile);
        }

        ApplyEvent({
            .Type = TranscriptEventType::RevealDora,
            .Tiles = std::move(NewDoraIndicators),
            .Data = {std::max(NumUrasToAdd, 0)},
        });
    }
    if (NumUrasToAdd > 0) {
        for (int32 i = 0; i < NumUrasToAdd; ++i) {
            const int32 IndexFromBack =
                RiichiOptions.FirstDoraLocationFromBack + 2 * GameInfo.UraDoraIndicators.size() - 1;
            const auto& Tile = WallData[WallData.size() - 1 - IndexFromBack];
            GameInfo.UraDoraIndicators.emplace_back(Tile);
        }
    }
}

void RiichiMahjong::OnCharlestonEnd() {
    CommonMahjong::OnCharlestonEnd();
    AddDoras(RiichiOptions.NumDorasToStart, RiichiOptions.NumUraDorasToStart);
}

bool RiichiMahjong::HandleDiscard(int32 Player, FTranscriptEvent Event) {
    const bool Result = CommonMahjong::HandleDiscard(Player, std::move(Event));
    if (Result) {
        if (NumDorasPending > 0 || NumUrasPending > 0) {
            AddDoras(NumDorasPending, NumUrasPending);
            NumDorasPending = NumUrasPending = 0;
        }
    }
    return Result;
}

void RiichiMahjong::ExecuteCall(FTranscriptEvent Event, bool bIsSecondPhase) {
    bool bShouldAddDora = false;
    bool bShouldAddImmediately = false;
    if (bIsSecondPhase) {
        if (Event.Data[0] == static_cast<int32>(CallType::Flower)) {
            ++NumFlowers;
            bShouldAddDora = std::find(RiichiOptions.NumFlowersToAddDora.begin(),
                                       RiichiOptions.NumFlowersToAddDora.end(),
                                       NumFlowers) != RiichiOptions.NumFlowersToAddDora.end();
            bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForFlower;
        } else if (Event.Data[0] == static_cast<int32>(CallType::SemiOpenKong)) {
            bShouldAddDora = true;
            bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForSemiOpenKong;
        }
    } else {
        if (Event.Data[0] == static_cast<int32>(CallType::ConcealedKong)) {
            bShouldAddDora = true;
            bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForConcealedKong;
        } else if (Event.Data[0] == static_cast<int32>(CallType::OpenKong)) {
            bShouldAddDora = true;
            bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForOpenKong;
        }
    }
    CommonMahjong::ExecuteCall(std::move(Event), bIsSecondPhase);
    if (bShouldAddDora) {
        if (bShouldAddImmediately) {
            AddDoras(RiichiOptions.NumDorasToAddPerKong, RiichiOptions.NumUraDorasToAddPerKong);
        } else {
            NumDorasPending += RiichiOptions.NumDorasToAddPerKong;
            NumUrasPending += RiichiOptions.NumUraDorasToAddPerKong;
        }
    }
}

RiichiMahjongPlayer::RiichiMahjongPlayer(const RiichiMahjongOptions& Options,
                                         MahjongClientSystem& System)
    : CommonMahjongCommon(Options.CommonOptions),
      CommonMahjongPlayer(System, Options.CommonOptions), RiichiMahjongCommon(Options) {}

RiichiMahjongPlayer::~RiichiMahjongPlayer() = default;

RiichiMahjongMatch::RiichiMahjongMatch(RiichiMahjongOptions InOptions, MahjongServerSystem& System)
    : CommonMahjongMatch(System, InOptions.CommonOptions), Options(InOptions) {}

RiichiMahjongMatch::~RiichiMahjongMatch() = default;

void RiichiMahjongMatch::CreateGame(FGameInfo InitGameInfo) {
    Game = std::make_unique<RiichiMahjong>(Options, *this, std::move(InitGameInfo));
}
