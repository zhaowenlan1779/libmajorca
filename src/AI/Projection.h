#pragma once

#include "AI/Analysis.h"

namespace RiichiAI {
// Isolate hypothetical discards from the live client. Use the real Riichi
// matcher so scoring, yaku requirements and ato-zuke follow the table rules.
class Projection final : public MahjongGameView {
public:
    Projection(const MahjongGameView& Source, const RiichiMahjongOptions& Rules)
        : UseSuji(Rules.WinOptions.bHuriTenByDiscard && !Rules.WinOptions.bPartialHuriTen),
          Base(Source), Matcher(*this, Rules.PatternOptions, Rules.WinOptions) {
        GameInfo = Source.GameInfo;
        GameInfo.UraDoraIndicators.clear();
        Transcript = Source.Transcript;
    }
    const std::vector<FTile>& AllTiles() const override {
        return Base.AllTiles();
    }
    const std::vector<FTile>& WallTiles() const override {
        return Base.WallTiles();
    }
    const WinMatcher& Scorer() const {
        return Matcher;
    }

    const bool UseSuji;

private:
    const MahjongGameView& Base;
    RiichiWinMatcher Matcher;
};
} // namespace RiichiAI
