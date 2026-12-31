#pragma once

#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongPlayer.h"
#include "Core/WinMatcher/WinMatcher.h"

struct SichuanMahjongOptions {
    int32 Deals = 8;
    std::optional<uint32> Seed;
    CommonMahjongOptions::GameSeatChange SeatChange =
        CommonMahjongOptions::GameSeatChange::FirstWinnerOrDiscarderOnMultiRon;
    bool bTeams = false;
    bool bExchangeThree = true;
    bool bDeclareSuit = true;
    bool bRequireExcludedSuitFirst = false;
    bool bDeferWinScoreDisclosure = false;
    bool bRevealAllHandsAtGameEnd = false;
    bool bDisclosePreemptableCallsImmediately = false;
    bool bDisclosePreemptedCallsAfterResolution = false;
    bool bDiscloseProposedTiles = false;

    enum class BigHan { Disabled, HandPatterns, IncludeSituational };
    enum class RecentRound { Disabled, AllWins, EqualOrLowerHan };
    enum class Tsumo { ExtraPoint, ExtraHan };
    int32 MaxHan = 3;
    BigHan BigHans = BigHan::Disabled;
    RecentRound HuriTen = RecentRound::EqualOrLowerHan;
    Tsumo SelfDraw = Tsumo::ExtraPoint;
    WinMatcherOptions WaitOptions;
    // Zero disables a pattern.
    int32 OutsideHand = 2;
    int32 AllPungs258 = 3;
    int32 HeavenlyWin = 3;
    int32 EarthlyWin = 2;
    bool bEarthlyOnFirstDiscard = false;
    int32 ConcealedHand = 0;
    int32 AllSimples = 0;

    enum class DealIn { Transfer, Refund, Keep };
    enum class MultipleRon { Split, Nearest, FullEach };
    int32 OpenKong = 2;
    int32 ConcealedKong = 2;
    int32 AddedKong = 1;
    int32 DelayedAddedKong = 0;
    DealIn KongDealIn = DealIn::Transfer;
    MultipleRon TransferRecipients = MultipleRon::Split;
    bool bWholeKongChain = true;
    bool bRefundNoTenKongs = true;
    bool bReverseTransfersOnRefund = true;

    enum class FlowerPig { MinimumHan, Double };
    FlowerPig Penalty = FlowerPig::MinimumHan;
    std::optional<int32> MinimumHan; // Default to MaxHan.
    bool bPayNoTen = true;
    bool bPayWinners = false;
    bool bExemptUnavoidable = false;

    static SichuanMahjongOptions CompetitiveDoubles();
    // Opposite seats stay paired through every dealer rotation.
    int32 Partner(const FGameCommonData&, int32 Player) const;
    DealIn AfterKong() const { return bTeams ? DealIn::Refund : KongDealIn; }
    CommonMahjongOptions Common() const;
};

class SichuanMahjong final : public CommonMahjong {
public:
    SichuanMahjong(const SichuanMahjongOptions&, CommonMahjongMatch&, FGameInfo);
    Penalty ValidateDiscards(int32, const std::vector<FTile>&, const std::vector<TileOrientation>&,
                             bool) const override;

private:
    bool CheckGameEnd() override;
    SichuanMahjongOptions Config;
};

class SichuanMahjongPlayer final : public CommonMahjongPlayer {
public:
    SichuanMahjongPlayer(const SichuanMahjongOptions&, MahjongClientSystem&);
    Penalty ValidateDiscards(int32, const std::vector<FTile>&, const std::vector<TileOrientation>&,
                             bool) const override;

private:
    bool bRequireExcludedSuitFirst;
};

class SichuanMahjongMatch : public CommonMahjongMatch {
public:
    SichuanMahjongMatch(SichuanMahjongOptions, MahjongServerSystem&);

protected:
    void CreateGame(FGameInfo) override;
    OyaDecision CheckOyaRepeat(const FTranscriptEvent&) const override;
    MatchEnd ShouldMatchEnd() const override;

private:
    SichuanMahjongOptions Config;
};
