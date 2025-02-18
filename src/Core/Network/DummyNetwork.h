// Copyright 2024 Pengfei Zhu
// Refer to LICENSE file included.

#pragma once

#include <memory>
#include "Core/MahjongRule.h"

class DummyClient;

class DummyServer final : public MahjongServer {
public:
    explicit DummyServer(MahjongServerSystem& System);
    virtual ~DummyServer() override;

    void SetClient(int32 Player, std::shared_ptr<DummyClient> Client);
    virtual void SendEvent(int32 Player, const FTranscriptEvent& Event) override;

private:
    MahjongServerSystem& System;
    std::vector<std::shared_ptr<DummyClient>> Clients;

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
