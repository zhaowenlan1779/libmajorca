#pragma once

#include "Core/Rules/TwoHandMCR.h"
#include "Core/WinMatcher/RiichiShanten.h"

namespace MCRAI::Strategy {
using RiichiHand::Counts;
using Sets = std::vector<FExposure>;
using Offers = std::vector<std::pair<CallType, AllowedEvents>>;
using Event = TranscriptEventType;

int Distance(const Counts& Hand, int Fixed);
double Plans(const Counts& Hand, const Sets& Fixed, const Counts& Left, int Minimum, int Seat,
             int Round, int SevenPairs);
FTranscriptEvent ChooseFromPool(const CommonMahjongPlayer&, const TwoHandMatcher&, int,
                                MahjongFrontend::Command, const Offers&, const Counts&,
                                const Counts&, const MCRMahjongOptions&);

// Score hypothetical ordinary wins on a separate view. In particular, never
// inherit a kong draw, a robbed kong or the current player's last-tile bonus.
struct WaitProjection : MahjongGameView {
    const MahjongGameView& Source;
    struct ProjectedMatcher : MCRWinMatcher {
        using MCRWinMatcher::MCRWinMatcher;
        Counts Revealed{};
        int VisibleCopies(const FTile& Tile) const override {
            const int I = RiichiHand::Index(Tile);
            return MCRWinMatcher::VisibleCopies(Tile) + (I >= 0 ? Revealed[I] : 0);
        }
    } Matcher;
    Counts Completed{};
    static void Reveal(Counts& Seen, const FHand& Hand) {
        auto Add = [&](FTile T) {
            if (const int I = RiichiHand::Index(T); I >= 0)
                ++Seen[I];
        };
        for (auto T : Hand.PureHand)
            Add(T);
        for (const auto& A : Hand.Exposures)
            for (auto T : A.Tiles)
                Add(T);
    }
    static Counts CompletedTiles(const TwoHandMatcher& Two) {
        Counts Tiles{};
        for (const auto& Result : Two.Results())
            if (Result.Number)
                Reveal(Tiles, Result.Hand);
        return Tiles;
    }
    WaitProjection(const CommonMahjongPlayer& View, const MCRMahjongOptions& Rules)
        : Source(View), Matcher(*this, Rules) {
        Transcript.resize(1);
        if (const auto* Two = dynamic_cast<const TwoHandMatcher*>(&View.GetWinMatcher()))
            Completed = CompletedTiles(*Two);
    }
    const std::vector<FTile>& AllTiles() const override {
        return Source.AllTiles();
    }
    const std::vector<FTile>& WallTiles() const override {
        return Source.WallTiles();
    }

    // The current discard will move into the claimed set. Count it once.
    void Prepare(int P, const Sets& Fixed, int Discard, bool Claim, const FHand* First = nullptr) {
        Matcher.Revealed = Completed;
        if (First)
            Reveal(Matcher.Revealed, *First);
        GameInfo = Source.GameInfo;
        GameInfo.PlayerStates[P].Hand.Exposures = Fixed;
        if (Claim && !Source.Transcript.empty() &&
            Source.Transcript.back().Type == Event::Discard) {
            auto& River = GameInfo.PlayerStates[Source.Transcript.back().Player].Discards;
            if (!River.TileOrientations.empty())
                River.TileOrientations.back() = TileOrientation::Taken;
        }
        auto& River = GameInfo.PlayerStates[P].Discards;
        if (Discard >= 0) {
            River.Tiles.push_back(RiichiHand::TileAt(Discard));
            River.TileOrientations.push_back(TileOrientation::Normal);
        }
    }

    int Score(int P, const Counts& Complete, int Wait, bool Draw) {
        FHand Hand;
        Hand.Exposures = GameInfo.PlayerStates[P].Hand.Exposures;
        for (int I = 0; I < 34; ++I)
            Hand.PureHand.insert(Hand.PureHand.end(), Complete[I], RiichiHand::TileAt(I));
        const auto Seats = GameInfo.PlayerStates.size();
        auto& River = GameInfo.PlayerStates[(P + Seats - 1) % Seats].Discards;
        if (!Draw) {
            River.Tiles.push_back(RiichiHand::TileAt(Wait));
            River.TileOrientations.push_back(TileOrientation::Normal);
        }
        Transcript.front().Type = Draw ? Event::Pick : Event::Discard;
        // A complete hand saved for later may lose its winning-tile bonuses.
        const auto Win = Matcher.ScoreWin(
            P, Hand, Wait < 0 ? std::nullopt : std::optional{RiichiHand::TileAt(Wait)});
        if (!Draw) {
            River.Tiles.pop_back();
            River.TileOrientations.pop_back();
        }
        return Win && Matcher.MeetsMinimum(*Win) ? Win->BaseScore : 0;
    }
};

} // namespace MCRAI::Strategy
