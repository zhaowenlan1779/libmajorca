#pragma once

#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongPlayer.h"

struct ZungJungMahjongOptions {
    int32 Cycles = 4;
    std::optional<uint32> Seed;
    bool bAllowChickenHand = true;
    int32 PaymentThreshold = 25;
    bool bSameTurnImmunity = true;
    bool bDeferWinScoreDisclosure = false;
    bool bRevealAllHandsAtGameEnd = false;
    bool bDisclosePreemptableCallsImmediately = false;
    bool bDisclosePreemptedCallsAfterResolution = false;
    bool bDiscloseProposedTiles = false;

    CommonMahjongOptions Common() const;
};

class ZungJungMahjong final : public CommonMahjong {
public:
    ZungJungMahjong(const ZungJungMahjongOptions&, CommonMahjongMatch&, FGameInfo);
    Penalty ValidateDiscards(int32, const std::vector<FTile>&, const std::vector<TileOrientation>&,
                             bool) const override;

private:
    void OnWallGame() override;
};

class ZungJungMahjongPlayer final : public CommonMahjongPlayer {
public:
    ZungJungMahjongPlayer(const ZungJungMahjongOptions&, MahjongClientSystem&);
    Penalty ValidateDiscards(int32, const std::vector<FTile>&, const std::vector<TileOrientation>&,
                             bool) const override;
};

class ZungJungMahjongMatch : public CommonMahjongMatch {
public:
    ZungJungMahjongMatch(ZungJungMahjongOptions, MahjongServerSystem&);

private:
    void CreateGame(FGameInfo) override;
    ZungJungMahjongOptions Config;
};
