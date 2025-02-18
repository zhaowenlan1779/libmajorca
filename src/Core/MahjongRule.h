// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <cassert>
#include <map>
#include <memory>
#include <string_view>
#include <vector>
#include "Core/Common.h"

enum class TileSuit : uint8 {
    Characters,
    Bamboos,
    Dots,
    Symbols,
    Flower,
    Wild,
};

constexpr bool IsSuitValid(TileSuit Suit) {
    return static_cast<uint8>(Suit) <= static_cast<uint8>(TileSuit::Wild);
}

enum class TileType : uint8 {
    Normal,
    // With regard to rules that use transparent tiles
    Transparent,
    _, // Deleted
    // With repsect to Riichi
    Aka,
    AkaTransparent,
    WildAssigned,
    WildAssignedAka,
    WildAssignedTransparent,
    WildAssignedAkaTransparent,
};

constexpr bool IsTransparent(TileType Type) {
    return Type == TileType::Transparent || Type == TileType::AkaTransparent ||
           Type == TileType::WildAssignedTransparent ||
           Type == TileType::WildAssignedAkaTransparent;
}

constexpr bool IsAka(TileType Type) {
    return Type == TileType::Aka || Type == TileType::AkaTransparent ||
           Type == TileType::WildAssignedAka || Type == TileType::WildAssignedAkaTransparent;
}

constexpr bool IsWildAssigned(TileType Type) {
    return Type == TileType::WildAssigned || Type == TileType::WildAssignedTransparent ||
           Type == TileType::WildAssignedAka || Type == TileType::WildAssignedAkaTransparent;
}

constexpr TileType ToWildAssignedType(TileType Type) {
    switch (Type) {
    case TileType::Normal:
        return TileType::WildAssigned;
    case TileType::Transparent:
        return TileType::WildAssignedTransparent;
    case TileType::Aka:
        return TileType::WildAssignedAka;
    case TileType::AkaTransparent:
        return TileType::WildAssignedAkaTransparent;
    default:
        assert(false);
        return TileType::WildAssigned;
    }
}

struct FTile {
    TileSuit Suit{};

    // Rank of 0 indicates unknown tile; rank of -1 indicates wild tile
    int32 Rank = 0;
    TileType Type = TileType::Normal;

    auto operator<=>(const FTile& other) const = default;

    std::string ToString() const;
};

constexpr bool IsSameSuitRank(const FTile& A, const FTile& B) {
    return A.Suit == B.Suit && A.Rank == B.Rank;
}

struct TileComparatorSuitRank {
    bool operator()(const FTile& A, const FTile& B) const {
        if (A.Suit < B.Suit) {
            return true;
        }
        if (A.Suit > B.Suit) {
            return false;
        }
        if (A.Rank < B.Rank) {
            return true;
        }
        return false;
    }
};

std::vector<FTile> ParseTilesSpec(std::string_view Spec);

// Does not check if the target tile actually exists
constexpr bool CanRepresent(const FTile& RealTile, const FTile& TargetTile) {
    if (RealTile.Suit != TileSuit::Wild && RealTile.Suit != TargetTile.Suit) {
        return false;
    }
    if (RealTile.Rank == TargetTile.Rank) {
        return true;
    }
    if (RealTile.Rank == -1 &&
        (TargetTile.Suit == TileSuit::Characters || TargetTile.Suit == TileSuit::Bamboos ||
         TargetTile.Suit == TileSuit::Dots)) {
        return true;
    }
    return false;
}

enum class ExposureType : uint8 {
    Chow,
    Pung,
    OpenKong,
    SemiOpenKong,
    ConcealedKong,
    Quint,
    Sextet,
    Flowers,
    None,
    Win,
};

struct FExposure {
    ExposureType Type;
    std::vector<FTile> Tiles;

    // Tiles before wilds have been assigned
    std::vector<FTile> OriginalTiles;

    // Which tile of the tiles is called from another player.
    int32 CalledTileIndex = -1;
    int32 FromPlayer = -1;
};

struct FHand {
    std::vector<FTile> PureHand;
    std::vector<FExposure> Exposures;
};

struct FPattern {
    int32 PatternId = -1;
    int32 BaseScore = 0;
    bool bIsWholeHand = false;
};

struct FTileWall {
    int32 TotalNumTiles = 0;

    int32 NumTilesRemaining = 0;

    // Index, tile
    // Index in terms of col; each col has 2 tiles. Only the top tile may be shown
    std::map<int32, FTile> ShownTiles;
};

enum class TileOrientation : uint8 {
    Normal,
    UpsideDown,
    Sideways,
    Concealed,
    SidewaysConcealed,
    Taken,
};

constexpr bool IsSideways(TileOrientation Orientation) {
    return Orientation == TileOrientation::Sideways ||
           Orientation == TileOrientation::SidewaysConcealed;
}

constexpr bool IsConcealed(TileOrientation Orientation) {
    return Orientation == TileOrientation::Concealed ||
           Orientation == TileOrientation::SidewaysConcealed;
}

struct FDiscards {
    std::vector<FTile> Tiles;
    std::vector<TileOrientation> TileOrientations;
};

struct FPlayerPersistentState {
    int32 Score{};
    int32 Chonbo{};
};

enum class ChonboReason : uint8 {
    None,
    InvalidWin,
    HuriTen,
    HuriTenRiichi,
    NoTenRiichi,
};

struct FPlayerInfo {
    FHand Hand;
    FDiscards Discards;
    bool bRiichi = false;
    int32 ExcludeSuit = -1;
    bool bSkipped = false;
    bool bDisqualified = false;
    int32 WinMultiplier = 1;
    ChonboReason DelayedChonbo{};
};

struct FGameCommonData {
    // East 1: Set 1 Game 1
    int32 SetIndex = 1;
    int32 GameIndex = 1;
    int32 GameRepeatIndex = 0;

    // Advances regardless of repeat games.
    int32 TotalGameIndex = 1;

    int32 RiichiAmount = 0;
    std::vector<int32> PlayerSeats;
};

struct FGameInfo {
    FGameCommonData CommonData;
    int32 WallCutPosition = 0;
    int32 TotalNumTiles = 136;
    int32 TotalRetainTiles = 14;
    int32 WallIndex = 0;
    int32 WallIndexBack = 0;
    std::vector<FTile> DoraIndicators;
    std::vector<FPlayerPersistentState> PlayerPersistentStates;
    std::vector<FPlayerInfo> PlayerStates;

    int32 GetNumRemainingTiles() const {
        return TotalNumTiles - TotalRetainTiles - WallIndex - WallIndexBack;
    }
};

enum class CallType : uint8 {
    None,
    Chow,
    Pung,
    OpenKong,
    Quint,
    Sextet,
    SemiOpenKong,
    ConcealedKong,
    Riichi,
    Ron,
    Tsumo,
    // A no-game declaration that is made by a player as opposed to automatic
    DeclareNoGame,
    Flower,
    JokerExchange,
    DeadHand,
};

enum class NewGameReason : uint8 {
    Normal,
    WallGame,
    NineNine,
    FourWinds,
    FourKongs,
    FourRiichi,
    Chonbo,
    MultiRon,
};

enum class TranscriptEventType : uint8 {
    None,
    // Action & Event
    Discard,
    Call,
    WallGameDeclaration,
    OyaOption,
    CharlestonDiscard,
    CharlestonOption,

    // Action only
    Pass,

    // Event only
    Pick,
    Win,
    Chonbo,
    GameStart,
    WallGame,
    GameEnd,
    CharlestonPick,
};

struct FTranscriptEvent {
    TranscriptEventType Type;
    int32 Player = -1;
    std::vector<FTile> Tiles;
    std::vector<int32> Data;
    std::vector<int32> ScoreChanges;
    bool bIsLastPickedTile = false;
};

struct FGameTranscript {
    FGameCommonData CommonData;
    std::vector<FTranscriptEvent> Transcript;
};

class MahjongBackend {
public:
    virtual ~MahjongBackend() {}

    virtual void StartMatch() = 0;

    // Processes a player's action, represented as an event (sometimes with incomplete fields).
    // Returns true if successful, false otherwise.
    virtual bool ProcessInput(int32 Player, const FTranscriptEvent& Event) = 0;
};

class MahjongPlayer {
public:
    virtual ~MahjongPlayer() {}

    virtual void ProcessEvent(const FTranscriptEvent& Event) = 0;
};

class MahjongFrontend {
public:
    virtual ~MahjongFrontend() {}

    virtual void ProcessEvent(const FTranscriptEvent& Event) = 0;

    enum class Command {
        None,
        ReadyForDiscard,
        ReadyForCall,
        ReadyForWallGameDeclaration,
        CancelReady,
    };
    virtual void ProcessCommand(Command Command) = 0;
};

class MahjongClient {
public:
    virtual ~MahjongClient() {}

    // Sends the local player's action, represented as an event (sometimes with incomplete fields),
    // to the server
    virtual void SendInput(const FTranscriptEvent& Event) = 0;
};

class MahjongServer {
public:
    virtual ~MahjongServer() {}

    virtual void SendEvent(int32 Player, const FTranscriptEvent& Event) = 0;
};

struct MahjongServerSystem {
    std::unique_ptr<MahjongServer> Server;
    std::unique_ptr<MahjongBackend> Backend;
};

struct MahjongClientSystem {
    std::unique_ptr<MahjongClient> Client;
    std::unique_ptr<MahjongPlayer> Player;
    std::unique_ptr<MahjongFrontend> Frontend;
    int32 SelfPlayerIdx = -1;
};

struct MahjongGameView {
    FGameInfo GameInfo;
    std::vector<FTranscriptEvent> Transcript;
    int32 NextPickPlayer = -1;
    int32 NextDiscardPlayer = -1;
    int32 NextPickNumTiles = -1;
    bool bNextPickFromBack = false;

    int32 GetNumRemainingTiles() const {
        return GameInfo.GetNumRemainingTiles();
    }

    std::vector<FTile> GetLastPickedTiles() const {
        if (Transcript.empty()) {
            return {};
        }
        const auto& Event = Transcript.back();
        if (Event.Type != TranscriptEventType::Pick) {
            return {};
        }
        return Event.Tiles;
    }

    void RecordEventAndScore(FTranscriptEvent Event);

    virtual ~MahjongGameView();

    virtual int32 GetStartingPlayer() const;
    virtual int32 GetNextPlayer(int32 Player) const;

    virtual const std::vector<FTile>& AllTiles() const = 0;
};

enum class CallOrdering {
    BeforeDiscard, // Cannot call after a discard
    NoOrdering,    // Earlier call first
    NextSeatOnly,
    NearestSeatFirst,
    AllowSimultaneous,
};

inline void RemoveTileFromUnknownPureHand(FHand& Hand, const FTile& Tile) {
    if (IsTransparent(Tile.Type)) {
        EraseSingle(Hand.PureHand, Tile);
    } else {
        // Remove one single unknown tile
        for (std::size_t i = 0; i < Hand.PureHand.size(); ++i) {
            if (Hand.PureHand[i].Rank == 0) {
                Hand.PureHand.erase(Hand.PureHand.begin() + i);
                break;
            }
        }
    }
}
