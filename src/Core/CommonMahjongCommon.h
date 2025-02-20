// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <vector>
#include "Core/Common.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/MahjongRule.h"


class WinMatcher;
class MahjongCall;

class CommonMahjongCommon : public MahjongGameView {
public:
    explicit CommonMahjongCommon(CommonMahjongOptions Options);
    virtual ~CommonMahjongCommon() override;

    virtual bool CanDiscardNumTiles(int32 Num) const {
        return Num == 1;
    }
    virtual bool ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles) {
        return true;
    }

protected:
    virtual const std::vector<FTile>& AllTiles() const override;

    CommonMahjongOptions Options;

    std::unique_ptr<WinMatcher> WinMatch;

    // Should be populated by a derived class
    std::vector<std::tuple<CallType, CallOrdering, std::unique_ptr<MahjongCall>>> Calls;
};
