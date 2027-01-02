// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <optional>
#include <random>
#include <unordered_set>
#include "Core/MahjongRule.h"

struct CommonMahjongOptions {
    std::vector<FTile> AllTiles;
    std::vector<FTile> WallTiles;

    bool bSkipWinners = true;
    int32 NumSkippedPlayersToEndGame = 1;
    bool bChonboResultsInDisqualification = true;
    int32 NumDisqualifiedPlayersToEndGame = 1;

    std::size_t NumPlayers = 4;
    std::vector<int32> StartScore{25000, 25000, 25000, 25000};
    int32 ScoreResolution = 100;
    int32 RegularNumSets = 2;
    int32 MaxNumSets = 3;
    int32 TopMinScore = 30000;
    // Tobi score
    int32 MinScore = 0;
    // Hako-shita limit
    int32 HakoShitaLimit = -20000;

    enum class HakoShitaOption {
        // When only one person receives payment, the payment is reduced by the value missing
        // from payers who are below hakoshita
        // When multiple people receive payment, the reduction is distributed among them
        // proportionally; e.g. chonbo with only 2000 points becomes 500-1000
        DivideRemainder,
        // Even when some people are below hakoshita, the winners always get full value
        // The value in excess is usually then deducted from the final score
        IgnoreRemainder,
    };
    HakoShitaOption HakoShita = HakoShitaOption::IgnoreRemainder;

    int32 MaxScore = std::numeric_limits<int32>::max();

    bool bAbortGameForMinMaxScore = false;

    int32 NumGamesPerSet = 4;
    enum class GameSeatChange {
        Rotation,
        FirstWinnerGoesFirst,
        // If the first winners share a source, its player deals instead.
        FirstWinnerOrDiscarderOnMultiRon,
    };
    GameSeatChange SeatChange = GameSeatChange::Rotation;

    enum class MultiRonOption {
        AllowOne,
        AllowAll,
        NoGame,
    };
    MultiRonOption DoubleRon = MultiRonOption::AllowAll;
    MultiRonOption TripleRon = MultiRonOption::NoGame;

    // This is important in case of a multi-ron with chonbos
    // In a game with atama-negi, if the player nearest has a valid win, even if
    // the player next in order has made a chonbo, it is ignored because there is
    // no need to reach their hand
    // Set high enough to distinguish all enabled abortive draw outcomes.
    int32 MaxNumProcessedValidWinners = 3;

    // Send win payments to all seats with the end-of-deal hand reveals.
    bool bDeferWinScoreDisclosure = false;
    bool bRevealAllHandsAtGameEnd = false;
    bool bRepeatGameFeeOnlyOnFirstRon = false;
    bool bFirstMeldCallWins = false;
    // A queued call can be announced before priority is resolved. Otherwise
    // only announce losing claims after the accepted call has been published.
    bool bDisclosePreemptableCallsImmediately = false;
    bool bDisclosePreemptedCallsAfterResolution = false;
    bool bDiscloseProposedTiles = false;

    constexpr bool ShouldDiscloseAfterResolution() const {
        return bDisclosePreemptedCallsAfterResolution && !bDisclosePreemptableCallsImmediately;
    }

    enum class WinOrdering { OyaFirst, NextSeatFirst, LastSeatFirst };
    WinOrdering WinOrdering = WinOrdering::NextSeatFirst;

    bool bAutoDetermineTenPai = true;
    bool bRevealNoTenAtWallGame = false;
    bool bRiichiForceTenPai = true;
    bool bChonboIfRiichiDeclaresNoTen = true;
    bool bDisqualifiedForceNoTen = true;

    enum class OyaRepeatOption {
        NoTen,
        TenPai,
        WinAny,
        WinFirst,
        SoleWinner,
        NoRepeat,
    };
    std::vector<OyaRepeatOption> OyaRepeat = {OyaRepeatOption::TenPai, OyaRepeatOption::TenPai,
                                              OyaRepeatOption::TenPai, OyaRepeatOption::TenPai};
    enum class DealContinuation {
        AdvanceReset,
        AdvanceIncrement,
        RepeatIncrement,
        RepeatUnchanged,
    };
    // A Chonbo by the dealer takes precedence if several players are penalized.
    DealContinuation AfterNoGame = DealContinuation::RepeatIncrement;
    DealContinuation AfterOtherChonbo = DealContinuation::RepeatUnchanged;
    DealContinuation AfterOyaChonbo = DealContinuation::RepeatUnchanged;
    bool bIsOyaRepeatOptional = false;
    bool bIncrementRepeatOnDecline = false;

    enum class OyaOption {
        Never,
        Optional,
        AlwaysIfTop,
        OptionalIfTop,
    };
    OyaOption OyaEndGameOnLastWin = OyaOption::Never;
    OyaOption OyaEndGameOnLastTenPai = OyaOption::Never;

    // First and last refer to the opening seat order, regardless of dealer rotation.
    enum class TiePolicy { PreferFirstPlayer, PreferLastPlayer, SplitTies };
    TiePolicy Ties = TiePolicy::PreferFirstPlayer;

    constexpr bool RanksAhead(int32 ScoreA, int32 SeatA, int32 ScoreB, int32 SeatB) const {
        if (ScoreA != ScoreB)
            return ScoreA > ScoreB;
        if (Ties == TiePolicy::PreferFirstPlayer)
            return SeatA < SeatB;
        if (Ties == TiePolicy::PreferLastPlayer)
            return SeatA > SeatB;
        return false;
    }

    bool bRequireTargetForDealerStop = false;
    bool bAwardFinalDeposits = false;
    int32 ReturnScore = 25000;
    std::vector<int32> PlacementBonus;

    bool bIncrementRepeatOnNoTen = true;
    bool bIncrementRepeatOnNoWin = true;

    // Supply a seed for repeatable deals in tests and replays.
    std::optional<uint32> Seed;
    bool bOfferOpeningFlowers = false;
    int32 RetainTiles = 14;
};

class CommonMahjong;

class CommonMahjongMatch : public MahjongBackend {
public:
    explicit CommonMahjongMatch(MahjongServerSystem& System, CommonMahjongOptions Options);
    virtual ~CommonMahjongMatch() override;

    const CommonMahjongOptions& GetOptions() const {
        return Options;
    }

    virtual void OnGameEnd(FTranscriptEvent Event);

    // Play just one wind of a larger competition, with assigned starting seats.
    void StartCycle(int32 Wind, std::vector<int32> Seats);

protected:
    virtual void StartMatch() override;
    void BeginMatch(int32 Wind, std::vector<int32> Seats);
    virtual bool ProcessInput(int32 Player, FTranscriptEvent Event) override;

    virtual bool HandleGameEndOk(const FTranscriptEvent& Event);

    enum class MatchEnd {
        Always,
        Never,
        IfNoRepeat,
    };
    virtual MatchEnd ShouldMatchEnd() const;
    virtual bool IsAllLast() const;
    virtual bool IsPlayerTop(int32 Player, const std::vector<int32>& PendingScores) const;

    using Deal = CommonMahjongOptions::DealContinuation;
    struct OyaDecision {
        Deal Action;
        bool Optional = false;

        bool Repeats() const {
            return Action == Deal::RepeatIncrement || Action == Deal::RepeatUnchanged;
        }
    };
    virtual OyaDecision CheckOyaRepeat(const FTranscriptEvent& Event) const;

    virtual void ProcessGameEnd(OyaDecision Decision);
    virtual void RotatePlayerSeats(std::vector<int32>& Seats) const;
    virtual void CreateGame(FGameInfo InitGameInfo) = 0;

    virtual void EndMatch();

    MahjongServerSystem& System;
    CommonMahjongOptions Options;
    std::unique_ptr<CommonMahjong> Game;

    std::vector<FGameTranscript> MatchTranscript;
    std::vector<int32> StartingSeats;

    bool bMatchEnded = false;
    std::mt19937 Gen;

    bool bWaitingForGameEndOk = false;
    OyaDecision PendingDecision{};
    std::unordered_set<int32> GameEndOkPlayers;

    friend class CommonMahjong;
    friend class CharlestonRound;
};
