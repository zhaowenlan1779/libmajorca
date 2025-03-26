// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include <spdlog/fmt/ranges.h>
#include <spdlog/spdlog.h>
#include "Core/Calls/Call.h"
#include "Core/Charleston/NoCharleston.h"
#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/SearchCombination.h"
#include "Core/WinMatcher/WinMatcher.h"

CommonMahjong::CommonMahjong(CommonMahjongMatch& InParent, FGameInfo InitGameInfo)
    : CommonMahjongCommon(InParent.Options), Parent(InParent) {
    GameInfo = std::move(InitGameInfo);

    CharlestonManager = std::make_unique<NoCharleston>(*this);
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
    std::uniform_int_distribution<std::size_t> Dist(0, WallData.size() - 1);
    for (std::size_t i = 0; i < WallData.size(); ++i) {
        std::size_t j = Dist(Parent.Gen);
        if (i != j) {
            std::swap(WallData[i], WallData[j]);
        }
    }

    FTranscriptEvent GameStartEvent{
        .Type = TranscriptEventType::GameStart,
        .Data = {GameInfo.CommonData.SetIndex, GameInfo.CommonData.GameIndex,
                 GameInfo.CommonData.GameRepeatIndex},
    };
    GameStartEvent.Data.insert(GameStartEvent.Data.end(), GameInfo.CommonData.PlayerSeats.begin(),
                               GameInfo.CommonData.PlayerSeats.end());
    ApplyEvent(std::move(GameStartEvent));

    const int32 StartingPlayer = GetStartingPlayer();
    NextPickPlayer = StartingPlayer;
    bNextPickFromBack = false;
    do {
        const int32 Player = NextPickPlayer;
        NextPickNumTiles = GetStartingHandSize(Player);
        PlayerPick();
        NextPickPlayer = GetNextPlayer(Player);
    } while (NextPickPlayer != StartingPlayer);

    CharlestonManager->StartCharleston();
}

void CommonMahjong::OnCharlestonEnd() {
    State = GameState::Playing;
    NextPickNumTiles = GetPickNumTiles();
    NextDiscardPlayer = GetStartingPlayer();
    NextPickPlayer = -1;
    ResetPendingCalls();
}

bool CommonMahjong::ProcessInput(int32 Player, FTranscriptEvent Event) {
    SPDLOG_INFO("Received input from {}, type={}", Player, static_cast<int32>(Event.Type));

    if (Event.Player != Player) {
        SPDLOG_INFO("Invalid player specified");
        return false;
    }

    if (State == GameState::Charleston) {
        return CharlestonManager->ProcessInput(std::move(Event));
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
        HandlePass(Player);
        Result = true;
        break;
    }
    default: {
        Result = false;
        break;
    }
    }

    if (!PendingWins.empty()) {
        ProcessPendingWins();
    }

    // Delayed call only applied after player's discard (in case of Riichi)
    if (NextDiscardPlayer == -1 && PendingCalls.empty() && PendingDelayedCall) {
        SPDLOG_INFO("Executing delayed call, type = {}",
                    static_cast<int32>(PendingDelayedCall->Data[0]));
        auto Call = std::move(*PendingDelayedCall);
        PendingDelayedCall = {};

        ExecuteCall(std::move(Call), true);
        ResetPendingCalls();
    }
    if (PendingCalls.empty() && NextPickPlayer != -1) {
        PlayerPick();
    }
    return Result;
}

bool CommonMahjong::HandleDiscard(int32 Player, FTranscriptEvent Event) {
    if (NextDiscardPlayer != Player || !CanDiscardNumTiles(Event.Tiles.size())) {
        return false;
    }
    // Data is supposed to contain tile orientations
    if (Event.Data.size() != Event.Tiles.size()) {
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

    const bool bShouldCheckLastPickedTile =
        Transcript.back().Player == Player &&
        (Transcript.back().Type == TranscriptEventType::Pick ||
         (Transcript.back().Type == TranscriptEventType::CallFirstPhase &&
          Transcript.back().Data[0] == static_cast<int32>(CallType::Riichi)));

    if (bShouldCheckLastPickedTile && Event.bIsLastPickedTile) {
        const auto& LastPickedTiles = GetLastPickedTiles(CallType::Riichi);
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
    if (bShouldCheckLastPickedTile && !Event.bIsLastPickedTile &&
        std::find(NewHand.begin(), NewHand.end(), GetLastPickedTiles(CallType::Riichi).back()) ==
            NewHand.end()) {
        return false;
    }
    GameInfo.PlayerStates[Player].Hand.PureHand = std::move(NewHand);

    // Insert to discard
    auto& Tiles = GameInfo.PlayerStates[Player].Discards.Tiles;
    Tiles.insert(Tiles.end(), Event.Tiles.begin(), Event.Tiles.end());

    auto& OutOrientations = GameInfo.PlayerStates[Player].Discards.TileOrientations;
    OutOrientations.insert(OutOrientations.end(), TileOrientations.begin(), TileOrientations.end());

    auto FilteredEvent = Event;
    // Filter the event
    for (std::size_t i = 0; i < FilteredEvent.Tiles.size(); i++) {
        if (IsConcealed(TileOrientations[i]) && !IsTransparent(FilteredEvent.Tiles[i].Type)) {
            FilteredEvent.Tiles[i] = {
                .Suit = TileSuit::Flower,
                .Rank = 0,
            };
        }
    }
    ApplyEvent(std::move(Event), std::move(FilteredEvent));

    // Check penalty
    if (Penal == Penalty{PenaltyType::ImmediateDisqualification}) {
        GameInfo.PlayerStates[Player].bDisqualified = true;
    } else if (const auto* ChonboVal = std::get_if<std::pair<PenaltyType, ChonboReason>>(&Penal)) {
        const auto [Type, Reason] = *ChonboVal;
        if (Type == PenaltyType::ImmediateChonbo) {
            PlayerChonbo(Player, Reason);
        } else if (Type == PenaltyType::DelayedChonbo) {
            GameInfo.PlayerStates[Player].DelayedChonbo = Reason;
        }
    }

    NextDiscardPlayer = -1;
    NextPickPlayer = GetNextPlayer(Player);
    NextPickNumTiles = GetPickNumTiles();
    bNextPickFromBack = false;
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
    if (GameInfo.GetNumRemainingTiles() < NextPickNumTiles) {
        OnWallGame();
        return;
    }

    std::vector<FTile> Tiles;
    Tiles.reserve(NextPickNumTiles);
    for (int32 i = 0; i < NextPickNumTiles; ++i) {
        Tiles.emplace_back(WallData[GetWallIndex(WallData.size(), GameInfo.WallIndex,
                                                 GameInfo.WallIndexBack, bNextPickFromBack)]);
        if (bNextPickFromBack) {
            ++GameInfo.WallIndexBack;
        } else {
            ++GameInfo.WallIndex;
        }
    }

    FTranscriptEvent PickEvent{
        .Type = TranscriptEventType::Pick,
        .Player = NextPickPlayer,
        .Tiles = std::move(Tiles),
    };

    SPDLOG_INFO("Player {} picked {} tiles", PickEvent.Player, PickEvent.Tiles.size());

    auto& PureHand = GameInfo.PlayerStates[NextPickPlayer].Hand.PureHand;
    PureHand.insert(PureHand.end(), PickEvent.Tiles.begin(), PickEvent.Tiles.end());

    auto FilteredEvent = PickEvent;
    // Blind the events and send to other players
    for (auto& Tile : FilteredEvent.Tiles) {
        if (!IsTransparent(Tile.Type)) {
            Tile = {
                .Suit = TileSuit::Flower,
                .Rank = 0,
            };
        }
    }
    ApplyEvent(std::move(PickEvent), std::move(FilteredEvent));

    NextDiscardPlayer = NextPickPlayer;
    NextPickPlayer = -1;
    ResetPendingCalls();
}

void CommonMahjong::OnWallGame() {
    ApplyEvent({
        .Type = TranscriptEventType::WallGame,
    });

    State = GameState::WallGameDeclarations;

    int32 FirstPlayer = GetStartingPlayer();
    while (GameInfo.PlayerStates[FirstPlayer].bSkipped) {
        FirstPlayer = GetNextPlayer(FirstPlayer);
    }
    WallGameDeclarationStartingPlayer = FirstPlayer;
    NextPickPlayer = FirstPlayer;

    CheckWallGameAutoDeclaration();
}

void CommonMahjong::CheckWallGameAutoDeclaration() {
    if (Parent.Options.bDisqualifiedForceNoTen &&
        GameInfo.PlayerStates[NextPickPlayer].bDisqualified) {
        HandleWallGameDeclaration(NextPickPlayer, {.Type = TranscriptEventType::WallGameDeclaration,
                                                   .Player = NextPickPlayer,
                                                   .Data = {0}});
    } else if (Parent.Options.bAutoDetermineTenPai ||
               (Parent.Options.bRiichiForceTenPai &&
                GameInfo.PlayerStates[NextPickPlayer].bRiichi)) {
        HandleWallGameDeclaration(
            NextPickPlayer,
            {.Type = TranscriptEventType::WallGameDeclaration,
             .Player = NextPickPlayer,
             .Data = {static_cast<int32>(WinMatch->IsTenPaiAtWallGame(NextPickPlayer))}});
    }
}

bool CommonMahjong::HandleCall(int32 Player, FTranscriptEvent Event) {
    // If we are waiting before a discard (as opposed to after one), all calls are executed
    // immediately
    if (NextDiscardPlayer != -1) {
        if (PendingDelayedCall) {
            return false;
        }
        if (ValidateCall(Event)) {
            ExecuteCall(std::move(Event), false);
            ResetPendingCalls();
        }
        return true;
    }

    int32 Priority = -1;
    for (std::size_t i = 0; i < PendingCalls.size(); ++i) {
        if (Priority == -1 && std::find(PendingCalls[i].Calls.begin(), PendingCalls[i].Calls.end(),
                                        std::pair{Player, static_cast<CallType>(Event.Data[0])}) !=
                                  PendingCalls[i].Calls.end()) {
            Priority = i;
        }
        std::erase_if(PendingCalls[i].Calls, [Player](const std::pair<int32, CallType>& Call) {
            return Call.first == Player;
        });
        if (PendingCalls[i].Calls.empty() && PendingCallEvents[i].empty()) {
            PendingCalls.erase(PendingCalls.begin() + i);
            PendingCallEvents.erase(PendingCallEvents.begin() + i);
            --i;
        }
    }

    // Not an allowed call at all
    if (Priority == -1 || !ValidateCall(Event)) {
        return false;
    }

    if (PendingCallEvents[Priority].empty() || PendingCalls[Priority].bAllowSimultaneous) {
        PendingCallEvents[Priority].emplace_back(std::move(Event));
    }
    if (Priority == 0 &&
        (!PendingCalls[Priority].bAllowSimultaneous || PendingCalls[Priority].Calls.empty())) {
        for (auto& It : PendingCallEvents[0]) {
            ExecuteCall(std::move(It), false);
        }
        ResetPendingCalls();
    }
    return true;
}

void CommonMahjong::HandlePass(int32 Player) {
    for (int32 i = 0; i < static_cast<int32>(PendingCalls.size()); ++i) {
        std::erase_if(PendingCalls[i].Calls, [Player](const std::pair<int32, CallType>& Call) {
            return Call.first == Player;
        });
        if (PendingCalls[i].Calls.empty() && PendingCallEvents[i].empty()) {
            PendingCalls.erase(PendingCalls.begin() + i);
            PendingCallEvents.erase(PendingCallEvents.begin() + i);
            --i;
        }
    }

    if (!PendingCallEvents[0].empty() &&
        (!PendingCalls[0].bAllowSimultaneous || PendingCalls[0].Calls.empty())) {
        for (auto& Event : PendingCallEvents[0]) {
            ExecuteCall(std::move(Event), false);
        }
        ResetPendingCalls();
    }
}

void CommonMahjong::ResetPendingCalls() {
    // Priorities and stuff only apply to calls after a discard
    if (NextPickPlayer == -1 || State != GameState::Playing) {
        PendingCalls.clear();
        PendingCallEvents.clear();
    } else {
        PendingCalls = GetAllowedCalls();
        PendingCallEvents.clear();
        PendingCallEvents.resize(PendingCalls.size());
    }

    for (const auto& Calls : PendingCalls) {
        for (const auto& Call : Calls.Calls) {
            SPDLOG_INFO("Pending call player={} type={}", Call.first,
                        static_cast<int32>(Call.second));
        }
    }
}

bool CommonMahjong::HandleWallGameDeclaration(int32 Player, FTranscriptEvent Event) {
    if (Player != NextPickPlayer) {
        return false;
    }

    if (Event.Data[0] == 1 && !WinMatch->IsTenPaiAtWallGame(Player)) {
        return false;
    }
    if (Event.Data[0] == 1) {
        TenPaiDeclarations.emplace_back(Player);
    }
    if (Parent.Options.bChonboIfRiichiDeclaresNoTen && Event.Data[0] == 0 &&
        GameInfo.PlayerStates[Player].bRiichi) {

        GameInfo.PlayerStates[Player].DelayedChonbo = ChonboReason::NoTenRiichi;
    }

    ApplyEvent(std::move(Event));

    if (GameInfo.PlayerStates[Player].DelayedChonbo != ChonboReason::None) {
        PlayerChonbo(Player, GameInfo.PlayerStates[Player].DelayedChonbo);
    }

    NextPickPlayer = GetNextPlayer(NextPickPlayer);
    if (NextPickPlayer == WallGameDeclarationStartingPlayer) {
        if (!CheckGameEnd()) {
            Parent.OnGameEnd({
                .Type = TranscriptEventType::GameEnd,
                .Data = {static_cast<int32>(GameEndReason::WallGame)},
                .ScoreChanges = WinMatch->GetWallGameScoreChanges(TenPaiDeclarations),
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
    for (const auto& [Type, Ordering, Call] : Calls) {
        if (PendingDelayedCall && !Call->HasPriorityOverDelayExecution()) {
            continue;
        }
        if (Ordering == CallOrdering::BeforeDiscard) {
            continue;
        }
        if (Ordering == CallOrdering::NextSeatOnly) {
            if (Call->CheckCall(NextPickPlayer, SortedHands[NextPickPlayer])) {
                Out.emplace_back(
                    AllowedCalls{.Calls = {{NextPickPlayer, Type}}, .bAllowSimultaneous = false});
            }
        } else if (Ordering == CallOrdering::NearestSeatFirst) {
            int32 Player = NextPickPlayer;
            do {
                if (Call->CheckCall(Player, SortedHands[Player])) {
                    Out.emplace_back(
                        AllowedCalls{.Calls = {{Player, Type}}, .bAllowSimultaneous = false});
                }
                Player = GetNextPlayer(Player);
            } while (Player != NextPickPlayer);
        } else {
            AllowedCalls It{.bAllowSimultaneous = Ordering == CallOrdering::AllowSimultaneous};
            int32 Player = NextPickPlayer;
            do {
                if (Call->CheckCall(Player, SortedHands[Player])) {
                    It.Calls.emplace_back(Player, Type);
                }
                Player = GetNextPlayer(Player);
            } while (Player != NextPickPlayer);
            if (!It.Calls.empty()) {
                Out.emplace_back(std::move(It));
            }
        }
    }
    return Out;
}

bool CommonMahjong::ValidateCall(const FTranscriptEvent& Event) const {
    if (Event.Data.size() < 1) {
        return false;
    }
    for (const auto& [Type, _, Call] : Calls) {
        if (Type == static_cast<CallType>(Event.Data[0])) {
            return Call->ValidateCall(Event);
        }
    }
    return false;
}

void CommonMahjong::ExecuteCall(FTranscriptEvent Event, bool bIsSecondPhase) {
    for (auto& [Type, _, Call] : Calls) {
        if (Type == static_cast<CallType>(Event.Data[0])) {
            if (bIsSecondPhase) {
                Call->ExecuteCallSecondPhase(*this, Event);
            } else {
                if (Call->ShouldDelayExecution()) {
                    PendingDelayedCall = Event;
                    bPendingDelayedCallCancelIfRon = Call->IsCancelIfRon();
                    Event.Type = TranscriptEventType::CallFirstPhase;
                } else if (PendingDelayedCall && bPendingDelayedCallCancelIfRon) {
                    PendingDelayedCall = {};
                }
                Call->ExecuteCall(*this, std::move(Event));
            }
            return;
        }
    }
}

void CommonMahjong::AddPendingWin(FTranscriptEvent Event) {
    PendingWins.emplace_back(std::move(Event));
}

void CommonMahjong::PlayerChonbo(int32 Player, ChonboReason Reason) {
    GameInfo.PlayerPersistentStates[Player].Chonbo += 1;
    ApplyEvent(
        {
            .Type = TranscriptEventType::Chonbo,
            .Player = Player,
            .Data = {static_cast<int32>(Reason)},
            .ScoreChanges = WinMatch->GetChonboScoreChanges(Player),
        },
        {}, true);

    if (Parent.Options.bChonboResultsInDisqualification) {
        GameInfo.PlayerStates[Player].bDisqualified = true;
    }
}

void CommonMahjong::ProcessPendingWins() {
    if (PendingWins.size() > 1) {
        std::sort(PendingWins.begin(), PendingWins.end(),
                  [this](const FTranscriptEvent& A, const FTranscriptEvent& B) {
                      if (Parent.Options.WinOrdering ==
                          CommonMahjongOptions::WinOrdering::OyaFirst) {
                          return GameInfo.CommonData.PlayerSeats[A.Player] <
                                 GameInfo.CommonData.PlayerSeats[B.Player];
                      }

                      int32 CurPlayer = NextPickPlayer;
                      while (true) {
                          if (CurPlayer == A.Player) {
                              return Parent.Options.WinOrdering ==
                                     CommonMahjongOptions::WinOrdering::NextSeatFirst;
                          } else if (CurPlayer == B.Player) {
                              return Parent.Options.WinOrdering ==
                                     CommonMahjongOptions::WinOrdering::LastSeatFirst;
                          }
                          CurPlayer = GetNextPlayer(CurPlayer);
                      }
                  });
    }

    std::vector<std::pair<FTranscriptEvent, std::variant<ChonboReason, WinningCombination>>> Wins;
    int32 CountRealWins = 0;
    std::size_t Idx = 0;
    for (; Idx < PendingWins.size(); ++Idx) {
        if (CountRealWins >= Parent.Options.MaxNumProcessedValidWinners) {
            break;
        }

        const auto& Event = PendingWins[Idx];

        const bool bAutoChonbo = Event.Data[0] == static_cast<int32>(CallType::Ron)
                                     ? WinMatch->IsRonAutomaticChonbo(Event.Player)
                                     : WinMatch->IsTsumoAutomaticChonbo(Event.Player);
        if (bAutoChonbo) {
            Wins.emplace_back(Event, ChonboReason::HuriTen);
            continue;
        }

        auto Win = WinMatch->ScoreWin(Event.Player);
        if (Win) {
            ++CountRealWins;
            Wins.emplace_back(Event, std::move(*Win));
        } else {
            Wins.emplace_back(Event, ChonboReason::InvalidWin);
        }
    }

    if (Parent.Options.bSendAllWinDeclarations) {
        for (auto& Event : PendingWins) {
            ApplyEvent(std::move(Event));
        }
    } else {
        for (std::size_t i = 0; i < Idx; ++i) {
            ApplyEvent(std::move(PendingWins[i]));
        }
    }
    PendingWins.clear();

    const auto Option = CountRealWins >= 3
                            ? Parent.Options.TripleRon
                            : (CountRealWins >= 2 ? Parent.Options.DoubleRon
                                                  : CommonMahjongOptions::MultiRonOption::AllowAll);

    if (Option == CommonMahjongOptions::MultiRonOption::NoGame) {
        Parent.OnGameEnd({
            .Type = TranscriptEventType::GameEnd,
            .Data = {static_cast<int32>(GameEndReason::MultiRon)},
        });
        return;
    }

    const int32 MaxAllowed =
        Option == CommonMahjongOptions::MultiRonOption::AllowAll ? CountRealWins : 1;
    int32 CountWinsHandled = 0;
    const int32 OldRepeatCount = GameInfo.CommonData.GameRepeatIndex;
    for (const auto& [Event, WinChonbo] : Wins) {
        if (const auto* Win = std::get_if<WinningCombination>(&WinChonbo)) {
            if (CountWinsHandled >= MaxAllowed) {
                continue;
            }

            WinSnapshot.emplace_back(GameInfo, Transcript.size());
            ApplyEvent(
                {
                    .Type = TranscriptEventType::Win,
                    .Player = Event.Player,
                    .ScoreChanges = WinMatch->CalculateScoreChanges(Event, *Win),
                },
                {}, true);
            if (Parent.Options.bRepeatGameFeeOnlyOnFirstRon) {
                GameInfo.CommonData.GameRepeatIndex = 0;
            }

            if (Parent.Options.bSkipWinners) {
                GameInfo.PlayerStates[Event.Player].bSkipped = true;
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
        ApplyEvent({
            .Type = TranscriptEventType::RevealUraDora,
            .Tiles = GameInfo.UraDoraIndicators,
        });
    }
    for (std::size_t i = 0; i < WinSnapshot.size(); ++i) {
        const auto& [WinGameInfo, EventIdx] = WinSnapshot[i];
        const int32 Player = Transcript[EventIdx].Player;
        ApplyEvent({
            .Type = TranscriptEventType::RevealWinSnapshot,
            .Player = Player,
            .Tiles = WinGameInfo.PlayerStates[Player].Hand.PureHand,
            .Data = {static_cast<int32>(i)},
        });
    }
}

void CommonMahjong::ApplyEvent(FTranscriptEvent ActualEvent,
                               std::optional<FTranscriptEvent> FilteredEvent, bool bApplyScore) {
    if (!bApplyScore) {
        ActualEvent.ScoreChanges.clear();
        if (FilteredEvent) {
            FilteredEvent->ScoreChanges.clear();
        }
    }

    for (std::size_t It = 0; It < GameInfo.PlayerStates.size(); ++It) {
        if (!FilteredEvent || static_cast<int32>(It) == ActualEvent.Player) {
            Parent.System.Server->SendEvent(static_cast<int32>(It), ActualEvent);
        } else {
            Parent.System.Server->SendEvent(static_cast<int32>(It), *FilteredEvent);
        }
    }

    RecordEventAndScore(std::move(ActualEvent));
}
