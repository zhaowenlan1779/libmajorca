// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/MahjongRule.h"

#include <algorithm>
#include <array>
#include <stdexcept>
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

int32 FHand::CountKongs() const {
    return static_cast<int32>(
        std::count_if(Exposures.begin(), Exposures.end(), [](const auto& Exposure) {
            return Exposure.Type == ExposureType::OpenKong ||
                   Exposure.Type == ExposureType::SemiOpenKong ||
                   Exposure.Type == ExposureType::ConcealedKong;
        }));
}

int32 FTranscriptEvent::CheckedWinSourceIndex(std::size_t NumPreviousEvents) const {
    if (WinSourceIndex < 0 || static_cast<std::size_t>(WinSourceIndex) >= NumPreviousEvents) {
        throw std::out_of_range("WinSourceIndex must refer to an earlier transcript event");
    }
    return WinSourceIndex;
}

bool FTranscriptEvent::operator==(const FTranscriptEvent& other) const = default;
