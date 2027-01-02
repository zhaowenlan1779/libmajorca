#pragma once

#include <map>
#include "FrontendWeb/Table.h"

namespace MajorcaWeb {
// The unnamed table keeps the native client's standard rules and join protocol.
// Named rooms use server-side player views and independent web settings.
class Lobby final : public Handler {
public:
    Lobby(Table::Sender Send, int Humans, const RiichiMahjongOptions& House,
          std::chrono::milliseconds Delay, Table::Retire Close = {},
          std::chrono::seconds DefaultTakeover = {});
    void Connected(Peer Id, std::string_view Device) override;
    void Message(Peer Id, std::string_view Text) override;
    void Disconnected(Peer Id) override;
    using Clock = Table::Clock;
    void Tick() override { Tick(Clock::now()); }
    void Tick(Clock::time_point Now);

private:
    struct Room {
        std::unique_ptr<Table> Game;
        int Online = 0;
        Clock::time_point EmptySince{};
        Clock::time_point FinishedSince{};
    };
    void Remove(Peer Id, bool Leave);
    void Retire(Peer Id);
    void ResetDefault();

    Table::Sender Send;
    RiichiMahjongOptions House;
    std::chrono::milliseconds Delay;
    Table::Retire Close;
    int DefaultHumans;
    std::chrono::seconds DefaultTakeover;
    std::string Menu;
    std::map<Peer, std::string> Devices;
    std::map<std::string, Room> Rooms;
    std::map<Peer, std::string> Seats;
};
} // namespace MajorcaWeb
