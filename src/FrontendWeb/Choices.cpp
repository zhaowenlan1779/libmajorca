#include <algorithm>
#include <array>
#include "Core/WinMatcher/WinMatcher.h"
#include "FrontendWeb/Choices.h"

namespace MajorcaWeb {
std::string_view CallLabel(CallType Type) {
    switch (Type) {
    case CallType::Chow:
        return "Chow";
    case CallType::Pung:
        return "Pung";
    case CallType::OpenKong:
        return "Kong";
    case CallType::SemiOpenKong:
        return "Added kong";
    case CallType::ConcealedKong:
        return "Concealed kong";
    case CallType::Riichi:
        return "Riichi";
    case CallType::Ron:
        return "Ron";
    case CallType::Tsumo:
        return "Tsumo";
    case CallType::Flower:
        return "Nuki";
    case CallType::DeclareNoGame:
        return "Nine nines";
    default:
        return "Call";
    }
}

namespace {
using Event = TranscriptEventType;
using Command = MahjongFrontend::Command;

bool IsFlower(CallType Type, const FTranscriptEvent& Event) {
    return Type == CallType::Flower && !Event.Tiles.empty() &&
           Event.Tiles.front().Suit == TileSuit::Flower;
}

void AppendCalls(std::vector<Choice>& Out, const CommonMahjongPlayer& View,
                 const std::vector<FTile>& Hand) {
    for (const auto& [Type, Allowed] : View.GetAllowedCalls()) {
        for (const auto& Candidate : Allowed.Calls) {
            const auto& E = Candidate.Event;
            const auto Label = IsFlower(Type, E) ? "Flower" : CallLabel(Type);
            Out.push_back({E, Label});
            // The search groups physical copies by suit and rank. With one red
            // five per suit a call has at most one alternative composition.
            if (Allowed.bForceSelectLastPickedTile)
                continue;
            for (std::size_t I = 0; I < E.Tiles.size(); ++I) {
                if (static_cast<int32>(I) == Candidate.CalledTileIndex || E.Tiles[I].Rank != 5)
                    continue;
                auto Other = E;
                auto& Five = Other.Tiles[I];
                Five.Type = IsAka(Five.Type) ? TileType::Normal : TileType::Aka;
                if (std::find(Hand.begin(), Hand.end(), Five) != Hand.end() &&
                    View.GetCall(Type).ValidateCall(Other)) {
                    Out.push_back({std::move(Other), Label});
                    break;
                }
            }
        }
    }
}
} // namespace

// Web automation uses the event type, independent of the button text.
std::string_view Choice::Kind() const {
    if (Event.Type == TranscriptEventType::DeclarePatterns)
        return "patterns";
    if (Event.Type == TranscriptEventType::CharlestonDiscard)
        return "exchange";
    if (Event.Type == TranscriptEventType::CharlestonOption)
        return "suit";
    if (Event.Type == TranscriptEventType::Pass)
        return "pass";
    if (Event.Type == TranscriptEventType::Discard)
        return "discard";
    if (Event.Type == TranscriptEventType::Call) {
        const auto Type = static_cast<CallType>(Event.Data.at(0));
        if (IsWinDeclaration(Type))
            return "win";
        if (IsFlower(Type, Event))
            return "flower";
        if (Type == CallType::Chow || Type == CallType::Pung || Type == CallType::OpenKong)
            return "exposure";
    }
    return "manual";
}

std::vector<Choice> Choices(const CommonMahjongPlayer& View, int32 Self, Command Ready) {
    std::vector<Choice> Out;
    if (Ready == Command::ReadyForPatterns) {
        Out.push_back({{.Type = Event::DeclarePatterns, .Player = Self}, "Declare patterns"});
    } else if (Ready == Command::ReadyForExchange) {
        if (auto Exchange = View.GetExchangeOptions(Self))
            Out.push_back({.Event = {.Type = Event::CharlestonDiscard, .Player = Self},
                           .Label = "Exchange", .Exchange = Exchange});
    } else if (Ready == Command::ReadyForSuit) {
        static constexpr std::array Labels{"Characters", "Bamboos", "Dots"};
        for (auto& E : View.GetCharlestonChoices(Self)) {
            const auto Label = Labels.at(E.Data.front());
            Out.push_back({std::move(E), Label});
        }
    } else if (Ready == Command::ReadyForDiscard || Ready == Command::ReadyForCall) {
        const auto& Hand = View.GameInfo.PlayerStates[Self].Hand.PureHand;
        AppendCalls(Out, View, Hand);
        if (Ready == Command::ReadyForCall) {
            Out.push_back({{.Type = Event::Pass, .Player = Self}, "Pass"});
        } else {
            const auto Discards = View.GetValidDiscards(Self);
            const bool Drawn = View.HasDrawnTile(Self);
            for (std::size_t I = 0; I < Hand.size(); ++I) {
                const bool Last = Drawn && I + 1 == Hand.size();
                for (const auto& D : Discards) {
                    if (D.Event.bIsLastPickedTile == Last && D.Event.Tiles.front() == Hand[I]) {
                        Out.push_back({D.Event, "Discard", static_cast<int32>(I)});
                        break;
                    }
                }
            }
        }
    } else if (Ready == Command::ReadyForWallGameDeclaration) {
        if (View.GetWinMatcher().IsTenPaiAtWallGame(Self))
            Out.push_back(
                {{.Type = Event::WallGameDeclaration, .Player = Self, .Data = {1}}, "Tenpai"});
        Out.push_back(
            {{.Type = Event::WallGameDeclaration, .Player = Self, .Data = {0}}, "No-ten"});
    } else if (Ready == Command::ReadyForGameEnd) {
        if (View.Transcript.back().Data.at(1) && View.GameInfo.CommonData.PlayerSeats[Self] == 0) {
            Out.push_back({{.Type = Event::GameEndOk, .Player = Self, .Data = {1}}, "Repeat"});
            Out.push_back({{.Type = Event::GameEndOk, .Player = Self, .Data = {0}}, "Pass deal"});
        } else {
            Out.push_back({{.Type = Event::GameEndOk, .Player = Self}, "Continue"});
        }
    }
    return Out;
}
} // namespace MajorcaWeb
