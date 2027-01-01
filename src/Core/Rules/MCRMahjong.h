#pragma once

#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongPlayer.h"
#include "Core/WinMatcher/Patterns/MCRPatterns.h"

struct MCRMahjongOptions {
    int32 Cycles = 4;
    std::optional<uint32> Seed;
    MCRPatternOptions Patterns = MCRPatternOptions::World();
    int32 MinimumPoints = 8;
    int32 BasePayment = 8;
    // Offender, then the next three seats in play order. Empty prevents under-minimum declarations.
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

class MCRMahjong final : public CommonMahjong {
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

private:
    void RotatePlayerSeats(std::vector<int32>&) const override;
    void CreateGame(FGameInfo) override;
    MCRMahjongOptions Config;
};
