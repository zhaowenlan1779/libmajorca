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
                   int Score, int& Best, std::vector<Relation>& Out,
                   const std::map<int32, int>* Requested) {
    if (Score > Best) {
        Best = Score;
        Out = Path;
    }
    for (const auto& R : Choices) {
        if (!(R.Mask & ~Used) || std::popcount(Used & R.Mask) > 1)
            continue;
        if (Requested && std::ranges::count_if(Path, [&](const auto& Other) {
                return Other.Fan.PatternId == R.Fan.PatternId;
            }) >= Requested->at(R.Fan.PatternId))
            continue;
        if (std::ranges::any_of(Path, [&](auto& Other) {
                return Other.Fan.PatternId == R.Fan.PatternId && (R.Mask & Other.Mask);
            }))
            continue;
        Path.push_back(R);
        BestRelations(Choices, Used | R.Mask, Path, Score + R.Fan.BaseScore, Best, Out, Requested);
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

int MCRWinMatcher::VisibleSets(const FHand& Hand, const FTile& Tile) {
    int Count = 0;
    for (const auto& A : Hand.Exposures)
        if (A.Type != ExposureType::ConcealedKong && A.Type != ExposureType::Flowers)
            for (const auto& T : A.Tiles)
                Count += IsSameSuitRank(Tile, T);
    return Count;
}

int MCRWinMatcher::VisibleCopies(const FGameInfo& Info, const FTile& Tile) {
    int Count = 0;
    for (const auto& Player : Info.PlayerStates) {
        const auto& River = Player.Discards;
        for (std::size_t i = 0; i < River.Tiles.size(); ++i)
            if (River.TileOrientations[i] != TileOrientation::Taken &&
                IsSameSuitRank(Tile, River.Tiles[i]))
                ++Count;
        Count += VisibleSets(Player.Hand, Tile);
    }
    return Count;
}

int MCRWinMatcher::VisibleCopies(const FTile& Tile) const {
    return VisibleCopies(GameInfo(), Tile);
}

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
    if (!Config.IsTwoHand() && Config.bDeclarePatterns && Snapshot && Snapshot->second < View.Transcript.size()) {
        const auto& Evt = View.Transcript[Snapshot->second];
        if (Evt.Type == E::Win && Last) {
            // The accepted names are part of the win, including in replays.
            const auto* Previous = WinSnapshot;
            WinSnapshot = Snapshot;
            SCOPE_EXIT({ WinSnapshot = Previous; });
            return MatchDeclaration(Player, Hand, *Last, Evt.Data);
        }
    }
    // First maximize ordinary points across ALL interpretations. A zero-point
    // decomposition may not replace an actual low score with Chicken Hand.
    auto Win = CombinationWinMatcher::ScoreWin(Player, Hand, Last, false, Snapshot);
    if (!Win)
        return {};
    if (Win->BaseScore == 0) {
        Win->Patterns.push_back({ToPatternID(P::ChickenHand), Config.Patterns.ChickenPoints, true});
        Win->BaseScore = Config.Patterns.ChickenPoints;
    }
    if (!Config.IsTwoHand() && Win->BaseScore < Config.MinimumPoints)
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
    return MatchForm(Player, R, nullptr);
}

std::optional<WinningCombination> MCRWinMatcher::MatchForm(
    int32 Player, const CombinationSearchResult& R, const std::map<int32, int>* Requested) const {
    WinningCombination Win;
    auto Unmatched = Requested ? *Requested : std::map<int32, int>{};
    std::vector<Relation> Choices;
    std::set<int32> Excluded;
    bool WindGroup = false, NineGates = false;
    const bool Knitted = std::ranges::any_of(R.Combinations, [](const auto& A) {
        return A.Type == C::KnittedStraight;
    });
    int TerminalAllowance = 0;
    for (auto& [Id, Matcher, Children] : Patterns) {
        const auto X = static_cast<P>(Id - ToPatternID(P::BigFourWinds));
        if (Config.IsTwoHand() && R.LastTileIndexInCombination < 0 &&
            (WaitFan(X) || X == P::NineGates || X == P::LastTile || X == P::LastTileDraw ||
             X == P::LastTileClaim || X == P::OutWithReplacementTile || X == P::RobbingTheKong))
            continue;
        // An omitted pattern cannot suppress a lower declaration.
        if ((Requested && !Requested->contains(Id)) || Excluded.contains(Id))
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
            if (Requested && !Unmatched.at(Id))
                break;
            int Copies = X == P::TileHog ? CountMCRTileHogs(R.Combinations) : 1;
            if (X == P::TwoConcealedKongs && std::ranges::count_if(R.Combinations, [](auto& A) {
                                                 return A.Exposure == ExposureType::ConcealedKong;
                                             }) == 4)
                Copies = 2;
            if (Requested) {
                auto& Remaining = Unmatched.at(Id);
                Copies = std::min(Remaining, Copies);
                Remaining -= Copies;
            }
            Fan.BaseScore *= Copies;
            Win.Patterns.push_back(Fan);
            Win.BaseScore += Fan.BaseScore;
        }
    }
    std::vector<Relation> Path, Best;
    int Extra = 0;
    BestRelations(Choices, 0, Path, 0, Extra, Best, Requested);
    Win.BaseScore += Extra;
    for (auto& Relation : Best) {
        Win.Patterns.push_back(Relation.Fan);
        if (Requested)
            --Unmatched.at(Relation.Fan.PatternId);
    }
    if (std::ranges::any_of(Unmatched, [](const auto& Entry) { return Entry.second != 0; }))
        return {};
    std::ranges::sort(Win.Patterns, {}, &FPattern::PatternId);
    return Win;
}

std::vector<FPattern> MCRWinMatcher::PatternMenu() const {
    std::vector<FPattern> Menu{{ToPatternID(P::ChickenHand), Config.Patterns.ChickenPoints}, {ToPatternID(P::FlowerTiles), 1}};
    for (const auto& [Id, Matcher, _] : Patterns)
        if (const auto Points = Matcher->GetBaseScore(0); Points > 0)
            Menu.push_back({Id, Points});
    std::ranges::sort(Menu, [](const auto& A, const auto& B) {
        return A.BaseScore == B.BaseScore ? A.PatternId < B.PatternId : A.BaseScore < B.BaseScore;
    });
    return Menu;
}

// Public limits depend only on the rules, never on what the hand can score.
int MCRWinMatcher::MaxDeclarations(int32 PatternId) const {
    switch (PatternId) {
    case ToPatternID(P::PungOfTerminalsOrHonors):
        return 4;
    case ToPatternID(P::TileHog):
    case ToPatternID(P::DragonPung):
        return 3;
    case ToPatternID(P::PureDoubleChow):
    case ToPatternID(P::MixedDoubleChow):
    case ToPatternID(P::ShortStraight):
    case ToPatternID(P::TwoTerminalChows):
    case ToPatternID(P::DoublePung):
        return 2;
    case ToPatternID(P::TwoConcealedKongs):
        return Config.Patterns.bAddConcealedKongBonuses ? 2 : 1;
    default:
        return 1;
    }
}

bool MCRWinMatcher::MeetsMinimum(const WinningCombination& Win) const {
    int Points = Win.BaseScore;
    for (const auto& Fan : Win.Patterns)
        if (Fan.PatternId == ToPatternID(P::FlowerTiles))
            Points -= Fan.BaseScore;
    return Points >= Config.MinimumPoints;
}

std::optional<WinningCombination> MCRWinMatcher::MatchDeclaration(
    int32 Player, const FHand& Hand, std::optional<FTile> Last, std::span<const int32> Names) const {
    std::map<int32, int> Requested;
    for (int Id : Names) {
        if (Id < ToPatternID(P::BigFourWinds) || Id >= ToPatternID(P::Count) ||
            ++Requested[Id] > MaxDeclarations(Id))
            return {};
    }
    int Flowers = 0;
    if (auto It = Requested.find(ToPatternID(P::FlowerTiles)); It != Requested.end()) {
        for (const auto& A : Hand.Exposures)
            if (A.Type == ExposureType::Flowers)
                Flowers += static_cast<int>(A.Tiles.size());
        if (!Flowers)
            return {};
        Requested.erase(It);
    }

    std::optional<WinningCombination> Win;
    if (Requested.contains(ToPatternID(P::ChickenHand))) {
        // Omitting points cannot manufacture a Chicken Hand.
        if (Requested.size() != 1)
            return {};
        Win = FindBestCombination(Player, Hand, Last, false);
        if (!Win || Win->BaseScore)
            return {};
        Win->Patterns.push_back({ToPatternID(P::ChickenHand), Config.Patterns.ChickenPoints, true});
        Win->BaseScore = Config.Patterns.ChickenPoints;
    } else {
        Win = FindBestCombination(Player, Hand, Last, true, [&](const auto& R) {
            return MatchForm(Player, R, &Requested);
        });
    }
    if (Win && Flowers) {
        Win->Patterns.push_back({ToPatternID(P::FlowerTiles), Flowers, true});
        Win->BaseScore += Flowers;
    }
    return Win;
}

std::optional<WinningCombination> MCRWinMatcher::ScoreDeclaration(std::span<const int32> Names) const {
    const auto& Call = View.Transcript.back();
    const auto Source = Call.CheckedWinSourceIndex(View.Transcript.size() - 1);
    const auto& Event = View.Transcript[Source];
    const auto Last = Event.Tiles.back();
    auto Hand = View.GameInfo.PlayerStates[Call.Player].Hand;
    if (Event.Type != E::Pick)
        Hand.PureHand.push_back(Last);
    SortHand(Hand);
    const auto Snapshot = std::pair{View.GameInfo, static_cast<std::size_t>(Source + 1)};
    const auto* Previous = WinSnapshot;
    WinSnapshot = &Snapshot;
    SCOPE_EXIT({ WinSnapshot = Previous; });
    return MatchDeclaration(Call.Player, Hand, Last, Names);
}

std::vector<int32> MCRWinMatcher::RejectedDeclarations(std::span<const int32> Names) const {
    // Only diagnose a failed submission. Preserve earlier compatible claims and
    // check later ones against them without settling a win or applying a penalty.
    std::vector<int32> Accepted, Rejected;
    for (std::size_t i = 0; i < Names.size(); ++i) {
        Accepted.push_back(Names[i]);
        if (!ScoreDeclaration(Accepted)) {
            Rejected.push_back(static_cast<int32>(i));
            Accepted.pop_back();
        }
    }
    return Rejected;
}

std::vector<int32> MCRWinMatcher::BestDeclaration() const {
    const auto& Call = View.Transcript.back();
    const auto Source = Call.CheckedWinSourceIndex(View.Transcript.size() - 1);
    const auto Snapshot = std::pair{View.GameInfo, static_cast<std::size_t>(Source + 1)};
    const auto Win = ScoreWin(Call.Player, &Snapshot);
    if (!Win)
        return {};
    return DeclarationNames(*Win);
}

std::vector<int32> MCRWinMatcher::DeclarationNames(const WinningCombination& Win) const {
    // Scoring may combine repeated patterns into a single row. The menu gives
    // the unit price for this edition. Flowers always take just one name.
    const auto Menu = PatternMenu();
    std::vector<int32> Names;
    for (const auto& Fan : Win.Patterns) {
        const auto Entry = std::ranges::find(Menu, Fan.PatternId, &FPattern::PatternId);
        assert(Entry != Menu.end());
        const int Copies = Fan.PatternId == ToPatternID(P::FlowerTiles)
                               ? 1 : Fan.BaseScore / Entry->BaseScore;
        Names.insert(Names.end(), Copies, Fan.PatternId);
    }
    return Names;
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
    std::vector<int32> Changes(Config.Seats);
    const auto& Seats = GameInfo().CommonData.PlayerSeats;
    if (!Config.ChonboChanges.empty())
        for (int i = 0; i < Config.Seats; ++i)
            Changes[i] = Config.ChonboChanges[(Seats[i] - Seats[Player] + Config.Seats) % Config.Seats];
    return Changes;
}
