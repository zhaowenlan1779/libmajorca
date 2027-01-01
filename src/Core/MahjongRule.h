// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <cassert>
#include <map>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>
#include "Core/Common.h"

template <typename Enum>
constexpr bool IsValidEnumValue(int32 Value) {
    return Value >= 0 && Value < static_cast<int32>(Enum::Count);
}

enum class TileSuit : uint8 {
    Characters,
    Bamboos,
    Dots,
    Symbols,
    Flower,
    Wild,
    Count,
};

constexpr bool IsSuitValid(TileSuit Suit) {
    return IsValidEnumValue<TileSuit>(static_cast<int32>(Suit));
}

constexpr bool IsValidExposureSuit(int32 Value) {
    return IsValidEnumValue<TileSuit>(Value) && static_cast<TileSuit>(Value) != TileSuit::Wild;
}

constexpr bool IsNumberedSuit(TileSuit Suit) {
    return Suit == TileSuit::Characters || Suit == TileSuit::Bamboos || Suit == TileSuit::Dots;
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
    Virtual,
    Count,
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
    if (RealTile.Suit == TileSuit::Wild) {
        // Ww is unrestricted. A ranked wild such as 7w only matches numbered sevens.
        return RealTile.Rank == -1 ||
               (IsNumberedSuit(TargetTile.Suit) && RealTile.Rank == TargetTile.Rank);
    }
    return RealTile.Suit == TargetTile.Suit &&
           (RealTile.Rank == -1 || RealTile.Rank == TargetTile.Rank);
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

    int32 CountKongs() const;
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
    Count,
};

constexpr bool IsSideways(TileOrientation Orientation) {
    return Orientation == TileOrientation::Sideways ||
           Orientation == TileOrientation::SidewaysConcealed;
}

constexpr bool IsConcealed(TileOrientation Orientation) {
    return Orientation == TileOrientation::Concealed ||
           Orientation == TileOrientation::SidewaysConcealed;
}

constexpr bool IsValid(TileOrientation Orientation) {
    return IsValidEnumValue<TileOrientation>(static_cast<int32>(Orientation));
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
    IllegalDiscard,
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
    std::optional<bool> DeclaredTenPai;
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
    std::vector<FTile> UraDoraIndicators;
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
    Count,
};

constexpr bool IsKongCall(CallType Type) {
    return Type == CallType::OpenKong || Type == CallType::ConcealedKong ||
           Type == CallType::SemiOpenKong;
}

constexpr bool IsWinDeclaration(CallType Type) {
    return Type == CallType::Ron || Type == CallType::Tsumo;
}

enum class GameEndReason : uint8 {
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
    CharlestonDiscard,
    CharlestonOption,

    // Also an event during opening flower replacement, to advance the seat.
    Pass,

    // Action only (not on transcript)
    GameEndOk,

    // Event only
    Pick,
    CallFirstPhase,
    Win,
    Chonbo,
    GameStart,
    WallGame,
    GameEnd,
    CharlestonPick,
    RevealDora,
    RevealHand,

    // Full transcript only. Data contains the call type, Tiles may be withheld.
    CallAnnouncement,

    // Event only (not on transcript)
    RevealUraDora,
    RevealWinSnapshot,
    MatchEnd,
    DeclarePatterns, // Action only. Data lists pattern IDs. An empty list claims zero points.
    Count,
};

struct FTranscriptEvent {
    TranscriptEventType Type;
    int32 Player = -1;
    std::vector<FTile> Tiles;
    std::vector<int32> Data;
    std::vector<int32> ScoreChanges;
    bool bIsLastPickedTile = false;
    // Index in the filtered transcript of the pick, discard or kong that triggered a win.
    int32 WinSourceIndex = -1;
    bool bDisqualifiesPlayer = false;

    int32 CheckedWinSourceIndex(std::size_t NumPreviousEvents) const;
    bool operator==(const FTranscriptEvent& other) const;
};

struct FGameTranscript {
    FGameCommonData CommonData;
    std::vector<FTranscriptEvent> Transcript;
    std::vector<FTranscriptEvent> FullTranscript;
};

class MahjongBackend {
public:
    virtual ~MahjongBackend() {}

    virtual void StartMatch() = 0;

    // Processes a player's action, represented as an event (sometimes with incomplete fields).
    // Returns true if successful, false otherwise.
    virtual bool ProcessInput(int32 Player, FTranscriptEvent Event) = 0;
};

class MahjongPlayer {
public:
    virtual ~MahjongPlayer() {}

    virtual void ProcessEvent(FTranscriptEvent Event) = 0;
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
        ReadyForGameEnd,
        CancelReady,
        ReadyForExchange,
        ReadyForSuit,
        ReadyForPatterns,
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

enum class CallOrdering {
    BeforeDiscard, // Cannot call after a discard
    NoOrdering,    // Earlier call first
    NextSeatOnly,
    NearestSeatFirst,
    AllowSimultaneous,
};
