// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include <algorithm>
#include "Core/Calls/Call.h"
#include "Core/CommonMahjong.h"
#include "Core/SearchCombination.h"

CommonMahjong::CommonMahjong(const CommonMahjongOptions& InOptions, std::vector<FTile> InAllTiles,
                             std::vector<FTile> InTileWall)
    : Options(InOptions), WallTiles(std::move(InTileWall)), SeedSeq{Rng(), Rng(), Rng(), Rng()},
      Gen(SeedSeq) {
    AllTiles = std::move(InAllTiles);
    std::sort(AllTiles.begin(), AllTiles.end());
}

CommonMahjong::~CommonMahjong() = default;

bool CommonMahjong::ProcessInput(int32 Player, const FTranscriptEvent& Event) {
    if (Event.Player != Player) {
        return false;
    }

    bool result = false;
    switch (Event.Type) {
    case TranscriptEventType::Discard: {
        result = HandleDiscard(Player, Event);
        break;
    }
    case TranscriptEventType::Call: {
        result = HandleCall(Player, Event);
        break;
    }
    case TranscriptEventType::Pass: {
        HandlePass(Player);
        result = true;
        break;
    }
    default: {
        result = false;
        break;
    }
    }

    if (PendingCalls.empty() && NextPickPlayer != -1) {
        PlayerPick();
    }
    return result;
}

int32 CommonMahjong::GetNextPlayer(int32 Player) const {
    bool bHasNonSkippedPlayer = false;
    for (const auto& PlayerState : GameInfo.PlayerStates) {
        if (!PlayerState.bSkipped) {
            bHasNonSkippedPlayer = true;
        }
    }
    assert(bHasNonSkippedPlayer);

    do {
        const int32 NextPickSeat =
            (GameInfo.CommonData.PlayerSeats[Player] + 1) % GameInfo.PlayerStates.size();
        Player = std::find(GameInfo.CommonData.PlayerSeats.begin(),
                           GameInfo.CommonData.PlayerSeats.end(), NextPickSeat) -
                 GameInfo.CommonData.PlayerSeats.begin();
    } while (GameInfo.PlayerStates[Player].bSkipped);
    return Player;
}

bool CommonMahjong::HandleDiscard(int32 Player, const FTranscriptEvent& Event) {
    if (NextDiscardPlayer != Player || !CanDiscardNumTiles(Event.Tiles.size())) {
        return false;
    }
    // Data is supposed to contain tile orientations
    if (Event.Data.size() != Event.Tiles.size()) {
        return false;
    }

    if (Event.bIsLastPickedTile) {
        const auto& LastPickedTiles = GetLastPickedTiles();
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
    if (!Event.bIsLastPickedTile &&
        std::find(NewHand.begin(), NewHand.end(), Event.Tiles.back()) == NewHand.end()) {
        return false;
    }
    if (!ValidateDiscards(Player, Event.Tiles)) {
        return false;
    }
    GameInfo.PlayerStates[Player].Hand.PureHand = std::move(NewHand);

    std::vector<TileOrientation> TileOrientations(Event.Data.size());
    std::transform(Event.Data.begin(), Event.Data.end(), TileOrientations.begin(),
                   [](int32 Value) { return static_cast<TileOrientation>(Value); });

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
    ApplyEvent(Event, FilteredEvent);

    ResetPendingCalls();
    NextDiscardPlayer = -1;
    NextPickPlayer = GetNextPlayer(Player);
    NextPickNumTiles = GetPickNumTiles();
    bNextPickFromBack = false;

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
    const int32 NumTiles =
        std::min(NextPickNumTiles, static_cast<int32>(WallData.size()) - GameInfo.WallIndex);

    std::vector<FTile> Tiles;
    Tiles.reserve(NumTiles);
    for (int32 i = 0; i < NumTiles; ++i) {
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
    ApplyEvent(std::move(PickEvent), FilteredEvent);

    ResetPendingCalls();
    NextDiscardPlayer = NextPickPlayer;
    NextPickPlayer = -1;
}

bool CommonMahjong::HandleCall(int32 Player, const FTranscriptEvent& Event) {
    // If we are waiting before a discard (as opposed to after one), all calls are executed
    // immediately
    if (NextPickPlayer == -1) {
        if (ValidateCall(Event)) {
            ExecuteCall(Event);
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
    }

    // Not an allowed call at all
    if (Priority == -1 || !ValidateCall(Event)) {
        return false;
    }

    if (PendingCallEvents[Priority].empty() || PendingCalls[Priority].bAllowSimultaneous) {
        PendingCallEvents[Priority].emplace_back(Event);
    }
    if (Priority == 0 &&
        (!PendingCalls[Priority].bAllowSimultaneous || PendingCalls[Priority].Calls.empty())) {
        for (const auto& It : PendingCallEvents[0]) {
            ExecuteCall(It);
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

    if (PendingCalls.empty()) {
        if (NextPickPlayer != -1) {
            PlayerPick();
        }
    } else if (!PendingCallEvents[0].empty() &&
               (!PendingCalls[0].bAllowSimultaneous || PendingCalls[0].Calls.empty())) {
        for (const auto& Event : PendingCallEvents[0]) {
            ExecuteCall(Event);
        }
        ResetPendingCalls();
    }
}

void CommonMahjong::ResetPendingCalls() {
    // Priorities and stuff only apply to calls after a discard
    if (NextPickPlayer == -1) {
        PendingCalls.clear();
        PendingCallEvents.clear();
    } else {
        PendingCalls = GetAllowedCalls();
        PendingCallEvents.clear();
        PendingCallEvents.resize(PendingCalls.size());
    }
}

void CommonMahjong::GameEnd(const FTranscriptEvent& Event) {
    ApplyEvent(Event);
    MatchTranscript.emplace_back(FGameTranscript{
        .CommonData = GameInfo.CommonData,
        .Transcript = std::move(Transcript),
    });

    NextPickPlayer = NextDiscardPlayer = -1;
    NextPickNumTiles = -1;
    bNextPickFromBack = false;

    PendingCalls.clear();
    PendingCallEvents.clear();

    for (auto& State : GameInfo.PlayerStates) {
        State = {};
    }
}

void CommonMahjong::NewGame() {
    // Reshuffle the wall
    WallData = WallTiles;
    GameInfo.WallIndex = GameInfo.WallIndexBack = 0;
    std::uniform_int_distribution<std::size_t> Dist(0, WallData.size() - 1);
    for (std::size_t i = 0; i < WallData.size(); ++i) {
        std::size_t j = Dist(Gen);
        if (i != j) {
            std::swap(WallData[i], WallData[j]);
        }
    }

    const int32 StartingPlayer = GetStartingPlayer();
    NextPickPlayer = StartingPlayer;
    bNextPickFromBack = false;
    do {
        const int32 Player = NextPickPlayer;
        NextPickNumTiles = GetStartingHandSize(Player);
        PlayerPick();
        NextPickPlayer = GetNextPlayer(Player);
    } while (NextPickPlayer != StartingPlayer);

    NextPickNumTiles = GetPickNumTiles();

    // Start the game with a pick
    PlayerPick();
}

void CommonMahjong::StartMatch() {
    NewGame();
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
            Out.emplace_back(std::move(It));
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

void CommonMahjong::ExecuteCall(const FTranscriptEvent& Event) {
    for (auto& [Type, _, Call] : Calls) {
        if (Type == static_cast<CallType>(Event.Data[0])) {
            Call->ExecuteCall(*this, Event);
            return;
        }
    }
}

void CommonMahjong::OnWinningHand(int32 Player, std::vector<int32> ScoreChanges) {
    ApplyEvent({
        .Type = TranscriptEventType::Win,
        .Player = Player,
        .ScoreChanges = std::move(ScoreChanges),
    });

    if (Options.bSkipWinners) {
        GameInfo.PlayerStates[Player].bSkipped = true;
    }
    CheckGameEnd();
}

void CommonMahjong::OnChonbo(int32 Player, std::vector<int32> ScoreChanges) {
    GameInfo.PlayerPersistentStates[Player].Chonbo += 1;
    ApplyEvent({
        .Type = TranscriptEventType::Chonbo,
        .Player = Player,
        .ScoreChanges = std::move(ScoreChanges),
    });

    if (Options.bChonboResultsInDisqualification) {
        GameInfo.PlayerStates[Player].bDisqualified = true;
    }
    CheckGameEnd();
}

void CommonMahjong::CheckGameEnd() {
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
    if (NumSkippedPlayers >= Options.NumSkippedPlayersToEndGame) {
        GameEnd(FTranscriptEvent{
            .Type = TranscriptEventType::NewGame,
            .Data = {static_cast<int32>(NewGameReason::Normal)},
        });
    } else if (NumDisqualifiedPlayers >= Options.NumDisqualifiedPlayersToEndGame) {
        GameEnd(FTranscriptEvent{
            .Type = TranscriptEventType::NewGame,
            .Data = {static_cast<int32>(NewGameReason::FourChonbo)},
        });
    }
}

void CommonMahjong::ApplyEvent(FTranscriptEvent ActualEvent,
                               const std::optional<FTranscriptEvent>& FilteredEvent,
                               bool bAddRemainderToRiichi) {
    int32 TotalScore = 0;
    for (std::size_t It = 0; It < GameInfo.PlayerStates.size(); ++It) {
        GameInfo.PlayerPersistentStates[It].Score += ActualEvent.ScoreChanges[It];
        TotalScore += ActualEvent.ScoreChanges[It];
        if (!FilteredEvent || static_cast<int32>(It) == ActualEvent.Player) {
            Server->SendEvent(static_cast<int32>(It), ActualEvent);
        } else {
            Server->SendEvent(static_cast<int32>(It), *FilteredEvent);
        }
    }

    Transcript.emplace_back(std::move(ActualEvent));
    if (bAddRemainderToRiichi) {
        GameInfo.CommonData.RiichiAmount -= TotalScore;
    }
}
