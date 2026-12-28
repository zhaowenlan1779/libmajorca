// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Rules/RiichiMahjong.h"
#include "Core/Calls/NoGame.h"

namespace {
PenaltyType HuriTenRiichiPenalty(const RiichiMahjongOptions& Options) {
    const auto Penalty = Options.GeneralOptions.HuriTenRiichi;
    if (Penalty == PenaltyType::Allowed && !Options.WinOptions.bAllowHuriTenRiichi) {
        return PenaltyType::Disallowed;
    }
    return Penalty;
}

MahjongRules MakeRiichiRules(MahjongGameView& View, const RiichiMahjongOptions& Options) {
    auto WinOptions = Options.WinOptions;
    WinOptions.bAllowHuriTenRiichi = HuriTenRiichiPenalty(Options) == PenaltyType::Allowed;

    MahjongRules Rules;
    Rules.NoGame = std::make_unique<RiichiNoGameRules>(Options);
    Rules.Matcher = std::make_unique<RiichiWinMatcher>(View, Options.PatternOptions, WinOptions);
    auto& Matcher = *Rules.Matcher;
    auto& Calls = Rules.Calls;
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(View, Matcher, Options.Ron));
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering,
                       std::make_unique<Pung>(View, false));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(View, false));
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly,
                       std::make_unique<Chow>(View, false));
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(View, Matcher, Options.Tsumo));
    Calls.emplace_back(CallType::Riichi, CallOrdering::BeforeDiscard,
                       std::make_unique<Riichi>(View, Matcher, Options.Riichi));
    Calls.emplace_back(CallType::SemiOpenKong, CallOrdering::BeforeDiscard,
                       std::make_unique<SemiOpenKong>(View, Options.SemiOpenKong));
    const bool bCanStealConcealed = WinOptions.bAllowStealConcealedKong ||
                                    WinOptions.bAllowStealConcealedKongFourteenCardinals;
    Calls.emplace_back(CallType::ConcealedKong, CallOrdering::BeforeDiscard,
                       std::make_unique<ConcealedKong>(View, Options.ConcealedKong, Matcher,
                                                       bCanStealConcealed));
    Calls.emplace_back(CallType::DeclareNoGame, CallOrdering::BeforeDiscard,
                       std::make_unique<NoGameCall>(View, *Rules.NoGame));
    return Rules;
}

bool ValidateOrientations(const FPlayerInfo& State, bool bWasJustRiichi,
                          const std::vector<TileOrientation>& Orientations) {
    if (std::any_of(Orientations.begin(), Orientations.end(), [](TileOrientation Orien) {
            return !IsValid(Orien) || IsConcealed(Orien) || Orien == TileOrientation::Taken;
        })) {
        return false;
    }
    if (bWasJustRiichi || State.bRiichi) {
        const auto& TileOrientations = State.Discards.TileOrientations;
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
} // namespace

RiichiDiscardRules::RiichiDiscardRules(const RiichiMahjongOptions& Options)
    : NoTenRiichi(Options.GeneralOptions.NoTenRiichi), HuriTenRiichi(HuriTenRiichiPenalty(Options)),
      DiscardSameTileAsExposure(Options.GeneralOptions.DiscardSameTileAsExposure),
      ChowSlideInExposure(Options.GeneralOptions.ChowSlideInExposure) {}

Penalty RiichiDiscardRules::ValidateDiscardsAfterRiichi(const WinMatcher& Matcher, int32 Player,
                                                        FHand Hand,
                                                        const std::vector<FTile>& Tiles) const {
    for (const auto& Tile : Tiles) {
        EraseSingle(Hand.PureHand, Tile);
    }

    SortHand(Hand);
    const auto WaitingTiles = Matcher.GetWaitingTilesInForm(Hand);
    const auto PenaltyFor = [](PenaltyType Type, ChonboReason Reason) -> Penalty {
        if (Type == PenaltyType::ImmediateChonbo || Type == PenaltyType::DelayedChonbo) {
            return std::pair{Type, Reason};
        }
        return Type;
    };
    if (WaitingTiles.empty()) {
        return PenaltyFor(NoTenRiichi, ChonboReason::NoTenRiichi);
    }
    if (!Matcher.CanDeclareRiichi(Player, Hand, WaitingTiles, Tiles)) {
        return PenaltyFor(HuriTenRiichi, ChonboReason::HuriTenRiichi);
    }
    return PenaltyType::Allowed;
}

Penalty RiichiDiscardRules::ValidateDiscardsAfterExposure(const FHand& Hand,
                                                          const std::vector<FTile>& Tiles) const {
    assert(Hand.Exposures.size() != 0);

    const auto& Exposure = Hand.Exposures.back();
    assert(Exposure.CalledTileIndex != -1);

    if (DiscardSameTileAsExposure != PenaltyType::Allowed) {
        const bool bIsSameTile =
            std::find_if(Tiles.begin(), Tiles.end(), [&Exposure](const FTile& Tile) {
                return IsSameSuitRank(Tile, Exposure.Tiles[Exposure.CalledTileIndex]);
            }) != Tiles.end();
        if (bIsSameTile) {
            if (DiscardSameTileAsExposure == PenaltyType::Disallowed) {
                return PenaltyType::Disallowed;
            } else if (DiscardSameTileAsExposure == PenaltyType::ImmediateDisqualification) {
                return PenaltyType::ImmediateDisqualification;
            }
        }
    }

    if (ChowSlideInExposure != PenaltyType::Allowed && Exposure.Type == ExposureType::Chow &&
        Exposure.CalledTileIndex != 1) {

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
            if (ChowSlideInExposure == PenaltyType::Disallowed) {
                return PenaltyType::Disallowed;
            } else if (ChowSlideInExposure == PenaltyType::ImmediateDisqualification) {
                return PenaltyType::ImmediateDisqualification;
            }
        }
    }
    return PenaltyType::Allowed;
}

Penalty RiichiDiscardRules::Validate(const MahjongGameView& View, const WinMatcher& Matcher,
                                     int32 Player, const std::vector<FTile>& Tiles,
                                     const std::vector<TileOrientation>& Orientations,
                                     bool bIsLastPickedTile) const {
    const auto& State = View.GameInfo.PlayerStates[Player];
    const auto& Event = View.Transcript.back();
    const bool bWasJustRiichi = Event.Type == TranscriptEventType::CallFirstPhase &&
                                Event.Player == Player &&
                                Event.Data[0] == static_cast<int32>(CallType::Riichi);
    if (!ValidateOrientations(State, bWasJustRiichi, Orientations)) {
        return PenaltyType::Disallowed;
    }

    if (State.bRiichi && !bIsLastPickedTile) {
        return PenaltyType::Disallowed;
    }

    // Special case for discards after a riichi call / exposure call
    if (Event.Type != TranscriptEventType::Call &&
        Event.Type != TranscriptEventType::CallFirstPhase) {
        return PenaltyType::Allowed;
    }
    assert(Event.Player == Player);

    if (Event.Data[0] == static_cast<int32>(CallType::Riichi)) {
        return ValidateDiscardsAfterRiichi(Matcher, Player, State.Hand, Tiles);
    } else if (Event.Data[0] == static_cast<int32>(CallType::Chow) ||
               Event.Data[0] == static_cast<int32>(CallType::Pung) ||
               Event.Data[0] == static_cast<int32>(CallType::OpenKong)) {

        return ValidateDiscardsAfterExposure(State.Hand, Tiles);
    }
    return PenaltyType::Allowed;
}

RiichiMahjong::RiichiMahjong(const RiichiMahjongOptions& Options, CommonMahjongMatch& Parent,
                             FGameInfo InitGameInfo)
    : CommonMahjong(Parent, std::move(InitGameInfo), Options.CommonOptions),
      RiichiOptions(Options.GeneralOptions), DiscardRules(Options) {
    Rules = MakeRiichiRules(*this, Options);
}

RiichiMahjong::~RiichiMahjong() = default;

Penalty RiichiMahjong::ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles,
                                        const std::vector<TileOrientation>& Orientations,
                                        bool bIsLastPickedTile) {
    return DiscardRules.Validate(*this, GetWinMatcher(), Player, Tiles, Orientations,
                                 bIsLastPickedTile);
}

void RiichiMahjong::AddDoras(int32 NumDoras, int32 NumUraDoras) {
    const int32 NumDorasToAdd = std::min(
        RiichiOptions.NumMaxDoras - static_cast<int32>(GameInfo.DoraIndicators.size()), NumDoras);
    const int32 NumUrasToAdd = std::min(RiichiOptions.NumMaxUraDoras -
                                            static_cast<int32>(GameInfo.UraDoraIndicators.size()),
                                        NumUraDoras);
    if (NumDorasToAdd <= 0 && NumUrasToAdd <= 0) {
        return;
    }

    std::vector<FTile> NewDoraIndicators;
    for (int32 i = 0; i < NumDorasToAdd; ++i) {
        const int32 IndexFromBack = RiichiOptions.FirstDoraLocationFromBack +
                                    2 * (GameInfo.DoraIndicators.size() + i);
        NewDoraIndicators.emplace_back(WallData[WallData.size() - 1 - IndexFromBack]);
    }
    // Keep hidden indicators on the server. Only their count is public.
    for (int32 i = 0; i < NumUrasToAdd; ++i) {
        const int32 IndexFromBack =
            RiichiOptions.FirstDoraLocationFromBack + 2 * GameInfo.UraDoraIndicators.size() - 1;
        GameInfo.UraDoraIndicators.emplace_back(WallData[WallData.size() - 1 - IndexFromBack]);
    }
    PublishEvent({
        .Type = TranscriptEventType::RevealDora,
        .Tiles = std::move(NewDoraIndicators),
        .Data = {std::max(NumUrasToAdd, 0)},
    });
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
    const auto Type = static_cast<CallType>(Event.Data.front());
    if (Type == CallType::ConcealedKong) {
        bShouldAddDora = bIsSecondPhase || !Rules.FindCall(Type)->ShouldDelayExecution();
        bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForConcealedKong;
    } else if (bIsSecondPhase) {
        if (Type == CallType::Flower) {
            ++NumFlowers;
            bShouldAddDora = std::find(RiichiOptions.NumFlowersToAddDora.begin(),
                                       RiichiOptions.NumFlowersToAddDora.end(),
                                       NumFlowers) != RiichiOptions.NumFlowersToAddDora.end();
            bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForFlower;
        } else if (Type == CallType::SemiOpenKong) {
            bShouldAddDora = true;
            bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForSemiOpenKong;
        }
    } else if (Type == CallType::OpenKong) {
        bShouldAddDora = true;
        bShouldAddImmediately = RiichiOptions.bAddDoraImmediatelyForOpenKong;
    }
    CommonMahjong::ExecuteCall(std::move(Event), bIsSecondPhase);
    if (bShouldAddDora && !PendingNoGame) {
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
    : CommonMahjongPlayer(System, Options.CommonOptions), DiscardRules(Options) {
    Rules = MakeRiichiRules(*this, Options);
}

RiichiMahjongPlayer::~RiichiMahjongPlayer() = default;

Penalty RiichiMahjongPlayer::ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles,
                                              const std::vector<TileOrientation>& Orientations,
                                              bool bIsLastPickedTile) {
    return DiscardRules.Validate(*this, GetWinMatcher(), Player, Tiles, Orientations,
                                 bIsLastPickedTile);
}

RiichiMahjongMatch::RiichiMahjongMatch(RiichiMahjongOptions InOptions, MahjongServerSystem& System)
    : CommonMahjongMatch(System, InOptions.CommonOptions), Options(InOptions) {}

RiichiMahjongMatch::~RiichiMahjongMatch() = default;

void RiichiMahjongMatch::CreateGame(FGameInfo InitGameInfo) {
    Game = std::make_unique<RiichiMahjong>(Options, *this, std::move(InitGameInfo));
}
