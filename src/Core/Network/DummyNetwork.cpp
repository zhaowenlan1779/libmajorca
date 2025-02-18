// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/Network/DummyNetwork.h"

DummyServer::DummyServer(MahjongServerSystem& InSystem) : System(InSystem) {}

DummyServer::~DummyServer() = default;

void DummyServer::SetClient(int32 Player, std::shared_ptr<DummyClient> Client) {
    if (Player >= static_cast<int32>(Clients.size())) {
        Clients.resize(Player + 1);
    }
    if (Client->System.SelfPlayerIdx == -1) {
        Client->System.SelfPlayerIdx = Player;
    }
    Clients[Player] = std::move(Client);
}

void DummyServer::SendEvent(int32 Player, const FTranscriptEvent& Event) {
    assert(Player >= 0 && Player < static_cast<int32>(Clients.size()));
    Clients[Player]->System.Player->ProcessEvent(Event);
}

DummyClient::DummyClient(MahjongClientSystem& InSystem, DummyServer& InServer) : System(InSystem), Server(InServer) {}

DummyClient::~DummyClient() = default;

void DummyClient::SendInput(const FTranscriptEvent& Event) {
    assert(Server.System.Backend);
    assert(System.SelfPlayerIdx != -1);
    Server.System.Backend->ProcessInput(System.SelfPlayerIdx, Event);
}
