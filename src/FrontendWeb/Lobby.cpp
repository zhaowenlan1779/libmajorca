#include <random>
#include "FrontendWeb/Lobby.h"
#include "FrontendWeb/RuleForm.h"
#include "Network/Protocol.h"

namespace MajorcaWeb {
namespace json = boost::json;

Lobby::Lobby(Table::Sender Output, int Humans, const RiichiMahjongOptions& Options,
             std::chrono::milliseconds BotDelay, Table::Retire Close,
             std::chrono::seconds DefaultTakeover)
    : Send(std::move(Output)), House(Options), Delay(BotDelay),
      Close(std::move(Close)), DefaultHumans(Humans), DefaultTakeover(DefaultTakeover),
      Menu(json::serialize(RuleMenu(House, Humans))) {
    ResetDefault();
}

void Lobby::ResetDefault() {
    Rooms[""] = Room{std::make_unique<Table>(Send, DefaultHumans, House, Delay, "",
        DefaultTakeover, [this](Peer Id) { Retire(Id); })};
}

void Lobby::Connected(Peer Id, std::string_view Device) {
    if (!Device.empty())
        Devices[Id] = Device;
}

void Lobby::Retire(Peer Id) {
    if (auto It = Seats.find(Id); It != Seats.end()) {
        --Rooms.at(It->second).Online;
        Seats.erase(It);
    }
    Devices.erase(Id);
    if (Close)
        Close(Id);
}

void Lobby::Message(Peer Id, std::string_view Text) {
    auto Error = [&](std::string_view Message) {
        Send(Id, json::serialize(
                     json::object{{"type", "error"}, {"code", "room"}, {"message", Message}}));
    };
    boost::system::error_code Ec;
    auto Packet = json::parse(Text, Ec);
    if (Ec || !Packet.is_object())
        return Error("Invalid message");
    auto& Request = Packet.as_object();
    const auto Type = Request["type"];
    if (Type == "ping")
        return Send(Id, R"({"type":"pong"})");
    if (auto It = Seats.find(Id); It != Seats.end()) {
        if (Type == "leave")
            return Remove(Id, true);
        return Rooms.at(It->second).Game->Request(Id, Request);
    }
    auto It = Devices.find(Id);
    const std::string_view Device = It == Devices.end() ? std::string_view{} : It->second;
    if (Type == "menu") {
        json::array Resume;
        if (!Device.empty())
            for (auto& [Code, Room] : Rooms)
                Room.Game->ListSeats(Device, Resume);
        if (Resume.empty())
            return Send(Id, Menu);
        auto Reply = json::parse(Menu);
        Reply.as_object()["resume"] = std::move(Resume);
        return Send(Id, json::serialize(Reply));
    }

    std::string Code;
    if (Type == "create") {
        constexpr std::size_t MaxCustomTables = 64;
        if (Rooms.size() >= MaxCustomTables + 1) // Includes the unnamed default table.
            return Error("All tables are in use");
        if (Request["version"] != MajorcaNet::Version || !Request["humans"].is_int64() ||
            Request["humans"].as_int64() < 1 || Request["humans"].as_int64() > 4 ||
            !Request["preset"].is_string() || !Request["rules"].is_object())
            return Error("Invalid table settings");
        std::chrono::seconds Takeover{};
        if (const auto* Seconds = Request.if_contains("botAfter")) {
            if (!Seconds->is_int64() || Seconds->as_int64() < 0 || Seconds->as_int64() > 3600)
                return Error("Invalid bot takeover delay");
            Takeover = std::chrono::seconds(Seconds->as_int64());
        }
        try {
            Table::Ruleset Options;
            const auto& Changes = Request["rules"].as_object();
            const auto& Preset = Request["preset"].as_string();
            if (Preset == "gauntlet")
                Options = ConfigureGauntlet(House, Changes);
            else if (Preset == "sichuan" || Preset == "sichuan2v2")
                Options = ConfigureSichuan(Changes, Preset);
            else if (Preset == "mcr" || Preset == "mcr98" || Preset == "mil" || Preset == "twohand")
                Options = ConfigureMCR(Changes, Preset);
            else if (Preset == "zungjung")
                Options = ConfigureZungJung(Changes);
            else
                Options = ConfigureRules(House, Preset, Changes);
            std::random_device Random;
            std::uniform_int_distribution<int> Digit(0, 9);
            Code.resize(4);
            do {
                for (auto& C : Code)
                    C = static_cast<char>('0' + Digit(Random));
            } while (Rooms.contains(Code));
            Rooms[Code].Game = std::make_unique<Table>(Send, Request["humans"].as_int64(),
                std::move(Options), Delay, Code, Takeover, [this](Peer Id) { Retire(Id); });
        } catch (const std::invalid_argument& E) {
            return Error(std::string("Invalid setting — ") + E.what());
        }
        Rooms.at(Code).Game->Request(
            Id, {{"type", "join"}, {"version", MajorcaNet::Version}, {"token", ""}}, Device);
    } else if (Type == "join") {
        if (auto Room = Request.if_contains("room")) {
            if (!Room->is_string())
                return Error("Invalid table code");
            Code = Room->as_string();
            if (!Code.empty() && (Code.size() != 4 || Code.find_first_not_of("0123456789") != Code.npos))
                return Error("Invalid table code");
        }
        if (!Rooms.contains(Code))
            return Error("Table not found. Check the code or create a new table.");
        if (!Code.empty() && Request.if_contains("native") && Request.at("native") == true)
            return Error("Custom tables require the browser client");
        Rooms.at(Code).Game->Request(Id, Request, Device);
    } else {
        return Error("Join or create a table first");
    }
    auto& Room = Rooms.at(Code);
    if (Room.Game->HasSeat(Id)) {
        Seats[Id] = Code;
        ++Room.Online;
    }
}

void Lobby::Remove(Peer Id, bool Leave) {
    auto It = Seats.find(Id);
    if (It == Seats.end())
        return;
    auto& Room = Rooms.at(It->second);
    if (Leave)
        Room.Game->Leave(Id);
    else
        Room.Game->Disconnected(Id);
    if (--Room.Online == 0) {
        Room.EmptySince = Clock::now();
        if (Room.Game->Finished() || (Leave && !Room.Game->HasReservations())) {
            if (It->second.empty())
                ResetDefault();
            else
                Rooms.erase(It->second);
        }
    }
    Seats.erase(It);
}

void Lobby::Disconnected(Peer Id) {
    Devices.erase(Id);
    Remove(Id, false);
}

void Lobby::Tick(Clock::time_point Now) {
    for (auto It = Rooms.begin(); It != Rooms.end();) {
        auto& [Code, Room] = *It;
        if (Room.Online || !Room.Game->InPlay())
            Room.Game->Tick(Now);
        if (Room.Game->Finished() && Room.FinishedSince == Clock::time_point{})
            Room.FinishedSince = Now;

        const auto Lifetime = Room.Game->InPlay() ? std::chrono::minutes(30) : Table::Reservation;
        const bool Abandoned = !Room.Online && Room.EmptySince != Clock::time_point{} &&
                               Now - Room.EmptySince >= Lifetime;
        const bool Expired = Room.FinishedSince != Clock::time_point{} &&
                             Now - Room.FinishedSince >= std::chrono::minutes(5);
        if (!Abandoned && !Expired) {
            ++It;
            continue;
        }
        // A completed game's final standings may still be open in a browser.
        for (auto Seat = Seats.begin(); Seat != Seats.end();) {
            auto Current = Seat++;
            if (Current->second == Code)
                Retire(Current->first);
        }
        if (Code.empty()) {
            ResetDefault();
            ++It;
        } else {
            It = Rooms.erase(It);
        }
    }
}
} // namespace MajorcaWeb
