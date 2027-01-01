// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <array>
#include <ranges>
#include <unordered_map>
#include <spdlog/fmt/fmt.h>
#include <spdlog/spdlog.h>
#include "Core/Calls/Exposure.h"
#include "Core/CommonMahjongPlayer.h"
#include "Core/WinMatcher/MCRWinMatcher.h"
#include "Core/WinMatcher/Patterns/RiichiPatterns.h"
#include "Core/WinMatcher/WinMatcher.h"
#include "Frontend/CallName.h"
#include "Frontend/HandDisplay.h"
#include "FrontendCli/MahjongWidgets.h"

namespace {

constexpr int GetWidth(TileOrientation Orientation) {
    return IsSideways(Orientation) ? 6 : 4;
}

constexpr int GetHeight(TileOrientation Orientation) {
    return 3;
}

TileOrientation CombineOrientations(TileTableWindow::Orientation WindowOrien,
                                    TileOrientation TileOrien) {
    if (WindowOrien == TileTableWindow::Orientation::Normal) {
        return TileOrien;
    }

    static constexpr std::array<std::pair<TileOrientation, int>, 8> OrientationDegreesMap{{
        {TileOrientation::Normal, 0},
        {TileOrientation::UpsideDown, 180},
        {TileOrientation::Sideways, 90},
        {TileOrientation::Concealed, 0},
        {TileOrientation::SidewaysConcealed, 90},
        // Alternative mappings
        {TileOrientation::Concealed, 180},
        {TileOrientation::Sideways, 270},
        {TileOrientation::SidewaysConcealed, 270},
    }};
    int Degrees = std::find_if(OrientationDegreesMap.begin(), OrientationDegreesMap.end(),
                               [TileOrien](const auto& Pair) { return Pair.first == TileOrien; })
                      ->second;

    if (WindowOrien == TileTableWindow::Orientation::SidewaysFaceLeft) {
        Degrees += 90;
    } else if (WindowOrien == TileTableWindow::Orientation::SidewaysFaceRight) {
        Degrees += 270;
    } else if (WindowOrien == TileTableWindow::Orientation::UpsideDown) {
        Degrees += 180;
    }
    Degrees %= 360;
    const auto It = std::find_if(OrientationDegreesMap.begin(), OrientationDegreesMap.end(),
                                 [Degrees, TileOrien](const auto& Pair) {
                                     return IsConcealed(Pair.first) == IsConcealed(TileOrien) &&
                                            Pair.second == Degrees;
                                 });
    assert(It != OrientationDegreesMap.end());
    return It->first;
}

std::pair<int, int> GetTileTableSize(int MaxCol, int MaxRow, int MaxSideways,
                                     TileTableWindow::Orientation Orien) {
    const bool bIsSideways = Orien == TileTableWindow::Orientation::SidewaysFaceLeft ||
                             Orien == TileTableWindow::Orientation::SidewaysFaceRight;

    // Two neighboring tiles share a column and a row
    const int NormalTileWidth =
        bIsSideways ? GetHeight(TileOrientation::Sideways) : GetWidth(TileOrientation::Normal);
    const int SidewaysTileWidth =
        bIsSideways ? GetHeight(TileOrientation::Normal) : GetWidth(TileOrientation::Sideways);
    int Width = 1 + MaxCol * (NormalTileWidth - 1);
    Width += MaxSideways * std::max(SidewaysTileWidth - NormalTileWidth, 0);

    const int NormalTileHeight =
        bIsSideways ? GetWidth(TileOrientation::Sideways) : GetHeight(TileOrientation::Normal);
    const int Height = 1 + MaxRow * (NormalTileHeight - 1);

    if (bIsSideways) {
        return {Width, Height};
    } else {
        return {Height, Width};
    }
}

struct CharInfo {
    uint8_t bIsVerticalEdge : 1 = 0;
    uint8_t bIsHorizontalEdge : 1 = 0;
    uint8_t bIsUpperLeftCorner : 1 = 0;
    uint8_t bIsUpperRightCorner : 1 = 0;
    uint8_t bIsLowerLeftCorner : 1 = 0;
    uint8_t bIsLowerRightCorner : 1 = 0;
};

chtype GetCharacter(CharInfo Info) {
    static constexpr uint8_t Top = 1 << 0;
    static constexpr uint8_t Left = 1 << 1;
    static constexpr uint8_t Bottom = 1 << 2;
    static constexpr uint8_t Right = 1 << 3;

    uint8_t Mask = 0;
    if (Info.bIsVerticalEdge || Info.bIsLowerLeftCorner || Info.bIsLowerRightCorner) {
        Mask |= Top;
    }
    if (Info.bIsHorizontalEdge || Info.bIsLowerRightCorner || Info.bIsUpperRightCorner) {
        Mask |= Left;
    }
    if (Info.bIsVerticalEdge || Info.bIsUpperLeftCorner || Info.bIsUpperRightCorner) {
        Mask |= Bottom;
    }
    if (Info.bIsHorizontalEdge || Info.bIsLowerLeftCorner || Info.bIsUpperLeftCorner) {
        Mask |= Right;
    }

    static const std::map<uint8_t, chtype> CharacterMap{
        {Top | Bottom, ACS_VLINE},
        {Left | Right, ACS_HLINE},
        {Top | Right, ACS_LLCORNER},
        {Bottom | Right, ACS_ULCORNER},
        {Top | Left, ACS_LRCORNER},
        {Bottom | Left, ACS_URCORNER},
        {Top | Left | Right, ACS_BTEE},
        {Top | Left | Bottom, ACS_RTEE},
        {Top | Right | Bottom, ACS_LTEE},
        {Left | Right | Bottom, ACS_TTEE},
        {Top | Left | Bottom | Right, ACS_PLUS},
    };

    assert(CharacterMap.count(Mask));
    return CharacterMap.at(Mask);
}

constexpr std::array<std::tuple<TileSuit, int, int>, 3> SuitColors{{
    {TileSuit::Characters, ColorPairs::RED_BLACK, ColorPairs::RED_WHITE},
    {TileSuit::Bamboos, ColorPairs::GREEN_BLACK, ColorPairs::GREEN_WHITE},
    {TileSuit::Dots, ColorPairs::BLUE_BLACK, ColorPairs::BLUE_WHITE},
}};

struct BorderCharacters {
    WINDOW* Window;
    std::map<std::pair<int, int>, CharInfo> Val;

    ~BorderCharacters() {
        for (const auto& [Pos, Char] : Val) {
            mvwaddch(Window, Pos.first, Pos.second, GetCharacter(Char));
        }
    }
};

struct TileDrawInfo {
    int StartY;
    int StartX;
    FTile Tile;
    std::optional<FTile> OriginalTile;
    TileOrientation TileOrien;
    HighlightType Highlight;
};

std::vector<chtype> GetPrettyString(const std::vector<FTile>& Tiles,
                                    const std::vector<FTile>& OriginalTiles) {
    std::vector<chtype> Out;
    for (std::size_t i = 0; i < Tiles.size(); ++i) {
        const auto TileStr = Tiles[i].ToString();

        const bool bShouldNumberStandout =
            IsTransparent(Tiles[i].Type) || (!OriginalTiles.empty() && OriginalTiles[i].Rank == -1);
        const int NumberColor =
            bShouldNumberStandout
                ? (IsAka(Tiles[i].Type) ? ColorPairs::RED_WHITE : ColorPairs::BLACK_WHITE)
                : (IsAka(Tiles[i].Type) ? ColorPairs::RED_BLACK : ColorPairs::WHITE_BLACK);

        if (NumberColor != ColorPairs::WHITE_BLACK) {
            Out.emplace_back(TileStr[0] | NumberColor);
        } else {
            Out.emplace_back(TileStr[0]);
        }

        if (i == Tiles.size() - 1 || Tiles[i].Suit != Tiles[i + 1].Suit ||
            (!OriginalTiles.empty() && OriginalTiles[i].Suit != OriginalTiles[i + 1].Suit)) {
            const bool bShouldSuitStandout =
                Tiles.size() <= 1 &&
                (IsTransparent(Tiles[i].Type) ||
                 (!OriginalTiles.empty() && OriginalTiles[i].Suit == TileSuit::Wild));
            int SuitColor = bShouldSuitStandout ? ColorPairs::BLACK_WHITE : ColorPairs::WHITE_BLACK;
            for (const auto& [Suit, Color, ColorReverse] : SuitColors) {
                if (Suit == Tiles[i].Suit) {
                    SuitColor = bShouldSuitStandout ? ColorReverse : Color;
                    break;
                }
            }
            if (SuitColor != ColorPairs::WHITE_BLACK) {
                Out.emplace_back(TileStr[1] | SuitColor);
            } else {
                Out.emplace_back(TileStr[1]);
            }
        }
    }
    return Out;
}

// Borders are painted onto the temporary BorderCharacters buffer, while contents are drawn
// directly to the window
void DrawTile(WINDOW* Window, BorderCharacters& BorderCharacters, const TileDrawInfo& Info) {
    const auto& [StartY, StartX, Tile, OriginalTile, TileOrien, Highlight] = Info;

    // Paint the borders
    const int Width = GetWidth(TileOrien);
    const int Height = GetHeight(TileOrien);

    BorderCharacters.Val[{StartY, StartX}].bIsUpperLeftCorner = true;
    BorderCharacters.Val[{StartY + Height - 1, StartX}].bIsLowerLeftCorner = true;
    BorderCharacters.Val[{StartY, StartX + Width - 1}].bIsUpperRightCorner = true;
    BorderCharacters.Val[{StartY + Height - 1, StartX + Width - 1}].bIsLowerRightCorner = true;
    for (int CurX : {StartX, StartX + Width - 1}) {
        for (int CurY = StartY + 1; CurY < StartY + Height - 1; ++CurY) {
            BorderCharacters.Val[{CurY, CurX}].bIsVerticalEdge = true;
        }
    }
    for (int CurY : {StartY, StartY + Height - 1}) {
        for (int CurX = StartX + 1; CurX < StartX + Width - 1; ++CurX) {
            BorderCharacters.Val[{CurY, CurX}].bIsHorizontalEdge = true;
        }
    }

    if (Tile.Rank == 0 || IsConcealed(TileOrien)) {
        return;
    }

    if (IsSideways(TileOrien)) {
        wmove(Window, StartY + 1, StartX + 2);
    } else {
        wmove(Window, StartY + 1, StartX + 1);
    }
    const auto PrettyString = GetPrettyString(
        {Tile}, OriginalTile ? std::vector<FTile>{*OriginalTile} : std::vector<FTile>{});
    waddchnstr(Window, PrettyString.data(), PrettyString.size());
}

int GetAttributes(int ExistingAttributes, HighlightType Type) {
    // If we already have a background, do not override
    if (ExistingAttributes & (A_DIM | A_BLINK)) {
        return ExistingAttributes;
    }
    short Fg = 0, Bg = 0;
    if (ExistingAttributes & A_COLOR) {
        if (pair_content(PAIR_NUMBER(ExistingAttributes & A_COLOR), &Fg, &Bg) != ERR) {
            if (Bg != 0 && Bg != COLOR_BLACK) {
                return ExistingAttributes;
            }
        }
    }

    static const std::unordered_map<short, int> ColorMap{
        {0, ColorPairs::BLACK_YELLOW},           {COLOR_WHITE, ColorPairs::BLACK_YELLOW},
        {COLOR_RED, ColorPairs::RED_YELLOW},     {COLOR_BLUE, ColorPairs::BLUE_YELLOW},
        {COLOR_GREEN, ColorPairs::GREEN_YELLOW},
    };
    const int Color = ColorMap.count(Fg) ? ColorMap.at(Fg) : 0;
    switch (Type) {
    case HighlightType::Normal:
        return ExistingAttributes;
    case HighlightType::Active:
        ExistingAttributes &= ~A_COLOR;
#ifdef _WIN32
        // On Windows Terminal somehow A_DIM uses bright color for the background
        return ExistingAttributes | A_DIM | Color;
#else
        // This is supposed (?) to make background bright?
        // TODO: Check if this is correct
        return ExistingAttributes | A_BLINK | Color;
#endif
    case HighlightType::Selected:
        ExistingAttributes &= ~A_COLOR;
        return ExistingAttributes | Color;
    case HighlightType::Disabled:
#ifdef _WIN32
        return ExistingAttributes | A_DIM;
#else
        return ExistingAttributes | A_BLINK;
#endif
    default:
        assert(false);
        return 0;
    }
}

void HighlightTile(WINDOW* Window, const TileDrawInfo& Info) {
    const auto& [StartY, StartX, Tile, OriginalTile, TileOrien, Highlight] = Info;

    if (Highlight == HighlightType::Normal) {
        return;
    }

    const int Width = GetWidth(TileOrien);
    const int Height = GetHeight(TileOrien);
    for (int CurY = StartY; CurY < StartY + Height; ++CurY) {
        for (int CurX = StartX; CurX < StartX + Width; ++CurX) {
            auto Char = mvwinch(Window, CurY, CurX);
            Char = (Char & (~A_ATTRIBUTES)) | GetAttributes(Char & A_ATTRIBUTES, Highlight);
            waddch(Window, Char);
        }
    }
}

constexpr TileTableWindow::Orientation GetOrientation(int32 SelfDisplayPosition) {
    switch (SelfDisplayPosition) {
    case 0:
        return TileTableWindow::Orientation::Normal;
    case 1:
        return TileTableWindow::Orientation::SidewaysFaceLeft;
    case 2:
        return TileTableWindow::Orientation::UpsideDown;
    case 3:
        return TileTableWindow::Orientation::SidewaysFaceRight;
    default:
        assert(false);
        return TileTableWindow::Orientation::Normal;
    }
}

void DrawAndHighlightTiles(WINDOW* Window, const std::vector<TileDrawInfo>& Tiles) {
    std::array<std::vector<TileDrawInfo>, static_cast<std::size_t>(HighlightType::Count)>
        Highlights;
    {
        BorderCharacters Border{Window};
        for (const auto& Tile : Tiles) {
            DrawTile(Window, Border, Tile);
            if (Tile.Highlight != HighlightType::Normal) {
                Highlights[static_cast<std::size_t>(Tile.Highlight)].emplace_back(Tile);
            }
        }
    }

    // Earlier highlights have priority since highlight will not override color / attributes
    for (const auto& HighlightTiles : Highlights) {
        for (const auto& Tile : HighlightTiles) {
            HighlightTile(Window, Tile);
        }
    }
}

} // namespace

TileTableWindow::TileTableWindow(const CursesRect& Rect, Orientation InOrien,
                                 bool InTopLeftJustified)
    : CursesWindow(Rect), Orien(InOrien), bTopLeftJustified(InTopLeftJustified) {}

std::vector<std::pair<int, int>> TileTableWindow::Update(const std::vector<TileRow>& Rows) {
    werase(Window);

    int StartX = 0;
    int StartY = 0;
    if (bTopLeftJustified) {
        if (Orien == Orientation::SidewaysFaceLeft) {
            StartY = Dimensions.height - 1;
        } else if (Orien == Orientation::SidewaysFaceRight) {
            StartX = Dimensions.width - 1;
        } else if (Orien == Orientation::UpsideDown) {
            StartX = Dimensions.width - 1;
            StartY = Dimensions.height - 1;
        }
    } else {
        if (Orien == Orientation::Normal) {
            StartY = Dimensions.height - GetHeight(TileOrientation::Normal);
        } else if (Orien == Orientation::UpsideDown) {
            StartX = Dimensions.width - 1;
            StartY = GetHeight(TileOrientation::Normal) - 1;
        } else if (Orien == Orientation::SidewaysFaceLeft) {
            StartX = Dimensions.width - GetWidth(TileOrientation::Sideways);
            StartY = Dimensions.height - 1;
        } else if (Orien == Orientation::SidewaysFaceRight) {
            StartX = GetWidth(TileOrientation::Sideways) - 1;
        }
    }

    std::vector<TileDrawInfo> Tiles;
    std::vector<std::pair<int, int>> TilePositions;

    // Draw tiles
    int CurX = StartX;
    int CurY = StartY;
    for (const auto& Row : Rows) {
        if (Orien == Orientation::UpsideDown) {
            CurY -= GetHeight(TileOrientation::Normal) - 1;
            CurX = StartX;
        } else if (Orien == Orientation::SidewaysFaceRight) {
            CurX -= GetWidth(TileOrientation::Sideways) - 1;
            CurY = StartY;
        }

        for (std::size_t i = 0; i < Row.Tiles.size(); ++i) {
            const auto TileOrien = CombineOrientations(Orien, Row.Orientations[i]);
            if (Orien == Orientation::UpsideDown) {
                CurX -= GetWidth(TileOrien) - 1;
            } else if (Orien == Orientation::SidewaysFaceLeft) {
                CurY -= GetHeight(TileOrien) - 1;
            }

            Tiles.emplace_back(CurY, CurX, Row.Tiles[i], std::nullopt, TileOrien,
                               Row.Highlight.size() > i ? Row.Highlight[i] : HighlightType::Normal);
            TilePositions.emplace_back(CurY, CurX);

            if (Orien == Orientation::Normal) {
                CurX += GetWidth(TileOrien) - 1;
            } else if (Orien == Orientation::SidewaysFaceRight) {
                CurY += GetHeight(TileOrien) - 1;
            }
        }

        if (Orien == Orientation::Normal) {
            CurY += GetHeight(TileOrientation::Normal) - 1;
            CurX = StartX;
        } else if (Orien == Orientation::SidewaysFaceLeft) {
            CurX += GetWidth(TileOrientation::Sideways) - 1;
            CurY = StartY;
        }
    }

    DrawAndHighlightTiles(Window, Tiles);
    return TilePositions;
}

TileTableWindow::~TileTableWindow() = default;

static CursesRect GetDiscardsWindowRect(const GameScreen& Parent, int MaxCol, int MaxRow,
                                        int MaxSideways, int32 SelfDisplayPosition) {

    const auto CenterSquareDimensions = Parent.GetCenterSquareDimensions();

    const auto Orien = GetOrientation(SelfDisplayPosition);
    const auto [Height, Width] = GetTileTableSize(MaxCol, MaxRow, MaxSideways, Orien);

    const int CenterX = Parent.Dimensions.x + (Parent.Dimensions.width - Width) / 2;
    const int CenterY = Parent.Dimensions.y + (Parent.Dimensions.height - Height) / 2;

    if (SelfDisplayPosition == 0) {
        return {Height, Width, CenterSquareDimensions.y + CenterSquareDimensions.height, CenterX};
    } else if (SelfDisplayPosition == 1) {
        return {Height, Width, CenterY, CenterSquareDimensions.x + CenterSquareDimensions.width};
    } else if (SelfDisplayPosition == 2) {
        return {Height, Width, CenterSquareDimensions.y - Height, CenterX};
    } else if (SelfDisplayPosition == 3) {
        return {Height, Width, CenterY, CenterSquareDimensions.x - Width};
    } else {
        assert(false);
        return {};
    }
}

DiscardsWindow::DiscardsWindow(const GameScreen& Parent, int MaxCol, int MaxRow, int MaxSideways,
                               int32 SelfDisplayPosition)
    : TileTableWindow(
          GetDiscardsWindowRect(Parent, MaxCol, MaxRow, MaxSideways, SelfDisplayPosition),
          GetOrientation(SelfDisplayPosition)) {}

DiscardsWindow::~DiscardsWindow() = default;

void DiscardsWindow::Update(const FDiscards& Discards, bool bIsLastDiscard, bool bIsPicked,
                            int TilesPerRow) {
    std::size_t CurIdx = 0;
    std::vector<TileRow> Rows;
    while (CurIdx < Discards.Tiles.size()) {
        TileRow Row;
        while (CurIdx < Discards.Tiles.size() &&
               Row.Tiles.size() < static_cast<std::size_t>(TilesPerRow)) {
            if (Discards.TileOrientations[CurIdx] == TileOrientation::Taken) {
                ++CurIdx;
                continue;
            }
            Row.Tiles.emplace_back(Discards.Tiles[CurIdx]);
            Row.Orientations.emplace_back(Discards.TileOrientations[CurIdx]);
            ++CurIdx;
        }
        Rows.emplace_back(Row);
    }
    if (bIsLastDiscard && !Rows.empty() &&
        Discards.TileOrientations.back() != TileOrientation::Taken) {
        auto& LastRow = Rows.back();
        LastRow.Highlight.resize(LastRow.Tiles.size(), HighlightType::Normal);
        LastRow.Highlight.back() = bIsPicked ? HighlightType::Selected : HighlightType::Active;
    }
    TileTableWindow::Update(Rows);
}

static CursesRect GetHandWindowRect(const GameScreen& Parent, int MaxTilesInHand, int MaxExposures,
                                    int32 SelfDisplayPosition) {

    const auto Orien = GetOrientation(SelfDisplayPosition);
    const bool bIsSideways = Orien == TileTableWindow::Orientation::SidewaysFaceLeft ||
                             Orien == TileTableWindow::Orientation::SidewaysFaceRight;
    const int SidewayTileDiff =
        bIsSideways ? GetHeight(TileOrientation::Normal) - GetHeight(TileOrientation::Sideways)
                    : GetWidth(TileOrientation::Sideways) - GetWidth(TileOrientation::Normal);
    const int WidthPerTile = bIsSideways ? (GetHeight(TileOrientation::Sideways) - 1)
                                         : (GetWidth(TileOrientation::Normal) - 1);

    const int MaxNumTiles =
        MaxTilesInHand +
        ((1 + std::max(SidewayTileDiff, 0)) * MaxExposures + WidthPerTile - 1) / WidthPerTile;

    const auto [Height, Width] = GetTileTableSize(MaxNumTiles, 2, 0, Orien);

    const int CenterX = Parent.Dimensions.x + (Parent.Dimensions.width - Width) / 2;
    const int CenterY = Parent.Dimensions.y + (Parent.Dimensions.height - Height) / 2;
    if (SelfDisplayPosition == 0) {
        return {Height, Width, Parent.Dimensions.y + Parent.Dimensions.height - Height, CenterX};
    } else if (SelfDisplayPosition == 1) {
        return {Height, Width, CenterY, Parent.Dimensions.x + Parent.Dimensions.width - Width};
    } else if (SelfDisplayPosition == 2) {
        return {Height, Width, 0, CenterX};
    } else if (SelfDisplayPosition == 3) {
        return {Height, Width, CenterY, 0};
    } else {
        assert(false);
        return {};
    }
}

HandWindow::HandWindow(const GameScreen& InParent, int MaxTilesInHand, int MaxExposures,
                       int32 InSelfDisplayPosition)
    : TileTableWindow(
          GetHandWindowRect(InParent, MaxTilesInHand, MaxExposures, InSelfDisplayPosition),
          GetOrientation(InSelfDisplayPosition), false),
      Parent(InParent), SelfDisplayPosition(InSelfDisplayPosition) {}

HandWindow::~HandWindow() = default;

int HandWindow::GetSidewaysTileIndex(const FExposure& Exposure) const {
    if (Exposure.FromPlayer == -1) {
        return -1;
    }

    static constexpr int32 TotalDisplayPositions = 4;
    const int32 FromDisplayPosition = Parent.PlayerDisplayPositions[Exposure.FromPlayer];
    const int32 Distance =
        (SelfDisplayPosition - FromDisplayPosition + TotalDisplayPositions) % TotalDisplayPositions;
    if (Exposure.Type == ExposureType::OpenKong && Distance == TotalDisplayPositions - 1) {
        return Exposure.Tiles.size() - 1;
    }
    return Distance - 1;
}

// (next exposure coord, exposure tile positions)
static std::tuple<int, int, std::vector<std::pair<int, int>>> PaintExposure(
    std::vector<TileDrawInfo>& Out, int y, int x, const FExposure& Exposure,
    int32 SidewaysTileIndex, TileTableWindow::Orientation Orien, bool ShowKongs,
    const std::vector<HighlightType>& Highlight) {

    std::vector<std::size_t> Indices(Exposure.Tiles.size());
    std::iota(Indices.begin(), Indices.end(), 0);

    if (Exposure.CalledTileIndex != -1) {
        Indices.erase(Indices.begin() + Exposure.CalledTileIndex);
        Indices.insert(Indices.begin() + SidewaysTileIndex, Exposure.CalledTileIndex);
    }

    std::vector<std::pair<int, int>> TilePositions(Indices.size());

    int CurX = x;
    int CurY = y;
    int StackX = -1;
    int StackY = -1;
    for (int32 i = Indices.size() - 1; i >= 0; --i) {
        if (i == static_cast<int32>(Indices.size() - 1) &&
            Exposure.Type == ExposureType::SemiOpenKong) {
            continue;
        }

        auto TileOrienRaw =
            i == SidewaysTileIndex ? TileOrientation::Sideways : TileOrientation::Normal;
        if (Exposure.Type == ExposureType::ConcealedKong && !ShowKongs &&
            (i == 0 || i == static_cast<int32>(Indices.size() - 1))) {
            TileOrienRaw = TileOrientation::Concealed;
        }

        const auto TileOrien = CombineOrientations(Orien, TileOrienRaw);

        int X = CurX;
        int Y = CurY;
        if (Orien == TileTableWindow::Orientation::Normal) {
            X -= GetWidth(TileOrien) - 1;
            Y -= GetHeight(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::SidewaysFaceLeft) {
            X -= GetWidth(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::SidewaysFaceRight) {
            Y -= GetHeight(TileOrien) - 1;
        }

        Out.emplace_back(
            Y, X, Exposure.Tiles[Indices[i]], Exposure.OriginalTiles[Indices[i]], TileOrien,
            Highlight.size() > Indices[i] ? Highlight[Indices[i]] : HighlightType::Normal);
        TilePositions[Indices[i]] = {Y, X};
        if (i == SidewaysTileIndex) {
            StackX = X;
            StackY = Y;
        }

        if (Orien == TileTableWindow::Orientation::Normal) {
            CurX -= GetWidth(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::UpsideDown) {
            CurX += GetWidth(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::SidewaysFaceLeft) {
            CurY += GetHeight(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::SidewaysFaceRight) {
            CurY -= GetHeight(TileOrien) - 1;
        }
    }

    if (Exposure.Type == ExposureType::SemiOpenKong) {
        const auto TileOrien = CombineOrientations(Orien, TileOrientation::Sideways);

        int Y = StackY;
        int X = StackX;
        if (Orien == TileTableWindow::Orientation::Normal) {
            Y -= GetHeight(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::UpsideDown) {
            Y += GetHeight(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::SidewaysFaceLeft) {
            X -= GetWidth(TileOrien) - 1;
        } else if (Orien == TileTableWindow::Orientation::SidewaysFaceRight) {
            X += GetWidth(TileOrien) - 1;
        }
        Out.emplace_back(Y, X, Exposure.Tiles.back(), Exposure.OriginalTiles.back(), TileOrien,
                         Highlight.size() >= Exposure.Tiles.size() ? Highlight.back()
                                                                   : HighlightType::Normal);
        TilePositions.back() = {Y, X};
    }

    if (Orien == TileTableWindow::Orientation::Normal) {
        return {CurY, CurX - 1, std::move(TilePositions)};
    } else if (Orien == TileTableWindow::Orientation::UpsideDown) {
        return {CurY, CurX + 1, std::move(TilePositions)};
    } else if (Orien == TileTableWindow::Orientation::SidewaysFaceLeft) {
        return {CurY + 1, CurX, std::move(TilePositions)};
    } else {
        return {CurY - 1, CurX, std::move(TilePositions)};
    }
}

void HandWindow::Update(const FHand& Hand, bool bWasLastPick, bool ShowKongs,
                        const std::optional<HandHighlightInfo>& Highlight) {
    std::vector<std::pair<FTile, std::size_t>> SortedPureHand;
    const std::size_t LastIdx = bWasLastPick ? Hand.PureHand.size() - 1 : Hand.PureHand.size();
    for (std::size_t i = 0; i < LastIdx; ++i) {
        SortedPureHand.emplace_back(Hand.PureHand[i], i);
    }
    std::sort(SortedPureHand.begin(), SortedPureHand.end());
    if (bWasLastPick) {
        SortedPureHand.emplace_back(Hand.PureHand.back(), Hand.PureHand.size() - 1);
    }

    std::vector<FTile> PureHandTiles;
    std::vector<HighlightType> PureHandHighlight;
    for (const auto& [Tile, Idx] : SortedPureHand) {
        PureHandTiles.emplace_back(Tile);
        if (Highlight) {
            PureHandHighlight.emplace_back(Highlight->PureHand[Idx]);
        }
    }

    const auto PureHandPositions =
        TileTableWindow::Update({{.Tiles = std::move(PureHandTiles),
                                  .Orientations{Hand.PureHand.size(), TileOrientation::Normal},
                                  .Highlight = std::move(PureHandHighlight)}});
    TilePositions.clear();
    for (std::size_t i = 0; i < PureHandPositions.size(); ++i) {
        TilePositions.emplace_back(TileEntry{
            .y = PureHandPositions[i].first + Dimensions.y,
            .x = PureHandPositions[i].second + Dimensions.x,
            .ExposureIdx = -1,
            .TileIdx = SortedPureHand[i].second,
        });
    }

    // Draw exposures
    int CurX = 0;
    int CurY = 0;
    if (Orien == Orientation::Normal) {
        CurX = Dimensions.width - 1;
        CurY = Dimensions.height - 1;
    } else if (Orien == Orientation::SidewaysFaceLeft) {
        CurX = Dimensions.width - 1;
    } else if (Orien == Orientation::SidewaysFaceRight) {
        CurY = Dimensions.height - 1;
    }

    std::vector<TileDrawInfo> Tiles;
    for (std::size_t i = 0; i < Hand.Exposures.size(); ++i) {
        const auto& Exposure = Hand.Exposures[i];
        const auto& [NextY, NextX, ExposurePositions] = PaintExposure(
            Tiles, CurY, CurX, Exposure, GetSidewaysTileIndex(Exposure), Orien, ShowKongs,
            (Highlight && Highlight->Exposures.size() > i) ? Highlight->Exposures[i]
                                                           : std::vector<HighlightType>{});
        for (std::size_t j = 0; j < ExposurePositions.size(); ++j) {
            TilePositions.emplace_back(TileEntry{
                .y = ExposurePositions[j].first + Dimensions.y,
                .x = ExposurePositions[j].second + Dimensions.x,
                .ExposureIdx = static_cast<int32>(i),
                .TileIdx = j,
            });
        }
        CurY = NextY;
        CurX = NextX;
    }
    DrawAndHighlightTiles(Window, Tiles);
}

static CursesRect GetCallLabelRect(const CursesRect& HandRect, const CursesRect& DiscardRect,
                                   int32 DisplayPosition) {
    const bool Side = DisplayPosition == 1 || DisplayPosition == 3;
    const int Width = Side ? 6 : 20;
    int Y = 0;
    if (DisplayPosition == 1 || DisplayPosition == 3) {
        Y = LINES / 2;
    } else if (DisplayPosition == 0) {
        Y = (DiscardRect.y + DiscardRect.height + HandRect.y) / 2;
    } else if (DisplayPosition == 2) {
        Y = (HandRect.y + HandRect.height + DiscardRect.y) / 2;
    }

    int X = 0;
    if (DisplayPosition == 0 || DisplayPosition == 2) {
        X = COLS / 2;
    } else if (DisplayPosition == 1) {
        X = (DiscardRect.x + DiscardRect.width + HandRect.x) / 2;
    } else {
        X = (HandRect.x + HandRect.width + DiscardRect.x) / 2;
    }

    return {
        .height = Side ? 3 : 1,
        .width = Width,
        .y = Y,
        .x = X - Width / 2,
    };
}

CallLabel::CallLabel(int32 SelfDisplayPosition, const CursesRect& HandRect,
                     const CursesRect& DiscardRect)
    : CursesWindow(GetCallLabelRect(HandRect, DiscardRect, SelfDisplayPosition)) {}

CallLabel::~CallLabel() = default;

void CallLabel::Update(CallType Type, bool Announced, const std::vector<FTile>& Tiles) {
    werase(Window);
    if (Type == CallType::None)
        return;
    const auto Name = CallShortName(Type);
    std::vector<chtype> Text(Name.begin(), Name.end());
    if (Announced)
        Text.push_back('?');
    const auto Proposed = GetPrettyString(Tiles, {});
    if (Dimensions.height == 1 && !Proposed.empty()) {
        Text.push_back(' ');
        Text.insert(Text.end(), Proposed.begin(), Proposed.end());
    }
    const int Width = Dimensions.width;
    const int Size = std::min(Width, static_cast<int>(Text.size()));
    mvwaddchnstr(Window, 0, (Width - Size) / 2, Text.data(), Size);
    for (int Row = 1; Row < Dimensions.height; ++Row) {
        const int Offset = (Row - 1) * Width;
        const int Count = std::min(Width, static_cast<int>(Proposed.size()) - Offset);
        if (Count > 0)
            mvwaddchnstr(Window, Row, (Width - Count) / 2, Proposed.data() + Offset, Count);
    }
}

static CursesRect ComputeCenterRect(const CursesRect& ParentRect, int Height, int Width) {
    const int X = ParentRect.x + (ParentRect.width - Width) / 2;
    const int Y = ParentRect.y + (ParentRect.height - Height) / 2;
    return {Height, Width, Y, X};
}

CenterSquare::CenterSquare(const GameScreen& InParent, const CenterSquareOptions& InOptions)
    : CursesWindow(ComputeCenterRect(InParent.Dimensions, InOptions.Height, InOptions.Width)),
      Parent(InParent), Options(InOptions) {}

CenterSquare::~CenterSquare() = default;

static std::string GetGameInfoText(const FGameCommonData& CommonData) {
    // E.g. '2 East 1-1'
    std::string Out;
    const int32 RoundIndex = (CommonData.SetIndex - 1) / 4;
    if (RoundIndex != 0) {
        Out = std::to_string(RoundIndex + 1);
        Out += ' ';
    }
    switch ((CommonData.SetIndex - 1) % 4) {
    case 0:
        Out += "East";
        break;
    case 1:
        Out += "South";
        break;
    case 2:
        Out += "West";
        break;
    case 3:
        Out += "North";
        break;
    }
    Out += ' ';
    Out += std::to_string(CommonData.GameIndex);
    if (CommonData.GameRepeatIndex != 0) {
        Out += '-';
        Out += std::to_string(CommonData.GameRepeatIndex);
    }
    return Out;
}

static std::string GetGameStateText(const FGameInfo& GameInfo, const CenterSquareOptions& Options) {
    std::string Out = std::to_string(GameInfo.GetNumRemainingTiles());
    if (Options.bShowRiichiAmount) {
        Out += " # ";
        Out += std::to_string(GameInfo.CommonData.RiichiAmount / Options.RiichiAmountResolution);
    }
    return Out;
}

static void DrawPlayerScore(WINDOW* Window, const CursesRect& Dimensions, int32 DisplayPosition,
                            int32 Seat, int32 Score, bool bRiichi,
                            const CenterSquareOptions& Options, bool bIsActive) {
    std::vector<chtype> Out;
    if (bIsActive) {
        if (DisplayPosition == 0) {
            Out.emplace_back(ACS_DARROW);
        } else if (DisplayPosition == 1) {
            Out.emplace_back(ACS_RARROW);
        } else if (DisplayPosition == 2) {
            Out.emplace_back(ACS_UARROW);
        } else {
            Out.emplace_back(ACS_LARROW);
        }
        Out.emplace_back(' ');
    }

    if (Seat == 0) {
        Out.emplace_back('E');
    } else if (Seat == 1) {
        Out.emplace_back('S');
    } else if (Seat == 2) {
        Out.emplace_back('W');
    } else if (Seat == 3) {
        Out.emplace_back('N');
    }

    Out.emplace_back(' ');
    const auto ScoreStr = std::to_string(Score / Options.ScoreResolution);
    Out.insert(Out.end(), ScoreStr.begin(), ScoreStr.end());

    if (bRiichi) {
        Out.emplace_back(' ');
        Out.emplace_back(ACS_BULLET | ColorPairs::RED_WHITE);
    }

    if (DisplayPosition == 0 || DisplayPosition == 2) {
        const int X = (Dimensions.width - Out.size()) / 2;
        mvwaddchnstr(Window, DisplayPosition == 0 ? Dimensions.height - 2 : 1, X, Out.data(),
                     Out.size());
    } else {
        const int Y = (Dimensions.height - Out.size()) / 2;
        const int X = DisplayPosition == 1 ? Dimensions.width - 2 : 1;
        for (std::size_t i = 0; i < Out.size(); ++i) {
            mvwaddch(Window, Y + i, X, Out[i]);
        }
    }
}

void CenterSquare::Update(const FGameInfo& GameInfo, int32 NextDiscardPlayer) {
    werase(Window);
    box(Window, 0, 0);

    // Draw dora indicators
    const auto [DorasHeight, DorasWidth] =
        GetTileTableSize(Options.NumDoraIndicators, 1, 0, TileTableWindow::Orientation::Normal);
    int X = (Dimensions.width - DorasWidth) / 2;
    int Y = (Dimensions.height - DorasHeight) / 2;

    {
        std::vector<TileDrawInfo> Tiles;
        for (std::size_t i = 0; i < GameInfo.DoraIndicators.size(); ++i) {
            Tiles.emplace_back(Y, X, GameInfo.DoraIndicators[i], std::nullopt,
                               TileOrientation::Normal, HighlightType::Normal);
            X += GetWidth(TileOrientation::Normal) - 1;
        }

        for (std::size_t i = GameInfo.DoraIndicators.size();
             i < static_cast<std::size_t>(Options.NumDoraIndicators); ++i) {
            Tiles.emplace_back(Y, X, FTile{}, std::nullopt, TileOrientation::Concealed,
                               HighlightType::Normal);
            X += GetWidth(TileOrientation::Normal) - 1;
        }
        DrawAndHighlightTiles(Window, Tiles);
    }

    // Game information
    const auto GameInfoText = GetGameInfoText(GameInfo.CommonData);
    const int GameInfoX = (Dimensions.width - GameInfoText.size()) / 2;
    mvwaddstr(Window, Y - 1, GameInfoX, GameInfoText.c_str());

    // Game state
    const auto GameStateText = GetGameStateText(GameInfo, Options);
    const int GameStateX = (Dimensions.width - GameStateText.size()) / 2;

    const std::size_t Pos = GameStateText.find('#');
    if (Pos == std::string::npos) {
        mvwaddstr(Window, Y + GetHeight(TileOrientation::Normal), GameStateX,
                  GameStateText.c_str());
    } else {
        mvwaddstr(Window, Y + GetHeight(TileOrientation::Normal), GameStateX,
                  GameStateText.substr(0, Pos).c_str());
        wattron(Window, ColorPairs::RED_WHITE);
        waddch(Window, ACS_BULLET);
        wattroff(Window, ColorPairs::RED_WHITE);
        waddstr(Window, GameStateText.substr(Pos + 1).c_str());
    }

    // Player scores
    for (std::size_t i = 0; i < Parent.PlayerDisplayPositions.size(); ++i) {
        const int32 DisplayPosition = Parent.PlayerDisplayPositions[i];
        if (DisplayPosition != -1) {
            DrawPlayerScore(Window, Dimensions, DisplayPosition, GameInfo.CommonData.PlayerSeats[i],
                            GameInfo.PlayerPersistentStates[i].Score,
                            GameInfo.PlayerStates[i].bRiichi, Options,
                            NextDiscardPlayer == static_cast<int32>(i));
        }
    }
}

WinDialog::WinDialog(const GameScreen& InParent, const WinDialogOptions& InOptions,
                     std::vector<Page> InPages,
                     std::function<void()> InOnComplete)
    : CursesWindow(ComputeCenterRect(InParent.Dimensions, InOptions.Height, InOptions.Width)),
      Parent(InParent), Options(InOptions), Pages(std::move(InPages)),
      OnComplete(std::move(InOnComplete)) {
    NextPage();
}

WinDialog::~WinDialog() = default;

static std::vector<chtype> GetGameInfoStateText(const FGameInfo& GameInfo,
                                                const WinDialogOptions& Options) {
    const auto GameInfoStr = GetGameInfoText(GameInfo.CommonData);
    std::vector<chtype> Out{GameInfoStr.begin(), GameInfoStr.end()};

    if (Options.bShowRiichiAmount) {
        Out.emplace_back(' ');
        Out.emplace_back(ColorPairs::RED_WHITE | ACS_BULLET);
        Out.emplace_back(' ');
        const auto ScoreStr =
            std::to_string(GameInfo.CommonData.RiichiAmount / Options.RiichiAmountResolution);
        Out.insert(Out.end(), ScoreStr.begin(), ScoreStr.end());
    }
    return Out;
}

constexpr int ScoreBoxHeight = 2;
constexpr int ScoreBoxWidth = 20;

static void DrawScoreBox(WINDOW* Window, int Y, int X, int32 Seat, int32 InitScore, int32 Change) {
    if (Seat == 0) {
        mvwaddch(Window, Y, X + 1, 'E');
    } else if (Seat == 1) {
        mvwaddch(Window, Y, X + 1, 'S');
    } else if (Seat == 2) {
        mvwaddch(Window, Y, X + 1, 'W');
    } else if (Seat == 3) {
        mvwaddch(Window, Y, X + 1, 'N');
    }

    const auto FirstLine = Change == 0 ? std::to_string(InitScore)
                                       : (Change > 0 ? fmt::format("{}+{}", InitScore, Change)
                                                     : fmt::format("{}-{}", InitScore, -Change));
    mvwaddnstr(Window, Y, X + ScoreBoxWidth - 1 - FirstLine.size(), FirstLine.c_str(),
               FirstLine.size());

    if (Change != 0) {
        const auto SecondLine = fmt::format("={}", InitScore + Change);
        mvwaddnstr(Window, Y + 1, X + ScoreBoxWidth - 1 - SecondLine.size(), SecondLine.c_str(),
                   SecondLine.size());
    }
}

static constexpr std::array SeatNames{"East", "South", "West", "North"};

void WinDialog::UpdateCommon(const FGameInfo& GameInfo, const FTranscriptEvent& ScoreEvent) {
    StartTime = std::chrono::system_clock::now();
    werase(Window);
    box(Window, 0, 0);

    // Draw game info state
    const auto GameInfoState = GetGameInfoStateText(GameInfo, Options);
    mvwaddchnstr(Window, 4, Dimensions.width - 3 - GameInfoState.size(), GameInfoState.data(),
                 GameInfoState.size());

    // Draw score changes
    const int ScoreBottomY = Dimensions.height - 2;
    for (std::size_t i = 0; i < Parent.PlayerDisplayPositions.size(); ++i) {
        const int32 DisplayPosition = Parent.PlayerDisplayPositions[i];

        int X = 0;
        if (DisplayPosition == 0 || DisplayPosition == 2) {
            X = Dimensions.width / 2 - ScoreBoxWidth / 2;
        } else if (DisplayPosition == 1) {
            X = Dimensions.width / 2 + ScoreBoxWidth / 2;
        } else {
            X = Dimensions.width / 2 - ScoreBoxWidth * 3 / 2;
        }

        int Y = 0;
        if (DisplayPosition == 1 || DisplayPosition == 3) {
            Y = ScoreBottomY - 2 * ScoreBoxHeight;
        } else if (DisplayPosition == 0) {
            Y = ScoreBottomY - ScoreBoxHeight;
        } else {
            Y = ScoreBottomY - 3 * ScoreBoxHeight;
        }
        DrawScoreBox(Window, Y, X, GameInfo.CommonData.PlayerSeats[i], GameInfo.PlayerPersistentStates[i].Score,
                     ScoreEvent.ScoreChanges.empty() ? 0 : ScoreEvent.ScoreChanges[i]);
    }

    // A Ron dialog can cover the call labels before the next screen refresh.
    // Show only announcements from the final response window that lost priority.
    const auto& Log = Parent.GameView.FullTranscript;
    std::set<int32> Accepted;
    std::vector<chtype> Notices;
    for (auto It = Log.rbegin(); It != Log.rend(); ++It) {
        if (It->Type == TranscriptEventType::Discard || It->Type == TranscriptEventType::Pick ||
            It->Type == TranscriptEventType::CallFirstPhase)
            break;
        if (It->Type == TranscriptEventType::Call)
            Accepted.insert(It->Player);
        if (It->Type != TranscriptEventType::CallAnnouncement || Accepted.contains(It->Player))
            continue;
        const auto Seat = GameInfo.CommonData.PlayerSeats[It->Player];
        const auto Label =
            fmt::format("{}{} {}", Notices.empty() ? "Preempted   " : "   ", SeatNames[Seat],
                        CallShortName(static_cast<CallType>(It->Data.front())));
        Notices.insert(Notices.end(), Label.begin(), Label.end());
        if (!It->Tiles.empty()) {
            const auto Tiles = GetPrettyString(It->Tiles, {});
            Notices.push_back(' ');
            Notices.insert(Notices.end(), Tiles.begin(), Tiles.end());
        }
    }
    if (!Notices.empty())
        mvwaddchnstr(Window, Dimensions.height - 2, 2, Notices.data(),
                     std::min(Dimensions.width - 4, static_cast<int>(Notices.size())));
}

static constexpr int WinningHandY = 10;
static constexpr int PatternsY = WinningHandY + GetHeight(TileOrientation::Normal) + 1;

static void DrawWinningHand(WINDOW* Window, int Width, const FHand& Hand,
                            const FTranscriptEvent& Source) {
    // Opponents see a masked pick. The revealed snapshot still has the draw
    // at the end. A Ron tile belongs to the discard or kong, outside the hand.
    auto Concealed = Hand.PureHand;
    const bool Tsumo = Source.Type == TranscriptEventType::Pick;
    const FTile Winner = Tsumo ? Concealed.back() : Source.Tiles.back();
    if (Tsumo)
        Concealed.pop_back();
    std::sort(Concealed.begin(), Concealed.end());

    std::vector<TileDrawInfo> Tiles;
    int X = 0;
    const auto Add = [&](FTile Tile, TileOrientation Orientation, HighlightType Highlight,
                         std::optional<FTile> Original = {}) {
        Tiles.emplace_back(WinningHandY, X, Tile, Original, Orientation, Highlight);
        X += GetWidth(Orientation) - 1;
    };
    for (const auto& Tile : Concealed)
        Add(Tile, TileOrientation::Normal, HighlightType::Normal);

    // Adjacent tiles share a border. Leave one blank column between groups.
    if (!Tiles.empty())
        X += 2;
    Add(Winner, TileOrientation::Normal, HighlightType::Selected);
    for (const auto& Exposure : Hand.Exposures | std::views::reverse) {
        X += 2;
        for (std::size_t i = 0; i < Exposure.Tiles.size(); ++i) {
            const bool Called = static_cast<int32>(i) == Exposure.CalledTileIndex;
            const auto Original = i < Exposure.OriginalTiles.size()
                                      ? std::optional{Exposure.OriginalTiles[i]}
                                      : std::nullopt;
            Add(Exposure.Tiles[i], Called ? TileOrientation::Sideways : TileOrientation::Normal,
                HighlightType::Normal, Original);
        }
    }
    for (auto& Tile : Tiles)
        Tile.StartX += (Width - (X + 1)) / 2;
    DrawAndHighlightTiles(Window, Tiles);
}

void WinDialog::UpdateWin(const FGameInfo& GameInfo, const WinningCombination& Win,
                          const FTranscriptEvent& Source, const FTranscriptEvent& WinEvent) {
    UpdateCommon(GameInfo, WinEvent);
    const auto& Winner = GameInfo.PlayerStates[WinEvent.Player];
    DrawWinningHand(Window, Dimensions.width, Winner.Hand, Source);

    // Draw dora indicators
    {
        std::vector<TileDrawInfo> Tiles;
        const auto DrawDoras = [this, &Tiles](const std::vector<FTile>& DoraIndicators, int Y) {
            int X = 2;
            for (std::size_t i = 0; i < DoraIndicators.size(); ++i) {
                Tiles.emplace_back(Y, X, DoraIndicators[i], std::nullopt, TileOrientation::Normal,
                                   HighlightType::Normal);
                X += GetWidth(TileOrientation::Normal) - 1;
            }

            for (std::size_t i = DoraIndicators.size();
                 i < static_cast<std::size_t>(Options.NumDoraIndicators); ++i) {
                Tiles.emplace_back(Y, X, FTile{}, std::nullopt, TileOrientation::Concealed,
                                   HighlightType::Normal);
                X += GetWidth(TileOrientation::Normal) - 1;
            }
        };
        DrawDoras(GameInfo.DoraIndicators, 4);

        const bool bShowUraDora = Winner.bRiichi
                                      ? Options.bShowUraDoraIfRiichi
                                      : Options.bShowUraDoraIfNoRiichi;
        if (bShowUraDora) {
            DrawDoras(GameInfo.UraDoraIndicators, 4 + GetHeight(TileOrientation::Normal) - 1);
        }

        DrawAndHighlightTiles(Window, Tiles);
    }

    // Draw title
    const int32 DisplayPosition = Parent.PlayerDisplayPositions[WinEvent.Player];

    std::vector<chtype> Title;
    if (DisplayPosition == 0) {
        Title.emplace_back(ACS_DARROW);
    } else if (DisplayPosition == 1) {
        Title.emplace_back(ACS_RARROW);
    } else if (DisplayPosition == 2) {
        Title.emplace_back(ACS_UARROW);
    } else {
        Title.emplace_back(ACS_LARROW);
    }

    const int32 Seat = GameInfo.CommonData.PlayerSeats[WinEvent.Player];
    const std::string_view WinnerSeat = SeatNames[Seat];
    Title.emplace_back(' ');
    Title.insert(Title.end(), WinnerSeat.begin(), WinnerSeat.end());
    Title.emplace_back(' ');

    if (Source.Type != TranscriptEventType::Pick) {
        const auto From = GameInfo.CommonData.PlayerSeats[Source.Player];
        const auto Ron = fmt::format("Ron from {}{}", SeatNames[From],
                                     Parent.PlayerDisplayPositions[Source.Player] == 0 ? " (you)" : "");
        Title.insert(Title.end(), Ron.begin(), Ron.end());
    } else {
        static constexpr std::string_view Tsumo = "Tsumo";
        Title.insert(Title.end(), Tsumo.begin(), Tsumo.end());
    }
    if (Pages.size() != 1) {
        const auto PageStr = fmt::format(" ({}/{})", CurPage + 1, Pages.size());
        Title.insert(Title.end(), PageStr.begin(), PageStr.end());
    }
    mvwaddchnstr(Window, 2, Dimensions.width / 2 - Title.size() / 2, Title.data(), Title.size());

    // Draw patterns
    static const std::unordered_map<int32, std::string> PatternNames{
        {ToPatternID(RiichiPatterns::FourteenCardinals), "Fourteen Cardinals"},
        {ToPatternID(RiichiPatterns::FourteenCardinalsPure), "Fourteen Cardinals Thirteen Waits"},
        {ToPatternID(RiichiPatterns::FourConcealedPungs), "Four Concealed Pungs"},
        {ToPatternID(RiichiPatterns::FourConcealedPungsFinalPair),
         "Four Concealed Pungs Complete In Hand"},
        {ToPatternID(RiichiPatterns::MajorDragons), "Major Three Dragons"},
        {ToPatternID(RiichiPatterns::MinorWinds), "Minor Four Winds"},
        {ToPatternID(RiichiPatterns::MajorWinds), "Major Four Winds"},
        {ToPatternID(RiichiPatterns::AllSymbols), "All Symbols"},
        {ToPatternID(RiichiPatterns::AllGreen), "All Green"},
        {ToPatternID(RiichiPatterns::AllCardinalsStrong), "All One-Nine Tiles"},
        {ToPatternID(RiichiPatterns::ChuRen), "Chu-Ren"},
        {ToPatternID(RiichiPatterns::ChuRenPure), "Pure Chu-Ren"},
        {ToPatternID(RiichiPatterns::FourKongs), "Four Kongs"},
        {ToPatternID(RiichiPatterns::HeavenWin), "Heaven Win"},
        {ToPatternID(RiichiPatterns::EarthWin), "Earth Win"},
        {ToPatternID(RiichiPatterns::HumanWin), "Human Win"},
        {ToPatternID(RiichiPatterns::Riichi), "Riichi"},
        {ToPatternID(RiichiPatterns::YiPaTsu), "Immediate"},
        {ToPatternID(RiichiPatterns::Tsumo), "Tsumo"},
        {ToPatternID(RiichiPatterns::PinHu), "PinHu (All Chows)"},
        {ToPatternID(RiichiPatterns::DanYao), "DanYao (No Cardinals)"},
        {ToPatternID(RiichiPatterns::YiPeiKo), "YiPeiKo (Pair of Chows)"},
        {ToPatternID(RiichiPatterns::YakuP), "White Dragon"},
        {ToPatternID(RiichiPatterns::YakuF), "Green Dragon"},
        {ToPatternID(RiichiPatterns::YakuC), "Red Dragon"},
        {ToPatternID(RiichiPatterns::YakuRoundWind), "Round Wind"},
        {ToPatternID(RiichiPatterns::YakuSelfWind), "Own Wind"},
        {ToPatternID(RiichiPatterns::YakuHaiGeneral), "Yaku Pung"},
        {ToPatternID(RiichiPatterns::KongTsumo), "Tsumo from Kong"},
        {ToPatternID(RiichiPatterns::StealKong), "Steal Kong"},
        {ToPatternID(RiichiPatterns::LastTsumo), "Final Tsumo"},
        {ToPatternID(RiichiPatterns::LastRon), "Final Ron"},
        {ToPatternID(RiichiPatterns::ThreeSuitChows), "Three Suits Same Chows"},
        {ToPatternID(RiichiPatterns::OneSuitStraight), "One Suit Straight"},
        {ToPatternID(RiichiPatterns::ContainsCardinalsWeak), "All Contains Cardinals"},
        {ToPatternID(RiichiPatterns::SevenPairs), "Seven Pairs"},
        {ToPatternID(RiichiPatterns::AllPungKong), "All Pungs/Kongs"},
        {ToPatternID(RiichiPatterns::ThreeConcealedPung), "Three Concealed Pungs"},
        {ToPatternID(RiichiPatterns::ThreeKongs), "Three Kongs"},
        {ToPatternID(RiichiPatterns::ThreeSuitPungs), "Three Suits Same Pungs"},
        {ToPatternID(RiichiPatterns::AllCardinalsWeak), "All Cardinals"},
        {ToPatternID(RiichiPatterns::MinorDragons), "Minor Three Dragons"},
        {ToPatternID(RiichiPatterns::DoubleRiichi), "Double Riichi"},
        {ToPatternID(RiichiPatterns::OneSuitWeak), "One Suit"},
        {ToPatternID(RiichiPatterns::ContainsCardinalsStrong), "All Contains One-Nine"},
        {ToPatternID(RiichiPatterns::TwoPeiKo), "Two Pairs of Chows"},
        {ToPatternID(RiichiPatterns::OneSuitStrong), "Pure One Suit"},
        {ToPatternID(RiichiPatterns::StealRiichi), "Steal Riichi"},
        {ToPatternID(RiichiPatterns::AllBorrow), "All From Others"},
        {ToPatternID(RiichiPatterns::Dora), "Dora"},
        {ToPatternID(RiichiPatterns::UraDora), "Ura Dora"},
        {ToPatternID(RiichiPatterns::AkaDora), "Aka Dora"},
        {ToPatternID(RiichiPatterns::AllAkaBonus), "All Aka Doras"},
        {ToPatternID(RiichiPatterns::FlowerBonus), "Nuki bonus"},
    };

    const bool MCR = !Win.Patterns.empty() &&
                     Win.Patterns.front().PatternId >= ToPatternID(MCRPatterns::BigFourWinds) &&
                     Win.Patterns.front().PatternId < ToPatternID(MCRPatterns::Count);
    const bool bHasYakuman = Win.Han >= 1000;
    if (bHasYakuman) {
        int Y = PatternsY;
        for (const auto& Pattern : Win.Patterns) {
            const auto& PatternName = PatternNames.at(Pattern.PatternId);
            mvwaddnstr(Window, Y, Dimensions.width / 2 - PatternName.size() / 2,
                       PatternName.c_str(), PatternName.size());
            ++Y;
        }
    } else {
        // Two column layout
        const int WidthPerColumn = (Dimensions.width - 10) / 2;
        const int LeftX = 3;
        const int RightX = Dimensions.width - 4 - WidthPerColumn;

        for (std::size_t i = 0; i < Win.Patterns.size(); ++i) {
            const bool bOnLeft = i < (Win.Patterns.size() + 1) / 2;
            const int X = bOnLeft ? LeftX : RightX;
            const int Y = PatternsY + (bOnLeft ? i : i - (Win.Patterns.size() + 1) / 2);
            const auto& Pattern = Win.Patterns[i];
            const std::string_view PatternName =
                MCR ? MCRPatternName(Pattern.PatternId) : PatternNames.at(Pattern.PatternId);
            mvwaddnstr(Window, Y, X, PatternName.data(),
                       std::min<int>(WidthPerColumn - 3, PatternName.size()));

            const auto BaseScoreStr = std::to_string(Pattern.BaseScore);
            mvwaddnstr(Window, Y, X + WidthPerColumn - BaseScoreStr.size(), BaseScoreStr.data(),
                       BaseScoreStr.size());
        }
    }

    const std::string FuText = Win.Fu == 0 ? "" : fmt::format("{} Fu ", Win.Fu);
    const std::string HanText =
        bHasYakuman ? (Win.Han == 1000 ? "Yakuman" : fmt::format("{}x Yakuman", Win.Han / 1000))
                    : fmt::format("{} Han", Win.Han);
    const auto ScoreText =
        MCR ? fmt::format("{} points", Win.BaseScore) : fmt::format("{}{}", FuText, HanText);
    mvwaddnstr(Window, Dimensions.height - 4 - 3 * ScoreBoxHeight,
               Dimensions.width / 2 - ScoreText.size() / 2, ScoreText.c_str(), ScoreText.size());
}

void WinDialog::UpdateNoGame(const FGameInfo& GameInfo, const FTranscriptEvent& NoGameEvent) {
    UpdateCommon(GameInfo, NoGameEvent);

    // Draw title
    static const std::unordered_map<GameEndReason, std::string> GameEndReasonText{
        {GameEndReason::NineNine, "Nine Kinds of Cardinals"},
        {GameEndReason::FourWinds, "Four Identical Wind Discards"},
        {GameEndReason::FourKongs, "Four Kongs"},
        {GameEndReason::FourRiichi, "Four Riichi"},
        {GameEndReason::MultiRon, "Multiple Ron"},
        {GameEndReason::WallGame, "Wall Game"},
        {GameEndReason::Chonbo, "Chonbo"},
    };
    assert(NoGameEvent.Type == TranscriptEventType::GameEnd);

    const auto Reason = static_cast<GameEndReason>(NoGameEvent.Data[0]);
    const auto& Title = GameEndReasonText.at(Reason);
    mvwaddnstr(Window, 2, Dimensions.width / 2 - Title.size() / 2, Title.data(), Title.size());

    for (std::size_t P = 0; P < GameInfo.PlayerStates.size(); ++P) {
        const auto& State = GameInfo.PlayerStates[P];
        const auto Seat = GameInfo.CommonData.PlayerSeats[P];
        const auto Y = 7 + Seat * 3;
        if (Reason == GameEndReason::WallGame && NoGameEvent.Data.size() > 2 &&
            std::find(NoGameEvent.Data.begin() + 2, NoGameEvent.Data.end(),
                      static_cast<int32>(P)) != NoGameEvent.Data.end())
            mvwaddstr(Window, Y + 1, 12, "Nagashi mangan");
        const bool ShowHand = Parent.GameView.HasHandRevealSinceLastPick(static_cast<int32>(P));
        if (ShowHand || State.DeclaredTenPai.has_value())
            mvwaddstr(Window, Y, 4, SeatNames[Seat]);
        if (State.DeclaredTenPai.has_value())
            mvwaddstr(Window, Y, 12, *State.DeclaredTenPai ? "Tenpai" : "No-ten");
        if (ShowHand) {
            auto Hand = State.Hand;
            SortHand(Hand);
            const auto Tiles = GetPrettyString(Hand.PureHand, {});
            const int X = State.DeclaredTenPai.has_value() ? 21 : 12;
            mvwaddchnstr(Window, Y, X, Tiles.data(), Tiles.size());
        }
    }
    if (Reason == GameEndReason::Chonbo) {
        for (const auto& E : Parent.GameView.Transcript) {
            if (E.Type != TranscriptEventType::Chonbo)
                continue;
            const auto Seat = GameInfo.CommonData.PlayerSeats[E.Player];
            mvwaddstr(Window, 7 + Seat * 3, 4, SeatNames[Seat]);
            mvwaddstr(Window, 7 + Seat * 3, 44,
                      E.Data.front() == static_cast<int32>(ChonboReason::NoTenRiichi)
                          ? "No-ten Riichi" : "Chonbo");
        }
    }
}

void WinDialog::NextPage() {
    if (CurPage == static_cast<int32>(Pages.size()) - 1) {
        OnComplete();
    } else {
        ++CurPage;
        const auto& [Page, GameInfo] = Pages[CurPage];
        if (const auto* Win = std::get_if<WinPage>(&Page)) {
            const auto& [WinComb, Source, WinEvent] = *Win;
            UpdateWin(GameInfo, WinComb, Source, WinEvent);
        } else if (const auto* NoGame = std::get_if<NoGamePage>(&Page)) {
            UpdateNoGame(GameInfo, *NoGame);
        }
    }
}

void WinDialog::ProcessEvents() {
    if (std::chrono::system_clock::now() >= StartTime + Options.AutoConfirmTime) {
        StartTime = std::chrono::system_clock::time_point::max();
        NextPage();
        return;
    }
    int c;
    while ((c = getch()) != ERR) {
        switch (c) {
        case KEY_ENTER:
        case '\n':
        case 27: {
            NextPage();
            return;
        }
        }
    }
}

GameScreen::GameScreen(CursesApplication& InApp, MahjongClientSystem& InSystem,
                       MahjongGameView& InGameView, 
                       const WinMatcher& InWinMatch, std::size_t NumPlayers)
    : App(InApp), System(InSystem), GameView(InGameView), WinMatch(InWinMatch) {
    Dimensions = {LINES, COLS, 0, 0};
    Square = std::make_shared<CenterSquare>(*this, CenterSquareOptions{
                                                       .Height = 13,
                                                       .Width = 24,
                                                       .bShowRiichiAmount = true,
                                                   });
    App.AddChild(Square);

    Discards.resize(NumPlayers);
    Hands.resize(NumPlayers);
    CallLabels.resize(NumPlayers);
    PlayerLastCalls.resize(NumPlayers);
    for (std::size_t i = 0; i < NumPlayers; ++i) {
        Discards[i] = std::make_shared<DiscardsWindow>(*this, 6, 4, 1, i);
        App.AddChild(Discards[i]);
        Hands[i] = std::make_shared<HandWindow>(*this, 18, 4, i);
        App.AddChild(Hands[i]);
        CallLabels[i] = std::make_shared<CallLabel>(
            static_cast<int32>(i), Hands[i]->GetDimensions(), Discards[i]->GetDimensions());
        App.AddChild(CallLabels[i]);
    }
}

GameScreen::~GameScreen() = default;

const FHand& GameScreen::GetHand(int32 Player) const {
    if (Player == -1)
        Player = System.SelfPlayerIdx;

    // The server reveals each winner's snapshot at settlement. Keep the live
    // hand untouched, since play may have continued after an earlier win.
    if (!GameView.Transcript.empty() &&
        GameView.Transcript.back().Type == TranscriptEventType::GameEnd) {
        for (auto It = GameView.WinSnapshot.rbegin(); It != GameView.WinSnapshot.rend(); ++It) {
            const auto& [Info, Index] = *It;
            const auto& Event = GameView.Transcript[Index];
            if (Event.Type == TranscriptEventType::Win && Event.Player == Player)
                return Info.PlayerStates[Player].Hand;
        }
    }
    return GameView.GameInfo.PlayerStates[Player].Hand;
}

const CursesRect& GameScreen::GetCenterSquareDimensions() const {
    return Square->GetDimensions();
}

void GameScreen::UpdatePlayerDisplayPositions() {
    // Update player display positions
    const int32 ReferenceSeat = GameView.GameInfo.CommonData.PlayerSeats[System.SelfPlayerIdx];
    const int32 NumPlayers = static_cast<int32>(GameView.GameInfo.CommonData.PlayerSeats.size());
    PlayerDisplayPositions.resize(NumPlayers);
    for (std::size_t i = 0; i < PlayerDisplayPositions.size(); ++i) {
        PlayerDisplayPositions[i] =
            (static_cast<int32>(GameView.GameInfo.CommonData.PlayerSeats[i]) - ReferenceSeat +
             NumPlayers) %
            NumPlayers;
    }
}

void GameScreen::Update() {
    UpdatePlayerDisplayPositions();

    const auto& GameInfo = GameView.GameInfo;
    Square->Update(GameInfo, GameView.NextDiscardPlayer);
    const bool ShowKongs = ShowAllKongTiles(GameView);

    std::vector<HandHighlightInfo> HighlightInfo;
    if (EventSelector) {
        HighlightInfo = EventSelector->GetHighlightInfo();
    }

    for (std::size_t i = 0; i < PlayerDisplayPositions.size(); ++i) {
        const int32 DisplayPosition = PlayerDisplayPositions[i];
        if (DisplayPosition != -1) {
            Discards[DisplayPosition]->Update(GameInfo.PlayerStates[i].Discards,
                                              LastDiscardPlayer == static_cast<int32>(i),
                                              bLastDiscardWasPicked);

            const bool bWasLastPick = GameView.HasDrawnTile(static_cast<int32>(i));
            const auto& Hand = GetHand(static_cast<int32>(i));
            if (static_cast<std::size_t>(DisplayPosition) < HighlightInfo.size()) {
                Hands[DisplayPosition]->Update(Hand, bWasLastPick, ShowKongs,
                                               HighlightInfo[DisplayPosition]);
            } else {
                Hands[DisplayPosition]->Update(Hand, bWasLastPick, ShowKongs);
            }

            const auto& Call = PlayerLastCalls[i];
            if (Call.Time + CallDisplayDuration >= std::chrono::system_clock::now()) {
                CallLabels[DisplayPosition]->Update(Call.Type, Call.Announced, Call.Tiles);
            } else {
                CallLabels[DisplayPosition]->Update(CallType::None);
            }
        }
    }
}

static CursesRect GetMenuRect(int Y, int X, const std::vector<std::vector<chtype>>& Items) {
    const int Height = std::min(static_cast<int>(Items.size()), 5);
    int Width = 5;
    for (const auto& Item : Items) {
        Width = std::max(Width, static_cast<int>(Item.size() + 4));
    }
    return {
        .height = Height,
        .width = Width,
        .y = Y - Height,
        .x = X - Width,
    };
}

std::vector<chtype> GameScreen::GetCallEventName(const FTranscriptEvent& Event) const {
    assert(Event.Type == TranscriptEventType::Call ||
           Event.Type == TranscriptEventType::CallFirstPhase);
    const auto& Hand = GetHand();
    const auto Type = static_cast<CallType>(Event.Data[0]);
    switch (Type) {
    case CallType::SemiOpenKong: {
        const int32 ExposureIdx = Event.Data[1];
        const auto& Exposure = Hand.Exposures[ExposureIdx];
        return GetPrettyString(Exposure.Tiles, Exposure.OriginalTiles);
    }
    case CallType::ConcealedKong:
    case CallType::Flower: {
        const FTile FirstTile{
            .Suit = static_cast<TileSuit>(Event.Data[1]),
            .Rank = Event.Data[2],
        };
        return GetPrettyString({FirstTile}, {});
    }
    case CallType::JokerExchange: {
        // No need to give them names
        return {};
    }
    default: {
        auto& Player = dynamic_cast<CommonMahjongPlayer&>(*System.Player);
        const auto* Call = dynamic_cast<const ExposureCall*>(&Player.GetCall(Type));
        assert(Call);

        const FTile FirstTile{
            .Suit = static_cast<TileSuit>(Event.Data[1]),
            .Rank = Event.Data[2],
        };
        const auto Tiles = Call->GetExpectedTiles(FirstTile);
        return GetPrettyString(Tiles, Event.Tiles);
    }
    }
}

void GameScreen::StartCall(bool bStartDiscardIfCancelled) {
    Update();

    auto& Player = dynamic_cast<CommonMahjongPlayer&>(*System.Player);
    AllowedCalls = Player.GetAllowedCalls();

    auto OnCancel = [this, bStartDiscardIfCancelled] {
        if (bStartDiscardIfCancelled) {
            StartDiscard();
        } else {
            auto* Client = System.Client.get();
            CancelInteractive();
            Client->SendInput(FTranscriptEvent{
                .Type = TranscriptEventType::Pass,
                .Player = System.SelfPlayerIdx,
            });
        }
    };
    if (AllowedCalls.empty()) {
        OnCancel();
        return;
    }

    static const std::map<CallType, std::string_view> CallNames{{
        {CallType::Chow, "Chow"},
        {CallType::Pung, "Pung"},
        {CallType::OpenKong, "Kong"},
        {CallType::Quint, "Quint"},
        {CallType::Sextet, "Sextet"},
        {CallType::Ron, "Ron"},
        {CallType::Tsumo, "Tsumo"},
        {CallType::SemiOpenKong, "Open Kong"},
        {CallType::ConcealedKong, "Concealed Kong"},
        {CallType::Flower, "Flower"},
        {CallType::Riichi, "Riichi"},
        {CallType::JokerExchange, "Joker Exchange"},
        {CallType::DeclareNoGame, "No Game (Nine Nines)"},
        {CallType::DeadHand, "Dead Hand"},
    }};
    std::vector<std::vector<chtype>> Choices;
    for (const auto& [Type, Calls] : AllowedCalls) {
        const auto& Name = CallNames.at(Type);
        Choices.emplace_back(Name.begin(), Name.end());
    }
    static constexpr std::string_view Cancel = "Cancel";
    Choices.emplace_back(Cancel.begin(), Cancel.end());

    const auto& HandDimensions = Hands[0]->GetDimensions();
    Menu = std::make_shared<ScrollableMenu>(
        GetMenuRect(HandDimensions.y, HandDimensions.x + HandDimensions.width, Choices),
        std::move(Choices),
        [this, OnCancel](int32 Item) {
            if (Item == static_cast<int32>(AllowedCalls.size())) {
                OnCancel();
                return;
            }

            EventSelector = std::make_shared<EventSelectionManager>(
                *this, AllowedCalls[Item].second,
                [this](FTranscriptEvent Event) {
                    auto* Client = System.Client.get();
                    CancelInteractive();
                    Client->SendInput(Event);
                },
                [this] {
                    // Reactivate the menu
                    EventSelector.reset();
                },
                false, true, /*isMultiple*/ AllowedCalls[Item].first != CallType::Chow);
            // Completing a call can synchronously replace the selector on a
            // replacement draw. Keep this one alive until Initialize returns.
            auto Selector = EventSelector;
            Selector->Initialize();
            if (EventSelector == Selector) {
                App.AddDialog(Selector);
            }
        },
        std::move(OnCancel));
    App.AddChild(Menu);
    App.AddDialog(Menu);
}

void GameScreen::StartDiscard() {
    const auto& Player = dynamic_cast<CommonMahjongPlayer&>(*System.Player);
    auto Choices = Player.GetValidDiscards(System.SelfPlayerIdx);
    AllowedEvents Discards{.bForceSelectLastPickedTile =
                               Choices.size() == 1 && Choices.front().Event.bIsLastPickedTile};
    // The selector substitutes the exact physical copy chosen by the player.
    std::set<FTile, TileComparatorSuitRank> Seen;
    for (auto& Choice : Choices) {
        if (Seen.insert(Choice.Event.Tiles.front()).second)
            Discards.Calls.push_back({.Event = std::move(Choice.Event)});
    }

    EventSelector = std::make_shared<EventSelectionManager>(
        *this, Discards,
        [this](FTranscriptEvent Event) {
            auto* Client = System.Client.get();
            CancelInteractive();
            Client->SendInput(Event);
        },
        [this] {
            if (AllowedCalls.empty()) {
                // Cannot cancel discard
                return;
            }
            EventSelector.reset();
        },
        false, false, false);
    EventSelector->Initialize();

    if (EventSelector) {
        App.AddDialog(EventSelector);
    }
}

// Both decisions use Data[0] == 1 for yes. Escape keeps the required
// decision open rather than silently declaring no-ten or passing the deal.
void GameScreen::StartDeclaration(TranscriptEventType Type, bool AllowYes) {
    CancelInteractive();
    const bool Wall = Type == TranscriptEventType::WallGameDeclaration;
    std::vector<std::vector<chtype>> Choices;
    const auto Add = [&](std::string_view Text) { Choices.emplace_back(Text.begin(), Text.end()); };
    if (!Wall || AllowYes)
        Add(Wall ? "Tenpai" : "Repeat");
    Add(Wall ? "No-ten" : "Pass");
    const auto& Hand = Hands[0]->GetDimensions();
    const auto Rect = GetMenuRect(Hand.y, Hand.x + Hand.width, Choices);
    Menu = std::make_shared<ScrollableMenu>(
        Rect, std::move(Choices),
        [this, Type, AllowYes](int32 Item) {
            CancelInteractive();
            System.Client->SendInput(
                {.Type = Type, .Player = System.SelfPlayerIdx, .Data = {AllowYes && Item == 0}});
        },
        [] {});
    Menu->Update();
    App.AddChild(Menu);
    App.AddDialog(Menu);
}

void GameScreen::StartPatternMenu(int32 Cursor, bool Retry, bool Confirm) {
    CancelInteractive();
    const auto& Matcher = static_cast<const MCRWinMatcher&>(WinMatch);
    const auto Fans = Matcher.PatternMenu();
    std::vector<std::vector<chtype>> Rows;
    auto Add = [&](std::string Text) { Rows.emplace_back(Text.begin(), Text.end()); };
    WinningCombination Total;
    for (auto Fan : Fans)
        if (Fan.PatternId != ToPatternID(MCRPatterns::FlowerTiles))
            Total.BaseScore += Fan.BaseScore * std::ranges::count(Claimed, Fan.PatternId);
    const bool Enough = Matcher.MeetsMinimum(Total);
    Add(fmt::format("{} ({} before flowers)", Retry ? "Rejected, retry" : Enough ? "Submit" : "Below minimum",
                    Total.BaseScore));
    Add("Undo last selection");
    if (Matcher.AllowsChonbo())
        Add(Confirm ? "Confirm Chonbo" : "Accept Chonbo...");
    const int32 First = static_cast<int32>(Rows.size());
    for (const auto& Fan : Fans) {
        const auto Count = std::ranges::count(Claimed, Fan.PatternId);
        Add(fmt::format("{:2}  {}{}", Fan.BaseScore, MCRPatternName(Fan.PatternId),
                        Count ? fmt::format(" x{}", Count) : ""));
    }
    const auto& Hand = Hands[0]->GetDimensions();
    auto Rect = GetMenuRect(Hand.y, Hand.x + Hand.width, Rows);
    Rect.height = std::min(14, Hand.y);
    Rect.y = Hand.y - Rect.height;
    Menu = std::make_shared<ScrollableMenu>(
        Rect, std::move(Rows),
        [this, Fans, First, Enough, Confirm, &Matcher](int32 Item) {
            const auto P = System.SelfPlayerIdx;
            if (Item == 0) {
                if (!Enough)
                    return;
                const auto Before = GameView.Transcript.size();
                System.Client->SendInput({.Type = TranscriptEventType::DeclarePatterns,
                                          .Player = P, .Data = Claimed});
                if (Before == GameView.Transcript.size())
                    StartPatternMenu(0, true);
                return;
            }
            if (Item == 1) {
                if (!Claimed.empty())
                    Claimed.pop_back();
            } else if (Item < First) {
                if (Confirm)
                    System.Client->SendInput({.Type = TranscriptEventType::DeclarePatterns, .Player = P});
                else
                    StartPatternMenu(Item, false, true);
                return;
            } else {
                const int32 Id = Fans[Item - First].PatternId;
                const int Limit = Matcher.MaxDeclarations(Id);
                if (std::ranges::count(Claimed, Id) < Limit)
                    Claimed.push_back(Id);
                else if (Limit == 1)
                    std::erase(Claimed, Id);
            }
            StartPatternMenu(Item);
        },
        [this] { StartPatternMenu(); });
    Menu->Select(Cursor);
    Menu->Update();
    App.AddChild(Menu);
    App.AddDialog(Menu);
}

void GameScreen::StartWinDialog() {
    const auto& LastEvent = GameView.Transcript.back();
    assert(LastEvent.Type == TranscriptEventType::GameEnd);

    std::vector<WinDialog::Page> Pages;
    if (LastEvent.Data[0] != static_cast<int32>(GameEndReason::Normal)) {
        auto Info = GameView.WinSnapshot.back().first;
        auto Result = LastEvent;
        if (LastEvent.Data.front() == static_cast<int32>(GameEndReason::Chonbo)) {
            // Chonbo scores were already applied before the final snapshot.
            Result.ScoreChanges.assign(Info.PlayerStates.size(), 0);
            for (const auto& E : GameView.Transcript) {
                if (E.Type != TranscriptEventType::Chonbo)
                    continue;
                for (std::size_t P = 0; P < E.ScoreChanges.size(); ++P) {
                    Info.PlayerPersistentStates[P].Score -= E.ScoreChanges[P];
                    Result.ScoreChanges[P] += E.ScoreChanges[P];
                }
            }
        }
        Pages.emplace_back(std::move(Result), std::move(Info));
    }
    for (std::size_t i = 0; i < GameView.WinSnapshot.size() - 1; ++i) {
        const auto& [WinGameInfo, EventIdx] = GameView.WinSnapshot[i];
        const auto& WinEvent = GameView.Transcript[EventIdx];
        assert(WinEvent.Type == TranscriptEventType::Win);
        
        auto Win = WinMatch.ScoreWin(WinEvent.Player, &GameView.WinSnapshot[i]);
        assert(Win);

        const auto& Source = GameView.Transcript[WinEvent.CheckedWinSourceIndex(EventIdx)];
        Pages.emplace_back(WinDialog::WinPage{*Win, Source, WinEvent}, WinGameInfo);
    }
    const bool AskDealer = LastEvent.Data.at(1) &&
                           GameView.GameInfo.CommonData.PlayerSeats[System.SelfPlayerIdx] == 0;
    WinnerDialog = std::make_shared<WinDialog>(*this, WinDialogOptions{}, std::move(Pages),
        [this, AskDealer] {
            WinnerDialog.reset();
            if (AskDealer) {
                StartDeclaration(TranscriptEventType::GameEndOk);
            } else {
                System.Client->SendInput({.Type = TranscriptEventType::GameEndOk,
                                          .Player = System.SelfPlayerIdx});
            }
        });
    App.AddChild(WinnerDialog);
    App.AddDialog(WinnerDialog);
}

void GameScreen::CancelInteractive() {
    Menu.reset();
    EventSelector.reset();
    WinnerDialog.reset();
}

void GameScreen::ProcessEvent(const FTranscriptEvent& Event) {
    switch (Event.Type) {
    case TranscriptEventType::Discard: {
        LastDiscardPlayer = Event.Player;
        bLastDiscardWasPicked = Event.bIsLastPickedTile;
        break;
    }
    case TranscriptEventType::Call:
    case TranscriptEventType::CallFirstPhase:
    case TranscriptEventType::CallAnnouncement: {
        const bool Announced = Event.Type == TranscriptEventType::CallAnnouncement;
        PlayerLastCalls[Event.Player] = {
            .Type = static_cast<CallType>(Event.Data[0]),
            .Time = std::chrono::system_clock::now(),
            .Announced = Announced,
            .Tiles = Announced ? Event.Tiles : std::vector<FTile>{},
        };
        break;
    }
    case TranscriptEventType::GameStart: {
        LastDiscardPlayer = -1;
        bLastDiscardWasPicked = false;
        for (auto& Call : PlayerLastCalls)
            Call = {};
        break;
    }
    default: {
        break;
    }
    }
    Update();
}

void GameScreen::ProcessCommand(Command Cmd) {
    SPDLOG_INFO("Player {} frontend command {}", System.SelfPlayerIdx, static_cast<int32>(Cmd));
    switch (Cmd) {
    case Command::ReadyForCall: {
        StartCall();
        break;
    }
    case Command::ReadyForDiscard: {
        StartCall(true);
        break;
    }
    case Command::ReadyForPatterns:
        Claimed.clear();
        StartPatternMenu();
        break;
    case Command::ReadyForWallGameDeclaration: {
        StartDeclaration(TranscriptEventType::WallGameDeclaration,
                         WinMatch.IsTenPaiAtWallGame(System.SelfPlayerIdx));
        break;
    }
    case Command::ReadyForGameEnd: {
        StartWinDialog();
        break;
    }
    case Command::CancelReady: {
        CancelInteractive();
        break;
    }
    default: {
        assert(false);
        break;
    }
    }
}

ScrollableMenu::ScrollableMenu(const CursesRect& InRect, std::vector<std::vector<chtype>> InItems,
                               std::function<void(int32)> InOnItemSelected,
                               std::function<void()> InOnCancel)
    : CursesWindow(InRect), Items(std::move(InItems)), OnItemSelected(std::move(InOnItemSelected)),
      OnCancel(std::move(InOnCancel)) {}

ScrollableMenu::~ScrollableMenu() = default;

void ScrollableMenu::Select(int32 Index) {
    CurrentActive = Index;
    CurrentVisibleStart = std::clamp(Index - Dimensions.height / 2, 0,
                                    std::max(0, static_cast<int32>(Items.size()) - Dimensions.height));
}

void ScrollableMenu::Update() {
    werase(Window);

    for (int i = 0; i < Dimensions.height; ++i) {
        if (static_cast<std::size_t>(CurrentVisibleStart + i) >= Items.size()) {
            break;
        }
        mvwaddchnstr(Window, i, 2, Items[CurrentVisibleStart + i].data(),
                     Items[CurrentVisibleStart + i].size());
    }

    mvwaddch(Window, CurrentActive - CurrentVisibleStart, 0, '>');
    if (CurrentVisibleStart != 0) {
        mvwaddch(Window, 0, Dimensions.width - 1, ACS_UARROW);
    }
    if (static_cast<std::size_t>(CurrentVisibleStart + Dimensions.height) < Items.size()) {
        mvwaddch(Window, Dimensions.height - 1, Dimensions.width - 1, ACS_DARROW);
    }
}

void ScrollableMenu::ProcessEvents() {
    int c;
    while ((c = getch()) != ERR) {
        switch (c) {
        case KEY_UP:
            MoveCursor(false, false);
            break;
        case KEY_DOWN:
            MoveCursor(true, false);
            break;

        case KEY_PPAGE:
        case KEY_SR:
        case KEY_LEFT: {
            MoveCursor(false, true);
            break;
        }

        case KEY_NPAGE:
        case KEY_SF:
        case KEY_RIGHT: {
            MoveCursor(true, true);
            break;
        }

        case KEY_ENTER:
        case '\n': {
            OnItemSelected(CurrentActive);
            return;
        }

        case 27: { // Escape key
            OnCancel();
            return;
        }
        }
    }
    Update();
}

void ScrollableMenu::MoveCursor(bool bForward, bool bShift) {
    if (bShift) {
        if (bForward) {
            if (static_cast<std::size_t>(CurrentVisibleStart + Dimensions.height) >= Items.size()) {
                CurrentActive = Items.size() - 1;
            } else {
                const int32 Offset =
                    std::min(CurrentVisibleStart + Dimensions.height,
                             std::max(static_cast<int32>(Items.size()) - Dimensions.height, 0)) -
                    CurrentVisibleStart;
                CurrentVisibleStart += Offset;
                CurrentActive += Offset;
            }
        } else {
            if (CurrentVisibleStart == 0) {
                CurrentActive = 0;
            } else {
                const int32 Offset =
                    CurrentVisibleStart - std::max(CurrentVisibleStart - Dimensions.height, 0);
                CurrentVisibleStart -= Offset;
                CurrentActive -= Offset;
            }
        }
        return;
    }

    if (bForward) {
        const int32 CurrentVisibleEnd =
            std::min(CurrentVisibleStart + Dimensions.height, static_cast<int32>(Items.size())) - 1;

        if (CurrentActive == static_cast<int32>(Items.size() - 1)) {
            CurrentVisibleStart = CurrentActive = 0;
        } else if (CurrentActive == CurrentVisibleEnd) {
            ++CurrentVisibleStart;
            ++CurrentActive;
        } else {
            ++CurrentActive;
        }
    } else {
        if (CurrentActive == 0) {
            CurrentVisibleStart = std::max(static_cast<int32>(Items.size()) - Dimensions.height, 0);
            CurrentActive = Items.size() - 1;
        } else if (CurrentActive == CurrentVisibleStart) {
            --CurrentVisibleStart;
            --CurrentActive;
        } else {
            --CurrentActive;
        }
    }
}

namespace {

enum class Direction {
    Up,
    Down,
    Left,
    Right,
};

constexpr Direction GetDirection(int Key) {
    switch (Key) {
    case KEY_UP:
    case KEY_SR:
        return Direction::Up;
    case KEY_DOWN:
    case KEY_SF:
        return Direction::Down;
    case KEY_LEFT:
    case KEY_SLEFT:
        return Direction::Left;
    case KEY_RIGHT:
    case KEY_SRIGHT:
        return Direction::Right;
    default:
        assert(false);
        return Direction::Right;
    }
}

constexpr bool IsShift(int Key) {
    return Key == KEY_SR || Key == KEY_SF || Key == KEY_SLEFT || Key == KEY_SRIGHT;
}

constexpr int GetDefaultDirectionKey(int32 HandIdx) {
    switch (HandIdx) {
    case 0:
        return KEY_RIGHT;
    case 1:
        return KEY_UP;
    case 2:
        return KEY_LEFT;
    case 3:
        return KEY_DOWN;
    default:
        assert(false);
        return KEY_RIGHT;
    }
}

constexpr int GetRevDefaultDirectionKey(int32 HandIdx) {
    switch (HandIdx) {
    case 0:
        return KEY_LEFT;
    case 1:
        return KEY_DOWN;
    case 2:
        return KEY_RIGHT;
    case 3:
        return KEY_UP;
    default:
        assert(false);
        return KEY_LEFT;
    }
}

bool IsWithinCone(Direction Dir, std::pair<int, int> Diff, bool bRelaxed) {
    // In typical terminals character cells are 1:2
    auto [Y, X] = Diff;
    Y *= 2;

    switch (Dir) {
    case Direction::Right:
        return X > 0 && (bRelaxed || std::abs(Y) <= X);
    case Direction::Left:
        return X < 0 && (bRelaxed || std::abs(Y) <= -X);
    case Direction::Up:
        return Y < 0 && (bRelaxed || std::abs(X) <= -Y);
    case Direction::Down:
        return Y > 0 && (bRelaxed || std::abs(X) <= Y);
    default:
        assert(false);
        return false;
    }
}

} // namespace

EventSelectionManager::EventSelectionManager(GameScreen& InParent, AllowedEvents InSelectionRule,
                                             std::function<void(FTranscriptEvent)> InOnComplete,
                                             std::function<void()> InOnCancel, bool InAutoComplete,
                                             bool InAutoCompleteInitial, bool InIsMultiple)
    : Parent(InParent), SelectionRule(std::move(InSelectionRule)), bAutoComplete(InAutoComplete),
      bAutoCompleteOnInitial(InAutoCompleteInitial), bIsMultiple(InIsMultiple),
      OnComplete(std::move(InOnComplete)), OnCancel(std::move(InOnCancel)) {}

void EventSelectionManager::Initialize() {
    UpdateSelectableTiles();
    if (CheckCompleteSelection(true)) {
        return;
    }

    assert(!SelectableTiles.empty());
    if (SelectionRule.Calls.front().Event.Type == TranscriptEventType::Discard) {
        CurrentActive = *SelectableTiles.rbegin();
    } else {
        CurrentActive = *SelectableTiles.begin();
    }
    if (std::find(CurrentSelectedTiles.begin(), CurrentSelectedTiles.end(), CurrentActive) !=
        CurrentSelectedTiles.end()) {
        MoveCursor(GetDefaultDirectionKey(CurrentActive.HandIdx), false);
    }
}

EventSelectionManager::~EventSelectionManager() = default;

void EventSelectionManager::MoveCursor(int Key, bool bShift) {
    if (CurrentActive.HandIdx == -1) {
        return;
    }

    const auto Dir = GetDirection(Key);

    std::vector<std::pair<double, TileEntry>> Candidates;
    const auto ProcessPosition = [&](int Y, int X, const TileEntry& Tile, bool bRelaxed) {
        const std::pair Diff{Y - CurrentActive.y, X - CurrentActive.x};
        const double DiffNorm = Diff.first * Diff.first + Diff.second * Diff.second;
        if (IsWithinCone(Dir, Diff, bRelaxed)) {
            Candidates.emplace_back(DiffNorm, Tile);
        }
    };
    for (const auto& Tile : SelectableTiles) {
        ProcessPosition(Tile.y, Tile.x, Tile, false);
    }
    if (Candidates.empty()) {
        for (const auto& Tile : SelectableTiles) {
            ProcessPosition(Tile.y, Tile.x, Tile, true);
        }
    }
    if (Candidates.empty()) {
        // Warparound
        for (const auto& Tile : SelectableTiles) {
            ProcessPosition(Tile.y - LINES, Tile.x, Tile, false);
            ProcessPosition(Tile.y + LINES, Tile.x, Tile, false);
            ProcessPosition(Tile.y, Tile.x - COLS, Tile, false);
            ProcessPosition(Tile.y, Tile.x + COLS, Tile, false);
        }
    }
    if (Candidates.empty()) {
        for (const auto& Tile : SelectableTiles) {
            ProcessPosition(Tile.y - LINES, Tile.x, Tile, true);
            ProcessPosition(Tile.y + LINES, Tile.x, Tile, true);
            ProcessPosition(Tile.y, Tile.x - COLS, Tile, true);
            ProcessPosition(Tile.y, Tile.x + COLS, Tile, true);
        }
    }

    if (bShift) {
        CurrentActive = std::max_element(Candidates.begin(), Candidates.end())->second;
    } else {
        CurrentActive = std::min_element(Candidates.begin(), Candidates.end())->second;
    }
}

void EventSelectionManager::ProcessEvents() {
    SCOPE_EXIT({ Parent.Update(); });

    int c;
    while ((c = getch()) != ERR) {
        switch (c) {
        case KEY_UP:
        case KEY_DOWN:
        case KEY_LEFT:
        case KEY_RIGHT:
        case KEY_SR:
        case KEY_SF:
        case KEY_SLEFT:
        case KEY_SRIGHT: {
            MoveCursor(c, IsShift(c));
            break;
        }

        case KEY_PPAGE: {
            MoveCursor(GetRevDefaultDirectionKey(CurrentActive.HandIdx), true);
            break;
        }
        case KEY_NPAGE: {
            MoveCursor(GetDefaultDirectionKey(CurrentActive.HandIdx), true);
            break;
        }

        case KEY_ENTER:
        case '\n': {
            if (CurrentActive.HandIdx != -1) {
                const TileIndex ActiveIdx = CurrentActive;
                if (!EraseSingle(CurrentSelectedTiles, ActiveIdx)) {
                    CurrentSelectedTiles.emplace_back(ActiveIdx);
                }

                UpdateSelectableTiles();
                if (CheckCompleteSelection(false)) {
                    return;
                }
                MoveCursor(GetDefaultDirectionKey(CurrentActive.HandIdx), false);
            }
            break;
        }

        case 27: {
            OnCancel();
            return;
        }
        }
    }
}

static bool IsCompatible(const std::vector<FTile>& SortedTarget,
                         const std::vector<FTile>& SortedCurrent, const FTile& New) {
    auto Current = SortedCurrent;
    Current.insert(std::upper_bound(Current.begin(), Current.end(), New), New);
    return std::includes(SortedTarget.begin(), SortedTarget.end(), Current.begin(), Current.end(),
                         TileComparatorSuitRank{});
}

std::vector<FTile> EventSelectionManager::GetSelectedTiles() const {
    std::vector<FTile> SelectedTiles;
    const auto& Hand = Parent.GetHand();
    for (const auto& Tile : CurrentSelectedTiles) {
        SelectedTiles.emplace_back(Hand.PureHand[Tile.TileIdx]);
    }
    return SelectedTiles;
}

static std::vector<FTile> TryAutoAssign(const std::vector<FTile>& Target,
                                        const std::vector<FTile>& PureHand,
                                        const std::vector<FTile>& SelectedTiles, bool bIsMultiple) {

    // A red five belongs to the same group as the other three fives.
    // Keep the actual tile types when submitting the selection.
    std::map<FTile, std::size_t, TileComparatorSuitRank> TargetTileCount;
    std::map<FTile, std::vector<FTile>, TileComparatorSuitRank> AssignedTiles;
    for (const auto& Tile : Target) {
        ++TargetTileCount[Tile];
    }

    auto Hand = PureHand;
    std::sort(Hand.begin(), Hand.end());
    for (const auto& Tile : SelectedTiles) {
        EraseSingle(Hand, Tile);
        AssignedTiles[Tile].emplace_back(Tile);
    }

    const TileComparatorSuitRank TileCmp;
    for (const auto& [Tile, Count] : TargetTileCount) {
        const std::size_t Remainder = Count - AssignedTiles[Tile].size();
        if (Remainder == 0) {
            continue;
        }

        const auto [Begin, End] = std::equal_range(Hand.begin(), Hand.end(), Tile, TileCmp);
        const auto NumTilesInHand = static_cast<std::size_t>(End - Begin);
        // There are multiple possible tiles. If the order does not matter (bIsMultiple), this
        // is permissible if we take all the tiles
        if (Remainder > NumTilesInHand ||
            (*Begin != *(End - 1) && (!bIsMultiple || Remainder < NumTilesInHand))) {
            return {};
        }
        AssignedTiles[Tile].insert(AssignedTiles[Tile].end(), Begin, Begin + Remainder);
    }

    std::map<FTile, std::size_t, TileComparatorSuitRank> TileIndices;
    std::vector<FTile> Out;
    for (const auto& Tile : Target) {
        assert(TileIndices[Tile] < AssignedTiles[Tile].size());
        Out.emplace_back(AssignedTiles[Tile][TileIndices[Tile]++]);
    }
    return Out;
}

void EventSelectionManager::UpdateSelectableTiles() {
    assert(!SelectionRule.Calls.empty());
    if (SelectionRule.Calls[0].Event.Type != TranscriptEventType::Call) {
        UpdateSelectableTilesByCandidates();
        return;
    }

    const auto Type = static_cast<CallType>(SelectionRule.Calls[0].Event.Data[0]);
    if (Type == CallType::JokerExchange) {
        UpdateSelectableTilesJokerExchange();
    } else {
        UpdateSelectableTilesByCandidates();
    }
}

void EventSelectionManager::UpdateSelectableTilesByCandidates() {
    const auto& Hand = Parent.GetHand();
    if (SortedCandidates.empty()) {
        SortedCandidates.reserve(SelectionRule.Calls.size());
        for (const auto& Candidate : SelectionRule.Calls) {
            auto Tiles = Candidate.Event.Tiles;
            if (Candidate.CalledTileIndex != -1) {
                Tiles.erase(Tiles.begin() + Candidate.CalledTileIndex);
            }
            std::sort(Tiles.begin(), Tiles.end());
            SortedCandidates.emplace_back(std::move(Tiles));
        }

        if (SelectionRule.bForceSelectLastPickedTile) {
            CurrentSelectedTiles.emplace_back(TileIndex{
                .HandIdx = 0,
                .ExposureIdx = -1,
                .TileIdx = Hand.PureHand.size() - 1,
            });
            bPartlyFixed = true;
        }
    }

    auto SortedSelectedTiles = GetSelectedTiles();
    std::sort(SortedSelectedTiles.begin(), SortedSelectedTiles.end());

    SelectableTiles.clear();
    const auto Tiles = Parent.Hands[0]->GetTilePositions();
    for (const auto& It : Tiles) {
        if (It.ExposureIdx != -1) {
            continue;
        }
        if (auto FoundIt = std::find(CurrentSelectedTiles.begin(), CurrentSelectedTiles.end(),
                                     TileEntry{It, 0});
            FoundIt != CurrentSelectedTiles.end()) {
            if (FoundIt != CurrentSelectedTiles.begin() || !bPartlyFixed) {
                SelectableTiles.emplace(TileEntry{It, 0});
            }
            continue;
        }

        const auto& Tile = Hand.PureHand[It.TileIdx];
        bool bIsCompatible = false;
        for (const auto& Candidate : SortedCandidates) {
            if (IsCompatible(Candidate, SortedSelectedTiles, Tile)) {
                bIsCompatible = true;
                break;
            }
        }
        if (bIsCompatible) {
            SelectableTiles.emplace(TileEntry{It, 0});
        }
    }
}

void EventSelectionManager::UpdateSelectableTilesJokerExchange() {
    if (!bIsJokerExchange) {
        bIsJokerExchange = true;

        const auto HandTiles = Parent.Hands[0]->GetTilePositions();
        std::vector<TileEntry> HandTileEntries;
        for (const auto& It : HandTiles) {
            if (It.ExposureIdx != -1) {
                continue;
            }
            if (HandTileEntries.size() <= It.TileIdx) {
                HandTileEntries.resize(It.TileIdx + 1);
            }
            HandTileEntries[It.TileIdx] = TileEntry{It, 0};
        }

        std::vector<std::pair<TileEntry, TileEntry>> JokerExchangePairs;
        const auto& Hand = Parent.GetHand().PureHand;
        for (const auto& [Event, CalledTileIndex] : SelectionRule.Calls) {
            const int32 PlayerIdx = Event.Data[1];
            const int32 ExposureIdx = Event.Data[2];
            const int32 TileIdx = Event.Data[3];

            const int32 DisplayIdx = Parent.PlayerDisplayPositions[PlayerIdx];
            const auto& TilePositions = Parent.Hands[DisplayIdx]->GetTilePositions();
            auto It = std::find_if(TilePositions.begin(), TilePositions.end(),
                                   [ExposureIdx, TileIdx](const HandWindow::TileEntry& Entry) {
                                       return Entry.ExposureIdx == ExposureIdx &&
                                              Entry.TileIdx == static_cast<std::size_t>(TileIdx);
                                   });
            assert(It != TilePositions.end());
            for (std::size_t i = 0; i < Hand.size(); ++i) {
                if (IsSameSuitRank(Event.Tiles[0], Hand[i])) {
                    JokerExchangePairs.emplace_back(HandTileEntries[i], TileEntry{*It, DisplayIdx});
                }
            }
        }
        for (const auto& [Self, Other] : JokerExchangePairs) {
            JokerExchangeMapSelf[Self].first = Self;
            JokerExchangeMapSelf[Self].second.emplace_back(Other);

            JokerExchangeMapOther[Other].first = Other;
            JokerExchangeMapOther[Other].second.emplace_back(Self);
        }

        if (SelectionRule.bForceSelectLastPickedTile) {
            CurrentSelectedTiles.emplace_back(TileIndex{
                .HandIdx = 0,
                .ExposureIdx = -1,
                .TileIdx = Hand.size() - 1,
            });
            bPartlyFixed = true;
        }

        if (bAutoCompleteOnInitial) {
            if (JokerExchangeMapSelf.size() == 1) {
                CurrentSelectedTiles.emplace_back(JokerExchangeMapSelf.begin()->first);
                bPartlyFixed = true;
            }
            if (JokerExchangeMapOther.size() == 1) {
                CurrentSelectedTiles.emplace_back(JokerExchangeMapOther.begin()->first);
                bPartlyFixed = true;
            }
        }
    }

    SelectableTiles.clear();
    if (CurrentSelectedTiles.size() == 1) {
        const auto& Tile = CurrentSelectedTiles[0];
        const auto& [SelectedEntry, OtherEntries] = JokerExchangeMapSelf.count(Tile)
                                                        ? JokerExchangeMapSelf.at(Tile)
                                                        : JokerExchangeMapOther.at(Tile);

        if (!bPartlyFixed) {
            SelectableTiles.emplace(SelectedEntry);
        }
        SelectableTiles.insert(OtherEntries.begin(), OtherEntries.end());
    } else {
        for (const auto& Map :
             {std::cref(JokerExchangeMapSelf), std::cref(JokerExchangeMapOther)}) {
            for (const auto& [Index, Data] : Map.get()) {
                const auto& [Entry, OtherEntries] = Data;
                SelectableTiles.emplace(Entry);
            }
        }
    }
}

bool EventSelectionManager::CheckCompleteSelection(bool bIsInit) {
    const bool ShouldAutoComplete =
        (bIsInit && bAutoCompleteOnInitial) || (!bIsInit && bAutoComplete);

    if (bIsJokerExchange) {
        if (CurrentSelectedTiles.size() == 1 && ShouldAutoComplete) {
            const auto& Tile = CurrentSelectedTiles[0];
            if (JokerExchangeMapSelf.count(Tile) && JokerExchangeMapSelf[Tile].second.size() == 1) {
                CurrentSelectedTiles.emplace_back(JokerExchangeMapSelf[Tile].second[0]);
            } else if (JokerExchangeMapOther.count(Tile) &&
                       JokerExchangeMapOther[Tile].second.size() == 1) {
                CurrentSelectedTiles.emplace_back(JokerExchangeMapOther[Tile].second[0]);
            }
        }

        if (CurrentSelectedTiles.size() >= 2) {
            if (bIsInit) {
                bFullyFixed = true;
            }
            CompleteSelectionJokerExchange();
            return true;
        }
    } else {
        auto SelectedTiles = GetSelectedTiles();
        if (SelectedTiles.size() == SortedCandidates[0].size()) {
            if (bIsInit) {
                bFullyFixed = true;
            }
            CompleteSelection(std::move(SelectedTiles));
            return true;
        }

        auto SortedSelectedTiles = SelectedTiles;
        std::sort(SortedSelectedTiles.begin(), SortedSelectedTiles.end());

        std::vector<std::size_t> FilteredCandidateIndices;
        for (std::size_t i = 0; i < SortedCandidates.size(); ++i) {
            if (std::includes(SortedCandidates[i].begin(), SortedCandidates[i].end(),
                              SortedSelectedTiles.begin(), SortedSelectedTiles.end(),
                              TileComparatorSuitRank{})) {
                FilteredCandidateIndices.emplace_back(i);
            }
        }

        const auto& Hand = Parent.GetHand();

        assert(SortedCandidates.empty() || !FilteredCandidateIndices.empty());
        if (FilteredCandidateIndices.size() == 1 && ShouldAutoComplete) {
            if (auto Result = TryAutoAssign(SortedCandidates[FilteredCandidateIndices[0]],
                                            Hand.PureHand, SelectedTiles, bIsMultiple);
                !Result.empty()) {
                if (bIsInit) {
                    bFullyFixed = true;
                }
                CompleteSelection(std::move(Result));
                return true;
            }
        }
    }
    return false;
}

std::vector<HandHighlightInfo> EventSelectionManager::GetHighlightInfo() const {
    if (bIsJokerExchange) {
        return GetHighlightInfoJokerExchange();
    }

    const auto& Hand = Parent.GetHand();
    std::vector<HighlightType> Out(Hand.PureHand.size(), HighlightType::Disabled);
    for (const auto& Tile : SelectableTiles) {
        Out[Tile.TileIdx] = HighlightType::Normal;
    }
    for (const auto& Tile : CurrentSelectedTiles) {
        Out[Tile.TileIdx] = HighlightType::Selected;
    }
    if (!Menu && CurrentActive.HandIdx != -1) {
        Out[CurrentActive.TileIdx] = HighlightType::Active;
    }
    return {{.PureHand = std::move(Out)}};
}

static void SetHighlight(std::vector<HandHighlightInfo>& Out,
                         const EventSelectionManager::TileIndex& Index, HighlightType Type) {
    auto& Info = Out[Index.HandIdx];
    if (Index.ExposureIdx == -1) {
        Info.PureHand[Index.TileIdx] = Type;
    } else {
        Info.Exposures[Index.ExposureIdx][Index.TileIdx] = Type;
    }
}

std::vector<HandHighlightInfo> EventSelectionManager::GetHighlightInfoJokerExchange() const {
    std::vector<HandHighlightInfo> Out(4);
    for (std::size_t i = 0; i < Parent.PlayerDisplayPositions.size(); ++i) {
        const auto& Hand = Parent.GetHand(i);
        auto& OutExposures = Out[Parent.PlayerDisplayPositions[i]].Exposures;
        OutExposures.resize(Hand.Exposures.size());
        for (std::size_t j = 0; j < Hand.Exposures.size(); ++j) {
            const auto& Exposure = Hand.Exposures[j];
            auto& Highlights = OutExposures[j];
            Highlights.resize(Exposure.Tiles.size(), HighlightType::Disabled);
        }
    }
    Out[0].PureHand.resize(Parent.GetHand().PureHand.size(), HighlightType::Disabled);
    for (const auto& Tile : SelectableTiles) {
        SetHighlight(Out, Tile, HighlightType::Normal);
    }
    for (const auto& Tile : CurrentSelectedTiles) {
        SetHighlight(Out, Tile, HighlightType::Selected);
    }
    if (!Menu && CurrentActive.HandIdx != -1) {
        SetHighlight(Out, CurrentActive, HighlightType::Active);
    }
    return Out;
}

static std::vector<FTranscriptEvent> GetCallCandidates(const AllowedEvents& Allowed,
                                                       const std::vector<FTile>& Tiles,
                                                       bool bIsLastPickedTile) {
    std::vector<FTranscriptEvent> Out;
    for (const auto& Call : Allowed.Calls) {
        auto RemainingTiles = Tiles;

        std::vector<FTile> RealTiles;
        for (std::size_t i = 0; i < Call.Event.Tiles.size(); ++i) {
            if (static_cast<int32>(i) == Call.CalledTileIndex) {
                RealTiles.emplace_back(Call.Event.Tiles[i]);
                continue;
            }
            auto It = std::find_if(RemainingTiles.begin(), RemainingTiles.end(),
                                   [&Call, i](const FTile& Tile) {
                                       return IsSameSuitRank(Tile, Call.Event.Tiles[i]);
                                   });
            if (It == RemainingTiles.end()) {
                break;
            }
            RealTiles.emplace_back(*It);
            RemainingTiles.erase(It);
        }
        if (RealTiles.size() >= Call.Event.Tiles.size()) {
            // Success
            auto Event = Call.Event;
            Event.Tiles = std::move(RealTiles);
            Event.bIsLastPickedTile = bIsLastPickedTile;
            Out.emplace_back(std::move(Event));
        }
    }
    return Out;
}

void EventSelectionManager::CompleteSelection(std::vector<FTile> Tiles) {
    const bool bIsLastPickedTile =
        Parent.GameView.HasDrawnTile(Parent.System.SelfPlayerIdx) &&
        !CurrentSelectedTiles.empty() &&
        CurrentSelectedTiles.back().TileIdx == Parent.GetHand().PureHand.size() - 1;

    auto CallCandidates = GetCallCandidates(SelectionRule, Tiles, bIsLastPickedTile);
    assert(!CallCandidates.empty());
    if (CallCandidates.size() == 1) {
        OnComplete(std::move(CallCandidates[0]));
        return;
    }

    std::vector<std::vector<chtype>> Names;
    for (const auto& Candidate : CallCandidates) {
        Names.emplace_back(Parent.GetCallEventName(Candidate));
    }
    const auto& ParentMenuDimension = Parent.Menu->GetDimensions();
    Menu = std::make_shared<ScrollableMenu>(
        GetMenuRect(ParentMenuDimension.y + ParentMenuDimension.height, ParentMenuDimension.x,
                    Names),
        std::move(Names),
        [this, Candidates = std::move(CallCandidates)](int32 Item) {
            OnComplete(std::move(Candidates[Item]));
        },
        [this] {
            auto* That = this;
            Menu.reset();
            if (That->bFullyFixed) {
                That->OnCancel();
            } else {
                That->CurrentSelectedTiles.pop_back();
            }
        });
    Parent.App.AddChild(Menu);
    Parent.App.AddDialog(Menu);
}

void EventSelectionManager::CompleteSelectionJokerExchange() {
    assert(CurrentSelectedTiles.size() == 2);
    const auto SelfTileIdx =
        CurrentSelectedTiles[0].HandIdx == 0 ? CurrentSelectedTiles[0] : CurrentSelectedTiles[1];
    const auto OtherTileIdx =
        CurrentSelectedTiles[0].HandIdx == 0 ? CurrentSelectedTiles[1] : CurrentSelectedTiles[0];
    const auto SelfTile = Parent.GetHand().PureHand[SelfTileIdx.TileIdx];
    for (const auto& [Event, _] : SelectionRule.Calls) {
        const int32 PlayerIdx = Event.Data[1];
        const int32 ExposureIdx = Event.Data[2];
        const int32 TileIdx = Event.Data[3];
        if (IsSameSuitRank(SelfTile, Event.Tiles[0]) &&
            OtherTileIdx == TileIndex{Parent.PlayerDisplayPositions[PlayerIdx], ExposureIdx,
                                      static_cast<std::size_t>(TileIdx)}) {
            OnComplete(Event);
            return;
        }
    }
}
