#include <set>
#include <stdexcept>
#include "Core/Rules/RiichiMahjong.h"
#include "Core/Rules/RiichiNoGame.h"

namespace {
using Timing = NoGameOptions::FourKongsTiming;
using SamePlayer = NoGameOptions::SamePlayerRule;

bool FourMatchingWinds(const MahjongGameView& View, const FTile& Tile) {
    const auto& Players = View.GameInfo.PlayerStates;
    return Players.size() == 4 && Tile.Suit == TileSuit::Symbols && Tile.Rank >= 1 &&
           Tile.Rank <= 4 && std::all_of(Players.begin(), Players.end(), [&](const auto& Player) {
               const auto& River = Player.Discards.Tiles;
               return River.size() == 1 && IsSameSuitRank(River.front(), Tile);
           });
}

struct KongCount {
    int32 Total = 0;
    int32 Players = 0;
};

KongCount CountKongs(const FGameInfo& Game) {
    KongCount Count;
    for (const auto& Player : Game.PlayerStates) {
        const auto Kongs = Player.Hand.CountKongs();
        Count.Total += Kongs;
        Count.Players += Kongs > 0;
    }
    return Count;
}
} // namespace

NoGameOptions::FourKongsTiming NoGameOptions::KongDrawTiming(const FGameInfo& Game,
                                                             int32 NextPlayer) const {
    if (FourKongs == Timing::Disabled)
        return Timing::Disabled;
    auto [Total, Players] = CountKongs(Game);
    if (NextPlayer >= 0) {
        ++Total;
        Players += Game.PlayerStates[NextPlayer].Hand.CountKongs() == 0;
    }
    if (Total > 4)
        return Timing::Immediately;
    if (Total == 4 && (Players > 1 || FourKongsBySamePlayer == SamePlayer::NoException))
        return FourKongs;
    return Timing::Disabled;
}

RiichiNoGameRules::RiichiNoGameRules(const RiichiMahjongOptions& InOptions)
    : Options(InOptions.NoGame), bAbortOnDoubleRon(InOptions.CommonOptions.DoubleRon ==
                                                   CommonMahjongOptions::MultiRonOption::NoGame),
      bAbortOnTripleRon(InOptions.CommonOptions.TripleRon ==
                        CommonMahjongOptions::MultiRonOption::NoGame) {
    const auto& Common = InOptions.CommonOptions;
    const auto Limit = Common.MaxNumProcessedValidWinners;
    if (Limit < 1) {
        throw std::invalid_argument("MaxNumProcessedValidWinners must be positive");
    }
    if (Common.NumPlayers >= 3 && bAbortOnDoubleRon && Limit < 2) {
        throw std::invalid_argument("Double Ron requires MaxNumProcessedValidWinners >= 2");
    }
    // If both counts abort, the second valid Ron already determines the outcome.
    if (Common.NumPlayers >= 4 && bAbortOnDoubleRon != bAbortOnTripleRon && Limit < 3) {
        throw std::invalid_argument(
            "Distinguishing double and triple Ron draws requires MaxNumProcessedValidWinners >= 3");
    }
}

bool RiichiNoGameRules::CanDeclare(const MahjongGameView& View, int32 Player,
                                   const FHand& Hand) const {
    if (!Options.bAllowNineNine || Player < 0 || Player != View.NextDiscardPlayer ||
        static_cast<std::size_t>(Player) >= View.GameInfo.PlayerStates.size() ||
        !View.GameInfo.PlayerStates[Player].Discards.Tiles.empty() ||
        std::none_of(
            View.Transcript.begin(), View.Transcript.end(),
            [Player](const auto& Event) {
                return Event.Type == TranscriptEventType::Pick && Event.Player == Player;
            }) ||
        Options.Interruptions.HasInterruption(View.Transcript)) {
        return false;
    }

    std::set<FTile, TileComparatorSuitRank> Cardinals;
    for (const auto& Tile : Hand.PureHand) {
        if ((IsNumberedSuit(Tile.Suit) && (Tile.Rank == 1 || Tile.Rank == 9)) ||
            (Tile.Suit == TileSuit::Symbols && Tile.Rank >= 1 && Tile.Rank <= 7)) {
            Cardinals.insert(Tile);
        }
    }
    return Cardinals.size() >= 9;
}

bool RiichiNoGameRules::CanOfferCall(const MahjongGameView& View, CallType Type,
                                     bool bPending) const {
    if (bPending) {
        // Only Ron can interrupt a draw triggered by a discard.
        return Type == CallType::Ron && View.Transcript.back().Type == TranscriptEventType::Discard;
    }
    if (!IsKongCall(Type)) {
        return true;
    }
    const auto [Total, Players] = CountKongs(View.GameInfo);
    // Disabling the draw does not add replacement tiles to the dead wall.
    return Total < 4 || (Total == 4 && Players == 1 && Options.FourKongs != Timing::Disabled &&
                         Options.FourKongsBySamePlayer == SamePlayer::AbortOnFifth);
}

std::optional<GameEndReason> RiichiNoGameRules::CheckEvent(const MahjongGameView& View,
                                                           const FTranscriptEvent& Event) const {
    const bool bDiscard = Event.Type == TranscriptEventType::Discard;
    if (bDiscard) {
        if (Options.bAbortOnFourWinds && !Event.Tiles.empty() &&
            FourMatchingWinds(View, Event.Tiles.back()) &&
            !Options.Interruptions.HasInterruption(View.Transcript)) {
            return GameEndReason::FourWinds;
        }
        if (Options.FourKongs != Timing::AfterDiscard) {
            return {};
        }
    } else if (Event.Type == TranscriptEventType::Call) {
        const auto Type = static_cast<CallType>(Event.Data.front());
        if (Type == CallType::DeclareNoGame && Options.bAllowNineNine) {
            return GameEndReason::NineNine;
        }
        if (Type == CallType::Riichi && Options.bAbortOnFourRiichi) {
            const auto& Players = View.GameInfo.PlayerStates;
            if (std::count_if(Players.begin(), Players.end(),
                              [](const auto& Player) { return Player.bRiichi; }) == 4) {
                return GameEndReason::FourRiichi;
            }
        }
        if (!IsKongCall(Type) || Options.FourKongs == Timing::Disabled) {
            return {};
        }
    } else {
        return {};
    }

    const auto TimingForHand = Options.KongDrawTiming(View.GameInfo);
    if (TimingForHand == (bDiscard ? Timing::AfterDiscard : Timing::Immediately))
        return GameEndReason::FourKongs;
    return {};
}

std::vector<NoGameRules::Reveal> RiichiNoGameRules::GetReveals(
    const MahjongGameView& View, GameEndReason Reason, const WinMatcher& Matcher) const {
    if (Reason == GameEndReason::NineNine)
        return {{View.Transcript.back().Player}};
    if (Reason != GameEndReason::FourRiichi)
        return {};

    std::vector<Reveal> Out;
    const auto& Players = View.GameInfo.PlayerStates;
    for (int32 P = 0; P < static_cast<int32>(Players.size()); ++P) {
        // Use the same structural tenpai test as the Riichi discard. Exhausted
        // waits and other wall-game restrictions do not invalidate a Riichi.
        auto Hand = Players[P].Hand;
        SortHand(Hand);
        const bool NoTen = Players[P].bRiichi &&
                           (Players[P].DelayedChonbo == ChonboReason::NoTenRiichi ||
                            Matcher.GetWaitingTilesInForm(Hand).empty());
        Out.push_back({P, NoTen ? ChonboReason::NoTenRiichi : ChonboReason::None});
    }
    return Out;
}

std::optional<GameEndReason> RiichiNoGameRules::CheckRon(int32 ValidRons) const {
    if ((ValidRons == 2 && bAbortOnDoubleRon) || (ValidRons >= 3 && bAbortOnTripleRon)) {
        return GameEndReason::MultiRon;
    }
    return {};
}
