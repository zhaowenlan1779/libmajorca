// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <array>
#include <optional>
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

// Borders are painted onto the temporary BorderCharacters buffer, while contents are drawn
// directly to the window
void DrawTile(WINDOW* Window, BorderCharacters& BorderCharacters, int StartY, int StartX,
              const FTile& Tile, const std::optional<FTile>& OriginalTile,
              TileOrientation TileOrien) {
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

} // namespace

TileTableWindow::TileTableWindow(const CursesRect& Rect, Orientation InOrien,
                                 bool InTopLeftJustified)
    : CursesWindow(Rect), Orien(InOrien), bTopLeftJustified(InTopLeftJustified) {}

void TileTableWindow::Update(const std::vector<TileRow>& Rows) {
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

    BorderCharacters BorderCharacters{Window};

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

            DrawTile(Window, BorderCharacters, CurY, CurX, Row.Tiles[i], {}, TileOrien);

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

static int DrawExposure(WINDOW* Window, BorderCharacters& BorderCharacters, int y, int x,
                        const FExposure& Exposure, int32 SidewaysTileIndex,
                        TileTableWindow::Orientation Orien) {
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

        DrawTile(Window, BorderCharacters, Y, X, Tiles[i], OriginalTiles[i], TileOrien);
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
        DrawTile(Window, BorderCharacters, Y, X, Tiles.back(), OriginalTiles.back(), TileOrien);
    }

    if (Orien == TileTableWindow::Orientation::Normal) {
        return CurX - 1;
    } else if (Orien == TileTableWindow::Orientation::UpsideDown) {
        return CurX + 1;
    } else if (Orien == TileTableWindow::Orientation::SidewaysFaceLeft) {
        return CurY + 1;
    } else {
        return CurY - 1;
    }
}

void HandWindow::Update(const FHand& Hand) {
    TileTableWindow::Update({{Hand.PureHand, std::vector<TileOrientation>(
                                                 Hand.PureHand.size(), TileOrientation::Normal)}});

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

    BorderCharacters BorderCharacters{Window};
    for (const auto& Exposure : Hand.Exposures) {
        const int NewCoord = DrawExposure(Window, BorderCharacters, CurY, CurX, Exposure,
                                          GetSidewaysTileIndex(Exposure), Orien);
        if (Orien == Orientation::Normal || Orien == Orientation::UpsideDown) {
            CurX = NewCoord;
        } else {
            CurY = NewCoord;
        }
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
        BorderCharacters BorderCharacters{Window};
        for (std::size_t i = 0; i < GameInfo.DoraIndicators.size(); ++i) {
            DrawTile(Window, BorderCharacters, Y, X, GameInfo.DoraIndicators[i], {},
                     TileOrientation::Normal);
            X += GetWidth(TileOrientation::Normal) - 1;
        }

        for (std::size_t i = GameInfo.DoraIndicators.size();
             i < static_cast<std::size_t>(Options.NumDoraIndicators); ++i) {
            DrawTile(Window, BorderCharacters, Y, X, {}, {}, TileOrientation::Concealed);
            X += GetWidth(TileOrientation::Normal) - 1;
        }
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
        }
    }
}

GameScreen::~GameScreen() = default;

const CursesRect& GameScreen::GetCenterSquareDimensions() const {
    return Square->GetDimensions();
}

void GameScreen::Update(const FGameInfo& GameInfo) {
    Square->Update(GameInfo);

    for (std::size_t i = 0; i < PlayerDisplayPositions.size(); ++i) {
        const int32 DisplayPosition = PlayerDisplayPositions[i];
        if (DisplayPosition != -1) {
            Discards[DisplayPosition]->Update(GameInfo.PlayerStates[i].Discards);
            Hands[DisplayPosition]->Update(GameInfo.PlayerStates[i].Hand);
        }
    }
}
