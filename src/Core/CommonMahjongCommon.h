// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <variant>
#include <vector>
#include "Core/Common.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/MahjongRule.h"
#include "Core/Rules/NoGameRules.h"
#include "Core/TileVisibility.h"

struct MahjongGameView {
    FGameInfo GameInfo;
    // Play events and settlements used for rule evaluation
    std::vector<FTranscriptEvent> Transcript;
    // All recorded events except private snapshot and ura reveals
    std::vector<FTranscriptEvent> FullTranscript;
    std::vector<std::pair<FGameInfo, std::size_t>> WinSnapshot;
    int32 NextPickPlayer = -1;
    int32 NextDiscardPlayer = -1;
    int32 NextPickNumTiles = -1;
    bool bNextPickFromBack = false;
    int32 MaxBackDraws = std::numeric_limits<int32>::max();

    virtual ~MahjongGameView();

    virtual int32 GetStartingPlayer() const;
    virtual int32 GetNextPlayer(int32 Player) const;

    virtual const std::vector<FTile>& AllTiles() const = 0;
    virtual const std::vector<FTile>& WallTiles() const = 0;

    int32 GetNumRemainingTiles() const {
        return GameInfo.GetNumRemainingTiles();
    }

    // A pending Riichi declaration does not change what led to the discard.
    const FTranscriptEvent* GetDiscardSource(int32 Player) const;
    bool HasDrawnTile(int32 Player) const {
        const auto* Source = GetDiscardSource(Player);
        return Source && Source->Type == TranscriptEventType::Pick;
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
        // Join the preceding rule's priority group, even when it has no eligible callers.
        // Entries in a group must agree on whether responses are simultaneous.
        bool bSamePriorityAsPrevious = false;
    };

    // Handlers may reference both dependencies, so destroy them first.
    std::unique_ptr<WinMatcher> Matcher;
    std::unique_ptr<NoGameRules> NoGame;
    std::vector<CallEntry> Calls;

    MahjongCall* FindCall(CallType Type) const;
};

enum class PenaltyType {
    Disallowed,
    Allowed,
    ImmediateDisqualification,
    ImmediateChonbo,
    DelayedChonbo,
};

using Penalty = std::variant<PenaltyType, std::pair<PenaltyType, ChonboReason>>;

struct ValidDiscard {
    FTranscriptEvent Event;
    Penalty Consequence;
};

class CommonMahjongCommon : public MahjongGameView {
public:
    explicit CommonMahjongCommon(CommonMahjongOptions Options);
    virtual ~CommonMahjongCommon() override;

    // The matcher and call handlers keep references to this game view.
    CommonMahjongCommon(const CommonMahjongCommon&) = delete;
    CommonMahjongCommon& operator=(const CommonMahjongCommon&) = delete;
    CommonMahjongCommon(CommonMahjongCommon&&) = delete;
    CommonMahjongCommon& operator=(CommonMahjongCommon&&) = delete;

    // Single-tile discards for this turn, including permitted moves carrying a penalty.
    std::vector<ValidDiscard> GetValidDiscards(int32 Player) const;
    const FExposure* GetDiscardExposure(int32 Player) const;

    virtual bool CanDiscardNumTiles(int32 Num) const {
        return Num == 1;
    }
    virtual Penalty ValidateDiscards(int32 Player, const std::vector<FTile>& Tiles,
                                     const std::vector<TileOrientation>& Orientations,
                                     bool bIsLastPickedTile) const {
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

    // Apply only resolved events. Handlers must see the preceding transcript.
    void ApplyEvent(const FTranscriptEvent& Event, TileVisibility Visibility);
    void BeginPlay();
    bool CanOfferCall(CallType Type, const MahjongCall& Call) const;
    virtual int32 GetPickNumTiles() const {
        return 1;
    }

    enum class WallGameDeclaration { Manual, ForceNoTen, DetermineTenPai };
    WallGameDeclaration GetWallGameDeclaration(int32 Player) const;

    enum class GameState {
        InitialDeal,
        Charleston,
        Playing,
        WallGameDeclarations,
        GameEnd,
        MatchEnd,
    };
    GameState State = GameState::Charleston;
    std::optional<FTranscriptEvent> PendingDelayedCall;
    std::optional<GameEndReason> PendingNoGame;
    CommonMahjongOptions Options;
    MahjongRules Rules;

private:
    void ApplyPick(const FTranscriptEvent& Event);
    void ApplyDiscard(const FTranscriptEvent& Event, TileVisibility Visibility);
    void ApplyCall(const FTranscriptEvent& Event, TileVisibility Visibility);
};
