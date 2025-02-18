// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/MahjongRule.h"

#include <array>
#include <string>

static constexpr std::array<std::pair<char, TileSuit>, 6> SuitChars{{{'m', TileSuit::Characters},
                                                                     {'s', TileSuit::Bamboos},
                                                                     {'p', TileSuit::Dots},
                                                                     {'z', TileSuit::Symbols},
                                                                     {'f', TileSuit::Flower},
                                                                     {'w', TileSuit::Wild}}};

std::string FTile::ToString() const {
    if (Rank == 0) {
        return "??";
    }

    std::string Out;
    if (Rank == -1) {
        Out += 'W';
    } else {
        Out += (Rank + '0');
    }
    Out +=
        std::find_if(SuitChars.begin(), SuitChars.end(),
                     [this](const std::pair<char, TileSuit>& Pair) { return Pair.second == Suit; })
            ->first;
    return Out;
}

std::vector<FTile> ParseTilesSpec(std::string_view Spec) {
    std::vector<FTile> Out;
    while (!Spec.empty()) {
        std::size_t Index = 0;
        TileSuit CurSuit = TileSuit::Wild;
        for (; Index < Spec.size(); ++Index) {
            bool Flag = false;
            for (const auto& [Symbol, Suit] : SuitChars) {
                if (Spec[Index] == Symbol) {
                    CurSuit = Suit;
                    Flag = true;
                    break;
                }
            }
            if (Flag) {
                break;
            }
        }
        if (Index >= Spec.size()) {
            return {};
        }

        for (std::size_t i = 0; i < Index; ++i) {
            if ('0' <= Spec[i] && Spec[i] <= '9') {
                const int32 Rank = Spec[i] - '0';

                if (Rank == 0) {
                    Out.emplace_back(FTile{
                        .Suit = CurSuit,
                        .Rank = 5,
                        .Type = TileType::Aka,
                    });
                } else {
                    Out.emplace_back(FTile{
                        .Suit = CurSuit,
                        .Rank = Rank,
                    });
                }
            } else if (Spec[i] == 'W') {
                Out.emplace_back(FTile{
                    .Suit = CurSuit,
                    .Rank = -1,
                });
            }
        }

        Spec = Spec.substr(Index + 1);
    }
    return Out;
}

MahjongGameView::~MahjongGameView() = default;

void MahjongGameView::RecordEventAndScore(FTranscriptEvent ActualEvent) {
    int32 TotalScore = 0;

    if (!ActualEvent.ScoreChanges.empty()) {
        for (std::size_t It = 0; It < GameInfo.PlayerStates.size(); ++It) {
            GameInfo.PlayerPersistentStates[It].Score += ActualEvent.ScoreChanges[It];
            TotalScore += ActualEvent.ScoreChanges[It];
        }
    }

    Transcript.emplace_back(std::move(ActualEvent));
    GameInfo.CommonData.RiichiAmount -= TotalScore;
}

int32 MahjongGameView::GetStartingPlayer() const {
    for (int32 i = 0; i < static_cast<int32>(GameInfo.CommonData.PlayerSeats.size()); ++i) {
        if (GameInfo.CommonData.PlayerSeats[i] == 0) {
            return i;
        }
    }
    assert(false);
    return -1;
}

int32 MahjongGameView::GetNextPlayer(int32 Player) const {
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
