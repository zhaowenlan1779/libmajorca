#include <boost/uuid/random_generator.hpp>
#include <boost/uuid/uuid_io.hpp>
#include "FrontendWeb/Lobby.h"
#include "FrontendWeb/RuleForm.h"
#include "Network/Protocol.h"

namespace MajorcaWeb {
namespace json = boost::json;

Lobby::Lobby(Table::Sender Output, int Humans, const RiichiMahjongOptions& Options,
             std::chrono::milliseconds BotDelay)
    : Send(std::move(Output)), House(Options), Delay(BotDelay),
      Menu(json::serialize(RuleMenu(House, Humans))) {
    Rooms[""].Game = std::make_unique<Table>(Send, Humans, House, Delay);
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
    if (auto It = Seats.find(Id); It != Seats.end()) {
        if (!It->second.empty() && Type == "leave")
            return Remove(Id, true);
        return Rooms.at(It->second).Game->Request(Id, Request);
    }
    if (Type == "menu")
        return Send(Id, Menu);

    std::string Code;
    if (Type == "create") {
        if (Rooms.size() >= 65)
            return Error("All tables are in use");
        if (Request["version"] != MajorcaNet::Version || !Request["humans"].is_int64() ||
            Request["humans"].as_int64() < 1 || Request["humans"].as_int64() > 4 ||
            !Request["preset"].is_string() || !Request["rules"].is_object())
            return Error("Invalid table settings");
        try {
            Table::Ruleset Options;
            const auto& Changes = Request["rules"].as_object();
            const auto& Preset = Request["preset"].as_string();
            if (Preset == "sichuan" || Preset == "sichuan2v2")
                Options = ConfigureSichuan(Changes, Preset);
            else if (Preset == "mcr" || Preset == "mcr98" || Preset == "mil" || Preset == "twohand")
                Options = ConfigureMCR(Changes, Preset);
            else if (Preset == "zungjung")
                Options = ConfigureZungJung(Changes);
            else
                Options = ConfigureRules(House, Preset, Changes);
            do {
                Code = boost::uuids::to_string(boost::uuids::random_generator()()).substr(0, 8);
            } while (Rooms.contains(Code));
            auto Game =
                std::make_unique<Table>(Send, Request["humans"].as_int64(), Options, Delay, Code);
            Rooms[Code].Game = std::move(Game);
        } catch (const std::invalid_argument& E) {
            return Error(std::string("Invalid setting — ") + E.what());
        }
        Rooms.at(Code).Game->Request(
            Id, {{"type", "join"}, {"version", MajorcaNet::Version}, {"token", ""}});
    } else if (Type == "join") {
        if (auto Room = Request.if_contains("room")) {
            if (!Room->is_string())
                return Error("Invalid table code");
            Code = Room->as_string();
        }
        if (!Rooms.contains(Code))
            return Error("Table not found. Check the code or create a new table.");
        if (!Code.empty() && Request.if_contains("native") && Request.at("native") == true)
            return Error("Custom tables require the browser client");
        Rooms.at(Code).Game->Request(Id, Request);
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
    Room.Game->Disconnected(Id);
    if (--Room.Online == 0) {
        Room.EmptySince = Clock::now();
        if (!It->second.empty() && (Leave || !Room.Game->InPlay()))
            Rooms.erase(It->second);
    }
    Seats.erase(It);
}

void Lobby::Disconnected(Peer Id) {
    Remove(Id, false);
}

void Lobby::Tick() {
    const auto Cutoff = Clock::now() - std::chrono::minutes(30);
    std::erase_if(Rooms, [&](auto& Entry) {
        return !Entry.first.empty() && !Entry.second.Online && Entry.second.EmptySince < Cutoff;
    });
    for (auto& [Code, Room] : Rooms)
        if (Room.Online)
            Room.Game->Tick();
}
} // namespace MajorcaWeb
