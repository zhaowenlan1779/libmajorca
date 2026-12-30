// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <set>
#include <unordered_set>
#include "Core/WinMatcher/Patterns/Pattern.h"
#include "Core/WinMatcher/Patterns/RiichiPatterns.h"
#include "Core/WinMatcher/RiichiShanten.h"
#include "Core/WinMatcher/RiichiWinMatcher.h"

RiichiWinMatcher::RiichiWinMatcher(MahjongGameView& InParent,
                                   const RiichiPatternOptions& RiichiPatternOptions,
                                   const RiichiWinOptions& InRiichiOptions)
    : CombinationWinMatcher(
          InParent,
          InRiichiOptions.WaitOptions,
          CombinationWinOptions{
              .Combinations = {{CombinationType::ChowPungKong, CombinationType::ChowPungKong,
                                CombinationType::ChowPungKong, CombinationType::ChowPungKong,
                                CombinationType::Pair},
                               {CombinationType::Pair, CombinationType::Pair, CombinationType::Pair,
                                CombinationType::Pair, CombinationType::Pair, CombinationType::Pair,
                                CombinationType::Pair}},
              .DisallowIdenticalPairs = true,
              .LimitNumAssignedTiles = 4}),
      RiichiOptions(InRiichiOptions) {

    auto PatternsMap = CreateRiichiPatterns(*this, RiichiPatternOptions);
    auto PatternRelations = GetRiichiPatternRelations(RiichiPatternOptions);
    Patterns = SortPatternsTopologically(std::move(PatternsMap), std::move(PatternRelations));
}

RiichiWinMatcher::~RiichiWinMatcher() = default;

static bool IsCardinal(const FTile& Tile) {
    return Tile.Suit == TileSuit::Symbols ||
           (IsNumberedSuit(Tile.Suit) && (Tile.Rank == 1 || Tile.Rank == 9));
}

static int32 CountFlowers(const FHand& Hand) {
    int32 Count = 0;
    for (const auto& Exposure : Hand.Exposures)
        if (Exposure.Type == ExposureType::Flowers)
            Count += static_cast<int32>(Exposure.Tiles.size());
    return Count;
}

int32 RiichiWinMatcher::GetBaseValue(int32 Player, const Combination& Combination) const {
    const int32 ConcealedMultiplier = IsCombinationConcealed(Combination) ? 2 : 1;
    const int32 CardinalMultiplier = IsCardinal(Combination.Tiles[0]) ? 2 : 1;
    const int32 Multiplier = ConcealedMultiplier * CardinalMultiplier;
    if (Combination.Type == CombinationType::Pung) {
        return 2 * Multiplier;
    } else if (Combination.Type == CombinationType::Kong) {
        return 8 * Multiplier;
    } else if (Combination.Type == CombinationType::Pair) {
        if (Combination.Tiles[0].Suit != TileSuit::Symbols) {
            return 0;
        }
        if (Combination.Tiles[0].Rank >= 5) {
            return 2;
        }

        int32 Total = 0;
        if (Combination.Tiles[0].Rank == (GameInfo().CommonData.SetIndex - 1) % 4 + 1) {
            Total += 2;
        }
        if (Combination.Tiles[0].Rank == GameInfo().CommonData.PlayerSeats[Player] + 1) {
            Total += 2;
        }
        if (RiichiOptions.bCountDoubleWindPairs) {
            return Total;
        } else {
            return std::min(Total, 2);
        }
    }
    return 0;
}

int32 RiichiWinMatcher::ComputeBase(int32 Player,
                                    const CombinationSearchResult& Combinations, int32 Flowers) const {

    if (Combinations.Combinations.empty()) {
        // A win awarded without a complete hand has no fu.
        return 0;
    }
    const auto Bonus = Flowers * RiichiOptions.FuPerFlower;
    if (Combinations.Combinations.size() != 5) {
        // Special form
        return 25 + Bonus;
    }

    const bool bTsumo = IsTsumo();
    const bool bConcealed = IsHandConcealed(Player);

    int32 Score = 20;
    if (bTsumo) {
        Score += 2;
    } else if (bConcealed) {
        Score += 10;
    }

    for (const auto& Combination : Combinations.Combinations) {
        Score += GetBaseValue(Player, Combination);

        if (Combination.Exposure == ExposureType::Win) {
            if (Combination.Type == CombinationType::Pair) {
                Score += 2;
            }
            if (Combination.Type == CombinationType::Chow &&
                !IsTwoSidedWait(Combination, Combinations.LastTileIndexInCombination)) {
                Score += 2;
            }
        }
    }

    if (bConcealed && bTsumo && Score == 22 && RiichiOptions.bPinHuTsumoFix20) {
        // PinHu special case
        Score = 20;
    }
    if (!bConcealed && Score == 20) {
        // Exposed DanYao, etc, special case
        Score = 30;
    }

    // Round up to next 10
    return (Score + Bonus + 9) / 10 * 10;
}

std::optional<FPattern> RiichiWinMatcher::FindPattern(int32 Player, const FHand& SortedHand,
                                                      const CombinationSearchResult& Combinations,
                                                      const PatternMatcher& Pattern,
                                                      bool bIgnoreAtoTsuke) const {

    int32 Han = Pattern.GetBaseScore(Player);
    if (!RiichiOptions.bAllowDoubleYakuman) {
        Han = std::min(Han, 1000);
    }
    FPattern Candidate{.PatternId = Pattern.GetPatternID(),
                       .BaseScore = Han,
                       .bIsWholeHand = Pattern.GetTargetCombinations().empty()};

    auto Match = RunPatternMatcher(Player, Pattern, Combinations, !bIgnoreAtoTsuke);
    if (Match.empty()) {
        return {};
    }

    if (bIgnoreAtoTsuke) {
        bool bIsAtoTsuke = true;
        for (const auto& It : Match) {
            if (!IsAtoTsuke(Player, SortedHand, Combinations, Candidate, It)) {
                bIsAtoTsuke = false;
                break;
            }
        }
        if (bIsAtoTsuke) {
            return {};
        }
    }
    return Candidate;
}

std::vector<FPattern> RiichiWinMatcher::FindPatterns(int32 Player, const FHand& SortedHand,
                                                     const CombinationSearchResult& Combinations,
                                                     bool bIgnoreAtoTsuke) const {

    std::vector<FPattern> Out;
    bool bIsYakuman = false;

    // In the case of Riichi, it is always best to take a pattern when possible,
    // and taking a parent is always better than taking the children. So there's
    // no need to search
    std::unordered_set<int32> ForbiddenPatterns;
    for (const auto& [Id, Pattern, Children] : Patterns) {
        if (ForbiddenPatterns.count(Id)) {
            continue;
        }
        if (bIsYakuman && Pattern->GetBaseScore(Player) < 1000) {
            continue;
        }
        auto Candidate = FindPattern(Player, SortedHand, Combinations, *Pattern, bIgnoreAtoTsuke);
        if (!Candidate.has_value()) {
            continue;
        }

        ForbiddenPatterns.insert(Children.begin(), Children.end());
        if (!bIsYakuman && Candidate->BaseScore >= 1000) {
            // Clear any previous patterns and force yakumans only
            bIsYakuman = true;
            Out.clear();
        }
        Out.emplace_back(std::move(*Candidate));
    }

    return Out;
}

std::optional<WinningCombination> RiichiWinMatcher::ScoreWinCommonPatternsOnly(
    int32 Player, const FHand& OriginalHand, const FTile& LastTile, bool bIgnoreAtoTsuke) const {

    auto WaitingHand = OriginalHand;
    EraseSingle(WaitingHand.PureHand, LastTile);

    const auto Waits = GetWaitingTilesInForm(WaitingHand);
    const auto& mAllTiles = AllTiles();
    std::vector<std::pair<FHand, std::vector<CombinationSearchResult>>> Results;
    for (std::size_t i = 0; i < Waits.size(); ++i) {
        const auto& Wait = Waits[i];
        if (IsSameSuitRank(Wait, LastTile)) {
            continue;
        }
        auto Hand = WaitingHand;
        Hand.PureHand.emplace_back(Wait);
        SortHand(Hand);

        std::vector<CombinationSearchResult> Out;
        for (const auto& Combinations : CombOptions.Combinations) {
            auto Combs = SearchCombinations(Hand, Combinations, mAllTiles, Wait, false,
                                            CombOptions.DisallowIdenticalPairs,
                                            CombOptions.LimitNumAssignedTiles);
            Out.insert(Out.end(), std::make_move_iterator(Combs.begin()),
                       std::make_move_iterator(Combs.end()));
        }
        Results.emplace_back(std::move(Hand), std::move(Out));
    }

    std::optional<WinningCombination> BestWin{};

    for (const auto& Combinations : CombOptions.Combinations) {
        const auto Combs = SearchCombinations(OriginalHand, Combinations, mAllTiles, LastTile,
                                              false, CombOptions.DisallowIdenticalPairs,
                                              CombOptions.LimitNumAssignedTiles);
        for (const auto& Result : Combs) {
            std::vector<FPattern> Out;
            bool bIsYakuman = false;

            // In the case of Riichi, it is always best to take a pattern when possible,
            // and taking a parent is always better than taking the children. So there's
            // no need to search
            std::unordered_set<int32> ForbiddenPatterns;
            for (const auto& [Id, Pattern, Children] : Patterns) {
                if (ForbiddenPatterns.count(Id)) {
                    continue;
                }
                if (bIsYakuman && Pattern->GetBaseScore(Player) < 1000) {
                    continue;
                }
                auto PatternCandidate =
                    FindPattern(Player, OriginalHand, Result, *Pattern, bIgnoreAtoTsuke);
                if (!PatternCandidate.has_value()) {
                    continue;
                }

                // Check if the pattern is attainable in all others
                bool bIsCommonPattern = true;
                for (const auto& [Hand, ResultsForWait] : Results) {
                    bool bHasPattern = false;
                    for (const auto& OtherResult : ResultsForWait) {
                        if (FindPattern(Player, Hand, OtherResult, *Pattern, bIgnoreAtoTsuke)) {
                            bHasPattern = true;
                            break;
                        }
                    }
                    if (!bHasPattern) {
                        bIsCommonPattern = false;
                        break;
                    }
                }
                if (!bIsCommonPattern) {
                    continue;
                }

                ForbiddenPatterns.insert(Children.begin(), Children.end());
                if (!bIsYakuman && PatternCandidate->BaseScore >= 1000) {
                    // Clear any previous patterns and force yakumans only
                    bIsYakuman = true;
                    Out.clear();
                }
                Out.emplace_back(std::move(*PatternCandidate));
            }
            // Check the common yaku before ScorePatterns adds bonus tiles.
            if (!CheckMinimumHan(Out))
                continue;
            auto Win = ScorePatterns(Player, Result, std::move(Out));
            if (!BestWin.has_value() || BestWin < Win) {
                BestWin = std::move(Win);
            }
        }
    }
    return BestWin;
}

std::vector<FTile> RiichiWinMatcher::GetDoras(const std::vector<FTile>& DoraIndicators,
                                              bool bAllowWild,
                                              const CombinationSearchResult& Combinations) const {

    std::vector<FTile> OutDoras;
    for (const auto& Tile : DoraIndicators) {
        if (Tile.Rank != -1 && Tile.Suit != TileSuit::Wild) {
            FTile NextTile{.Suit = Tile.Suit};
            if (Tile.Suit == TileSuit::Symbols) {
                if (Tile.Rank == 7) {
                    NextTile.Rank = 5;
                } else if (Tile.Rank == 4) {
                    NextTile.Rank = 1;
                } else {
                    NextTile.Rank = Tile.Rank + 1;
                }
            } else {
                NextTile.Rank = (Tile.Rank % 9) + 1;
            }
            OutDoras.emplace_back(NextTile);
            continue;
        }

        if (!bAllowWild) {
            continue;
        }

        std::map<FTile, std::size_t> CompatibleTileCounts;
        for (const auto& Comb : Combinations.Combinations) {
            for (const auto& TargetTile : Comb.Tiles) {
                if (CanRepresent(Tile, TargetTile)) {
                    ++CompatibleTileCounts[{TargetTile.Suit, TargetTile.Rank}];
                }
            }
        }
        FTile BestTile{};
        std::size_t BestCount{};
        for (const auto& [TargetTile, Count] : CompatibleTileCounts) {
            if (Count > BestCount) {
                BestTile = TargetTile;
                BestCount = Count;
            }
        }
        OutDoras.emplace_back(BestTile);
    }
    return OutDoras;
}

WinningCombination RiichiWinMatcher::ScorePatterns(int32 Player,
                                                   const CombinationSearchResult& Combinations,
                                                   std::vector<FPattern> InPatterns) const {
    if (RiichiOptions.bStandaloneHumanWin) {
        const auto Human = std::find_if(InPatterns.begin(), InPatterns.end(), [](const auto& P) {
            return P.PatternId == ToPatternID(RiichiPatterns::HumanWin);
        });
        if (Human != InPatterns.end()) {
            const auto Standalone = *Human;
            InPatterns.erase(Human);
            if (Standalone.BaseScore >= RiichiOptions.MinRequiredHan) {
                auto Renhou = ScorePatternSet(Player, Combinations, {Standalone}, false);
                if (!CheckMinimumHan(InPatterns))
                    return Renhou;
                auto Ordinary = ScorePatternSet(Player, Combinations, std::move(InPatterns), true);
                return Ordinary > Renhou ? std::move(Ordinary) : std::move(Renhou);
            }
        }
    }
    return ScorePatternSet(Player, Combinations, std::move(InPatterns), true);
}

WinningCombination RiichiWinMatcher::ScorePatternSet(
    int32 Player, const CombinationSearchResult& Combinations, std::vector<FPattern> InPatterns,
    bool IncludeBonuses) const {
    const auto Flowers = IncludeBonuses ? CountFlowers(GameInfo().PlayerStates[Player].Hand) : 0;
    WinningCombination Out{.Fu = ComputeBase(Player, Combinations, Flowers),
                           .Patterns = std::move(InPatterns)};
    for (const auto& Pattern : Out.Patterns) {
        Out.Han += Pattern.BaseScore;
    }
    if (!RiichiOptions.bAllowYakumanCombination && Out.Han > 1000) {
        // Take maximum instead of sum
        Out.Han = std::max_element(Out.Patterns.begin(), Out.Patterns.end(),
                                   [](const FPattern& a, const FPattern& b) {
                                       return a.BaseScore < b.BaseScore;
                                   })
                      ->BaseScore;
    }

    // Doras; do not count dora for yakuman
    if (IncludeBonuses && Out.Han < 1000) {
        const int32 Bonus = Flowers * RiichiOptions.HalfHanPerFlower / 2;
        if (Bonus > 0) {
            Out.Patterns.push_back({.PatternId = ToPatternID(RiichiPatterns::FlowerBonus),
                                    .BaseScore = Bonus});
            Out.Han += Bonus;
        }
        int32 TotalDoras = 0;
        int32 TotalUras = 0;
        int32 TotalAkas = 0;

        const bool bRiichi = GameInfo().PlayerStates[Player].bRiichi;
        const auto Doras =
            GetDoras(GameInfo().DoraIndicators, RiichiOptions.bAllowWildDora, Combinations);
        const bool bHasUraDora = RiichiOptions.HasUraDora(bRiichi);
        const auto UraDoras = bHasUraDora ? GetDoras(GameInfo().UraDoraIndicators,
                                                     RiichiOptions.bAllowWildUraDora, Combinations)
                                          : std::vector<FTile>{};
        for (const auto& Combination : Combinations.Combinations) {
            for (const auto& Tile : Combination.Tiles) {
                TotalDoras +=
                    std::count_if(Doras.begin(), Doras.end(), [&Tile](const FTile& DoraTile) {
                        return IsSameSuitRank(Tile, DoraTile);
                    });

                TotalUras +=
                    std::count_if(UraDoras.begin(), UraDoras.end(), [&Tile](const FTile& DoraTile) {
                        return IsSameSuitRank(Tile, DoraTile);
                    });
                if (IsAka(Tile.Type)) {
                    ++TotalAkas;
                }
            }
        }

        if (TotalDoras > 0) {
            Out.Patterns.emplace_back(
                FPattern{.PatternId = ToPatternID(RiichiPatterns::Dora), .BaseScore = TotalDoras});
        }
        if (TotalUras > 0) {
            Out.Patterns.emplace_back(FPattern{.PatternId = ToPatternID(RiichiPatterns::UraDora),
                                               .BaseScore = TotalUras});
        }
        if (TotalAkas > 0) {
            Out.Patterns.emplace_back(FPattern{.PatternId = ToPatternID(RiichiPatterns::AkaDora),
                                               .BaseScore = TotalAkas});
        }
        Out.Han += TotalDoras + TotalUras + TotalAkas;
        if (TotalAkas == RiichiOptions.TotalNumAkas && RiichiOptions.AllAkaBonus != 0) {
            Out.Patterns.emplace_back(
                FPattern{.PatternId = ToPatternID(RiichiPatterns::AllAkaBonus),
                         .BaseScore = RiichiOptions.AllAkaBonus});
            Out.Han += RiichiOptions.AllAkaBonus;
        }
    }

    if (Out.Han >= 1000) {
        Out.BaseScore = RiichiOptions.YakumanBaseScore * (Out.Han / 1000);
    } else if (RiichiOptions.ScoreLimitHans.empty()) {
        // Unlimited
        Out.BaseScore = Out.Fu << (Out.Han + RiichiOptions.DefaultHan);
    } else {
        for (int32 i = RiichiOptions.ScoreLimitHans.size() - 1; i >= 1; --i) {
            if (Out.Han >= RiichiOptions.ScoreLimitHans[i].first) {
                Out.BaseScore = RiichiOptions.ScoreLimitHans[i].second;
                break;
            }
        }

        if (Out.BaseScore == 0) {
            Out.BaseScore = std::min(Out.Fu << (Out.Han + RiichiOptions.DefaultHan),
                                     RiichiOptions.ScoreLimitHans[0].second);

            // 30f4h, 60f3h
            if (Out.BaseScore >= RiichiOptions.RoundUpManKan) {
                Out.BaseScore = RiichiOptions.ScoreLimitHans[0].second;
            }
        }
    }
    return Out;
}

std::optional<CombinationSearchResult> RiichiWinMatcher::ValidateSpecial(
    const FHand& SortedHand, const std::optional<FTile>& LastTile) const {
    const auto Result = SearchFourteenCardinals(SortedHand, LastTile);

    CombinationType Type = CombinationType::None;
    if (Result == FourteenCardinalResults::Pure) {
        Type = CombinationType::Special_FourteenCardinalsPure;
    } else if (Result == FourteenCardinalResults::Regular) {
        Type = CombinationType::Special_FourteenCardinalsRegular;
    } else {
        return {};
    }

    // This result is not meant to be a faithful representation of the hand,
    // but only good enough for the pattern matchers (so they don't find bogus patterns)
    return CombinationSearchResult{
        .Combinations = {Combination{.Type = Type,
                                     .Tiles = ParseTilesSpec("19m19s19p1234567z"),
                                     .OriginalTiles = ParseTilesSpec("19m19s19p1234567z")}}};
}

std::map<int32, int32> RiichiWinMatcher::ComputeResponsibility(
    int32 Player, const WinningCombination& Win) const {
    if (Win.BaseScore < RiichiOptions.YakumanBaseScore) {
        return {};
    }

    std::map<int32, int32> Shares;
    int32 Remaining = Win.BaseScore;

    for (const auto& Pattern : Win.Patterns) {
        if (std::find(RiichiOptions.YakumanResponsibility.begin(),
                      RiichiOptions.YakumanResponsibility.end(),
                      Pattern.PatternId) == RiichiOptions.YakumanResponsibility.end()) {
            continue;
        }

        std::set<int32> ExpectedMajorDragonRanks{5, 6, 7};
        int32 NumExposures = 0;
        for (const auto& Exposure : GameInfo().PlayerStates[Player].Hand.Exposures) {
            if (Exposure.Type == ExposureType::Flowers) {
                continue;
            }
            // For the others there is no need to filter since there are only up to 4
            // exposures anyways
            if (Pattern.PatternId == ToPatternID(RiichiPatterns::MajorDragons)) {
                if (Exposure.Type == ExposureType::Chow ||
                    Exposure.Tiles[0].Suit != TileSuit::Symbols ||
                    !ExpectedMajorDragonRanks.count(Exposure.Tiles[0].Rank)) {
                    continue;
                }
                ExpectedMajorDragonRanks.erase(Exposure.Tiles[0].Rank);
            }
            ++NumExposures;

            const int32 ExpectedNumExposures =
                Pattern.PatternId == ToPatternID(RiichiPatterns::MajorDragons) ? 3 : 4;
            if (NumExposures != ExpectedNumExposures) {
                continue;
            }
            if (Exposure.FromPlayer == -1) {
                break;
            }
            if (Pattern.PatternId == ToPatternID(RiichiPatterns::FourKongs) &&
                !RiichiOptions.bFourKongResponsibilitySemiOpenKong &&
                Exposure.Type == ExposureType::SemiOpenKong) {
                break;
            }

            if (RiichiOptions.bResponsibilityForFullValue)
                return {{Exposure.FromPlayer, Win.BaseScore}};
            const auto Amount =
                std::min(Remaining, RiichiOptions.YakumanBaseScore * Pattern.BaseScore / 1000);
            Shares[Exposure.FromPlayer] += Amount;
            Remaining -= Amount;
            if (!Remaining)
                return Shares;
            break;
        }
    }
    return Shares;
}

std::vector<int32> RiichiWinMatcher::CalculateScoreChanges(const FTranscriptEvent& Event,
                                                           const WinningCombination& Win) const {

    const int32 Player = Event.Player;

    int32 Thrower = -1;
    const auto& mTranscript = Transcript();
    if (Event.Data[0] == static_cast<int32>(CallType::Ron)) {
        Thrower = mTranscript[Event.CheckedWinSourceIndex(mTranscript.size())].Player;
    } else if (RiichiOptions.bOpenKongTsumoTakenAsRon && mTranscript.size() >= 2) {
        // Discard, Kong, Pick, Tsumo
        const auto& ThirdEvent = mTranscript[mTranscript.size() - 2];
        if (ThirdEvent.Type == TranscriptEventType::Call &&
            ThirdEvent.Data[0] == static_cast<int32>(CallType::OpenKong)) {

            const auto& Exposures = GameInfo().PlayerStates[Player].Hand.Exposures;
            const auto It =
                std::find_if(Exposures.rbegin(), Exposures.rend(), [](const FExposure& Exposure) {
                    return Exposure.Type == ExposureType::OpenKong;
                });
            assert(It != Exposures.rend());
            Thrower = It->FromPlayer;
        }
    }

    const auto& Common = GameInfo().CommonData;
    return Payment(Player, Thrower, Win, Common.GameRepeatIndex, Common.RiichiAmount);
}

std::vector<int32> RiichiWinMatcher::Payment(int32 Player, int32 Thrower,
                                             const WinningCombination& Win, int32 RepeatCount,
                                             int32 Deposits) const {
    int32 BaseScore = Win.BaseScore;

    const auto& PlayerSeats = GameInfo().CommonData.PlayerSeats;
    const auto& PlayerStates = GameInfo().PlayerStates;

    std::vector<int32> RawScores(PlayerSeats.size());

    int32 TotalActiveMultipliers = 0;
    int32 NumActivePlayers = 0;
    for (std::size_t It = 0; It < RawScores.size(); ++It) {
        if (static_cast<int32>(It) == Player ||
            (RiichiOptions.bNoScoreForSkippedPlayers && PlayerStates[It].bSkipped)) {
            continue;
        }
        if (PlayerSeats[It] == 0 || PlayerSeats[Player] == 0) {
            TotalActiveMultipliers += 2;
        } else {
            TotalActiveMultipliers += 1;
        }
        ++NumActivePlayers;
    }

    int32 RonMultiplier = PlayerSeats[Player] == 0 ? 6 : 4;
    if (RiichiOptions.TsumoCalculation == RiichiWinOptions::TsumoOptions::ChangeRonValue) {
        RonMultiplier = TotalActiveMultipliers;
    }

    // Check for responsibility
    for (auto [ResponsibilityBearer, Share] : ComputeResponsibility(Player, Win)) {
        if (RiichiOptions.bNoResponsibilityForSkippedPlayers &&
            PlayerStates[ResponsibilityBearer].bSkipped)
            continue;
        int32 ResponsibilityScore = Share;
        if (Thrower != -1) {
            ResponsibilityScore /= 2;
        }
        RawScores[ResponsibilityBearer] -= ResponsibilityScore * RonMultiplier;
        BaseScore -= ResponsibilityScore;

        bool ShouldPayRepeatFee = false;
        if (Thrower == -1) {
            ShouldPayRepeatFee =
                Win.Patterns.size() > 1
                    ? RiichiOptions.bResponsibilityPaysRepeatFeeForTsumoOnCombineYakuman
                    : RiichiOptions.bResponsibilityPaysRepeatFeeForTsumo;
        } else {
            ShouldPayRepeatFee =
                Win.Patterns.size() > 1
                    ? RiichiOptions.bResponsibilityPaysRepeatFeeForRonOnCombineYakuman
                    : RiichiOptions.bResponsibilityPaysRepeatFeeForRon;
        }
        if (RiichiOptions.bResponsibilityForcePayRepeatFeeWhenFullyCovered && BaseScore == 0) {
            ShouldPayRepeatFee = true;
        }
        if (ShouldPayRepeatFee) {
            RawScores[ResponsibilityBearer] -= RiichiOptions.RepeatFeeRon * RepeatCount;
            RepeatCount = 0;
        }
    }

    if (Thrower == -1) {
        int32 TotalValue = BaseScore * RonMultiplier;
        if (RiichiOptions.TsumoCalculation == RiichiWinOptions::TsumoOptions::DivideEqually) {
            for (std::size_t It = 0; It < RawScores.size(); ++It) {
                if (static_cast<int32>(It) == Player ||
                    (RiichiOptions.bNoScoreForSkippedPlayers && PlayerStates[It].bSkipped)) {
                    continue;
                }
                RawScores[It] -=
                    TotalValue / NumActivePlayers + RiichiOptions.RepeatFeeTsumo * RepeatCount;
            }
        } else {
            if (RiichiOptions.TsumoCalculation ==
                RiichiWinOptions::TsumoOptions::DivideProportionally) {

                BaseScore = TotalValue / TotalActiveMultipliers;
            }

            for (std::size_t It = 0; It < RawScores.size(); ++It) {
                if (static_cast<int32>(It) == Player ||
                    (RiichiOptions.bNoScoreForSkippedPlayers && PlayerStates[It].bSkipped)) {
                    continue;
                }
                if (PlayerSeats[It] == 0 || PlayerSeats[Player] == 0) {
                    RawScores[It] -= 2 * BaseScore + RiichiOptions.RepeatFeeTsumo * RepeatCount;
                    TotalValue -= 2 * BaseScore;
                } else {
                    RawScores[It] -= BaseScore + RiichiOptions.RepeatFeeTsumo * RepeatCount;
                    TotalValue -= BaseScore;
                }
                if (RiichiOptions.TsumoCalculation == RiichiWinOptions::TsumoOptions::FlatBonus) {
                    RawScores[It] -= RiichiOptions.FlatBonus;
                }
            }

            // One final round of allocation
            for (std::size_t It = 0; It < RawScores.size(); ++It) {
                if (static_cast<int32>(It) == Player ||
                    (RiichiOptions.bNoScoreForSkippedPlayers && PlayerStates[It].bSkipped)) {
                    continue;
                }
                if (RiichiOptions.TsumoCalculation ==
                    RiichiWinOptions::TsumoOptions::DivideRemainderEqually) {

                    RawScores[It] -= TotalValue / NumActivePlayers;
                } else if (RiichiOptions.TsumoCalculation ==
                               RiichiWinOptions::TsumoOptions::RemainderPaidByOya &&
                           PlayerSeats[It] == 0) {
                    RawScores[It] -= TotalValue;
                }
            }
        }
    } else {
        RawScores[Thrower] -= BaseScore * RonMultiplier + RiichiOptions.RepeatFeeRon * RepeatCount;
    }

    int32 TotalPlus = 0;
    for (std::size_t i = 0; i < RawScores.size(); ++i) {
        // Round up
        RawScores[i] = (RawScores[i] - (RiichiOptions.ScoreResolution - 1)) /
                       RiichiOptions.ScoreResolution * RiichiOptions.ScoreResolution;
        TotalPlus += -RawScores[i];
    }
    RawScores[Player] = TotalPlus + Deposits;
    return RawScores;
}

bool RiichiWinMatcher::IsAtoTsuke(int32 Player, const FHand& SortedHand,
                                  const CombinationSearchResult& Combinations,
                                  const FPattern& Pattern, const std::vector<int32>& Match) const {

    if (Pattern.bIsWholeHand || IsHandConcealed(Player)) {
        return false;
    }

    int32 FirstExposure = -2;
    for (std::size_t i = 0; i < SortedHand.Exposures.size(); ++i) {
        const auto& Exposure = SortedHand.Exposures[i];
        if (Exposure.Type != ExposureType::ConcealedKong &&
            Exposure.Type != ExposureType::Flowers) {
            FirstExposure = static_cast<int32>(i);
            break;
        }
    }

    static const std::set<int32> YakuHaiPatterns{
        ToPatternID(RiichiPatterns::YakuP),         ToPatternID(RiichiPatterns::YakuF),
        ToPatternID(RiichiPatterns::YakuC),         ToPatternID(RiichiPatterns::YakuSelfWind),
        ToPatternID(RiichiPatterns::YakuRoundWind), ToPatternID(RiichiPatterns::YakuHaiGeneral)};

    std::vector<int32> Exposures;
    for (const int32 Idx : Match) {
        const auto& Combination = Combinations.Combinations[Idx];
        if (Combination.Exposure == ExposureType::Win) {
            if (RiichiOptions.bLastTileIsExposureForAtoTsuke)
                Exposures.emplace_back(-1);
        } else if (Combination.Exposure != ExposureType::None &&
                   Combination.Exposure != ExposureType::ConcealedKong) {
            Exposures.emplace_back(Combination.ExposureIdx);
        }
    }

    if (Exposures.empty()) {
        // Complete pure-hand
        return RiichiOptions.bYakuCompleteInPureHandIsAtoTsukeIfExposed;
    }

    if (RiichiOptions.bLimitOneExposurePerYaku && Exposures.size() != 1) {
        return true;
    }

    if (std::find(Exposures.begin(), Exposures.end(), FirstExposure) != Exposures.end()) {
        return false;
    }

    if (YakuHaiPatterns.count(Pattern.PatternId)) {
        return RiichiOptions.bYakuHaiAtoTsukeUnlessInFirstExposure;
    }
    return RiichiOptions.bExposedYakusAreAtoTsukeUnlessInFirstExposure;
}

bool RiichiWinMatcher::CheckMinimumHan(const std::vector<FPattern>& InPatterns) const {
    static const std::set<int32> SituationalYakuIDs{
        ToPatternID(RiichiPatterns::KongTsumo), ToPatternID(RiichiPatterns::StealKong),
        ToPatternID(RiichiPatterns::LastTsumo), ToPatternID(RiichiPatterns::LastRon),
        ToPatternID(RiichiPatterns::YiPaTsu)};

    int32 TotalHan = 0;
    for (const auto& Pattern : InPatterns) {
        // A standalone yaku cannot contribute to the ordinary hand's minimum.
        if (RiichiOptions.bStandaloneHumanWin &&
            Pattern.PatternId == ToPatternID(RiichiPatterns::HumanWin)) {
            if (Pattern.BaseScore >= RiichiOptions.MinRequiredHan)
                return true;
            continue;
        }
        if (!RiichiOptions.bDisallowSituationalYakusOnly ||
            !SituationalYakuIDs.count(Pattern.PatternId)) {
            TotalHan += Pattern.BaseScore;
        }
    }
    if (TotalHan >= RiichiOptions.MinRequiredHan) {
        return true;
    }
    return false;
}

bool RiichiWinMatcher::CheckMinimumHan(int32 Player, const FHand& SortedHand,
                                       const std::optional<FTile>& LastTile) const {

    const auto& mAllTiles = AllTiles();
    for (const auto& Combinations : CombOptions.Combinations) {
        const auto Combs = SearchCombinations(SortedHand, Combinations, mAllTiles, LastTile, false,
                                              CombOptions.DisallowIdenticalPairs,
                                              CombOptions.LimitNumAssignedTiles);
        for (const auto& Result : Combs) {
            const auto CombPatterns =
                FindPatterns(Player, SortedHand, Result, RiichiOptions.bRequireNonAtoTsukeMinHan);
            if (CheckMinimumHan(CombPatterns)) {
                return true;
            }
        }
    }
    return false;
}

std::vector<FTile> RiichiWinMatcher::GetWaitingTilesInForm(const FHand& Hand) const {
    // Most discard candidates are far from tenpai. Only prune ordinary hands,
    // leaving wildcards, unusual layouts and the exact waits to the full search.
    const int NumExposures = RiichiHand::ExposureCount(Hand);
    if (NumExposures <= 4 && Hand.PureHand.size() + 3 * NumExposures == 13) {
        RiichiHand::Counts Counts{};
        for (auto Tile : Hand.PureHand) {
            const int I = RiichiHand::Index(Tile);
            if (I < 0 || ++Counts[I] > 4) {
                return WinMatcher::GetWaitingTilesInForm(Hand);
            }
        }
        // Shanten assumes a concealed quadruplet cannot wait on a fifth copy.
        if (Options.AllowsAnotherRealTile(4, 0) &&
            std::find(Counts.begin(), Counts.end(), 4) != Counts.end()) {
            return WinMatcher::GetWaitingTilesInForm(Hand);
        }
        if (RiichiHand::Shanten(Counts, NumExposures) > 0) {
            return {};
        }
    }
    return WinMatcher::GetWaitingTilesInForm(Hand);
}

bool RiichiWinMatcher::IsFourKongsTsumoWithoutPair(int32 Player, const FHand& SortedHand) const {
    if (!RiichiOptions.bAllowFourKongsTsumoWithoutPair || SortedHand.PureHand.size() != 2 ||
        SortedHand.CountKongs() != 4 || !IsTsumoAllowed(Player)) {
        return false;
    }
    const auto Events = Transcript();
    if (Events.size() < 2) {
        return false;
    }
    const auto& Kong = Events[Events.size() - 2];
    return Kong.Type == TranscriptEventType::Call && Kong.Player == Player &&
           IsKongCall(static_cast<CallType>(Kong.Data.front())) && !IsWinningInForm(SortedHand);
}

std::optional<WinningCombination> RiichiWinMatcher::ScoreWin(
    int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile, bool ExitEarly,
    const std::pair<FGameInfo, std::size_t>* InWinSnapshot) const {

    WinSnapshot = InWinSnapshot;
    SCOPE_EXIT({ WinSnapshot = nullptr; });

    if (RiichiOptions.bBestTileOnOpeningWin && !ExitEarly && IsTsumoAllowed(Player) &&
        Transcript().back().Tiles.size() == 14 && GameInfo().CommonData.PlayerSeats[Player] == 0) {
        std::optional<WinningCombination> Best;
        for (const auto& Tile : std::set<FTile>(SortedHand.PureHand.begin(), SortedHand.PureHand.end())) {
            auto Score = ScoreWithLastTile(Player, SortedHand, Tile, false);
            if (Score > Best)
                Best = std::move(Score);
        }
        return Best;
    }
    return ScoreWithLastTile(Player, SortedHand, LastTile, ExitEarly);
}

std::optional<WinningCombination> RiichiWinMatcher::ScoreWithLastTile(
    int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile, bool ExitEarly) const {
    if (IsFourKongsTsumoWithoutPair(Player, SortedHand)) {
        // Use the registered yakuman value without matching any other patterns.
        for (const auto& [Id, Pattern, Children] : Patterns) {
            if (Id == ToPatternID(RiichiPatterns::FourKongs)) {
                const auto Han = Pattern->GetBaseScore(Player);
                if (Han >= RiichiOptions.MinRequiredHan) {
                    return ScorePatterns(Player, {}, {{.PatternId = Id, .BaseScore = Han}});
                }
                break;
            }
        }
        return {};
    }

    const auto& mAllTiles = AllTiles();

    std::optional<WinningCombination> BestWin{};
    // Try score as special
    if (const auto Result = ValidateSpecial(SortedHand, LastTile)) {
        const auto Matched = FindPatterns(Player, SortedHand, *Result, false);
        if (!CheckMinimumHan(Matched)) {
            return {};
        }
        return ScorePatterns(Player, *Result, Matched);
    }

    if (RiichiOptions.bRequireCommonYakuForAllWaits) {
        if (!LastTile.has_value()) {
            return {};
        }
        const auto CommonWin = ScoreWinCommonPatternsOnly(Player, SortedHand, *LastTile,
                                                          RiichiOptions.bRequireNonAtoTsukeMinHan);
        if (!CommonWin.has_value()) {
            return {};
        }
        if (RiichiOptions.bIgnoreNonCommonYakuInScoring) {
            return CommonWin;
        }
    } else if (RiichiOptions.bRequireMinHanForAllWaits) {
        if (!LastTile.has_value()) {
            return {};
        }
        auto Hand = SortedHand;
        EraseSingle(Hand.PureHand, *LastTile);

        const auto Waits = GetWaitingTilesInForm(Hand);
        for (const auto& Wait : Waits) {
            auto NewHand = Hand;
            NewHand.PureHand.emplace_back(Wait);
            SortHand(NewHand);

            if (!CheckMinimumHan(Player, NewHand, Wait)) {
                return {};
            }
        }
    } else {
        // This is not the most efficient but anyways.
        if (!CheckMinimumHan(Player, SortedHand, LastTile)) {
            return {};
        }
    }

    for (const auto& Combinations : CombOptions.Combinations) {
        const auto Combs = SearchCombinations(SortedHand, Combinations, mAllTiles, LastTile, false,
                                              CombOptions.DisallowIdenticalPairs,
                                              CombOptions.LimitNumAssignedTiles);
        for (const auto& Result : Combs) {
            auto CombPatterns = FindPatterns(Player, SortedHand, Result,
                                             RiichiOptions.bIgnoreAtoTsukeYakuInScoring);
            auto Win = ScorePatterns(Player, Result, std::move(CombPatterns));
            if (!BestWin.has_value() || BestWin < Win) {
                BestWin = std::move(Win);
                if (ExitEarly) {
                    return BestWin;
                }
            }
        }
    }
    return BestWin;
}

bool RiichiWinMatcher::IsRonAllowed(int32 Player, int32 Idx) const {
    const auto& LastEvent = Transcript()[Idx];
    if (LastEvent.Player == Player) {
        return false;
    }
    if (!RiichiOptions.bAllowRonOnWild && LastEvent.Tiles.size() > 0) {
        const auto& Tile = LastEvent.Tiles.back();
        if (Tile.Suit == TileSuit::Wild || Tile.Rank == -1) {
            return false;
        }
    }
    if (LastEvent.Type == TranscriptEventType::Discard) {
        return true;
    }
    if (LastEvent.Type == TranscriptEventType::CallFirstPhase) {
        if (static_cast<CallType>(LastEvent.Data[0]) == CallType::SemiOpenKong) {
            return RiichiOptions.bAllowStealSemiOpenKong;
        } else if (static_cast<CallType>(LastEvent.Data[0]) == CallType::ConcealedKong) {
            if (RiichiOptions.bAllowStealConcealedKong) {
                return true;
            }
            if (RiichiOptions.bAllowStealConcealedKongFourteenCardinals) {
                auto Hand = GameInfo().PlayerStates[Player].Hand;
                Hand.PureHand.emplace_back(LastEvent.Tiles.back());
                SortHand(Hand);

                return SearchFourteenCardinals(Hand) != FourteenCardinalResults::None;
            }
            return false;
        } else if (static_cast<CallType>(LastEvent.Data[0]) == CallType::Flower) {
            return RiichiOptions.bAllowStealFlower;
        }
    }
    return false;
}

bool RiichiWinMatcher::IsRonAllowed(int32 Player) const {
    const auto Events = Transcript();
    return !Events.empty() && IsRonAllowed(Player, Events.size() - 1);
}

bool RiichiWinMatcher::IsTsumoAllowed(int32 Player) const {
    const auto Events = Transcript();
    return !Events.empty() && Events.back().Type == TranscriptEventType::Pick &&
           Events.back().Player == Player && !Events.back().Tiles.empty();
}

bool RiichiWinMatcher::IsHuriTenByDiscard(int32 Player, const std::vector<FTile>& WaitingTiles,
                                          std::span<const FTile> Discards) const {
    const auto& mAllTiles = AllTiles();
    const auto& River = GameInfo().PlayerStates[Player].Discards.Tiles;
    for (const auto& WaitTile : WaitingTiles) {
        const bool CanUseWild = std::binary_search(mAllTiles.begin(), mAllTiles.end(), WaitTile);
        const auto Matches = [&](const FTile& Discard) {
            if (RiichiOptions.bIgnoreWildSelfDiscardForHuriTen &&
                (Discard.Rank == -1 || Discard.Suit == TileSuit::Wild)) {
                return false;
            }
            return IsSameSuitRank(Discard, WaitTile) ||
                   (CanUseWild && CanRepresent(Discard, WaitTile));
        };
        if (std::any_of(River.begin(), River.end(), Matches) ||
            std::any_of(Discards.begin(), Discards.end(), Matches)) {
            return true;
        }
    }
    if (RiichiOptions.bSemiOpenKongCountsAsDiscardForHuriTen) {
        for (const auto& Exposure : GameInfo().PlayerStates[Player].Hand.Exposures) {
            if (Exposure.Type != ExposureType::SemiOpenKong) {
                continue;
            }
            for (const auto& WaitTile : WaitingTiles) {
                if (IsSameSuitRank(Exposure.Tiles[0], WaitTile)) {
                    return true;
                }
            }
        }
    }
    if (RiichiOptions.bFlowerCountsAsDiscardForHuriTen) {
        for (const auto& Exposure : GameInfo().PlayerStates[Player].Hand.Exposures) {
            if (Exposure.Type != ExposureType::Flowers) {
                continue;
            }
            for (const auto& Tile : Exposure.Tiles) {
                for (const auto& WaitTile : WaitingTiles) {
                    if (IsSameSuitRank(Tile, WaitTile)) {
                        return true;
                    }
                }
            }
        }
    }
    return false;
}

bool RiichiWinMatcher::HasRonOpportunitySince(int32 Player, const std::vector<FTile>& WaitingTiles,
                                              int32 Idx) const {
    const auto& mTranscript = Transcript();
    const auto& mAllTiles = AllTiles();
    for (int32 i = mTranscript.size() - 2; i >= Idx; --i) {
        const auto& Event = mTranscript[i];
        // Find valid Ron time points
        if (Event.Type != TranscriptEventType::Discard &&
            Event.Type != TranscriptEventType::CallFirstPhase) {
            continue;
        }
        if (Event.Tiles.empty()) {
            continue;
        }

        if (!IsRonAllowed(Player, i)) {
            continue;
        }

        for (const auto& WaitTile : WaitingTiles) {
            if (IsSameSuitRank(Event.Tiles.back(), WaitTile) ||
                (CanRepresent(Event.Tiles.back(), WaitTile) &&
                 std::binary_search(mAllTiles.begin(), mAllTiles.end(), WaitTile))) {

                return true;
            }
        }
    }
    return false;
}

bool RiichiWinMatcher::IsHuriTenByRecentRound(int32 Player,
                                              const std::vector<FTile>& WaitingTiles) const {
    auto mTranscript = Transcript();
    // The optional Tsumo check asks whether the player was furiten immediately
    // before this draw. The draw resets temporary furiten for subsequent events.
    if (!mTranscript.empty() && mTranscript.back().Player == Player &&
        mTranscript.back().Type == TranscriptEventType::Pick) {
        mTranscript = mTranscript.first(mTranscript.size() - 1);
    }
    const auto It = std::find_if(
        mTranscript.rbegin(), mTranscript.rend(), [Player](const FTranscriptEvent& Event) {
            return Event.Player == Player &&
                   (Event.Type == TranscriptEventType::Discard ||
                    Event.Type == TranscriptEventType::Pick ||
                    (Event.Type == TranscriptEventType::Call &&
                     IsKongCall(static_cast<CallType>(Event.Data.front()))));
        });
    const int32 LastIdx = It == mTranscript.rend() ? 0 : (&*It) - mTranscript.data();
    return HasRonOpportunitySince(Player, WaitingTiles, LastIdx);
}

bool RiichiWinMatcher::IsHuriTenByRiichi(int32 Player,
                                         const std::vector<FTile>& WaitingTiles) const {
    if (!GameInfo().PlayerStates[Player].bRiichi) {
        return false;
    }
    const auto& mTranscript = Transcript();
    const auto It = std::find_if(
        mTranscript.rbegin(), mTranscript.rend(), [Player](const FTranscriptEvent& Event) {
            return Event.Type == TranscriptEventType::Call && Event.Player == Player &&
                   static_cast<CallType>(Event.Data[0]) == CallType::Riichi;
        });
    return It != mTranscript.rend() &&
           HasRonOpportunitySince(Player, WaitingTiles, static_cast<int32>(&*It - mTranscript.data()));
}

bool RiichiWinMatcher::HasPureFourteenCardinalsWait(const FHand& SortedHand,
                                                    const std::vector<FTile>& WaitingTiles) const {
    bool bIsPureFourteenCardinals = false;
    for (const auto& WaitTile : WaitingTiles) {
        auto NewHand = SortedHand;
        NewHand.PureHand.emplace_back(WaitTile);
        SortHand(NewHand);

        const auto SearchResult = SearchFourteenCardinals(NewHand, WaitTile);
        if (SearchResult == FourteenCardinalResults::Pure) {
            bIsPureFourteenCardinals = true;
            break;
        } else if (SearchResult == FourteenCardinalResults::None) {
            bIsPureFourteenCardinals = false;
            break;
        }
    }
    return bIsPureFourteenCardinals;
}

bool RiichiWinMatcher::IsHuriTen(int32 Player, bool bIsTsumo, const FTile& LastTile) const {
    auto Hand = GameInfo().PlayerStates[Player].Hand;
    if (bIsTsumo)
        EraseSingle(Hand.PureHand, LastTile);
    auto WaitingTiles = GetWaitingTilesInForm(Hand);
    if (RiichiOptions.bPartialHuriTen) {
        WaitingTiles = {LastTile};
    } else if (RiichiOptions.bPartialHuriTenForPureFourteenCardinals &&
               HasPureFourteenCardinalsWait(Hand, WaitingTiles)) {
        WaitingTiles = {LastTile};
    }

    const bool bHuriTenByDiscard =
        bIsTsumo ? RiichiOptions.bTsumoHuriTenByDiscard : RiichiOptions.bHuriTenByDiscard;
    if (bHuriTenByDiscard && IsHuriTenByDiscard(Player, WaitingTiles)) {
        return true;
    }
    const bool bHuriTenByRecentRound =
        bIsTsumo ? RiichiOptions.bTsumoHuriTenByRecentRound : RiichiOptions.bHuriTenByRecentRound;
    if (bHuriTenByRecentRound && IsHuriTenByRecentRound(Player, WaitingTiles)) {
        return true;
    }
    const bool bHuriTenByRiichi =
        bIsTsumo ? RiichiOptions.bTsumoHuriTenByRiichi : RiichiOptions.bHuriTenByRiichi;
    if (bHuriTenByRiichi && IsHuriTenByRiichi(Player, WaitingTiles)) {
        return true;
    }
    return false;
}

bool RiichiWinMatcher::IsRonAutomaticChonbo(int32 Player) const {
    return IsHuriTen(Player, false, Transcript().back().Tiles.back());
}

bool RiichiWinMatcher::IsTsumoAutomaticChonbo(int32 Player) const {
    if (!RiichiOptions.bTsumoHuriTenByDiscard && !RiichiOptions.bTsumoHuriTenByRecentRound &&
        !RiichiOptions.bTsumoHuriTenByRiichi) {
        return false;
    }
    return IsHuriTen(Player, true, Transcript().back().Tiles.back());
}

bool RiichiWinMatcher::CheckHuriTenForRiichi(int32 Player, const FHand& SortedHand,
                                             const std::vector<FTile>& WaitingTiles) const {
    return CanDeclareRiichi(Player, SortedHand, WaitingTiles, {});
}

bool RiichiWinMatcher::CanDeclareRiichi(int32 Player, const FHand& SortedHand,
                                        const std::vector<FTile>& WaitingTiles,
                                        std::span<const FTile> Discards) const {
    if (RiichiOptions.bAllowHuriTenRiichi || RiichiOptions.bPartialHuriTen) {
        return true;
    }

    if (RiichiOptions.bPartialHuriTenForPureFourteenCardinals &&
        HasPureFourteenCardinalsWait(SortedHand, WaitingTiles)) {
        return true;
    }

    if (!RiichiOptions.bHuriTenByDiscard) {
        return true;
    }
    return !IsHuriTenByDiscard(Player, WaitingTiles, Discards);
}

bool RiichiWinMatcher::IsTileExhausted(const FTile& TargetTile, int32 Player) const {
    const auto& mWallTiles = WallTiles();
    std::size_t NumRemaining = std::count_if(mWallTiles.begin(), mWallTiles.end(),
        [&](const FTile& Tile) { return IsSameSuitRank(Tile, TargetTile); });
    if (NumRemaining == 0) {
        return true;
    }

    const auto& PlayerStates = GameInfo().PlayerStates;
    for (std::size_t i = 0; i < PlayerStates.size(); ++i) {
        if (static_cast<int32>(i) == Player) {
            for (const auto& Tile : PlayerStates[i].Hand.PureHand) {
                if (IsSameSuitRank(Tile, TargetTile) && --NumRemaining == 0) {
                    return true;
                }
            }
        }
        for (const auto& Exposure : PlayerStates[i].Hand.Exposures) {
            const auto& Tiles =
                Exposure.OriginalTiles.empty() ? Exposure.Tiles : Exposure.OriginalTiles;
            for (const auto& Tile : Tiles) {
                if (!IsWildAssigned(Tile.Type) && Tile.Type != TileType::Virtual &&
                    IsSameSuitRank(Tile, TargetTile) && --NumRemaining == 0) {
                    return true;
                }
            }
        }
        const auto& Discards = PlayerStates[i].Discards;
        for (std::size_t j = 0; j < Discards.Tiles.size(); ++j) {
            if (j < Discards.TileOrientations.size() &&
                Discards.TileOrientations[j] == TileOrientation::Taken) {
                continue; // Already counted in the caller's exposure.
            }
            if (IsSameSuitRank(Discards.Tiles[j], TargetTile) && --NumRemaining == 0) {
                return true;
            }
        }
    }
    for (const auto& Tile : GameInfo().DoraIndicators) {
        if (IsSameSuitRank(Tile, TargetTile) && --NumRemaining == 0) {
            return true;
        }
    }
    return false;
}

bool RiichiWinMatcher::IsTenPaiAtWallGame(int32 Player) const {
    const auto& Hand = GameInfo().PlayerStates[Player].Hand;
    auto WaitingTiles = GetWaitingTilesInForm(Hand);
    if (!RiichiOptions.bNoRemainingTileCountsAsTenPai) {
        // Remove all tiles which are exhausted
        std::vector<FTile> ValidWaitingTiles;
        for (const auto& Tile : WaitingTiles) {
            if (!IsTileExhausted(Tile, Player)) {
                ValidWaitingTiles.emplace_back(Tile);
            }
        }
        WaitingTiles = std::move(ValidWaitingTiles);
    }
    if (WaitingTiles.empty()) {
        return false;
    }
    if (!RiichiOptions.bHuriTenCountsAsTenPai) {
        if (RiichiOptions.bPartialHuriTen ||
            RiichiOptions.bPartialHuriTenForPureFourteenCardinals) {
            std::vector<FTile> ValidWaitingTiles;
            for (const auto& Tile : WaitingTiles) {
                if (!IsHuriTen(Player, false, Tile)) {
                    ValidWaitingTiles.emplace_back(Tile);
                }
            }
            if (ValidWaitingTiles.empty()) {
                return false;
            }
            WaitingTiles = std::move(ValidWaitingTiles);
        } else {
            if (IsHuriTen(Player, false, WaitingTiles[0])) {
                return false;
            }
        }
    }
    if (!RiichiOptions.bInsufficientCountsAsTenPai) {
        bool bHasValidWait = false;
        for (const auto& Tile : WaitingTiles) {
            auto NewHand = Hand;
            NewHand.PureHand.emplace_back(Tile);
            SortHand(NewHand);
            if (ScoreWin(Player, NewHand, Tile, true, nullptr)) {
                bHasValidWait = true;
                break;
            }
        }
        if (!bHasValidWait) {
            return false;
        }
    }
    return true;
}

bool RiichiWinMatcher::DoesConcealedKongChangeForm(int32 Player, const FHand& Hand,
                                                   const std::vector<FTile>& KongTiles,
                                                   const FTile& TargetTile) const {

    const auto& mAllTiles = AllTiles();

    const auto ChuRenPatternIt =
        std::find_if(Patterns.begin(), Patterns.end(), [](const auto& Pattern) {
            return std::get<0>(Pattern) == ToPatternID(RiichiPatterns::ChuRen);
        });

    for (const auto& Tile : GetWaitingTilesInForm(Hand)) {
        auto NewHand = Hand;
        NewHand.PureHand.emplace_back(TileForFormCheck(Tile));
        SortHand(NewHand);
        for (const auto& Combinations : CombOptions.Combinations) {
            const auto Combs = SearchCombinations(NewHand, Combinations, mAllTiles, {}, false,
                                                  CombOptions.DisallowIdenticalPairs,
                                                  CombOptions.LimitNumAssignedTiles);
            for (const auto& Result : Combs) {
                std::vector<FTile> CandidateTiles;
                for (const auto& Combination : Result.Combinations) {
                    if (Combination.Exposure == ExposureType::None &&
                        Combination.Type == CombinationType::Pung &&
                        IsSameSuitRank(Combination.Tiles[0], TargetTile)) {

                        CandidateTiles.insert(CandidateTiles.end(),
                                              Combination.OriginalTiles.begin(),
                                              Combination.OriginalTiles.end());
                    }
                }

                for (const auto& KongTile : KongTiles) {
                    if (!EraseSingle(CandidateTiles, KongTile)) {
                        return true;
                    }
                }
            }

            if (!RiichiOptions.bAllowChuRenKong && ChuRenPatternIt != Patterns.end()) {
                const auto& [Id, Pattern, Children] = *ChuRenPatternIt;
                for (const auto& Result : Combs) {
                    if (Pattern->FindPattern(Player, Result.Combinations, -1)) {
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

std::vector<int32> RiichiWinMatcher::GetChonboScoreChanges(int32 Player) const {
    const auto& PlayerSeats = GameInfo().CommonData.PlayerSeats;
    const auto& PlayerStates = GameInfo().PlayerStates;

    std::vector<int32> RawScores(PlayerSeats.size());
    for (std::size_t It = 0; It < RawScores.size(); ++It) {
        if (static_cast<int32>(It) == Player ||
            (!RiichiOptions.bChonboScoreForSkippedPlayers && PlayerStates[It].bSkipped)) {
            continue;
        }
        if (PlayerSeats[It] == 0 || PlayerSeats[Player] == 0) {
            RawScores[It] += 2 * RiichiOptions.ChonboBaseScore;
        } else {
            RawScores[It] += RiichiOptions.ChonboBaseScore;
        }
    }

    int32 TotalMinus = 0;
    for (std::size_t i = 0; i < RawScores.size(); ++i) {
        // Round up
        TotalMinus += -RawScores[i];
    }
    RawScores[Player] = TotalMinus;
    return RawScores;
}

WallGameSettlement RiichiWinMatcher::SettleWallGame(const std::vector<int32>& TenPai,
                                                    std::span<const int32> Priority,
                                                    bool FirstRepeatFeeOnly) const {
    const auto& Rule = RiichiOptions.Nagashi;
    const auto& Info = GameInfo();
    WallGameSettlement Result;
    if (Rule.Enabled) {
        for (const auto Player : Priority) {
            const auto& State = Info.PlayerStates[Player];
            const auto& River = State.Discards;
            if (!State.bDisqualified && !River.Tiles.empty() &&
                std::all_of(River.Tiles.begin(), River.Tiles.end(), IsCardinal) &&
                std::find(River.TileOrientations.begin(), River.TileOrientations.end(),
                          TileOrientation::Taken) == River.TileOrientations.end())
                Result.Awardees.push_back(Player);
        }
    }
    if (Result.Awardees.empty() || !Rule.ReplaceWallPayment)
        Result.ScoreChanges = GetWallGameScoreChanges(TenPai);
    else
        Result.ScoreChanges.resize(Info.PlayerStates.size());

    Result.CountsAsWin = Rule.CountsAsWin;
    int32 Deposits = Rule.AwardDeposits ? Info.CommonData.RiichiAmount : 0;
    int32 Repeats = Rule.AwardRepeatFees ? Info.CommonData.GameRepeatIndex : 0;
    for (const auto Player : Result.Awardees) {
        const auto Changes = Payment(Player, -1, {.BaseScore = Rule.BaseScore}, Repeats, Deposits);
        for (std::size_t i = 0; i < Changes.size(); ++i)
            Result.ScoreChanges[i] += Changes[i];
        Deposits = 0;
        if (FirstRepeatFeeOnly)
            Repeats = 0;
    }
    return Result;
}

std::vector<int32> RiichiWinMatcher::GetWallGameScoreChanges(
    std::vector<int32> TenPaiDeclarations) const {

    std::vector<int32> ScoreChanges(GameInfo().PlayerStates.size());
    const auto& WallGameChanges = RiichiOptions.WallGameScoreChanges[TenPaiDeclarations.size()];
    std::size_t Idx = 0;
    for (int32 Player : TenPaiDeclarations) {
        ScoreChanges[Player] = WallGameChanges[Idx++];
    }
    for (int32 Player = 0; Player < static_cast<int32>(ScoreChanges.size()); ++Player) {
        if (std::find(TenPaiDeclarations.begin(), TenPaiDeclarations.end(), Player) ==
            TenPaiDeclarations.end()) {
            ScoreChanges[Player] = WallGameChanges[Idx++];
        }
    }
    return ScoreChanges;
}
