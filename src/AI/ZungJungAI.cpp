#include "AI/ZungJungAI.h"

#include <algorithm>
#include <bit>
#include "Core/WinMatcher/RiichiShanten.h"
#include "Core/WinMatcher/ZungJungWinMatcher.h"

namespace ZungJungAI {
namespace {
using namespace RiichiHand;

int Distance(const Counts& Hand, int Sets) {
    const int Ordinary = Shanten(Hand, Sets);
    if (Sets)
        return Ordinary;
    // An undeclared quad supplies two pairs in Zung Jung.
    int Pairs = 0;
    for (int N : Hand)
        Pairs += N / 2;
    return std::min(Ordinary, 6 - Pairs);
}

// Estimate likely patterns before exact wait scoring becomes available.
// Count a declared Kong as one group of three in the 13-tile shape.
double Potential(const Counts& Hand, const std::vector<FExposure>& Sets, const Counts& Unseen,
                 const Weights& W) {
    if (!W.Flush && !W.Chows && !W.Groups && !W.Simples)
        return 0;
    int Suits[4]{}, Pairs = 0, Triplets = 0, SevenPairs = 0;
    int Outside = 0;
    bool CanUseSimples = true;
    bool NoChow = true;
    bool FixedChows[27]{};
    unsigned Locked = 0;
    for (const auto& Set : Sets) {
        const int I = Index(Set.Tiles.front());
        Suits[I / 9] += 3;
        for (auto T : Set.Tiles)
            if (!IsNumberedSuit(T.Suit) || T.Rank == 1 || T.Rank == 9)
                CanUseSimples = false;
        Locked |= 1u << (I / 9);
        if (Set.Type == ExposureType::Chow) {
            NoChow = false;
            FixedChows[I] = true;
        } else
            ++Triplets;
    }
    int LoneHonors = 0;
    for (int I = 0; I < 34; ++I) {
        Suits[I / 9] += Hand[I];
        Pairs += Hand[I] == 2;
        SevenPairs += Hand[I] / 2;
        if (I >= 27 || I % 9 == 0 || I % 9 == 8)
            Outside += Hand[I];
        Triplets += Hand[I] >= 3;
        LoneHonors += I >= 27 && Hand[I] == 1;
    }
    // Reward concentration from nine tiles onward. Lone honors need
    // another copy before they can help a half flush.
    constexpr unsigned Honors = 1u << 3;
    double Flush = 0;
    for (int S = 0; S < 3; ++S) {
        if (Locked & ~(Honors | (1u << S)))
            continue;
        const int Half = std::max(0, Suits[S] + Suits[3] - LoneHonors - 8);
        const int Pure = (Locked & Honors) ? 0 : std::max(0, Suits[S] - 8);
        Flush = std::max(Flush, 3.0 * (Half * Half + Pure * Pure));
    }

    // Compare the three chows of a straight or a mixed triple chow.
    // A fixed set outside the target uses up the fourth group.
    int Runs = 0;
    if (W.Chows) {
        constexpr std::array RunBonus{75, 50, 28, 12, 4};
        int Missing[27]{};
        for (int I = 0; I < 27; ++I) {
            if (I % 9 >= 7 || FixedChows[I])
                continue;
            for (int J = I; J < I + 3; ++J) {
                if (Hand[J])
                    continue;
                if (!Unseen[J]) {
                    Missing[I] = RunBonus.size(); // This chow is no longer possible.
                    break;
                }
                ++Missing[I];
            }
        }
        const auto Check = [&](int A, int B, int C) {
            const int Used = FixedChows[A] + FixedChows[B] + FixedChows[C];
            if (static_cast<int>(Sets.size()) - Used > 1)
                return;
            const auto Need = Missing[A] + Missing[B] + Missing[C];
            if (Need < static_cast<int>(RunBonus.size()))
                Runs = std::max(Runs, RunBonus[Need]);
        };
        for (int I = 0; I < 27; I += 9)
            Check(I, I + 3, I + 6);
        for (int I = 0; I < 7; ++I)
            Check(I, I + 9, I + 18);
    }
    int Groups = NoChow ? 4 * std::max(0, Pairs + Triplets - 3) * (Triplets + 1) : 0;
    if (Sets.empty())
        Groups = std::max(Groups, 16 * std::max(0, SevenPairs - 3));
    const int Simples = CanUseSimples && Outside < 4 ? std::array{24, 13, 6, 2}[Outside] : 0;
    return W.Flush * Flush + W.Chows * Runs + W.Groups * Groups + W.Simples * Simples;
}

// Estimate how well this tile fits expensive exposed hands. Two matching
// chows can telegraph a straight or the missing suit in a mixed triple chow.
double ExposureRisk(int I, const std::vector<FExposure>& Sets, const Counts& Unseen) {
    if (Sets.size() < 2)
        return 0;
    unsigned Suits = 0;
    int Pungs = 0;
    int Straight = 0, Similar = 0;
    for (const auto& Set : Sets) {
        const int J = Index(Set.Tiles.front());
        if (J < 27)
            Suits |= 1u << (J / 9);
        if (Set.Type != ExposureType::Chow) {
            ++Pungs;
            continue;
        }
        if (I / 9 == J / 9 && J % 3 == 0)
            Straight |= 1 << (J % 9 / 3);
        if (I / 9 != J / 9 && I % 9 >= J % 9 && I % 9 <= J % 9 + 2)
            Similar |= 1 << (J / 9);
    }
    if (I >= 27 && !Unseen[I])
        return 0;
    double Risk = 0;
    if (std::has_single_bit(Suits) && (I >= 27 || Suits == (1u << (I / 9))))
        Risk += Sets.size() >= 3 ? 4 : 1.5;
    // Each mask must contain exactly the other two suits or rank blocks.
    constexpr int AllThree = 0b111;
    if (I < 27 &&
        (Similar == (AllThree ^ (1 << (I / 9))) || Straight == (AllThree ^ (1 << (I % 9 / 3)))))
        Risk += 2;
    if (Pungs >= 2 && Unseen[I] >= 2)
        Risk += 1;
    return Risk;
}

// Ordinary future Ron, independent of the live turn's event bonuses.
struct RonProjection : MahjongGameView {
    const MahjongGameView& Source;
    ZungJungWinMatcher Matcher;
    RonProjection(const MahjongGameView& View, const ZungJungMahjongOptions& Rules)
        : Source(View), Matcher(*this, Rules) {
        GameInfo.CommonData.PlayerSeats = View.GameInfo.CommonData.PlayerSeats;
        Transcript.push_back({.Type = TranscriptEventType::Discard});
    }
    const std::vector<FTile>& AllTiles() const override {
        return Source.AllTiles();
    }
    const std::vector<FTile>& WallTiles() const override {
        return Source.WallTiles();
    }

    int Points(int P, const Counts& Hand, const std::vector<FExposure>& Sets, int Wait) const {
        FHand Complete;
        Complete.Exposures = Sets;
        for (int I = 0; I < 34; ++I)
            Complete.PureHand.insert(Complete.PureHand.end(), Hand[I], TileAt(I));
        const WinMatcher& Scorer = Matcher;
        const auto Win = Scorer.ScoreWin(P, Complete, TileAt(Wait));
        return Win ? Win->BaseScore : 0;
    }
};
} // namespace

std::optional<FTranscriptEvent> Choose(const CommonMahjongPlayer& View, int32 P,
                                       MahjongFrontend::Command Cmd,
                                       const ZungJungMahjongOptions& Rules, const Weights& W) {
    using Command = MahjongFrontend::Command;
    using Event = TranscriptEventType;
    if (Cmd == Command::ReadyForGameEnd)
        return FTranscriptEvent{.Type = Event::GameEndOk, .Player = P};
    if (Cmd != Command::ReadyForDiscard && Cmd != Command::ReadyForCall)
        return {};
    const auto Calls = View.GetAllowedCalls();
    for (const auto& [Type, Choices] : Calls)
        if (IsWinDeclaration(Type))
            return Choices.Calls.front().Event;
    const FTranscriptEvent Pass{.Type = Event::Pass, .Player = P};
    if (Cmd == Command::ReadyForCall && Calls.empty())
        return Pass;

    const auto& Players = View.GameInfo.PlayerStates;
    const auto Held = CountTiles(Players[P].Hand.PureHand);
    const auto ValueHonor = [&](int I) {
        return I >= 31 || I == 27 + View.GameInfo.CommonData.PlayerSeats[P];
    };
    Counts Unseen{};
    for (int I = 0; I < 34; ++I)
        Unseen[I] = 4 - Held[I];
    const auto& Fixed = Players[P].Hand.Exposures;
    for (const auto& State : Players) {
        const auto& River = State.Discards;
        for (std::size_t I = 0; I < River.Tiles.size(); ++I)
            if (River.TileOrientations[I] != TileOrientation::Taken)
                --Unseen[Index(River.Tiles[I])];
        for (const auto& Set : State.Hand.Exposures) {
            for (auto T : Set.Tiles)
                --Unseen[Index(T)];
        }
    }

    // Estimate our share of a possible 60-point Ron. A repeated discard
    // changes the payer but can still cost us the whole ordinary share.
    const RonProjection Projection(View, Rules);
    std::array<std::optional<double>, 34> Risks{};
    const auto Risk = [&](int I) {
        if (Risks[I])
            return *Risks[I];
        const double Share = std::min(60, Rules.PaymentThreshold) / 60.0;
        double Cost = 0;
        for (int Other = 0; Other < 4; ++Other) {
            if (Other == P)
                continue;
            const int Payer =
                Projection.Matcher.ResponsiblePlayer(View.Transcript, Other, P, TileAt(I));
            const auto& Sets = Players[Other].Hand.Exposures;
            const double Threat =
                (1 + Sets.size()) * (1 + (W.Read ? W.Read * ExposureRisk(I, Sets, Unseen) : 0));
            Cost += Threat * (Payer == P ? 3 - 2 * Share : Payer < 0 ? 1 : Share);
        }
        Risks[I] =
            W.Caution * Cost * (I >= 27 ? .35 : 1) * (View.GetNumRemainingTiles() < 24 ? 1 : .3);
        return *Risks[I];
    };

    std::optional<FTranscriptEvent> Action;
    double Best = std::numeric_limits<double>::lowest();
    auto Consider = [&](const FTranscriptEvent& E, Counts Hand, const std::vector<FExposure>& Sets,
                        double Bonus) {
        const int Away = Distance(Hand, Sets.size());
        double Value = Bonus - W.Speed * 160 * Away;
        bool Closed = true, Sequences = true, ScoringSet = false;
        for (const auto& Set : Sets) {
            Closed &= Set.Type == ExposureType::ConcealedKong;
            Sequences &= Set.Type == ExposureType::Chow;
            ScoringSet |= Set.Tiles.size() == 4 || ValueHonor(Index(Set.Tiles.front()));
        }
        for (int I = 0; I < 34; ++I) {
            if (Hand[I] >= 3)
                Sequences = false;
            if (ValueHonor(I) && Hand[I] >= 2) {
                Value += W.Value * (Hand[I] == 2 ? 6 : 12);
                ScoringSet |= Hand[I] >= 3;
            }
        }
        if (Closed)
            Value += W.Closed * 14;
        if (Sequences)
            Value += W.Value * 8;

        // Keep speculative pattern bonuses below one normal step of progress.
        if (Away > 0) {
            const auto Patterns = std::min(120.0, Potential(Hand, Sets, Unseen, W));
            Value += Patterns;
            // Opening gives up Concealed Hand. Under a five-point minimum
            // discount that cost only as another scoring route takes shape.
            if (!Rules.bAllowChickenHand && !Closed && !ScoringSet && !Sequences)
                Value -= 145 * std::max(0.0, 1.0 - W.OpenCredit * Patterns / 40);
        }

        // For ready hands count only live, legal waits. Weight points by
        // remaining copies so a lone expensive out does not dominate.
        if (Away > 0 && Value + 136 <= Best)
            return;
        int Live = 0, Points = 0;
        for (int I = 0; I < 34; ++I) {
            if (Unseen[I] <= 0)
                continue;
            ++Hand[I];
            if (Distance(Hand, Sets.size()) < Away) {
                const int Score = Away == 0 ? Projection.Points(P, Hand, Sets, I) : 1;
                if (Score) {
                    Live += Unseen[I];
                    Points += Score * Unseen[I];
                }
            }
            --Hand[I];
        }
        Value += Live;
        if (Away == 0) {
            if (!Live)
                Value -= 240;
            else if (Points == Live && View.GetNumRemainingTiles() > 24)
                Value -= W.Value * 120;
            else
                Value += 3 * Live + W.Value * std::min(90, 3 * Points / Live);
        }
        if (Value > Best) {
            Best = Value;
            Action = E;
        }
    };

    if (Cmd == Command::ReadyForCall) {
        Consider(Pass, Held, Fixed, 0);
    } else {
        for (const auto& D : View.GetValidDiscards(P)) {
            auto After = Held;
            const auto I = Index(D.Event.Tiles.front());
            --After[I];
            Consider(D.Event, After, Fixed, -Risk(I));
        }
    }
    for (const auto& [Type, Choices] : Calls) {
        for (const auto& Choice : Choices.Calls) {
            const auto& E = Choice.Event;
            auto After = Held;
            auto Sets = Fixed;
            const int I = Index(E.Tiles.front());
            if (Type == CallType::SemiOpenKong) {
                auto& Pung = Sets.at(E.Data.at(1));
                Pung.Type = ExposureType::SemiOpenKong;
                Pung.Tiles.push_back(E.Tiles.front());
                Pung.OriginalTiles = Pung.Tiles;
            } else {
                const auto Kind = Type == CallType::Chow       ? ExposureType::Chow
                                  : Type == CallType::Pung     ? ExposureType::Pung
                                  : Type == CallType::OpenKong ? ExposureType::OpenKong
                                                               : ExposureType::ConcealedKong;
                Sets.push_back({.Type = Kind, .Tiles = E.Tiles, .OriginalTiles = E.Tiles});
            }
            if (IsKongCall(Type)) {
                After[I] -= Type == CallType::SemiOpenKong ? 1 : Type == CallType::OpenKong ? 3 : 4;
                Consider(E, After, Sets, 22);
                continue;
            }
            for (int J = 0; J < static_cast<int>(E.Tiles.size()); ++J)
                if (J != Choice.CalledTileIndex)
                    --After[Index(E.Tiles[J])];
            for (int J = 0; J < 34; ++J) {
                if (!After[J])
                    continue;
                --After[J];
                Consider(E, After, Sets, (ValueHonor(I) ? W.Value * 12 : -3) - Risk(J));
                ++After[J];
            }
        }
    }
    return Action;
}
} // namespace ZungJungAI
