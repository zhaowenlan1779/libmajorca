#include "FrontendWeb/Table.h"

#include "FrontendWeb/Credentials.h"
#include "AI/MCRAI.h"
#include "Core/Rules/TwoHandMCR.h"
#include "AI/RiichiAI.h"
#include "AI/SichuanAI.h"
#include "AI/ZungJungAI.h"
#include "FrontendWeb/Choices.h"
#include "FrontendWeb/WebView.h"
#include "Network/Protocol.h"

namespace MajorcaWeb {
namespace json = boost::json;
using MajorcaNet::Encode;
using MajorcaNet::Version;

struct Table::Seat final : MahjongFrontend {
    Peer Id = 0;
    std::string Token;
    std::string Device;
    Clock::time_point OfflineSince;
    bool Substitute = false;
    bool Native = false;
    bool Dirty = false;
    std::int64_t Turn = 0;
    std::vector<Choice> Actions;
    json::array Events;
    json::array Deals;
    std::size_t SentDeals = 0;
    bool RecordDeal = false;
    Command Pending = Command::None;

    void ProcessEvent(const FTranscriptEvent& E) override {
        if (E.Type == TranscriptEventType::GameEnd)
            RecordDeal = true;
        if (Id)
            Events.emplace_back(Encode(E));
        Dirty = true;
    }
    void ProcessCommand(Command Next) override {
        Pending = Next;
        Dirty = true;
        ++Turn;
    }
};

struct Table::Router final : MahjongServer {
    explicit Router(Table& Owner) : Owner(Owner) {}
    void SendEvent(int32 Player, const FTranscriptEvent& E) override {
        // The backend has already filtered this event for exactly one seat.
        auto& Client = *Owner.Clients[Player].Player;
        Client.ProcessEvent(E);
        if (Player == 0 && Owner.Series)
            Owner.Series->Observe(E, static_cast<CommonMahjongPlayer&>(Client).GameInfo.CommonData.RiichiAmount);
    }
    Table& Owner;
};

Table::Table(Sender Output, int32 NumHumans, Ruleset Options,
             std::chrono::milliseconds Delay, std::string Code,
             std::chrono::seconds TakeoverDelay, Retire RetirePeer)
    : Send(std::move(Output)), Humans(NumHumans), Rules(std::move(Options)), BotDelay(Delay),
      Room(std::move(Code)), TakeoverDelay(TakeoverDelay), RetirePeer(std::move(RetirePeer)) {
    if (auto* Options = std::get_if<GauntletOptions>(&Rules))
        Series.emplace(std::move(*Options));
    Server.Server = std::make_unique<Router>(*this);
    PrepareCycle();
}

void Table::PrepareCycle() {
    if (Series)
        Rules = Series->Rules();
    const auto* Riichi = std::get_if<RiichiMahjongOptions>(&Rules);
    const auto* MCR = std::get_if<MCRMahjongOptions>(&Rules);
    const auto* Zung = std::get_if<ZungJungMahjongOptions>(&Rules);
    const auto Seats = MCR ? MCR->Seats : 4;
    if (Clients.empty())
        Clients.resize(Seats);
    if (Humans < 1 || Humans > Seats || (Riichi && Riichi->CommonOptions.NumPlayers != 4))
        throw std::invalid_argument("Expected one to four human players");
    if (Riichi)
        Server.Backend = std::make_unique<RiichiMahjongMatch>(*Riichi, Server);
    else if (MCR)
        Server.Backend = std::make_unique<MCRMahjongMatch>(*MCR, Server);
    else if (Zung)
        Server.Backend = std::make_unique<ZungJungMahjongMatch>(*Zung, Server);
    else
        Server.Backend = std::make_unique<SichuanMahjongMatch>(std::get<SichuanMahjongOptions>(Rules), Server);
    namespace P = RiichiAI::Profiles;
    constexpr std::array Profiles{P::Aggressive, P::Balanced, P::Defensive};
    for (int32 I = 0; I < Seats; ++I) {
        auto& Client = Clients[I];
        // Retain human credentials, turn numbers and score sheets across cycles.
        if (I >= Humans)
            Client.Frontend.reset();
        Client.SelfPlayerIdx = I;
        if (Riichi)
            Client.Player = std::make_unique<RiichiMahjongPlayer>(*Riichi, Client);
        else if (MCR)
            Client.Player = std::make_unique<MCRMahjongPlayer>(*MCR, Client);
        else if (Zung)
            Client.Player = std::make_unique<ZungJungMahjongPlayer>(*Zung, Client);
        else
            Client.Player = std::make_unique<SichuanMahjongPlayer>(std::get<SichuanMahjongOptions>(Rules), Client);
        if (I >= Humans && Riichi)
            Client.Frontend = std::make_unique<RiichiAI::Frontend>(
                static_cast<CommonMahjongPlayer&>(*Client.Player), I, *Riichi,
                RiichiAI::Style::Balanced, Profiles[I - Humans]);
        else if (!Client.Frontend)
            Client.Frontend = std::make_unique<Seat>();
    }
}

Table::Seat& Table::Human(int32 Player) {
    return static_cast<Seat&>(*Clients[Player].Frontend);
}

int32 Table::Find(Peer Id) {
    for (int32 I = 0; I < Humans; ++I)
        if (Human(I).Id == Id)
            return I;
    return -1;
}

void Table::Error(Peer Id, std::string_view Reason, std::string_view Code) {
    Send(Id, json::serialize(json::object{{"type", "error"}, {"code", Code}, {"message", Reason}}));
}

void Table::Message(Peer Id, std::string_view Text) {
    boost::system::error_code Ec;
    const auto Packet = json::parse(Text, Ec);
    if (Ec || !Packet.is_object())
        return Error(Id, "Invalid JSON message");
    Request(Id, Packet.as_object());
}

// The two masks refer to the player's original loose tiles and exposures.
// No row numbers or row assignments are stored on the table.
static bool SelectHand(FTranscriptEvent& Call, const json::value& Selection) {
    if (!Selection.is_array() || Selection.as_array().size() != 2)
        return false;
    for (const auto& Mask : Selection.as_array()) {
        if (!Mask.is_int64() || Mask.as_int64() < 0 || Mask.as_int64() >= (1 << 28))
            return false;
        Call.Data.push_back(static_cast<int32>(Mask.as_int64()));
    }
    return true;
}

void Table::Request(Peer Id, const json::object& Msg, std::string_view Device) {
    const auto* Type = Msg.if_contains("type");
    const auto Player = Find(Id);
    if (Type && *Type == "join" && Player == -1)
        return Join(Id, Msg, Device);
    if (Type && *Type == "checkHand" && Player >= 0 && Started && IsTwoHand()) {
        const auto& S = Human(Player);
        const auto* Index = Msg.if_contains("index");
        const auto* Turn = Msg.if_contains("turn");
        const auto* Revision = Msg.if_contains("revision");
        const auto* Selection = Msg.if_contains("selection");
        if (!Index || !Index->is_int64() || Index->as_int64() < 0 ||
            static_cast<std::size_t>(Index->as_int64()) >= S.Actions.size() ||
            !Turn || *Turn != S.Turn || !Revision || !Revision->is_int64() || !Selection)
            return;
        auto Attempt = S.Actions[Index->as_int64()].Event;
        if (S.Actions[Index->as_int64()].Kind() != "win" || !SelectHand(Attempt, *Selection))
            return;
        const auto& View = static_cast<const MCRMahjongPlayer&>(*Clients[Player].Player);
        const auto& Matcher = static_cast<const TwoHandMatcher&>(View.GetWinMatcher());
        return Send(Id, json::serialize(json::object{{"type", "handCheck"}, {"turn", S.Turn},
             {"revision", *Revision}, {"valid", Matcher.Valid(Attempt)}}));
    }
    if (Type && *Type == "act" && Player >= 0 && Started) {
        const auto* Turn = Msg.if_contains("turn");
        const auto* Index = Msg.if_contains("index");
        if (Turn && Turn->is_int64() && Index && Index->is_int64())
            return Act(Player, Turn->as_int64(), Index->as_int64(), Msg.if_contains("indices"),
                       Msg.if_contains("patterns"));
    }
    Error(Id, "Unexpected message");
}

bool Table::IsTwoHand() const {
    const auto* MCR = std::get_if<MCRMahjongOptions>(&Rules);
    return MCR && MCR->IsTwoHand();
}

bool Table::Finished() const {
    return Started && static_cast<const CommonMahjongPlayer&>(*Clients[0].Player).HasMatchEnded();
}

bool Table::HasReservations() {
    for (int32 I = 0; I < Humans; ++I)
        if (!Human(I).Token.empty())
            return true;
    return false;
}

void Table::ListSeats(std::string_view Device, json::array& Result) {
    if (Device.empty() || Finished())
        return;
    for (int32 I = 0; I < Humans; ++I) {
        auto& S = Human(I);
        if (S.Device == Device)
            Result.emplace_back(json::object{{"room", Room}, {"player", I}, {"online", S.Id != 0}});
    }
}

void Table::Join(Peer Id, const json::object& Msg, std::string_view Device) {
    const auto* V = Msg.if_contains("version");
    const auto* Key = Msg.if_contains("token");
    const auto* NativeFlag = Msg.if_contains("native");
    const auto* Resume = Msg.if_contains("resume");
    const auto* Takeover = Msg.if_contains("takeover");
    if (!V || !V->is_int64() || V->as_int64() != Version)
        return Error(Id, "Unsupported protocol version");
    if (!Key || !Key->is_string() || (NativeFlag && !NativeFlag->is_bool()) ||
        (Takeover && !Takeover->is_bool()) || (Resume && !Resume->is_int64()))
        return Error(Id, "Invalid join");
    const bool Native = NativeFlag && NativeFlag->as_bool();
    const auto& Token = Key->as_string();
    if (Native && (Series || IsTwoHand()))
        return Error(Id, "Custom tables require the browser client");
    for (int32 I = 0; I < Humans; ++I) {
        auto& S = Human(I);
        // Resume never falls back to claiming a vacant seat.
        if (Resume) {
            if (Device.empty() || Resume->as_int64() != I || S.Device != Device)
                continue;
        } else if (S.Token != Token) {
            continue;
        }
        if (Started && Native)
            return Error(Id, "A native player requires the opening deal");
        if (S.Id && !(Takeover && Takeover->as_bool()))
            return Error(Id, "Seat already connected", "connected");
        if (S.Token.empty() || S.Id || Device != S.Device)
            S.Token = NewSecret();
        if (S.Id) {
            Send(S.Id, R"({"type":"replaced"})");
            if (RetirePeer)
                RetirePeer(S.Id);
        }
        S.Device = Device;
        S.Substitute = false;
        S.Events.clear();
        S.SentDeals = 0;
        S.Id = Id;
        S.Native = Native;
        const auto& C = static_cast<CommonMahjongMatch&>(*Server.Backend).GetOptions();
        Send(Id, json::serialize(json::object{{"type", "welcome"},
                                              {"version", Version},
                                              {"room", Room},
                                              {"humans", Humans},
                                              {"botAfter", TakeoverDelay.count()},
                                              {"startScores", Series ? json::value(json::array{0, 0, 0, 0}) : json::value_from(C.StartScore)},
                                              {"player", I},
                                              {"token", S.Token},
                                              {"manualTenpai", !C.bAutoDetermineTenPai},
                                              {"revealNoten", C.bRevealNoTenAtWallGame},
                                              {"optionalOya", C.bIsOyaRepeatOptional}}));
        if (!Started)
            return Lobby();
        Presence();
        S.Dirty = true;
        return Flush();
    }
    if (!Resume && Token.empty())
        return Error(Id, "Table is full", "full");
    Error(Id, "Invalid token", "token");
}

void Table::Disconnected(Peer Id) {
    const int32 Player = Find(Id);
    if (Player < 0)
        return;
    auto& S = Human(Player);
    S.Id = 0;
    S.OfflineSince = Clock::now();
    if (!Started)
        Lobby();
    else if (!Finished())
        Presence();
}

void Table::Leave(Peer Id) {
    const auto I = Find(Id);
    if (I >= 0 && (!Started || Humans == 1)) {
        Human(I).Token.clear();
        Human(I).Device.clear();
    }
    Disconnected(Id);
}

// Presence changes don't replay the current prompt or trigger browser automation.
void Table::Presence() {
    json::array Offline;
    for (int32 I = 0; I < Humans; ++I) {
        auto& S = Human(I);
        if (!S.Id)
            Offline.emplace_back(json::object{{"player", I}, {"bot", S.Substitute}});
    }
    const auto Packet = json::serialize(json::object{{"type", "presence"}, {"offline", Offline}});
    for (int32 I = 0; I < Humans; ++I) {
        auto& S = Human(I);
        if (S.Id && !S.Native)
            Send(S.Id, Packet);
    }
}

void Table::Lobby() {
    int32 Count = 0;
    for (int32 I = 0; I < Humans; ++I)
        Count += Human(I).Id != 0;
    if (Count == Humans) {
        Started = true;
        StartCycle();
        return Flush();
    }
    for (int32 I = 0; I < Humans; ++I)
        if (auto Id = Human(I).Id)
            Send(Id, json::serialize(
                         json::object{{"type", "lobby"}, {"joined", Count}, {"needed", Humans}}));
}

void Table::Act(int32 Player, std::int64_t Turn, std::int64_t Index,
                const json::value* Selection, const json::value* Patterns) {
    auto& S = Human(Player);
    if (Turn != S.Turn)
        return Error(S.Id, "This turn has ended", "stale");
    if (Index < 0 || static_cast<std::size_t>(Index) >= S.Actions.size())
        return Error(S.Id, "Invalid choice");
    const auto& Choice = S.Actions[Index];
    auto Input = Choice.Event;
    if (Input.Type == TranscriptEventType::DeclarePatterns) {
        if (Selection || !Patterns || !Patterns->is_array())
            return Error(S.Id, "Choose patterns and submit again.", "patterns");
        for (const auto& Id : Patterns->as_array()) {
            if (!Id.is_int64() || Id.as_int64() < ToPatternID(MCRPatterns::BigFourWinds) ||
                Id.as_int64() >= ToPatternID(MCRPatterns::Count))
                return Error(S.Id, "Unknown pattern. Please redeclare.", "patterns");
            Input.Data.push_back(static_cast<int32>(Id.as_int64()));
        }
        // An invalid list leaves this prompt and its turn number intact.
        if (!Server.Backend->ProcessInput(Player, Input)) {
            const auto& View = static_cast<const MCRMahjongPlayer&>(*Clients[Player].Player);
            const auto& Matcher = static_cast<const MCRWinMatcher&>(View.GetWinMatcher());
            auto Rejected = Matcher.RejectedDeclarations(Input.Data);
            if (Rejected.empty())
                return Error(S.Id, "The declaration is below the minimum.", "patterns");
            return Send(S.Id, json::serialize(json::object{
                {"type", "error"}, {"code", "patterns"}, {"rejected", json::value_from(Rejected)},
                {"message", "Check the highlighted patterns and try again."}}));
        }
        return Flush();
    }
    if (Patterns)
        return Error(S.Id, "Unexpected pattern declaration");
    if (IsTwoHand() && Choice.Kind() == "win") {
        if (!Selection || !SelectHand(Input, *Selection))
            return Error(S.Id, "Invalid choice");
    } else if (Choice.Exchange) {
        const auto Count = static_cast<std::size_t>(Choice.Exchange->ExchangeCount);
        if (!Selection || !Selection->is_array() || Selection->as_array().size() != Count)
            return Error(S.Id, "Incorrect number of tiles");
        const auto& View = static_cast<CommonMahjongPlayer&>(*Clients[Player].Player);
        const auto& Hand = View.GameInfo.PlayerStates[Player].Hand.PureHand;
        std::vector<bool> Used(Hand.size());
        for (const auto& I : Selection->as_array()) {
            if (!I.is_int64() || I.as_int64() < 0 ||
                static_cast<std::size_t>(I.as_int64()) >= Hand.size() || Used[I.as_int64()])
                return Error(S.Id, "Invalid exchange index");
            Used[I.as_int64()] = true;
            Input.Tiles.push_back(Hand[I.as_int64()]);
        }
    } else if (Selection) {
        return Error(S.Id, "Unexpected tile selection");
    }
    // Consume the prompt before submitting. The backend can synchronously
    // issue a fresh prompt, or silently wait for the other players' responses.
    const auto Previous = S.Pending;
    S.ProcessCommand(MahjongFrontend::Command::None);
    if (!Server.Backend->ProcessInput(Player, std::move(Input))) {
        S.ProcessCommand(Previous);
        Error(S.Id, "Action rejected");
    }
    Flush();
}

// Use the same seat-filtered settlement as the result dialog. Preserve the
// winning tiles before the next deal clears the snapshots, without archiving
// other hands, rivers, pending actions or the entire live board.
static json::object ScoreSheetEntry(const json::object& Board) {
    const auto& Result = Board.at("result").as_object();
    const auto& Players = Board.at("players").as_array();
    json::array Seats, Scores;
    for (const auto& Player : Players) {
        Seats.push_back(Player.at("seat"));
        Scores.push_back(Player.at("score"));
    }
    auto Wins = Result.at("wins").as_array();
    for (auto& Win : Wins) {
        if (Win.as_object().contains("hand"))
            continue; // Two-hand MCR records a separate hand for each award.
        const auto& Winner = Players.at(Win.at("player").to_number<int32>());
        for (auto Key : {"hand", "drawn", "exposures"})
            Win.as_object()[Key] = Winner.at(Key);
    }
    json::object Entry{{"deal", Board.at("deal")}, {"round", Board.at("round")}, {"honba", Board.at("honba")},
            {"seats", std::move(Seats)}, {"scores", std::move(Scores)},
            {"title", Result.at("title")}, {"lines", Result.at("lines")}, {"wins", std::move(Wins)}};
    if (const auto* Family = Board.if_contains("family"))
        Entry["family"] = *Family;
    return Entry;
}

void Table::StartCycle() {
    if (Series)
        static_cast<CommonMahjongMatch&>(*Server.Backend).StartCycle(Series->Cycle(), Series->Seats());
    else
        Server.Backend->StartMatch();
}

void Table::FinishCycle() {
    const auto& Final = static_cast<const CommonMahjongPlayer&>(*Clients[0].Player).GameInfo;
    // A player can decline a repeat after seeing the result. Only then is it
    // certain that outstanding sticks belong back in the last deal's balances.
    if (Series->Current() == Gauntlet::Family::Riichi && Final.CommonData.RiichiAmount) {
        for (int32 I = 0; I < Humans; ++I) {
            auto& S = Human(I);
            auto& Scores = S.Deals.back().at("scores").as_array();
            for (int32 P = 0; P < 4; ++P)
                Scores[P] = Series->Score(Final, P, true) / 100.0;
            S.SentDeals = std::min(S.SentDeals, S.Deals.size() - 1);
        }
    }
    if (Series->Last())
        return;
    Series->Advance(Final);
    PrepareCycle();
    StartCycle();
}

void Table::Flush() {
    // ProcessInput has returned. It is now safe to replace the old match and
    // its player models before publishing the next prompt.
    if (Series && Finished())
        FinishCycle();
    for (int32 I = 0; I < Humans; ++I) {
        auto& S = Human(I);
        if (!S.Dirty || (!S.Id && !S.RecordDeal))
            continue;
        S.Dirty = false;
        const auto& View = static_cast<CommonMahjongPlayer&>(*Clients[I].Player);
        json::object Board;
        if (!S.Native || S.RecordDeal) {
            const auto* Riichi = std::get_if<RiichiMahjongOptions>(&Rules);
            Board = WebView(View, I, Humans, Riichi ? &Riichi->WinOptions : nullptr,
                            Series ? &*Series : nullptr);
        }
        // A substitute may finish several deals before the browser returns.
        if (std::exchange(S.RecordDeal, false))
            S.Deals.emplace_back(ScoreSheetEntry(Board));
        if (!S.Id)
            continue;
        // A silent pass or acknowledgement doesn't restart the visible delay.
        if (!S.Events.empty())
            Deadline = Clock::now() + BotDelay;
        S.Actions = Choices(View, I, S.Pending);
        json::array Actions;
        for (const auto& A : S.Actions) {
            if (S.Native) {
                Actions.emplace_back(Encode(A.Event));
                continue;
            }
            json::object Item{{"label", A.Label}, {"kind", A.Kind()}};
            json::array Tiles;
            for (const auto& Tile : A.Event.Tiles)
                Tiles.emplace_back(TileName(Tile));
            Item["tiles"] = std::move(Tiles);
            if (A.Event.Type == TranscriptEventType::DeclarePatterns) {
                const auto& Matcher = static_cast<const MCRWinMatcher&>(View.GetWinMatcher());
                json::array Menu;
                for (const auto& Fan : Matcher.PatternMenu()) {
                    Menu.emplace_back(json::object{{"id", Fan.PatternId},
                                                   {"name", MCRPatternName(Fan.PatternId)},
                                                   {"points", Fan.BaseScore},
                                                   {"maxCount", Matcher.MaxDeclarations(Fan.PatternId)},
                                                   {"flowers", Fan.PatternId == ToPatternID(MCRPatterns::FlowerTiles)}});
                }
                Item["patterns"] = std::move(Menu);
                Item["allowChonbo"] = Matcher.AllowsChonbo();
                Item["minimum"] = std::get<MCRMahjongOptions>(Rules).MinimumPoints;
                if (const auto* Two = dynamic_cast<const TwoHandMatcher*>(&Matcher)) {
                    const auto Claim = Two->Select(*Two->Locked).value();
                    Item["selected"] = json::array{Two->Locked->Data[1], Two->Locked->Data[2]};
                    Item["usedDraw"] = Claim.Last && !Claim.Ron;
                    if (Claim.Ron)
                        Item["ron"] = TileName(*Claim.Last);
                } else {
                    const auto& Source = View.Transcript[View.Transcript.back().WinSourceIndex];
                    if (Source.Type != TranscriptEventType::Pick)
                        Item["ron"] = TileName(Source.Tiles.back());
                }
            }
            if (IsTwoHand() && A.Kind() == "win" && A.Event.Data.front() == static_cast<int>(CallType::Ron))
                Item["ron"] = TileName(View.Transcript.back().Tiles.back());
            if (A.Exchange) {
                Item["count"] = A.Exchange->ExchangeCount;
                Item["sameSuit"] = A.Exchange->bSameSuit;
            }
            if (A.Event.Type == TranscriptEventType::CharlestonOption)
                Item["suit"] = A.Event.Data.at(0);
            if (A.Discard >= 0)
                Item["discard"] = A.Discard;
            Actions.emplace_back(std::move(Item));
        }
        json::object State{{"type", "state"},
                           {"turn", S.Turn},
                           {"actions", std::move(Actions)},
                           {"events", std::exchange(S.Events, {})}};
        if (!S.Native) {
            if (Series)
                State["events"] = json::array{}; // Native per-cycle events carry unconverted scores.
            State["view"] = std::move(Board);
            if (S.SentDeals < S.Deals.size()) {
                State["deals"] = json::array(S.Deals.begin() + S.SentDeals, S.Deals.end());
                S.SentDeals = S.Deals.size();
            }
        }
        Send(S.Id, json::serialize(State));
    }
}

void Table::Tick(Clock::time_point Now) {
    bool Changed = false;
    for (int32 I = 0; I < Humans; ++I) {
        auto& S = Human(I);
        if (S.Id || S.Token.empty())
            continue;
        const auto Away = Now - S.OfflineSince;
        if (!Started && Away >= Reservation) {
            S.Token.clear();
            S.Device.clear();
        } else if (Started && TakeoverDelay.count() && !S.Substitute && Away >= TakeoverDelay) {
            S.Substitute = true;
            Changed = true;
        }
    }
    if (!Started || Finished())
        return;
    if (Changed)
        Presence();
    for (int32 I = 0; I < static_cast<int32>(Clients.size()); ++I) {
        if (I < Humans && !Human(I).Substitute)
            continue;
        std::optional<FTranscriptEvent> Input;
        if (I < Humans || !std::holds_alternative<RiichiMahjongOptions>(Rules)) {
            auto& S = Human(I);
            using Cmd = MahjongFrontend::Command;
            const auto Pending = S.Pending;
            if (Pending == Cmd::None || Pending == Cmd::CancelReady ||
                (Pending == Cmd::ReadyForDiscard && Now < Deadline))
                continue;
            auto& Player = static_cast<CommonMahjongPlayer&>(*Clients[I].Player);
            S.ProcessCommand(Cmd::None);
            if (const auto* Riichi = std::get_if<RiichiMahjongOptions>(&Rules))
                Input = RiichiAI::Decide(Player, I, *Riichi, RiichiAI::Style::Balanced, Pending);
            else if (const auto* Sichuan = std::get_if<SichuanMahjongOptions>(&Rules))
                Input = SichuanAI::Choose(Player, I, Pending, *Sichuan);
            else if (const auto* MCR = std::get_if<MCRMahjongOptions>(&Rules))
                Input = MCRAI::Choose(Player, I, Pending, *MCR);
            else
                Input = ZungJungAI::Choose(Player, I, Pending, std::get<ZungJungMahjongOptions>(Rules));
        } else {
            auto& Bot = static_cast<RiichiAI::Frontend&>(*Clients[I].Frontend);
            Input = Bot.TakePass();
            if (!Input && (Now >= Deadline ||
                           Bot.Pending() == MahjongFrontend::Command::ReadyForGameEnd))
                Input = Bot.TakeAction();
        }
        if (Input) {
            if (!Server.Backend->ProcessInput(I, *Input))
                throw std::logic_error("Bot submitted an illegal action");
            Flush();
            return;
        }
    }
}
} // namespace MajorcaWeb
