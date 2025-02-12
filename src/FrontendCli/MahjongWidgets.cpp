// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <array>
#include <unordered_map>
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

    const auto TileStr = Tile.ToString();

    const bool bShouldNumberStandout =
        IsTransparent(Tile.Type) || (OriginalTile && OriginalTile->Rank == -1);
    const int NumberColor =
        bShouldNumberStandout
            ? (IsAka(Tile.Type) ? ColorPairs::RED_WHITE : ColorPairs::BLACK_WHITE)
            : (IsAka(Tile.Type) ? ColorPairs::RED_BLACK : ColorPairs::WHITE_BLACK);

    if (NumberColor != ColorPairs::WHITE_BLACK) {
        wattron(Window, NumberColor);
    }
    wprintw(Window, TileStr.substr(0, 1).c_str());
    if (NumberColor != ColorPairs::WHITE_BLACK) {
        wattroff(Window, NumberColor);
    }

    const bool bShouldSuitStandout =
        IsTransparent(Tile.Type) || (OriginalTile && OriginalTile->Suit == TileSuit::Wild);
    int SuitColor = bShouldSuitStandout ? ColorPairs::BLACK_WHITE : ColorPairs::WHITE_BLACK;
    for (const auto& [Suit, Color, ColorReverse] : SuitColors) {
        if (Suit == Tile.Suit) {
            SuitColor = bShouldSuitStandout ? ColorReverse : Color;
            break;
        }
    }
    if (SuitColor != ColorPairs::WHITE_BLACK) {
        wattron(Window, SuitColor);
    }
    wprintw(Window, TileStr.c_str() + 1);
    if (SuitColor != ColorPairs::WHITE_BLACK) {
        wattroff(Window, SuitColor);
    }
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

void DiscardsWindow::Update(const FDiscards& Discards, int TilesPerRow) {
    std::size_t Start = 0;
    std::vector<TileRow> Rows;
    while (Start < Discards.Tiles.size()) {
        const std::size_t End = std::min(Start + TilesPerRow, Discards.Tiles.size());
        Rows.emplace_back(TileRow{
            .Tiles = {Discards.Tiles.begin() + Start, Discards.Tiles.begin() + End},
            .Orientations = {Discards.TileOrientations.begin() + Start,
                             Discards.TileOrientations.begin() + End},
        });
        Start = End;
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
    int32 SidewaysTileIndex, TileTableWindow::Orientation Orien,
    const std::vector<HighlightType>& Highlight) {
    std::vector<FTile> Tiles = Exposure.Tiles;
    std::vector<FTile> OriginalTiles = Exposure.OriginalTiles;
    if (Exposure.CalledTileIndex != -1) {
        const auto CalledTile = Tiles[Exposure.CalledTileIndex];
        Tiles.erase(Tiles.begin() + Exposure.CalledTileIndex);
        Tiles.insert(Tiles.begin() + SidewaysTileIndex, CalledTile);

        const auto CalledOriginalTile = OriginalTiles[Exposure.CalledTileIndex];
        OriginalTiles.erase(OriginalTiles.begin() + Exposure.CalledTileIndex);
        OriginalTiles.insert(OriginalTiles.begin() + SidewaysTileIndex, CalledOriginalTile);
    }

    std::vector<std::pair<int, int>> TilePositions;

    int CurX = x;
    int CurY = y;
    int StackX = -1;
    int StackY = -1;
    for (int32 i = Tiles.size() - 1; i >= 0; --i) {
        if (i == static_cast<int32>(Tiles.size() - 1) &&
            Exposure.Type == ExposureType::SemiOpenKong) {
            continue;
        }

        auto TileOrienRaw =
            i == SidewaysTileIndex ? TileOrientation::Sideways : TileOrientation::Normal;
        if (Exposure.Type == ExposureType::ConcealedKong &&
            (i == 0 || i == static_cast<int32>(Tiles.size() - 1))) {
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

        Out.emplace_back(Y, X, Tiles[i], OriginalTiles[i], TileOrien,
                         Highlight.size() > static_cast<std::size_t>(i) ? Highlight[i]
                                                                        : HighlightType::Normal);
        TilePositions.emplace_back(Y, X);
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
    std::reverse(TilePositions.begin(), TilePositions.end());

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
        Out.emplace_back(Y, X, Tiles.back(), OriginalTiles.back(), TileOrien,
                         Highlight.size() >= Exposure.Tiles.size() ? Highlight.back()
                                                                   : HighlightType::Normal);
        TilePositions.emplace_back(Y, X);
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

void HandWindow::Update(const FHand& Hand, const std::optional<HandHighlightInfo>& Highlight) {
    const auto PureHandPositions = TileTableWindow::Update(
        {{.Tiles = Hand.PureHand,
          .Orientations{Hand.PureHand.size(), TileOrientation::Normal},
          .Highlight = Highlight ? Highlight->PureHand : std::vector<HighlightType>{}}});
    TilePositions.clear();
    for (std::size_t i = 0; i < PureHandPositions.size(); ++i) {
        TilePositions.emplace_back(TileEntry{
            .y = PureHandPositions[i].first + Dimensions.y,
            .x = PureHandPositions[i].second + Dimensions.x,
            .ExposureIdx = -1,
            .TileIdx = i,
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
            Tiles, CurY, CurX, Exposure, GetSidewaysTileIndex(Exposure), Orien,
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
                            int32 Seat, int32 Score, const CenterSquareOptions& Options) {
    std::string Out;
    if (Seat == 0) {
        Out = "E";
    } else if (Seat == 1) {
        Out = "S";
    } else if (Seat == 2) {
        Out = "W";
    } else if (Seat == 3) {
        Out = "N";
    }

    Out += ' ';
    Out += std::to_string(Score / Options.ScoreResolution);

    if (DisplayPosition == 0 || DisplayPosition == 2) {
        const int X = (Dimensions.width - Out.size()) / 2;
        mvwaddstr(Window, DisplayPosition == 0 ? Dimensions.height - 2 : 1, X, Out.c_str());
    } else {
        const int Y = (Dimensions.height - Out.size()) / 2;
        const int X = DisplayPosition == 1 ? Dimensions.width - 2 : 1;
        for (std::size_t i = 0; i < Out.size(); ++i) {
            mvwaddch(Window, Y + i, X, Out[i]);
        }
    }
}

void CenterSquare::Update(const FGameInfo& GameInfo) {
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
                            GameInfo.PlayerPersistentStates[i].Score, Options);
        }
    }
}

GameScreen::GameScreen(CursesApplication& App, std::vector<int32> InPlayerDisplayPositions)
    : PlayerDisplayPositions(std::move(InPlayerDisplayPositions)) {
    Dimensions = {LINES, COLS, 0, 0};
    Square = std::make_shared<CenterSquare>(*this, CenterSquareOptions{
                                                       .Height = 13,
                                                       .Width = 24,
                                                       .bShowRiichiAmount = true,
                                                   });
    App.AddChild(Square);

    Discards.resize(4);
    Hands.resize(4);
    for (std::size_t i = 0; i < PlayerDisplayPositions.size(); ++i) {
        const int32 DisplayPosition = PlayerDisplayPositions[i];
        if (DisplayPosition != -1) {
            Discards[DisplayPosition] =
                std::make_shared<DiscardsWindow>(*this, 6, 4, 1, DisplayPosition);
            App.AddChild(Discards[DisplayPosition]);
            Hands[DisplayPosition] = std::make_shared<HandWindow>(*this, 18, 4, DisplayPosition);
            App.AddChild(Hands[DisplayPosition]);

            if (DisplayPosition == 0) {
                SelfPlayerIndex = i;
            }
        }
    }
}

GameScreen::~GameScreen() = default;

const CursesRect& GameScreen::GetCenterSquareDimensions() const {
    return Square->GetDimensions();
}

void GameScreen::SetGameInfo(const FGameInfo& InGameInfo) {
    GameInfo = InGameInfo;
}

void GameScreen::Update() {
    Square->Update(GameInfo);

    std::vector<HandHighlightInfo> HighlightInfo;
    if (TileSelector) {
        HighlightInfo = TileSelector->GetHighlightInfo();
    }

    for (std::size_t i = 0; i < PlayerDisplayPositions.size(); ++i) {
        const int32 DisplayPosition = PlayerDisplayPositions[i];
        if (DisplayPosition != -1) {
            Discards[DisplayPosition]->Update(GameInfo.PlayerStates[i].Discards);
            if (static_cast<std::size_t>(DisplayPosition) < HighlightInfo.size()) {
                Hands[DisplayPosition]->Update(GameInfo.PlayerStates[i].Hand,
                                               HighlightInfo[DisplayPosition]);
            } else {
                Hands[DisplayPosition]->Update(GameInfo.PlayerStates[i].Hand);
            }
        }
    }
}

ScrollableMenu::ScrollableMenu(const CursesRect& InRect, std::vector<std::string> InItems,
                               std::function<void(int32)> InOnItemSelected,
                               std::function<void()> InOnCancel)
    : CursesWindow(InRect), Items(std::move(InItems)), OnItemSelected(std::move(InOnItemSelected)),
      OnCancel(std::move(InOnCancel)) {}

ScrollableMenu::~ScrollableMenu() = default;

void ScrollableMenu::Update() {
    werase(Window);

    for (int i = 0; i < Dimensions.height; ++i) {
        if (static_cast<std::size_t>(CurrentVisibleStart + i) >= Items.size()) {
            break;
        }
        mvwaddstr(Window, i, 2, Items[CurrentVisibleStart + i].c_str());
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

TileSelectionManager::TileSelectionManager(GameScreen& InParent, SelectionRuleT InSelectionRule,
                                           std::function<void(std::vector<FTile>)> InOnComplete,
                                           std::function<void()> InOnCancel, bool InAutoComplete,
                                           bool InAutoCompleteInitial, bool InIsMultiple)
    : Parent(InParent), SelectionRule(std::move(InSelectionRule)), bAutoComplete(InAutoComplete),
      bAutoCompleteOnInitial(InAutoCompleteInitial), bIsMultiple(InIsMultiple),
      OnComplete(std::move(InOnComplete)), OnCancel(std::move(InOnCancel)) {

    UpdateSelectableTiles();
    assert(!SelectableTiles.empty());
    CurrentActive = *SelectableTiles.begin();
}

TileSelectionManager::~TileSelectionManager() = default;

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

void TileSelectionManager::MoveCursor(int Key, bool bShift) {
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

void TileSelectionManager::ProcessEvents() {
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
                const TileIndex ActiveIdx{
                    .HandIdx = CurrentActive.HandIdx,
                    .ExposureIdx = CurrentActive.ExposureIdx,
                    .TileIdx = CurrentActive.TileIdx,
                };
                if (!EraseSingle(CurrentSelectedTiles, ActiveIdx)) {
                    CurrentSelectedTiles.emplace_back(ActiveIdx);
                }

                UpdateSelectableTiles();
                if (!bIsActive) {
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

void TileSelectionManager::UpdateSelectableTiles() {
    if (const auto* Call = std::get_if<AllowedEvents>(&SelectionRule)) {
        std::visit([this](const auto& Variant) { UpdateSelectableTiles(Variant); }, *Call);
    } else if (const auto* Discard = std::get_if<AllowedDiscards>(&SelectionRule)) {
        UpdateSelectableTiles(*Discard);
    }
}

static bool IsCompatible(const std::vector<FTile>& SortedTarget,
                         const std::vector<FTile>& SortedCurrent, const FTile& New) {
    auto Current = SortedCurrent;
    Current.insert(std::upper_bound(Current.begin(), Current.end(), New), New);
    return std::includes(SortedTarget.begin(), SortedTarget.end(), Current.begin(), Current.end(),
                         TileComparatorSuitRank{});
}

std::vector<FTile> TileSelectionManager::GetSortedSelectedTiles() const {
    std::vector<FTile> SelectedTiles;
    const auto& Hand = Parent.GameInfo.PlayerStates[Parent.SelfPlayerIndex].Hand;
    for (const auto& Tile : CurrentSelectedTiles) {
        SelectedTiles.emplace_back(Hand.PureHand[Tile.TileIdx]);
    }
    std::sort(SelectedTiles.begin(), SelectedTiles.end());
    return SelectedTiles;
}

static std::vector<FTile> TryAutoAssign(const std::vector<FTile>& Target,
                                        const std::vector<FTile>& PureHand,
                                        const std::vector<FTile>& SelectedTiles, bool bIsMultiple) {

    std::map<FTile, std::size_t> TargetTileCount;
    std::map<FTile, std::vector<FTile>> AssignedTiles;
    for (const auto& Tile : Target) {
        ++TargetTileCount[Tile];
    }

    auto Hand = PureHand;
    for (const auto& Tile : SelectedTiles) {
        EraseSingle(Hand, Tile);
        const FTile Key{.Suit = Tile.Suit, .Rank = Tile.Rank};
        AssignedTiles[Key].emplace_back(Tile);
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
        if (*Begin != *(End - 1) && (!bIsMultiple || Remainder < NumTilesInHand)) {
            return {};
        }
        assert(Remainder == NumTilesInHand);
        AssignedTiles[Tile].insert(AssignedTiles[Tile].end(), Begin, End);
    }

    std::map<FTile, std::size_t> TileIndices;
    std::vector<FTile> Out;
    for (const auto& Tile : Target) {
        assert(TileIndices[Tile] < AssignedTiles[Tile].size());
        Out.emplace_back(AssignedTiles[Tile][TileIndices[Tile]++]);
    }
    return Out;
}

void TileSelectionManager::UpdateSelectableTilesByCandidates() {
    auto SelectedTiles = GetSortedSelectedTiles();

    if (SelectedTiles.size() == SortedCandidates[0].size()) {
        OnComplete(std::move(SelectedTiles));
        return;
    }

    std::vector<std::size_t> FilteredCandidateIndices;
    for (std::size_t i = 0; i < SortedCandidates.size(); ++i) {
        if (std::includes(SortedCandidates[i].begin(), SortedCandidates[i].end(),
                          SelectedTiles.begin(), SelectedTiles.end(), TileComparatorSuitRank{})) {
            FilteredCandidateIndices.emplace_back(i);
        }
    }

    const auto& Hand = Parent.GameInfo.PlayerStates[Parent.SelfPlayerIndex].Hand;

    assert(SortedCandidates.empty() || !FilteredCandidateIndices.empty());
    if (FilteredCandidateIndices.size() == 1 &&
        ((SelectedTiles.empty() && bAutoCompleteOnInitial) ||
         (!SelectedTiles.empty() && bAutoComplete))) {

        if (auto Result = TryAutoAssign(SortedCandidates[FilteredCandidateIndices[0]],
                                        Hand.PureHand, SelectedTiles, bIsMultiple);
            !Result.empty()) {
            OnComplete(std::move(Result));
            return;
        }
    }

    SelectableTiles.clear();
    const auto Tiles = Parent.Hands[0]->GetTilePositions();
    for (const auto& It : Tiles) {
        if (It.ExposureIdx != -1) {
            continue;
        }
        if (std::find(CurrentSelectedTiles.begin(), CurrentSelectedTiles.end(),
                      TileIndex{0, It.ExposureIdx, It.TileIdx}) != CurrentSelectedTiles.end()) {
            SelectableTiles.emplace(TileEntry{It, 0});
            continue;
        }

        const auto& Tile = Hand.PureHand[It.TileIdx];
        bool bIsCompatible = false;
        for (const auto& Candidate : SortedCandidates) {
            if (IsCompatible(Candidate, SelectedTiles, Tile)) {
                bIsCompatible = true;
                break;
            }
        }
        if (bIsCompatible) {
            SelectableTiles.emplace(TileEntry{It, 0});
        }
    }
}

void TileSelectionManager::UpdateSelectableTiles(const AllowedDiscards& Discards) {
    if (SortedCandidates.empty() && !Discards.empty()) {
        SortedCandidates = Discards;
        for (auto& Candidate : SortedCandidates) {
            std::sort(Candidate.begin(), Candidate.end());
        }
    }
    UpdateSelectableTilesByCandidates();
}

void TileSelectionManager::UpdateSelectableTiles(const std::vector<FTranscriptEvent>& Candidates) {
    assert(!Candidates.empty());
    const auto Type = static_cast<CallType>(Candidates[0].Data[0]);
    if (Type == CallType::JokerExchange) {
        UpdateSelectableTilesJokerExchange(Candidates);
        return;
    }

    if (SortedCandidates.empty()) {
        SortedCandidates.reserve(Candidates.size());
        for (const auto& Candidate : Candidates) {
            SortedCandidates.emplace_back(Candidate.Tiles);
            std::sort(SortedCandidates.back().begin(), SortedCandidates.back().end());
        }
    }
    UpdateSelectableTilesByCandidates();
}

void TileSelectionManager::UpdateSelectableTiles(const AllowedCalls& Extended) {
    if (SortedCandidates.empty()) {
        SortedCandidates.reserve(Extended.Calls.size());
        for (const auto& Call : Extended.Calls) {
            auto Candidate = Call.TilesInHand;
            EraseSingle(Candidate, FTile{.Suit = TileSuit::Flower, .Rank = 0});
            std::sort(Candidate.begin(), Candidate.end());
            SortedCandidates.emplace_back(std::move(Candidate));
        }
    }
    UpdateSelectableTilesByCandidates();
}

void TileSelectionManager::UpdateSelectableTilesJokerExchange(
    const std::vector<FTranscriptEvent>& Candidates) {
    bIsJokerExchange = true;

    if (auto SelectedTiles = GetSortedSelectedTiles(); !SelectedTiles.empty()) {
        OnComplete(std::move(SelectedTiles));
        return;
    }

    SelectableTiles.clear();
    for (const auto& Event : Candidates) {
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
        if (It != TilePositions.end()) {
            SelectableTiles.emplace(TileEntry{*It, DisplayIdx});
        }
    }
}

std::vector<HandHighlightInfo> TileSelectionManager::GetHighlightInfo() const {
    if (bIsJokerExchange) {
        return GetHighlightInfoJokerExchange();
    }

    const auto& Hand = Parent.GameInfo.PlayerStates[Parent.SelfPlayerIndex].Hand;
    std::vector<HighlightType> Out(Hand.PureHand.size(), HighlightType::Disabled);
    for (const auto& Tile : SelectableTiles) {
        Out[Tile.TileIdx] = HighlightType::Normal;
    }
    for (const auto& Tile : CurrentSelectedTiles) {
        Out[Tile.TileIdx] = HighlightType::Selected;
    }
    if (CurrentActive.HandIdx != -1) {
        Out[CurrentActive.TileIdx] = HighlightType::Active;
    }
    return {{.PureHand = std::move(Out)}};
}

std::vector<HandHighlightInfo> TileSelectionManager::GetHighlightInfoJokerExchange() const {
    std::vector<HandHighlightInfo> Out(4);
    for (std::size_t i = 0; i < Parent.PlayerDisplayPositions.size(); ++i) {
        const auto& Hand = Parent.GameInfo.PlayerStates[i].Hand;
        auto& OutExposures = Out[Parent.PlayerDisplayPositions[i]].Exposures;
        OutExposures.resize(Hand.Exposures.size());
        for (std::size_t j = 0; j < Hand.Exposures.size(); ++j) {
            const auto& Exposure = Hand.Exposures[j];
            auto& Highlights = OutExposures[j];
            Highlights.resize(Exposure.Tiles.size(), HighlightType::Disabled);
        }
    }
    for (const auto& Tile : SelectableTiles) {
        Out[Tile.HandIdx].Exposures[Tile.ExposureIdx][Tile.TileIdx] = HighlightType::Normal;
    }
    for (const auto& Tile : CurrentSelectedTiles) {
        Out[Tile.HandIdx].Exposures[Tile.ExposureIdx][Tile.TileIdx] = HighlightType::Selected;
    }
    if (CurrentActive.HandIdx != -1 && CurrentActive.ExposureIdx != -1) {
        Out[CurrentActive.HandIdx].Exposures[CurrentActive.ExposureIdx][CurrentActive.TileIdx] =
            HighlightType::Active;
    }
    return Out;
}
