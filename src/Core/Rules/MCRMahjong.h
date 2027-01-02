#pragma once

#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongPlayer.h"
#include "Core/WinMatcher/Patterns/MCRPatterns.h"

struct MCRMahjongOptions {
    // Four seats use ordinary MCR. Two or three use the two-hand variant.
    int32 Seats = 4;
    static MCRMahjongOptions TwoHand(int32 Seats = 3);
    bool IsTwoHand() const { return Seats != 4; }
    int32 Cycles = 4;
    std::optional<uint32> Seed;
    MCRPatternOptions Patterns = MCRPatternOptions::World();
    int32 MinimumPoints = 8;
    int32 BasePayment = 8;
    // Offender, then remaining seats in play order. Empty prevents under-minimum declarations.
    // In two-hand play only the offender may lose points.
    std::vector<int32> ChonboChanges{-30, 10, 10, 10};
    bool bDeclarePatterns = false;
    bool bDeferWinScoreDisclosure = false;
    bool bRevealAllHandsAtGameEnd = false;
    bool bDisclosePreemptableCallsImmediately = true;
    bool bDisclosePreemptedCallsAfterResolution = false;
    bool bDiscloseProposedTiles = false;

    static MCRMahjongOptions China1998();
    static MCRMahjongOptions MIL2025();
    static MCRMahjongOptions World();
    CommonMahjongOptions Common() const;
};

class MCRMahjong : public CommonMahjong {
public:
    MCRMahjong(const MCRMahjongOptions&, CommonMahjongMatch&, FGameInfo);
    Penalty ValidateDiscards(int32, const std::vector<FTile>&, const std::vector<TileOrientation>&,
                             bool) const override;

private:
    void OnWallGame() override;
    void ProcessPendingWins() override;
    bool ProcessInput(int32, FTranscriptEvent) override;
};

class MCRMahjongPlayer final : public CommonMahjongPlayer {
public:
    MCRMahjongPlayer(const MCRMahjongOptions&, MahjongClientSystem&);
    void ProcessEvent(FTranscriptEvent) override;
    Penalty ValidateDiscards(int32, const std::vector<FTile>&, const std::vector<TileOrientation>&,
                             bool) const override;
};

class MCRMahjongMatch : public CommonMahjongMatch {
public:
    MCRMahjongMatch(MCRMahjongOptions, MahjongServerSystem&);
    void OnGameEnd(FTranscriptEvent Event) override;
    static std::vector<int32> CycleSeats(std::vector<int32> OpeningSeats, int32 Wind);

private:
    void RotatePlayerSeats(std::vector<int32>&) const override;
    void CreateGame(FGameInfo) override;
    MCRMahjongOptions Config;
};
