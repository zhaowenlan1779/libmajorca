#pragma once

#include "Core/Rules/RiichiMahjong.h"
#include "Network/Connection.h"

namespace MajorcaNet {
// Connect to a trusted native table. Join sets up SelfPlayerIdx and Player.
// Install a frontend before calling Poll, which applies the server events.
class RemoteClient final : public MahjongClient {
public:
    RemoteClient(MahjongClientSystem& System, std::string Host, unsigned short Port);
    RiichiMahjongOptions Join();
    void Poll();
    void SendInput(const FTranscriptEvent& Event) override;
    const std::string& SeatToken() const {
        return Token;
    }

private:
    MahjongClientSystem& System;
    Connection Socket;
    std::string Token;
    std::int64_t Turn = 0;
    std::vector<FTranscriptEvent> Actions;
};
} // namespace MajorcaNet
