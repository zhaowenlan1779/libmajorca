#pragma once

#include <array>
#include <chrono>
#include <functional>
#include <boost/json/fwd.hpp>
#include "Core/Rules/MCRMahjong.h"
#include "Core/Rules/RiichiMahjong.h"
#include "Core/Rules/SichuanMahjong.h"
#include "Core/Rules/ZungJungMahjong.h"
#include "FrontendWeb/Listener.h"

namespace MajorcaWeb {
// A single serialized match. No socket callbacks run during a backend action.
class Table final : public Handler {
public:
    using Sender = std::function<void(Peer, std::string)>;
    using Ruleset = std::variant<RiichiMahjongOptions, SichuanMahjongOptions,
                                 ZungJungMahjongOptions, MCRMahjongOptions>;
    using Clock = std::chrono::steady_clock;
    using Retire = std::function<void(Peer)>;
    static constexpr auto Reservation = std::chrono::seconds(60);
    Table(Sender Send, int32 Humans, Ruleset Options,
          std::chrono::milliseconds Delay, std::string Code = {},
          std::chrono::seconds TakeoverDelay = {}, Retire RetirePeer = {});
    bool HasSeat(Peer Id) { return Find(Id) >= 0; }
    bool InPlay() const { return Started; }
    bool Finished() const;
    bool HasReservations();
    void ListSeats(std::string_view Device, boost::json::array& Result);
    void Message(Peer Id, std::string_view Text) override;
    void Request(Peer Id, const boost::json::object& Msg, std::string_view Device = {});
    void Disconnected(Peer Id) override;
    void Leave(Peer Id);
    void Tick() override { Tick(Clock::now()); }
    void Tick(Clock::time_point Now);

private:
    struct Seat;
    struct Router;
    Seat& Human(int32 Player);
    int32 Find(Peer Id);
    bool IsTwoHand() const;
    void Join(Peer Id, const boost::json::object& Msg, std::string_view Device);
    void Presence();
    void Lobby();
    void Flush();
    void Error(Peer Id, std::string_view Reason, std::string_view Code = "invalid");
    void Act(int32 Player, std::int64_t Turn, std::int64_t Index,
             const boost::json::value* Selection, const boost::json::value* Patterns);

    Sender Send;
    const int32 Humans;
    const Ruleset Rules;
    const std::chrono::milliseconds BotDelay;
    const std::string Room;
    const std::chrono::seconds TakeoverDelay;
    Retire RetirePeer;
    Clock::time_point Deadline;
    bool Started = false;
    std::vector<MahjongClientSystem> Clients;
    MahjongServerSystem Server;
};
} // namespace MajorcaWeb
