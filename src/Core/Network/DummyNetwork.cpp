// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Network/DummyNetwork.h"

DummyServer::DummyServer(MahjongServerSystem& InSystem) : System(InSystem) {}

DummyServer::~DummyServer() = default;

void DummyServer::SetClient(int32 Player, DummyClient* Client) {
    if (Player >= static_cast<int32>(Clients.size())) {
        Clients.resize(Player + 1);
    }
    if (Client->System.SelfPlayerIdx == -1) {
        Client->System.SelfPlayerIdx = Player;
    }
    Clients[Player] = Client;
}

void DummyServer::SendEvent(int32 Player, const FTranscriptEvent& Event) {
    assert(Player >= 0 && Player < static_cast<int32>(Clients.size()));
    Clients[Player]->System.Player->ProcessEvent(Event);
}

void DummyServer::ProcessPendingInputs() {
    bIsProcessingInput = true;
    while (!PendingInputs.empty()) {
        auto Event = std::move(PendingInputs.front());
        PendingInputs.pop();
        System.Backend->ProcessInput(Event.Player, Event);
    }
    bIsProcessingInput = false;
}

DummyClient::DummyClient(MahjongClientSystem& InSystem, DummyServer& InServer)
    : System(InSystem), Server(InServer) {}

DummyClient::~DummyClient() = default;

void DummyClient::SendInput(const FTranscriptEvent& Event) {
    assert(Server.System.Backend);
    assert(System.SelfPlayerIdx != -1);
    assert(Event.Player == System.SelfPlayerIdx);

    // Avoid recursively processing inputs - only send input once the server is done
    // with the previous one
    Server.PendingInputs.emplace(Event);
    if (!Server.bIsProcessingInput) {
        Server.ProcessPendingInputs();
    }
}
