#include <algorithm>
#include <array>
#include <bit>
#include "Core/WinMatcher/MCRWinMatcher.h"

namespace {
using C = CombinationType;
using P = MCRPatterns;
using E = TranscriptEventType;
const CombinationPattern Standard{C::ChowPungKong, C::ChowPungKong, C::ChowPungKong,
                                  C::ChowPungKong, C::Pair};
const CombinationPattern Pairs(7, C::Pair);
const CombinationPattern Remainder{C::ChowPungKong, C::Pair};

// Keep the winning position even for hands with no ordinary sets.
CombinationSearchResult Special(C Type, const std::vector<FTile>& Tiles,
                                const std::optional<FTile>& Last) {
    CombinationSearchResult R;
    R.Combinations.push_back({.Type = Type, .Tiles = Tiles, .OriginalTiles = Tiles});
    if (Last) {
        const auto It = std::find(Tiles.begin(), Tiles.end(), *Last);
        if (It != Tiles.end()) {
            R.Combinations.front().Exposure = ExposureType::Win;
            R.LastTileIndexInCombination = static_cast<int32>(It - Tiles.begin());
        }
    }
    return R;
}

struct Relation {
    FPattern Fan;
    unsigned Mask;
};

// A group may join a different relationship once a new group is brought in.
// Try each legal order. A third relationship can bridge two disjoint pairs.
void BestRelations(std::span<const Relation> Choices, unsigned Used, std::vector<Relation>& Path,
                   int Score, int& Best, std::vector<Relation>& Out) {
    if (Score > Best) {
        Best = Score;
        Out = Path;
    }
    for (const auto& R : Choices) {
        if (!(R.Mask & ~Used) || std::popcount(Used & R.Mask) > 1)
            continue;
        if (std::ranges::any_of(Path, [&](auto& Other) {
                return Other.Fan.PatternId == R.Fan.PatternId && (R.Mask & Other.Mask);
            }))
            continue;
        Path.push_back(R);
        BestRelations(Choices, Used | R.Mask, Path, Score + R.Fan.BaseScore, Best, Out);
        Path.pop_back();
    }
}

bool WaitFan(P X) {
    return X == P::SingleWait || X == P::ClosedWait || X == P::EdgeWait;
}
bool UniqueWait(const WinMatcher& Matcher, const CombinationSearchResult& R) {
    FHand Hand;
    for (auto& A : R.Combinations) {
        if (A.Exposure == ExposureType::None || A.Exposure == ExposureType::Win) {
            for (int32 i = 0; i < static_cast<int32>(A.Tiles.size()); ++i)
                if (A.Exposure != ExposureType::Win || i != R.LastTileIndexInCombination)
                    Hand.PureHand.push_back(A.Tiles[i]);
        } else
            Hand.Exposures.push_back(
                {.Type = A.Exposure, .Tiles = A.Tiles, .OriginalTiles = A.Tiles});
    }
    SortHand(Hand);
    return Matcher.GetWaitingTilesInForm(Hand).size() == 1;
}

} // namespace

MCRWinMatcher::MCRWinMatcher(MahjongGameView& Parent, const MCRMahjongOptions& Options)
    : CombinationWinMatcher(Parent, {.LimitNumRealTilesInPureHand = -1},
                            {.Combinations = {Standard, Pairs}, .LimitNumAssignedTiles = 4}),
      View(Parent), Config(Options),
      Patterns(SortPatternsTopologically(CreateMCRPatterns(*this, Config.Patterns),
                                         GetMCRPatternRelations(Config.Patterns))) {}

bool MCRWinMatcher::IsRonAllowed(int32 Player) const {
    if (View.Transcript.empty())
        return false;
    auto& Source = View.Transcript.back();
    return Source.Player != Player && !Source.Tiles.empty() &&
           Source.Tiles.back().Suit != TileSuit::Flower &&
           (Source.Type == E::Discard ||
            (Source.Type == E::CallFirstPhase &&
             Source.Data.front() == static_cast<int32>(CallType::SemiOpenKong)));
}
bool MCRWinMatcher::IsTsumoAllowed(int32 Player) const {
    return !View.Transcript.empty() && View.Transcript.back().Type == E::Pick &&
           View.Transcript.back().Player == Player;
}

std::vector<CombinationSearchResult> MCRWinMatcher::SearchSpecial(
    const FHand& Hand, const std::optional<FTile>& Last) const {
    std::vector<CombinationSearchResult> Out;
    const auto& Tiles = Hand.PureHand;
    if (Tiles.size() != 14 && Tiles.size() != 11)
        return Out;
    if (std::ranges::any_of(Tiles, [](auto T) { return T.Suit == TileSuit::Flower; }))
        return Out;
    if (SearchFourteenCardinals(Hand, Last) != FourteenCardinalResults::None)
        return {Special(C::Special_FourteenCardinalsRegular, Tiles, Last)};
    const bool Unique = Tiles.size() == 14 && std::adjacent_find(Tiles.begin(), Tiles.end(),
                                                                 IsSameSuitRank) == Tiles.end();
    std::array<TileSuit, 3> Suits{TileSuit::Characters, TileSuit::Bamboos, TileSuit::Dots};
    do {
        auto Fits = [&](auto T) {
            return IsNumberedSuit(T.Suit) && T.Rank >= 1 && T.Rank <= 9 &&
                   T.Suit == Suits[(T.Rank - 1) % 3];
        };
        if (Unique && std::ranges::all_of(
                          Tiles, [&](auto T) { return T.Suit == TileSuit::Symbols || Fits(T); }))
            return {Special(C::HonorsAndKnittedTiles, Tiles, Last)};
        if (std::ranges::count_if(Tiles, Fits) < 9)
            continue;
        auto Rest = Hand;
        std::vector<FTile> Knit;
        for (int Rank = 1; Rank <= 9; ++Rank) {
            auto It = std::find_if(Rest.PureHand.begin(), Rest.PureHand.end(),
                                   [&](auto T) { return T.Rank == Rank && Fits(T); });
            if (It == Rest.PureHand.end())
                break;
            Knit.push_back(*It);
            Rest.PureHand.erase(It);
        }
        if (Knit.size() != 9)
            continue;
        // The winning tile can occur in both parts. Enumerate the two placements independently.
        if (Last && Fits(*Last)) {
            for (auto R : SearchCombinations(Rest, Remainder, AllTiles())) {
                auto K = Special(C::KnittedStraight, Knit, Last);
                R.Combinations.push_back(std::move(K.Combinations.front()));
                R.LastTileIndexInCombination = K.LastTileIndexInCombination;
                Out.emplace_back(std::move(R));
            }
        }
        if (!Last || std::ranges::find(Rest.PureHand, *Last) != Rest.PureHand.end()) {
            for (auto R : SearchCombinations(Rest, Remainder, AllTiles(), Last)) {
                R.Combinations.push_back(
                    {.Type = C::KnittedStraight, .Tiles = Knit, .OriginalTiles = Knit});
                Out.emplace_back(std::move(R));
            }
        }
    } while (std::next_permutation(Suits.begin(), Suits.end()));
    return Out;
}

std::optional<WinningCombination> MCRWinMatcher::ScoreWin(
    int32 Player, const FHand& Hand, const std::optional<FTile>& Last, bool,
    const std::pair<FGameInfo, std::size_t>* Snapshot) const {
    if (std::ranges::any_of(Hand.PureHand, [](auto T) { return T.Suit == TileSuit::Flower; }))
        return {};
    // First maximize ordinary points across ALL interpretations. A zero-point
    // decomposition may not replace an actual low score with Chicken Hand.
    auto Win = CombinationWinMatcher::ScoreWin(Player, Hand, Last, false, Snapshot);
    if (!Win)
        return {};
    if (Win->BaseScore == 0) {
        Win->Patterns.push_back({ToPatternID(P::ChickenHand), 8, true});
        Win->BaseScore = 8;
    }
    if (Win->BaseScore < Config.MinimumPoints)
        return {};
    int Flowers = 0;
    for (auto& A : Hand.Exposures)
        if (A.Type == ExposureType::Flowers)
            Flowers += static_cast<int>(A.Tiles.size());
    if (Flowers) {
        Win->Patterns.push_back({ToPatternID(P::FlowerTiles), Flowers, true});
        Win->BaseScore += Flowers;
    }
    return Win;
}

std::optional<WinningCombination> MCRWinMatcher::ScoreCombinations(
    int32 Player, const CombinationSearchResult& R) const {
    WinningCombination Win;
    std::vector<Relation> Choices;
    std::set<int32> Excluded;
    bool WindGroup = false, NineGates = false, Knitted = false;
    int TerminalAllowance = 0;
    for (auto& [Id, Matcher, Children] : Patterns) {
        const auto X = static_cast<P>(Id - ToPatternID(P::BigFourWinds));
        if (Excluded.contains(Id))
            continue;
        auto Matches = RunPatternMatcher(Player, *Matcher, R, false);
        if (Matches.empty())
            continue;
        if (WaitFan(X)) {
            if (!UniqueWait(*this, R))
                continue;
            if (Knitted && !Config.Patterns.bKnittedWait) {
                auto& A = R.Combinations[Matches.front().front()];
                auto T = A.Tiles[R.LastTileIndexInCombination];
                if (std::ranges::any_of(R.Combinations, [&](auto& K) {
                        return K.Type == C::KnittedStraight &&
                               std::ranges::find(K.Tiles, T) != K.Tiles.end();
                    }))
                    continue;
            }
        }
        if (X == P::BigFourWinds || X == P::LittleFourWinds || X == P::BigThreeWinds)
            WindGroup = true;
        if (X == P::KnittedStraight)
            Knitted = true;
        if (X == P::NineGates) {
            NineGates = true;
            for (auto& A : R.Combinations)
                if (A.Exposure == ExposureType::Win)
                    TerminalAllowance = Config.Patterns.bNineGatesExtraTerminal &&
                                        A.Tiles[R.LastTileIndexInCombination].Rank % 3 == 2;
        }
        Excluded.insert(Children.begin(), Children.end());
        for (auto& Match : Matches) {
            FPattern Fan{Id, Matcher->GetBaseScore(Player), Match.empty()};
            if (Match.size() > 1) {
                unsigned Mask = 0;
                for (int Index : Match)
                    Mask |= 1u << Index;
                Choices.push_back({Fan, Mask});
                continue;
            }
            if (X == P::PungOfTerminalsOrHonors) {
                if (WindGroup &&
                    R.Combinations[Match.front()].Tiles.front().Suit == TileSuit::Symbols)
                    continue;
                if (NineGates && TerminalAllowance-- <= 0)
                    continue;
            }
            if (X == P::TileHog)
                Fan.BaseScore *= CountMCRTileHogs(R.Combinations);
            if (X == P::TwoConcealedKongs && std::ranges::count_if(R.Combinations, [](auto& A) {
                                                 return A.Exposure == ExposureType::ConcealedKong;
                                             }) == 4)
                Fan.BaseScore *= 2;
            Win.Patterns.push_back(Fan);
            Win.BaseScore += Fan.BaseScore;
        }
    }
    std::vector<Relation> Path, Best;
    int Extra = 0;
    BestRelations(Choices, 0, Path, 0, Extra, Best);
    Win.BaseScore += Extra;
    for (auto& R : Best)
        Win.Patterns.push_back(R.Fan);
    std::ranges::sort(Win.Patterns, {}, &FPattern::PatternId);
    return Win;
}

std::vector<int32> MCRWinMatcher::CalculateScoreChanges(const FTranscriptEvent& Win,
                                                        const WinningCombination& Result) const {
    const auto& Source = View.Transcript[Win.CheckedWinSourceIndex(View.Transcript.size())];
    const bool Draw = Source.Type == E::Pick;
    const auto Share = Config.BasePayment + (Draw ? Result.BaseScore : 0);
    std::vector<int32> Changes(4, -Share);
    Changes[Win.Player] = 3 * Share;
    if (!Draw) {
        Changes[Source.Player] -= Result.BaseScore;
        Changes[Win.Player] += Result.BaseScore;
    }
    return Changes;
}

std::vector<int32> MCRWinMatcher::GetChonboScoreChanges(int32 Player) const {
    std::vector<int32> Changes(4);
    const auto& Seats = GameInfo().CommonData.PlayerSeats;
    if (!Config.ChonboChanges.empty())
        for (int i = 0; i < 4; ++i)
            Changes[i] = Config.ChonboChanges[(Seats[i] - Seats[Player] + 4) % 4];
    return Changes;
}
