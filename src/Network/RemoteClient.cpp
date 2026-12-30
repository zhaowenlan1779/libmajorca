#include "Network/RemoteClient.h"

#include <chrono>
#include <thread>
#include "Network/Protocol.h"

namespace MajorcaNet {
namespace json = boost::json;
namespace {
json::value Receive(std::string_view Frame) {
    auto Msg = json::parse(Frame);
    // Another player's higher priority call may have closed our response
    // window in transit. The new state precedes this reply on the socket.
    if (Msg.at("type") == "error" && Msg.at("code") != "stale")
        throw std::runtime_error(std::string(Msg.at("message").as_string()));
    return Msg;
}

bool Matches(FTranscriptEvent A, FTranscriptEvent B) {
    // The engine resolves the draw flag for a kong. The selector may put
    // the red five in another position among tiles of the same rank.
    if (A.Type == TranscriptEventType::Call && B.Type == A.Type) {
        A.bIsLastPickedTile = B.bIsLastPickedTile;
        std::sort(A.Tiles.begin(), A.Tiles.end());
        std::sort(B.Tiles.begin(), B.Tiles.end());
    }
    if (A.Type == TranscriptEventType::GameEndOk && A.Data.empty())
        B.Data.clear(); // A non-optional acknowledgement ignores the AI's preference.
    return A == B;
}
} // namespace

RemoteClient::RemoteClient(MahjongClientSystem& Client, std::string Host, unsigned short Port)
    : System(Client), Socket(std::move(Host), Port) {}

RiichiMahjongOptions RemoteClient::Join() {
    Socket.Send(json::serialize(
        json::object{{"type", "join"}, {"version", Version}, {"token", ""}, {"native", true}}));
    for (;;) {
        if (auto Frame = Socket.Poll()) {
            const auto Msg = Receive(*Frame);
            if (Msg.at("type") != "welcome" || Msg.at("version") != Version)
                throw std::runtime_error("Unexpected server handshake");
            const auto Self = Msg.at("player").as_int64();
            if (Self < 0 || Self >= 4)
                throw std::runtime_error("Invalid seat");
            System.SelfPlayerIdx = static_cast<int32>(Self);
            Token = Msg.at("token").as_string();
            auto Options = StandardRiichiOptions();
            Options.CommonOptions.bAutoDetermineTenPai = !Msg.at("manualTenpai").as_bool();
            Options.CommonOptions.bRevealNoTenAtWallGame = Msg.at("revealNoten").as_bool();
            Options.CommonOptions.bIsOyaRepeatOptional = Msg.at("optionalOya").as_bool();
            System.Player = std::make_unique<RiichiMahjongPlayer>(Options, System);
            return Options;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void RemoteClient::Poll() {
    if (auto Frame = Socket.Poll()) {
        const auto Msg = Receive(*Frame);
        if (Msg.at("type") == "lobby" || Msg.at("type") == "error")
            return;
        if (Msg.at("type") != "state")
            throw std::runtime_error("Unexpected game message");
        Turn = Msg.at("turn").as_int64();
        Actions.clear();
        for (const auto& Action : Msg.at("actions").as_array())
            Actions.push_back(Decode(Action));
        for (const auto& Event : Msg.at("events").as_array())
            System.Player->ProcessEvent(Decode(Event));
    }
}

void RemoteClient::SendInput(const FTranscriptEvent& Event) {
    for (std::size_t I = 0; I < Actions.size(); ++I) {
        if (Matches(Actions[I], Event)) {
            Socket.Send(
                json::serialize(json::object{{"type", "act"}, {"turn", Turn}, {"index", I}}));
            Actions.clear();
            return;
        }
    }
    throw std::runtime_error("Local choice does not match a server action");
}
} // namespace MajorcaNet
