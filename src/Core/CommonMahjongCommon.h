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
    // Transcript that contains only Pick, Discard, Call events
    std::vector<FTranscriptEvent> Transcript;
    // Transcript that contains everything
    std::vector<FTranscriptEvent> FullTranscript;
    std::vector<std::pair<FGameInfo, std::size_t>> WinSnapshot;
    int32 NextPickPlayer = -1;
    int32 NextDiscardPlayer = -1;
    int32 NextPickNumTiles = -1;
    bool bNextPickFromBack = false;

    virtual ~MahjongGameView();

    virtual int32 GetStartingPlayer() const;
    virtual int32 GetNextPlayer(int32 Player) const;

    virtual const std::vector<FTile>& AllTiles() const = 0;
    virtual const std::vector<FTile>& WallTiles() const = 0;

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
        if (Transcript[Index].Type != TranscriptEventType::Pick) {
            return {};
        }
        return Transcript[Index].Tiles;
    }

    void RemoveTileFromUnknownPureHand(int32 SelfIdx, int32 Player, const FTile& Tile);
    bool ShouldEventBeInTranscript(const FTranscriptEvent& Event) const;
    bool ShouldEventBeInFullTranscript(const FTranscriptEvent& Event) const;
    void RecordEventAndScore(FTranscriptEvent Event);
};

class WinMatcher;
class MahjongCall;

struct MahjongRules {
    struct CallEntry {
        CallType Type;
        CallOrdering Ordering;
        std::unique_ptr<MahjongCall> Handler;
    };

    // Handlers may reference the matcher, so destroy them first.
    std::unique_ptr<WinMatcher> Matcher;
    std::vector<CallEntry> Calls;
};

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

    // The matcher and call handlers keep references to this game view.
    CommonMahjongCommon(const CommonMahjongCommon&) = delete;
    CommonMahjongCommon& operator=(const CommonMahjongCommon&) = delete;
    CommonMahjongCommon(CommonMahjongCommon&&) = delete;
    CommonMahjongCommon& operator=(CommonMahjongCommon&&) = delete;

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

    const WinMatcher& GetWinMatcher() const {
        return *Rules.Matcher;
    }

protected:
    virtual const std::vector<FTile>& AllTiles() const override;
    virtual const std::vector<FTile>& WallTiles() const override;

    CommonMahjongOptions Options;

    MahjongRules Rules;
};
