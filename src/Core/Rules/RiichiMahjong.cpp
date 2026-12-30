// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Rules/RiichiMahjong.h"
#include "Core/Calls/NoGame.h"

namespace {
Penalty PenaltyFor(PenaltyType Type, ChonboReason Reason) {
    if (Type == PenaltyType::ImmediateChonbo || Type == PenaltyType::DelayedChonbo)
        return std::pair{Type, Reason};
    return Type;
}

PenaltyType HuriTenRiichiPenalty(const RiichiMahjongOptions& Options) {
    const auto Penalty = Options.GeneralOptions.HuriTenRiichi;
    if (Penalty == PenaltyType::Allowed && !Options.WinOptions.bAllowHuriTenRiichi) {
        return PenaltyType::Disallowed;
    }
    return Penalty;
}

MahjongRules MakeRiichiRules(CommonMahjongCommon& View, const RiichiMahjongOptions& Options) {
    auto WinOptions = Options.WinOptions;
    WinOptions.bAllowHuriTenRiichi = HuriTenRiichiPenalty(Options) == PenaltyType::Allowed;

    MahjongRules Rules;
    Rules.NoGame = std::make_unique<RiichiNoGameRules>(Options);
    Rules.Matcher = std::make_unique<RiichiWinMatcher>(View, Options.PatternOptions, WinOptions);
    auto& Matcher = *Rules.Matcher;
    auto& Calls = Rules.Calls;
    View.MaxBackDraws = Options.GeneralOptions.FirstDoraLocationFromBack - 1;
    if (!Options.Flower.NukiTiles.empty())
        Calls.emplace_back(CallType::Flower, CallOrdering::BeforeDiscard,
                           std::make_unique<Flower>(View, Options.Flower));
    Calls.emplace_back(CallType::Ron, CallOrdering::AllowSimultaneous,
                       std::make_unique<Ron>(View, Matcher, Options.Ron));
    const auto CanDiscard = [Rules = RiichiDiscardRules(Options)](const FExposure& Exposure,
                                                                  const FTile& Tile) {
        return Rules.ValidateDiscardAfterExposure(Exposure, Tile) !=
               Penalty{PenaltyType::Disallowed};
    };
    auto PungCall = std::make_unique<Pung>(View, false);
    auto ChowCall = std::make_unique<Chow>(View, false);
    PungCall->CanDiscardAfter = ChowCall->CanDiscardAfter = CanDiscard;
    const bool bFirstMeldCallWins = Options.CommonOptions.bFirstMeldCallWins;
    Calls.emplace_back(CallType::Pung, CallOrdering::NoOrdering, std::move(PungCall));
    Calls.emplace_back(CallType::OpenKong, CallOrdering::NoOrdering,
                       std::make_unique<OpenKong>(View, false), bFirstMeldCallWins);
    Calls.emplace_back(CallType::Chow, CallOrdering::NextSeatOnly, std::move(ChowCall),
                       bFirstMeldCallWins);
    Calls.emplace_back(CallType::Tsumo, CallOrdering::BeforeDiscard,
                       std::make_unique<Tsumo>(View, Matcher, Options.Tsumo));
    auto Declaration = Options.Riichi;
    Declaration.bAllowNoTenRiichiChonbo &=
        Options.GeneralOptions.NoTenRiichi != PenaltyType::Disallowed;
    Declaration.bAllowHuriTenRiichiChonbo &=
        HuriTenRiichiPenalty(Options) != PenaltyType::Disallowed;
    Calls.emplace_back(CallType::Riichi, CallOrdering::BeforeDiscard,
                       std::make_unique<Riichi>(View, Matcher, Declaration));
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
        if (bHasSideway == IsSideways(Orientations[0])) {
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
    if (WaitingTiles.empty()) {
        return PenaltyFor(NoTenRiichi, ChonboReason::NoTenRiichi);
    }
    if (!Matcher.CanDeclareRiichi(Player, Hand, WaitingTiles, Tiles)) {
        return PenaltyFor(HuriTenRiichi, ChonboReason::HuriTenRiichi);
    }
    return PenaltyType::Allowed;
}

Penalty RiichiDiscardRules::ValidateDiscardAfterExposure(const FExposure& Exposure,
                                                         const FTile& Tile) const {
    assert(Exposure.CalledTileIndex != -1);
    const auto& Called = Exposure.Tiles[Exposure.CalledTileIndex];
    if (IsSameSuitRank(Tile, Called))
        return PenaltyFor(DiscardSameTileAsExposure, ChonboReason::IllegalDiscard);
    if (Exposure.Type == ExposureType::Chow && Tile.Suit == Called.Suit &&
        ((Exposure.CalledTileIndex == 0 && Tile.Rank == Called.Rank + 3) ||
         (Exposure.CalledTileIndex == 2 && Tile.Rank == Called.Rank - 3)))
        return PenaltyFor(ChowSlideInExposure, ChonboReason::IllegalDiscard);
    return PenaltyType::Allowed;
}

Penalty RiichiDiscardRules::Validate(const CommonMahjongCommon& View, int32 Player,
                                     const std::vector<FTile>& Tiles,
                                     const std::vector<TileOrientation>& Orientations,
                                     bool bIsLastPickedTile) const {
    if (Tiles.empty() || Tiles.size() != Orientations.size())
        return PenaltyType::Disallowed;
    const auto& State = View.GameInfo.PlayerStates[Player];
    const bool bWasJustRiichi =
        !View.Transcript.empty() &&
        View.Transcript.back().Type == TranscriptEventType::CallFirstPhase &&
        View.Transcript.back().Player == Player &&
        View.Transcript.back().Data[0] == static_cast<int32>(CallType::Riichi);
    if (!ValidateOrientations(State, bWasJustRiichi, Orientations)) {
        return PenaltyType::Disallowed;
    }

    if (State.bRiichi && !bIsLastPickedTile) {
        return PenaltyType::Disallowed;
    }

    // A declaration discard can also be the compulsory discard after an exposure.
    Penalty ExposurePenalty = PenaltyType::Allowed;
    if (const auto* Exposure = View.GetDiscardExposure(Player)) {
        if (bIsLastPickedTile)
            return PenaltyType::Disallowed;
        for (const auto& Tile : Tiles) {
            const auto Result = ValidateDiscardAfterExposure(*Exposure, Tile);
            if (Result == Penalty{PenaltyType::Disallowed})
                return Result;
            if (Result != Penalty{PenaltyType::Allowed})
                ExposurePenalty = Result;
        }
    }
    if (bWasJustRiichi) {
        const auto Result =
            ValidateDiscardsAfterRiichi(View.GetWinMatcher(), Player, State.Hand, Tiles);
        if (Result == Penalty{PenaltyType::Disallowed} ||
            ExposurePenalty == Penalty{PenaltyType::Allowed})
            return Result;
    }
    return ExposurePenalty;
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
                                        bool bIsLastPickedTile) const {
    return DiscardRules.Validate(*this, Player, Tiles, Orientations, bIsLastPickedTile);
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
    // A second successful kong reveals the previous delayed indicator before
    // the new replacement draw, even if the player never discarded.
    if (IsKongCall(Type) && (bIsSecondPhase || !Rules.FindCall(Type)->ShouldDelayExecution()) &&
        (NumDorasPending || NumUrasPending)) {
        AddDoras(NumDorasPending, NumUrasPending);
        NumDorasPending = NumUrasPending = 0;
    }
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
                                              bool bIsLastPickedTile) const {
    return DiscardRules.Validate(*this, Player, Tiles, Orientations, bIsLastPickedTile);
}

RiichiMahjongMatch::RiichiMahjongMatch(RiichiMahjongOptions InOptions, MahjongServerSystem& System)
    : CommonMahjongMatch(System, InOptions.CommonOptions), Options(InOptions) {}

RiichiMahjongMatch::~RiichiMahjongMatch() = default;

void RiichiMahjongMatch::CreateGame(FGameInfo InitGameInfo) {
    Game = std::make_unique<RiichiMahjong>(Options, *this, std::move(InitGameInfo));
}

RiichiMahjongOptions StandardRiichiOptions() {
    return {.CommonOptions = {
                .AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z"),
                .WallTiles = ParseTilesSpec(
                    "111122223333444455506666777788889999m111122223333444455506666777788889999s"
                    "111122223333444455506666777788889999p1111222233334444555566667777z")},
            .WinOptions = {.Nagashi = {.Enabled = true}}};
}

RiichiMahjongOptions PresetRiichiOptions(RiichiPreset Preset) {
    auto Rules = StandardRiichiOptions();
    auto& C = Rules.CommonOptions;
    auto& W = Rules.WinOptions;
    W.YakumanResponsibility = {ToPatternID(RiichiPatterns::MajorDragons),
                              ToPatternID(RiichiPatterns::MajorWinds)};
    C.PlacementBonus = {15000, 5000, -5000, -15000};
    W.bAllowDoubleYakuman = Preset == RiichiPreset::MahjongSoul;
    Rules.Riichi.bCancelIfRon = true;
    if (Preset == RiichiPreset::WRC2025) {
        C.StartScore.assign(4, 30000);
        C.ReturnScore = 30000;
        C.Ties = CommonMahjongOptions::TiePolicy::SplitTies;
        C.MaxNumSets = C.RegularNumSets;
        C.MinScore = std::numeric_limits<int32>::min();
        C.DoubleRon = C.TripleRon = CommonMahjongOptions::MultiRonOption::AllowOne;
        C.bFirstMeldCallWins = true;
        C.bAutoDetermineTenPai = false;
        for (auto& Tile : C.WallTiles)
            Tile.Type = TileType::Normal;
        W.TotalNumAkas = 0;
        W.Nagashi.Enabled = false;
        W.bCountDoubleWindPairs = false;
        W.YakumanResponsibility.push_back(ToPatternID(RiichiPatterns::FourKongs));
        W.bResponsibilityPaysRepeatFeeForTsumo = true;
        W.bResponsibilityForcePayRepeatFeeWhenFullyCovered = false;
        Rules.PatternOptions.HumanWinHan = 5;
        W.bStandaloneHumanWin = true;
        Rules.Riichi.bAllowNegative = true;
        Rules.Riichi.MinRemainingTiles = 0;
        Rules.NoGame.bAllowNineNine = false;
        Rules.NoGame.bAbortOnFourRiichi = false;
        Rules.NoGame.bAbortOnFourWinds = false;
        Rules.NoGame.FourKongs = NoGameOptions::FourKongsTiming::Disabled;
    } else {
        C.OyaEndGameOnLastWin = C.OyaEndGameOnLastTenPai =
            CommonMahjongOptions::OyaOption::AlwaysIfTop;
        C.bRequireTargetForDealerStop = true;
        C.bAwardFinalDeposits = true;
        C.bRepeatGameFeeOnlyOnFirstRon = true;
        W.RoundUpManKan = 2000;
        W.WaitOptions.LimitNumRealTilesInHand = -1;
        W.bResponsibilityPaysRepeatFeeForRon = W.bResponsibilityPaysRepeatFeeForTsumo = true;
        W.bResponsibilityPaysRepeatFeeForRonOnCombineYakuman = true;
        W.bResponsibilityPaysRepeatFeeForTsumoOnCombineYakuman = true;
        Rules.ConcealedKong.bDisallowChangingFormAfterRiichi = false;
        Rules.GeneralOptions.bAddDoraImmediatelyForOpenKong = false;
        Rules.GeneralOptions.bAddDoraImmediatelyForSemiOpenKong = false;
        if (Preset == RiichiPreset::Tenhou) {
            C.ReturnScore = 30000;
            C.PlacementBonus = {20000, 10000, -10000, -20000};
            W.bResponsibilityForFullValue = true;
        } else {
            C.TripleRon = CommonMahjongOptions::MultiRonOption::AllowAll;
            W.bBestTileOnOpeningWin = true;
            W.bAllowStealConcealedKongFourteenCardinals = true;
        }
    }
    return Rules;
}
