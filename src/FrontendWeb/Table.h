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
    Table(Sender Send, int32 Humans, Ruleset Options,
          std::chrono::milliseconds Delay, std::string Code = {});
    bool HasSeat(Peer Id) { return Find(Id) >= 0; }
    bool InPlay() const { return Started; }
    void Connected(Peer) override {}
    void Message(Peer Id, std::string_view Text) override;
    void Request(Peer Id, const boost::json::object& Msg);
    void Disconnected(Peer Id) override;
    void Tick() override;

private:
    using Clock = std::chrono::steady_clock;
    struct Seat;
    struct Router;
    Seat& Human(int32 Player);
    int32 Find(Peer Id);
    bool IsTwoHand() const;
    void Join(Peer Id, std::string_view Token, bool Native);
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
    Clock::time_point Deadline;
    bool Started = false;
    std::vector<MahjongClientSystem> Clients;
    MahjongServerSystem Server;
};
} // namespace MajorcaWeb
