// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <variant>
#include <vector>
#include "Core/Common.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/MahjongRule.h"

struct MahjongGameView {
    FGameInfo GameInfo;
    std::vector<FTranscriptEvent> Transcript;
    int32 NextPickPlayer = -1;
    int32 NextDiscardPlayer = -1;
    int32 NextPickNumTiles = -1;
    bool bNextPickFromBack = false;

    virtual ~MahjongGameView();

    virtual int32 GetStartingPlayer() const;
    virtual int32 GetNextPlayer(int32 Player) const;

    virtual const std::vector<FTile>& AllTiles() const = 0;

    int32 GetNumRemainingTiles() const {
        return GameInfo.GetNumRemainingTiles();
    }

    std::vector<FTile> GetLastPickedTiles(CallType SkipCallType = CallType::None) const {
        if (Transcript.empty()) {
            return {};
        }
        int32 Index = Transcript.size() - 1;
        while (Index > 0) {
            if (Transcript[Index].Type == TranscriptEventType::Pick ||
                (Transcript[Index].Type == TranscriptEventType::Call &&
                 Transcript[Index].Data[0] != static_cast<int32>(SkipCallType))) {

                break;
            }
            --Index;
        }
        return Transcript[Index].Tiles;
    }

    void RemoveTileFromUnknownPureHand(int32 SelfIdx, int32 Player, const FTile& Tile);
    void RecordEventAndScore(FTranscriptEvent Event);
};

class WinMatcher;
class MahjongCall;

enum class PenaltyType {
    Disallowed,
    Allowed,
    ImmediateDisqualification,
    ImmediateChonbo,
    DelayedChonbo,
};

using Penalty = std::variant<PenaltyType, std::pair<PenaltyType, ChonboReason>>;

class CommonMahjongCommon : public MahjongGameView {
public:
    explicit CommonMahjongCommon(CommonMahjongOptions Options);
    virtual ~CommonMahjongCommon() override;

    virtual bool CanDiscardNumTiles(int32 Num) const {
        return Num == 1;
    }
    virtual Penalty ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles,
                                     const std::vector<TileOrientation>& Orientations,
                                     bool bIsLastPickedTile) {
        if (std::all_of(Orientations.begin(), Orientations.end(), [](TileOrientation Orien) {
                return Orien == TileOrientation::Normal || Orien == TileOrientation::UpsideDown;
            })) {
            return PenaltyType::Allowed;
        } else {
            return PenaltyType::Disallowed;
        }
    }

protected:
    virtual const std::vector<FTile>& AllTiles() const override;

    CommonMahjongOptions Options;

    std::unique_ptr<WinMatcher> WinMatch;

    // Should be populated by a derived class
    std::vector<std::tuple<CallType, CallOrdering, std::unique_ptr<MahjongCall>>> Calls;
};
