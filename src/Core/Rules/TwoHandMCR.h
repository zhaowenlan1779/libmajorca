#pragma once

#include "Core/Calls/Call.h"
#include "Core/WinMatcher/MCRWinMatcher.h"

// A selection is relative to the unsorted active hand for one decision.
// Rows, their order and their contents between decisions are private UI state.
struct MCRSelection {
    int32 Loose = 0;
    int32 Exposed = 0;
};

struct MCRClaim {
    FHand Hand;
    std::optional<FTile> Last;
    bool Ron = false;
};

struct MCRSettlement {
    int32 Player;
    int32 From;
    FHand Hand;
    WinningCombination Score;
    int32 Award;
    int32 Number; // zero for a penalty
    bool HasWinningTile;
};

class TwoHandMatcher final : public MCRWinMatcher {
public:
    using MCRWinMatcher::MCRWinMatcher;
    int Wins(int32 Player) const;
    int VisibleCopies(const FTile&) const override;
    bool AllowsCall(int32 Player, CallType) const override;
    bool ApplySettlement(const FTranscriptEvent&, std::optional<int32>) override;
    void BeforeEvent(const FTranscriptEvent&, std::optional<int32>) override;
    std::optional<MCRClaim> Select(const FTranscriptEvent&) const;
    std::optional<WinningCombination> Evaluate(const FTranscriptEvent&,
        std::optional<std::span<const int32>> Names = {}) const;
    std::optional<WinningCombination> ScoreDeclaration(std::span<const int32>) const override;
    std::vector<int32> BestDeclaration() const override;
    std::optional<FTranscriptEvent> Find(int32 Player, CallType) const;
    void VisitCandidates(int32, CallType, const std::function<bool(const FTranscriptEvent&)>&) const;
    bool Valid(const FTranscriptEvent&) const;
    std::vector<int32> CalculateScoreChanges(const FTranscriptEvent&,
                                             const WinningCombination&) const override;
    FTranscriptEvent Settlement(const FTranscriptEvent&, const WinningCombination&) const;
    std::optional<FTranscriptEvent> Locked;
    const auto& Results() const { return History; }
    int32 Source(int32 Player, CallType) const;
    static void Search(const FHand&, std::optional<FTile> Ron, bool Draw,
                       const std::function<bool(MCRSelection)>& Visit);
private:
    bool IsTsumo() const override;
    mutable std::optional<bool> SelfDraw;
    std::vector<MCRSettlement> History;
};

class TwoHandWinCall final : public MahjongCall {
public:
    TwoHandWinCall(MahjongGameView& View, TwoHandMatcher& Matcher, CallType Type)
        : MahjongCall(View), Matcher(Matcher), Type(Type) {}
    bool HasPriorityOverDelayExecution() const override { return Type == CallType::Ron; }
    bool CheckCall(int32 Player, const FHand&) const override {
        return Matcher.Find(Player, Type).has_value();
    }
    AllowedEvents GetAllowedEvents(int32 Player, const FHand&) const override;
    bool ValidateCall(const FTranscriptEvent& Call) const override;
private:
    TwoHandMatcher& Matcher;
    CallType Type;
};

class TwoHandGame final : public MCRMahjong {
public:
    using MCRMahjong::MCRMahjong;
private:
    int32 GetStartingHandSize(int32 Player) const override;
    bool ProcessInput(int32 Player, FTranscriptEvent Event) override;
    void ProcessPendingWins() override;
    void Resolve(const WinningCombination&);
    void ResolvePendingCalls() override;
    const TwoHandMatcher& Matcher() const;
};
