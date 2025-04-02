// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include "Core/CommonMahjong.h"
#include "Core/CommonMahjongMatch.h"
#include "Core/WinMatcher/WinMatcher.h"
#include "Tests/Calls/CallTests.h"

namespace {
class TestServer final : public MahjongServer {
public:
    explicit TestServer() = default;
    virtual ~TestServer() override = default;

    virtual void SendEvent(int32 Player, const FTranscriptEvent& Event) override {}
};

class DummyMahjongMatch final : public CommonMahjongMatch {
public:
    using CommonMahjongMatch::CommonMahjongMatch;

    virtual void CreateGame(FGameInfo InitGameInfo) override {
        Game = std::make_unique<DummyCommonMahjong>(*this, std::move(InitGameInfo));
    }

    DummyCommonMahjong& GetGame() {
        return static_cast<DummyCommonMahjong&>(*Game);
    }
};
} // namespace

std::pair<std::unique_ptr<MahjongServerSystem>, DummyCommonMahjong&> MakeDummyMahjong() {
    auto ServerSystem = std::make_unique<MahjongServerSystem>();
    ServerSystem->Server = std::make_unique<TestServer>();
    auto Match = std::make_unique<DummyMahjongMatch>(
        *ServerSystem,
        CommonMahjongOptions{
            .AllTiles = ParseTilesSpec("123456789m123456789s123456789p1234567z"),
            .WallTiles = ParseTilesSpec(
                "111122223333444455506666777788889999m111122223333444455506666777788889999s11112222"
                "3333444455506666777788889999p1111222233334444555566667777z")});
    FGameInfo InitGameInfo{
        .CommonData = {.SetIndex = 1, .GameIndex = 1, .PlayerSeats = {0, 1, 2, 3}},
        .TotalNumTiles = 136,
        .TotalRetainTiles = 14,
    };
    InitGameInfo.PlayerStates.resize(4);
    InitGameInfo.PlayerPersistentStates.resize(4);
    Match->CreateGame(std::move(InitGameInfo));
    auto& Game = Match->GetGame();
    ServerSystem->Backend = std::move(Match);
    return {std::move(ServerSystem), Game};
}
