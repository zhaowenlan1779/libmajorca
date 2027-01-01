// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <spdlog/fmt/ranges.h>
#include <spdlog/spdlog.h>
#include "Core/Calls/Call.h"
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

CommonMahjong::CommonMahjong(CommonMahjongMatch& InParent, FGameInfo InitGameInfo)
    : CommonMahjong(InParent, std::move(InitGameInfo), InParent.Options) {}

CommonMahjong::CommonMahjong(CommonMahjongMatch& InParent, FGameInfo InitGameInfo,
                             const CommonMahjongOptions& InOptions)
    : CommonMahjongCommon(InOptions), Parent(InParent) {
    GameInfo = std::move(InitGameInfo);

    GameInfo.TotalRetainTiles = Options.RetainTiles;
}

CommonMahjong::~CommonMahjong() = default;

int32 CommonMahjong::GetStartingHandSize(int32 Player) const {
    if (GameInfo.CommonData.PlayerSeats[Player] == 0) {
        return 14;
    } else {
        return 13;
    }
}

void CommonMahjong::OnGameStart() {
    SPDLOG_INFO("Backend game start {}-{}-{}", GameInfo.CommonData.SetIndex,
                GameInfo.CommonData.GameIndex, GameInfo.CommonData.GameRepeatIndex);
    // Reshuffle the wall
    WallData = Parent.Options.WallTiles;
    std::shuffle(WallData.begin(), WallData.end(), Parent.Gen);

    FTranscriptEvent GameStartEvent{
        .Type = TranscriptEventType::GameStart,
        .Data = {GameInfo.CommonData.SetIndex, GameInfo.CommonData.GameIndex,
                 GameInfo.CommonData.GameRepeatIndex},
    };
    GameStartEvent.Data.insert(GameStartEvent.Data.end(), GameInfo.CommonData.PlayerSeats.begin(),
                               GameInfo.CommonData.PlayerSeats.end());
    PublishEvent(GameStartEvent);

    // Deal the dealer last so the final pick belongs to the opening player.
    const int32 FirstDeal = NextPickPlayer;
    do {
        const int32 Player = NextPickPlayer;
        PlayerPick();
        NextPickPlayer = GetNextPlayer(Player);
    } while (NextPickPlayer != FirstDeal);

    BeginCharleston();
    if (!Rules.Opening || Rules.Opening->IsComplete())
        OnCharlestonEnd();
}

void CommonMahjong::OnCharlestonEnd() {
    BeginPlay();
    SkipEmptyFlowerTurns();
    ResetPendingCalls();
}

// Emit the same Pass whether the player declined or had no flower to replace.
// Each client can then offer its own flowers without learning anyone else's hand.
void CommonMahjong::SkipEmptyFlowerTurns() {
    while (IsOpeningFlowers()) {
        const auto* Flower = Rules.FindCall(CallType::Flower);
        assert(Flower);
        const int32 Player = NextDiscardPlayer;
        auto Hand = GameInfo.PlayerStates[Player].Hand;
        SortHand(Hand);
        if (!Flower->GetAllowedEvents(Player, Hand).Calls.empty())
            return;
        PublishEvent({.Type = TranscriptEventType::Pass, .Player = Player});
    }
}

bool CommonMahjong::ProcessInput(int32 Player, FTranscriptEvent Event) {
    SPDLOG_INFO("Received input from {}, type={}", Player, static_cast<int32>(Event.Type));

    if (Event.Player != Player || Player < 0 ||
        static_cast<std::size_t>(Player) >= GameInfo.PlayerStates.size()) {
        SPDLOG_INFO("Invalid player specified");
        return false;
    }

    // These fields are set only by the server.
    Event.WinSourceIndex = -1;
    Event.bDisqualifiesPlayer = false;
    Event.ScoreChanges.clear();
    if (State == GameState::Charleston) {
        const bool Accepted = Rules.Opening->ProcessInput(*this, std::move(Event));
        if (Rules.Opening->IsComplete())
            OnCharlestonEnd();
        return Accepted;
    }
    if (State == GameState::WallGameDeclarations) {
        if (Event.Type != TranscriptEventType::WallGameDeclaration) {
            return false;
        }
        return HandleWallGameDeclaration(Player, std::move(Event));
    }

    bool Result = false;
    switch (Event.Type) {
    case TranscriptEventType::Discard: {
        Result = HandleDiscard(Player, std::move(Event));
        break;
    }
    case TranscriptEventType::Call: {
        Result = HandleCall(Player, std::move(Event));
        break;
    }
    case TranscriptEventType::Pass: {
        Result = Event.Data.empty() && Event.Tiles.empty() && HandlePass(Player);
        break;
    }
    default: {
        Result = false;
        break;
    }
    }

    if (!Result) {
        return false;
    }
    if (Parent.bWaitingForGameEndOk) {
        return true;
    }
    if (!PendingWins.empty()) {
        ProcessPendingWins();
        if (!PendingWins.empty() || Parent.bWaitingForGameEndOk) {
            return true;
        }
    }

    ContinueTurn();
    return true;
}

void CommonMahjong::ContinueTurn() {
    // Delayed call only applied after player's discard (in case of Riichi)
    if (NextDiscardPlayer == -1 && PendingCalls.empty() && PendingDelayedCall) {
        SPDLOG_INFO("Executing delayed call, type = {}",
                    static_cast<int32>(PendingDelayedCall->Data[0]));
        ExecuteCall(*PendingDelayedCall, true);
        ResetPendingCalls();
    }
    if (PendingCalls.empty() && PendingNoGame) {
        auto Reason = *PendingNoGame;
        const auto Reveals = Rules.NoGame->GetReveals(*this, Reason, GetWinMatcher());
        for (const auto& R : Reveals)
            RevealHand(R.Player);
        for (const auto& R : Reveals) {
            if (R.Penalty != ChonboReason::None) {
                PlayerChonbo(R.Player, R.Penalty);
                Reason = GameEndReason::Chonbo;
            }
        }
        Parent.OnGameEnd({.Type = TranscriptEventType::GameEnd,
                          .Data = {static_cast<int32>(Reason)}});
        return;
    }
    if (PendingCalls.empty() && NextPickPlayer != -1) {
        PlayerPick();
    }
    SkipEmptyFlowerTurns();
}

bool CommonMahjong::HandleDiscard(int32 Player, FTranscriptEvent Event) {
    if (IsOpeningFlowers() || NextDiscardPlayer != Player || !CanDiscardNumTiles(Event.Tiles.size())) {
        return false;
    }
    // Data is supposed to contain tile orientations
    if (Event.Data.size() != Event.Tiles.size() ||
        !std::all_of(Event.Data.begin(), Event.Data.end(), IsValidEnumValue<TileOrientation>)) {
        return false;
    }

    // Check discarded tiles & orientations
    std::vector<TileOrientation> TileOrientations(Event.Data.size());
    std::transform(Event.Data.begin(), Event.Data.end(), TileOrientations.begin(),
                   [](int32 Value) { return static_cast<TileOrientation>(Value); });

    const auto Penal =
        ValidateDiscards(Player, Event.Tiles, TileOrientations, Event.bIsLastPickedTile);
    if (Penal == Penalty{PenaltyType::Disallowed}) {
        return false;
    }

    const auto* Source = GetDiscardSource(Player);
    const auto LastPickedTiles = Source && Source->Type == TranscriptEventType::Pick
                                     ? std::span<const FTile>{Source->Tiles}
                                     : std::span<const FTile>{};
    if (Event.bIsLastPickedTile) {
        if (std::find(LastPickedTiles.begin(), LastPickedTiles.end(), Event.Tiles.back()) ==
            LastPickedTiles.end()) {
            return false;
        }
    }

    auto NewHand = GameInfo.PlayerStates[Player].Hand.PureHand;
    for (const auto& Tile : Event.Tiles) {
        if (!EraseSingle(NewHand, Tile)) {
            // Failed to find the tile discarded
            return false;
        }
    }
    // NewHand must still contain a copy of the last tile
    if (!LastPickedTiles.empty() && !Event.bIsLastPickedTile &&
        std::find(NewHand.begin(), NewHand.end(), LastPickedTiles.back()) ==
            NewHand.end()) {
        return false;
    }

    Event.bDisqualifiesPlayer = Penal == Penalty{PenaltyType::ImmediateDisqualification};
    auto FilteredEvent = Event;
    // Filter the event
    for (std::size_t i = 0; i < FilteredEvent.Tiles.size(); i++) {
        if (IsConcealed(TileOrientations[i])) {
            FilteredEvent.Tiles[i] = TileVisibility::ForOpponent(FilteredEvent.Tiles[i]);
        }
    }
    PublishEvent(Event, std::move(FilteredEvent));

    // Check penalty
    if (const auto* ChonboVal = std::get_if<std::pair<PenaltyType, ChonboReason>>(&Penal)) {
        const auto [Type, Reason] = *ChonboVal;
        if (Type == PenaltyType::ImmediateChonbo) {
            PlayerChonbo(Player, Reason);
        } else if (Type == PenaltyType::DelayedChonbo) {
            GameInfo.PlayerStates[Player].DelayedChonbo = Reason;
        }
    }

    if (GameInfo.PlayerStates[Player].bDisqualified && CheckGameEnd()) {
        return true;
    }
    ResetPendingCalls();

    return true;
}

static constexpr int32 GetWallIndex(int32 WallLength, int32 FrontIndex, int32 BackIndex,
                                    bool bFromBack) {
    if (bFromBack) {
        if (FrontIndex + BackIndex == WallLength - 1 && FrontIndex % 2 == 1) {
            return WallLength - 1 - BackIndex;
        }

        bool bIsUp = false;
        if (WallLength % 2 == 1) {
            bIsUp = BackIndex % 2 == 1;
        } else {
            bIsUp = BackIndex % 2 == 0;
        }
        if (bIsUp) {
            ++BackIndex;
        } else {
            BackIndex = std::max(BackIndex - 1, 0);
        }
        return WallLength - 1 - BackIndex;
    } else {
        if (FrontIndex + BackIndex == WallLength - 1 && FrontIndex % 2 == 0) {
            ++FrontIndex;
        }
        return FrontIndex;
    }
}

void CommonMahjong::PlayerPick() {
    const int32 NumTiles = State == GameState::InitialDeal ? GetStartingHandSize(NextPickPlayer)
                                                           : NextPickNumTiles;
    if (GameInfo.GetNumRemainingTiles() < NumTiles) {
        OnWallGame();
        return;
    }

    std::vector<FTile> Tiles;
    Tiles.reserve(NumTiles);
    // Preview the draw. Applying the pick advances the real wall indices.
    auto Front = GameInfo.WallIndex;
    auto Back = GameInfo.WallIndexBack;
    for (int32 i = 0; i < NumTiles; ++i) {
        Tiles.emplace_back(WallData[GetWallIndex(WallData.size(), Front, Back, bNextPickFromBack)]);
        ++(bNextPickFromBack ? Back : Front);
    }

    FTranscriptEvent PickEvent{
        .Type = TranscriptEventType::Pick,
        .Player = NextPickPlayer,
        .Tiles = std::move(Tiles),
    };

    SPDLOG_INFO("Player {} picked {} tiles", PickEvent.Player, PickEvent.Tiles.size());

    auto FilteredEvent = PickEvent;
    // Blind the events and send to other players
    for (auto& Tile : FilteredEvent.Tiles) {
        Tile = TileVisibility::ForOpponent(Tile);
    }
    PublishEvent(PickEvent, std::move(FilteredEvent));

    ResetPendingCalls();
}

void CommonMahjong::OnWallGame() {
    // Declarations start with East. Payment priority still follows the final discard.
    WallPaymentStartingPlayer = NextPickPlayer;
    PublishEvent({
        .Type = TranscriptEventType::WallGame,
    });

    WallGameDeclarationStartingPlayer = NextPickPlayer;
    CheckWallGameAutoDeclaration();
}

void CommonMahjong::CheckWallGameAutoDeclaration() {
    const auto Mode = GetWallGameDeclaration(NextPickPlayer);
    if (Mode != WallGameDeclaration::Manual) {
        const bool bTenPai = Mode == WallGameDeclaration::DetermineTenPai &&
                             GetWinMatcher().IsTenPaiAtWallGame(NextPickPlayer);
        HandleWallGameDeclaration(NextPickPlayer, {.Type = TranscriptEventType::WallGameDeclaration,
                                                   .Player = NextPickPlayer,
                                                   .Data = {static_cast<int32>(bTenPai)}});
    }
}

bool CommonMahjong::HandleCall(int32 Player, FTranscriptEvent Event) {
    if (Event.Data.empty() || !IsValidEnumValue<CallType>(Event.Data.front())) {
        return false;
    }
    const auto Type = static_cast<CallType>(Event.Data.front());
    if (Type == CallType::None || GameInfo.PlayerStates[Player].bDisqualified) {
        return false;
    }

    if (NextDiscardPlayer != -1) {
        if (Player != NextDiscardPlayer || PendingDelayedCall ||
            !std::any_of(Rules.Calls.begin(), Rules.Calls.end(), [Type](const auto& Entry) {
                return Entry.Type == Type && Entry.Ordering == CallOrdering::BeforeDiscard;
            }) ||
            !ValidateCall(Event)) {
            return false;
        }
        ExecuteCall(std::move(Event), false);
        ResetPendingCalls();
        return true;
    }

    bool HigherPriority = false;
    for (auto& Group : PendingCalls) {
        if (std::find(Group.Calls.begin(), Group.Calls.end(), std::pair{Player, Type}) ==
            Group.Calls.end()) {
            // Choosing this call also waives the player's own higher-priority options.
            HigherPriority |= !Group.Responses.empty() ||
                              std::any_of(Group.Calls.begin(), Group.Calls.end(),
                                          [Player](auto Choice) { return Choice.first != Player; });
            continue;
        }
        if (!ValidateCall(Event)) {
            return false;
        }
        if (Options.bDisclosePreemptableCallsImmediately &&
            (HigherPriority || (!Group.bAllowSimultaneous && !Group.Responses.empty()) ||
             (Type == CallType::Ron && CanPreemptRon(Group, Player)))) {
            AnnounceCall(Event);
        }
        Group.Responses.emplace_back(std::move(Event));
        return HandlePass(Player);
    }
    return false;
}

bool CommonMahjong::HandlePass(int32 Player) {
    if (IsOpeningFlowers()) {
        if (Player != NextDiscardPlayer)
            return false;
        PublishEvent({.Type = TranscriptEventType::Pass, .Player = Player});
        return true;
    }
    bool bEligible = false;
    for (auto& Group : PendingCalls) {
        if (std::erase_if(Group.Calls,
                          [Player](const auto& Call) { return Call.first == Player; })) {
            bEligible = true;
        }
    }
    if (!bEligible) {
        return false;
    }
    std::erase_if(PendingCalls, [](const AllowedCalls& Group) {
        return Group.Calls.empty() && Group.Responses.empty();
    });

    ResolvePendingCalls();
    return true;
}

void CommonMahjong::ResolvePendingCalls() {
    if (!PendingCalls.empty()) {
        auto& First = PendingCalls.front();
        if (!First.Responses.empty() && (!First.bAllowSimultaneous || First.Calls.empty())) {
            // The first response wins a non-simultaneous tie. Other groups
            // can also have responses queued behind this one.
            const auto Count = First.bAllowSimultaneous ? First.Responses.size() : 1u;
            if (Options.ShouldDiscloseAfterResolution()) {
                for (auto& Group : PendingCalls) {
                    const auto Skip = &Group == &First ? Count : 0;
                    for (std::size_t i = Skip; i < Group.Responses.size(); ++i)
                        PreemptedCalls.push_back(std::move(Group.Responses[i]));
                }
            }
            auto Responses = std::move(First.Responses);
            PendingCalls.clear();
            for (std::size_t i = 0; i < Count; ++i)
                ExecuteCall(std::move(Responses[i]), false);
            // ExecuteCall only queues Ron. ProcessPendingWins publishes the accepted
            // declarations first, then announces all preempted calls together.
            if (PendingWins.empty())
                PublishPreemptedCalls();
            ResetPendingCalls();
        }
    }
}

void CommonMahjong::AnnounceCall(const FTranscriptEvent& Call) {
    // Whitelist the public fields. Even Data beyond the type can reveal a chow.
    FTranscriptEvent Announcement{.Type = TranscriptEventType::CallAnnouncement,
                                  .Player = Call.Player,
                                  .Data = {Call.Data.front()}};
    if (Options.bDiscloseProposedTiles)
        Announcement.Tiles = Call.Tiles;
    PublishEvent(Announcement);
}

void CommonMahjong::PublishPreemptedCalls() {
    for (const auto& Call : PreemptedCalls)
        AnnounceCall(Call);
    PreemptedCalls.clear();
}

void CommonMahjong::ResetPendingCalls() {
    if (NextPickPlayer == -1 || State != GameState::Playing || !PendingWins.empty()) {
        PendingCalls.clear();
    } else {
        PendingCalls = GetAllowedCalls();
    }

    for (const auto& Calls : PendingCalls) {
        for (const auto& Call : Calls.Calls) {
            SPDLOG_INFO("Pending call player={} type={}", Call.first,
                        static_cast<int32>(Call.second));
        }
    }
}

bool CommonMahjong::HandleWallGameDeclaration(int32 Player, FTranscriptEvent Event) {
    if (Player != NextPickPlayer || Event.Data.size() != 1 ||
        (Event.Data[0] != 0 && Event.Data[0] != 1) || !Event.Tiles.empty()) {
        return false;
    }

    const bool TenPai = Event.Data.front() == 1;
    if (TenPai) {
        if (!GetWinMatcher().IsTenPaiAtWallGame(Player)) {
            return false;
        }
        TenPaiDeclarations.emplace_back(Player);
    } else if (Parent.Options.bChonboIfRiichiDeclaresNoTen &&
               GameInfo.PlayerStates[Player].bRiichi) {
        GameInfo.PlayerStates[Player].DelayedChonbo = ChonboReason::NoTenRiichi;
    }

    if (TenPai || Parent.Options.bRevealNoTenAtWallGame)
        RevealHand(Player);
    PublishEvent(Event);

    if (GameInfo.PlayerStates[Player].DelayedChonbo != ChonboReason::None) {
        PlayerChonbo(Player, GameInfo.PlayerStates[Player].DelayedChonbo);
    }

    if (NextPickPlayer == WallGameDeclarationStartingPlayer) {
        if (!CheckGameEnd()) {
            std::vector<int32> Priority;
            for (int32 i = 0; i < static_cast<int32>(GameInfo.PlayerStates.size()); ++i)
                if (!GameInfo.PlayerStates[i].bSkipped)
                    Priority.push_back(i);
            std::sort(Priority.begin(), Priority.end(), [this](int32 A, int32 B) {
                return WinPrecedes(A, B, WallPaymentStartingPlayer);
            });
            auto Settlement = GetWinMatcher().SettleWallGame(
                TenPaiDeclarations, Priority, Options.bRepeatGameFeeOnlyOnFirstRon);
            if (Settlement.CountsAsWin)
                WallGameWinners = Settlement.Awardees;
            std::vector<int32> Data{static_cast<int32>(GameEndReason::WallGame)};
            Data.insert(Data.end(), Settlement.Awardees.begin(), Settlement.Awardees.end());
            Parent.OnGameEnd({
                .Type = TranscriptEventType::GameEnd,
                .Data = std::move(Data),
                .ScoreChanges = std::move(Settlement.ScoreChanges),
            });
        }
    } else {
        CheckWallGameAutoDeclaration();
    }
    return true;
}

std::vector<CommonMahjong::AllowedCalls> CommonMahjong::GetAllowedCalls() const {
    std::vector<FHand> SortedHands;
    SortedHands.reserve(GameInfo.PlayerStates.size());
    for (const auto& PlayerState : GameInfo.PlayerStates) {
        auto SortedHand = PlayerState.Hand;
        SortHand(SortedHand);
        SortedHands.emplace_back(std::move(SortedHand));
    }

    std::vector<AllowedCalls> Out;
    std::size_t GroupStart = 0;
    for (const auto& [Type, Ordering, Call, bSamePriorityAsPrevious] : Rules.Calls) {
        if (!bSamePriorityAsPrevious) {
            GroupStart = Out.size();
        }
        if (Ordering == CallOrdering::BeforeDiscard || !CanOfferCall(Type, *Call)) {
            continue;
        }

        auto Priority = GroupStart;
        int32 Player = NextPickPlayer;
        do {
            if (!GameInfo.PlayerStates[Player].bDisqualified &&
                (!Rules.Matcher || Rules.Matcher->AllowsCall(Player, Type)) &&
                Call->CheckCall(Player, SortedHands[Player])) {
                if (Priority >= Out.size()) {
                    Out.resize(Priority + 1);
                    Out[Priority].bAllowSimultaneous = Ordering == CallOrdering::AllowSimultaneous;
                }
                auto& Group = Out[Priority];
                assert(Group.bAllowSimultaneous == (Ordering == CallOrdering::AllowSimultaneous));
                Group.Calls.emplace_back(Player, Type);
            }
            if (Ordering == CallOrdering::NextSeatOnly) {
                break;
            }
            // Reserve the same position for this seat across all calls in the group.
            if (Ordering == CallOrdering::NearestSeatFirst) {
                ++Priority;
            }
            Player = GetNextPlayer(Player);
        } while (Player != NextPickPlayer);
    }
    std::erase_if(Out, [](const AllowedCalls& Group) { return Group.Calls.empty(); });
    return Out;
}

bool CommonMahjong::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Data.size() < 1) {
        return false;
    }
    const auto Type = static_cast<CallType>(Event.Data.front());
    const auto* Call = Rules.FindCall(Type);
    return Call && CanOfferCall(Type, *Call) &&
           (!Rules.Matcher || Rules.Matcher->AllowsCall(Event.Player, Type)) &&
           Call->ValidateCall(Event);
}

void CommonMahjong::ExecuteCall(FTranscriptEvent Event, bool bIsSecondPhase) {
    const auto Type = static_cast<CallType>(Event.Data.front());
    if (IsWinDeclaration(Type)) {
        AddPendingWin(std::move(Event));
        return;
    }

    const auto* Call = Rules.FindCall(Type);
    assert(Call);
    if (!bIsSecondPhase && Call->ShouldDelayExecution()) {
        Event.Type = TranscriptEventType::CallFirstPhase;
    }
    Call->ResolveCall(Event);
    if (Event.Type == TranscriptEventType::Call && Rules.Matcher)
        Rules.Matcher->ScoreCall(Event);
    PublishEvent(Event, Call->FilterCall(Event));
}

void CommonMahjong::AddPendingWin(FTranscriptEvent Event) {
    PendingWins.emplace_back(std::move(Event));
}

static void AppendConcealedKongs(FTranscriptEvent& Reveal, const FHand& Hand) {
    for (const auto& E : Hand.Exposures) {
        if (E.Type != ExposureType::ConcealedKong || E.Tiles.empty())
            continue;
        Reveal.Data.push_back(static_cast<int32>(E.Tiles.front().Suit));
        Reveal.Data.push_back(E.Tiles.front().Rank);
    }
}

void CommonMahjong::RevealHand(int32 Player) {
    if (HasHandRevealSinceLastPick(Player))
        return;
    const auto& Hand = GameInfo.PlayerStates[Player].Hand;
    FTranscriptEvent Reveal{.Type = TranscriptEventType::RevealHand,
                            .Player = Player,
                            .Tiles = Hand.PureHand};
    AppendConcealedKongs(Reveal, Hand);
    PublishEvent(Reveal);
}

void CommonMahjong::PlayerChonbo(int32 Player, ChonboReason Reason) {
    RevealHand(Player);
    PublishEvent(
        {
            .Type = TranscriptEventType::Chonbo,
            .Player = Player,
            .Data = {static_cast<int32>(Reason)},
            .ScoreChanges = GetWinMatcher().GetChonboScoreChanges(Player),
        });
}

bool CommonMahjong::WinPrecedes(int32 A, int32 B, int32 First) const {
    if (A == B)
        return false;
    if (Options.WinOrdering == CommonMahjongOptions::WinOrdering::OyaFirst)
        return GameInfo.CommonData.PlayerSeats[A] < GameInfo.CommonData.PlayerSeats[B];

    int32 Player = First == -1 ? NextPickPlayer : First;
    while (Player != A && Player != B)
        Player = GetNextPlayer(Player);
    return Options.WinOrdering == CommonMahjongOptions::WinOrdering::NextSeatFirst ? Player == A
                                                                                   : Player == B;
}

bool CommonMahjong::CanPreemptRon(const AllowedCalls& Group, int32 Player) const {
    // Both outstanding and submitted claims can take precedence, irrespective
    // of the order in which the players answer.
    const auto Total = Group.Calls.size() + Group.Responses.size();
    if (Total < 2)
        return false;
    int32 Earlier = 0;
    for (const auto& [Other, Type] : Group.Calls)
        Earlier += WinPrecedes(Other, Player);
    for (const auto& Response : Group.Responses)
        Earlier += WinPrecedes(Response.Player, Player);

    using MultiRon = CommonMahjongOptions::MultiRonOption;
    return Earlier >= Options.MaxNumProcessedValidWinners ||
           (Earlier > 0 && (Options.DoubleRon == MultiRon::AllowOne ||
                            (Total >= 3 && Options.TripleRon == MultiRon::AllowOne)));
}

void CommonMahjong::ProcessPendingWins() {
    std::sort(PendingWins.begin(), PendingWins.end(),
              [this](const auto& A, const auto& B) { return WinPrecedes(A.Player, B.Player); });

    // All declarations in this batch refer to the same tile, even after earlier
    // winners have appended their settlements to the transcript.
    const int32 SourceIndex = static_cast<int32>(Transcript.size()) - 1;
    std::vector<std::pair<FTranscriptEvent, std::variant<ChonboReason, WinningCombination>>> Wins;
    using MultiRon = CommonMahjongOptions::MultiRonOption;
    int32 ValidWins = 0;
    int32 ValidRons = 0;
    for (auto& Event : PendingWins) {
        if (ValidWins >= Options.MaxNumProcessedValidWinners) {
            break;
        }
        Event.WinSourceIndex = SourceIndex;
        const bool bRon = Event.Data.front() == static_cast<int32>(CallType::Ron);
        const bool bAutoChonbo = bRon ? GetWinMatcher().IsRonAutomaticChonbo(Event.Player)
                                      : GetWinMatcher().IsTsumoAutomaticChonbo(Event.Player);
        if (bAutoChonbo) {
            Wins.emplace_back(Event, ChonboReason::HuriTen);
            continue;
        }

        auto Win = GetWinMatcher().ScoreWin(Event.Player);
        if (Win) {
            ++ValidWins;
            ValidRons += bRon;
            Wins.emplace_back(Event, std::move(*Win));
        } else {
            Wins.emplace_back(Event, ChonboReason::InvalidWin);
        }
    }

    const auto AbortReason = Rules.NoGame ? Rules.NoGame->CheckRon(ValidRons) : std::nullopt;
    const auto Option = ValidRons >= 3   ? Options.TripleRon
                        : ValidRons == 2 ? Options.DoubleRon
                                         : MultiRon::AllowAll;
    const bool OnlyFirst = !AbortReason && Option == MultiRon::AllowOne;
    const bool AnnounceSuppressed = Options.ShouldDiscloseAfterResolution();

    // A Chonbo is still adjudicated. A valid Ron displaced by priority, or
    // a claim beyond the processing limit, is only an optional announcement.
    const auto Processed = Wins.size();
    if (OnlyFirst) {
        bool AcceptedWin = false;
        std::erase_if(Wins, [&](const auto& Result) {
            if (!std::holds_alternative<WinningCombination>(Result.second))
                return false;
            if (!AcceptedWin) {
                AcceptedWin = true;
                return false;
            }
            if (AnnounceSuppressed)
                PreemptedCalls.push_back(Result.first);
            return true;
        });
    }
    if (AnnounceSuppressed) {
        for (std::size_t i = Processed; i < PendingWins.size(); ++i)
            PreemptedCalls.push_back(std::move(PendingWins[i]));
    }
    std::vector<int32> Winners;
    if (!AbortReason) {
        for (const auto& [Event, Result] : Wins)
            if (std::holds_alternative<WinningCombination>(Result))
                Winners.push_back(Event.Player);
    }
    for (auto& [Event, Result] : Wins) {
        if (!AbortReason && std::holds_alternative<WinningCombination>(Result))
            GetWinMatcher().ScoreCall(Event, Winners);
        PublishEvent(Event);
    }
    PendingWins.clear();
    PublishPreemptedCalls();

    if (AbortReason) {
        Parent.OnGameEnd(
            {.Type = TranscriptEventType::GameEnd, .Data = {static_cast<int32>(*AbortReason)}});
        return;
    }

    const int32 OldRepeatCount = GameInfo.CommonData.GameRepeatIndex;
    for (const auto& [Event, WinChonbo] : Wins) {
        if (const auto* Win = std::get_if<WinningCombination>(&WinChonbo)) {
            PublishEvent(
                {
                    .Type = TranscriptEventType::Win,
                    .Player = Event.Player,
                    .ScoreChanges = GetWinMatcher().CalculateScoreChanges(Event, *Win),
                    .WinSourceIndex = SourceIndex,
                });
            if (Parent.Options.bRepeatGameFeeOnlyOnFirstRon) {
                GameInfo.CommonData.GameRepeatIndex = 0;
            }
        } else {
            PlayerChonbo(Event.Player, std::get<ChonboReason>(WinChonbo));
        }
    }
    GameInfo.CommonData.GameRepeatIndex = OldRepeatCount;

    CheckGameEnd();
}

bool CommonMahjong::CheckGameEnd() {
    int32 NumSkippedPlayers = 0;
    int32 NumDisqualifiedPlayers = 0;
    for (const auto& PlayerState : GameInfo.PlayerStates) {
        if (PlayerState.bSkipped) {
            ++NumSkippedPlayers;
        }
        if (PlayerState.bDisqualified) {
            ++NumDisqualifiedPlayers;
        }
    }
    if (NumSkippedPlayers >= Parent.Options.NumSkippedPlayersToEndGame) {
        Parent.OnGameEnd(FTranscriptEvent{
            .Type = TranscriptEventType::GameEnd,
            .Data = {static_cast<int32>(GameEndReason::Normal)},
        });
        return true;
    } else if (NumDisqualifiedPlayers >= Parent.Options.NumDisqualifiedPlayersToEndGame) {
        Parent.OnGameEnd(FTranscriptEvent{
            .Type = TranscriptEventType::GameEnd,
            .Data = {static_cast<int32>(GameEndReason::Chonbo)},
        });
        return true;
    }
    if (Parent.Options.bAbortGameForMinMaxScore &&
        std::any_of(GameInfo.PlayerPersistentStates.begin(), GameInfo.PlayerPersistentStates.end(),
                    [this](const FPlayerPersistentState& State) {
                        return State.Score < Parent.Options.MinScore ||
                               State.Score > Parent.Options.MaxScore;
                    })) {
        Parent.OnGameEnd(FTranscriptEvent{
            .Type = TranscriptEventType::GameEnd,
            .Data = {static_cast<int32>(GameEndReason::Normal)},
        });
        return true;
    }

    return false;
}

void CommonMahjong::RevealWinSnapshots() {
    if (!GameInfo.UraDoraIndicators.empty()) {
        PublishEvent({
            .Type = TranscriptEventType::RevealUraDora,
            .Tiles = GameInfo.UraDoraIndicators,
        });
    }
    for (std::size_t i = 0; i < WinSnapshot.size(); ++i) {
        const auto& [WinGameInfo, EventIdx] = WinSnapshot[i];
        const int32 Player = Transcript[EventIdx].Player;
        FTranscriptEvent Reveal{
            .Type = TranscriptEventType::RevealWinSnapshot,
            .Player = Player,
            .Tiles = WinGameInfo.PlayerStates[Player].Hand.PureHand,
            .Data = {static_cast<int32>(i)},
        };
        AppendConcealedKongs(Reveal, WinGameInfo.PlayerStates[Player].Hand);
        PublishEvent(Reveal);
    }
}

void CommonMahjong::PublishEvent(const FTranscriptEvent& ActualEvent,
                                 const std::optional<FTranscriptEvent>& FilteredEvent) {
    ApplyEvent(ActualEvent, TileVisibility{});
    // Settle immediately on the server, including deposits and multi-Ron
    // priority. All clients, even the winner, see the same delayed payment.
    if (Options.bDeferWinScoreDisclosure &&
        (ActualEvent.Type == TranscriptEventType::Win ||
         ActualEvent.Type == TranscriptEventType::RevealWinSnapshot)) {
        auto Public = ActualEvent;
        if (Public.Type == TranscriptEventType::Win)
            Public.ScoreChanges.clear();
        else
            Public.ScoreChanges = Transcript[WinSnapshot[Public.Data.front()].second].ScoreChanges;
        for (std::size_t It = 0; It < GameInfo.PlayerStates.size(); ++It)
            Parent.System.Server->SendEvent(static_cast<int32>(It), Public);
        return;
    }
    for (std::size_t It = 0; It < GameInfo.PlayerStates.size(); ++It) {
        if (!FilteredEvent || static_cast<int32>(It) == ActualEvent.Player) {
            Parent.System.Server->SendEvent(static_cast<int32>(It), ActualEvent);
        } else {
            Parent.System.Server->SendEvent(static_cast<int32>(It), *FilteredEvent);
        }
    }
}
