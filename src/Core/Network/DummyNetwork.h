// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include <queue>
#include "Core/MahjongRule.h"

class DummyClient;

class DummyServer final : public MahjongServer {
public:
    explicit DummyServer(MahjongServerSystem& System);
    virtual ~DummyServer() override;

    void SetClient(int32 Player, DummyClient* Client);
    virtual void SendEvent(int32 Player, const FTranscriptEvent& Event) override;

private:
    void ProcessPendingInputs();

    MahjongServerSystem& System;
    std::vector<DummyClient*> Clients;
    std::queue<FTranscriptEvent> PendingInputs;
    bool bIsProcessingInput = false;

    friend class DummyClient;
};

class DummyClient final : public MahjongClient {
public:
    explicit DummyClient(MahjongClientSystem& System, DummyServer& Server);
    virtual ~DummyClient() override;

    virtual void SendInput(const FTranscriptEvent& Event) override;

private:
    MahjongClientSystem& System;
    DummyServer& Server;

    friend class DummyServer;
};
