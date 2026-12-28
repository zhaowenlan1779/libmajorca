// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/Calls/Riichi.h"
#include "Core/CommonMahjong.h"
#include "Tests/Calls/CallTests.h"

namespace {

void CheckEvent(const FTranscriptEvent& Event) {
    CHECK(Event.Type == TranscriptEventType::Call);
    CHECK(Event.Player == 0);

    const std::vector<int32> ExpectedData{static_cast<int32>(CallType::Riichi)};
    CHECK(Event.Data == ExpectedData);
    CHECK(Event.Tiles.empty());
}

void CheckAllowedEventsPresent(const AllowedEvents& Allowed) {
    REQUIRE(Allowed.Calls.size() == 1);
    CheckEvent(Allowed.Calls[0].Event);
}

class RiichiDummyWinMatcher final : public DummyWinMatcher {
public:
    using DummyWinMatcher::DummyWinMatcher;

    virtual bool CheckHuriTenForRiichi(int32 Player, const FHand& SortedHand,
                                       const std::vector<FTile>& WaitingTiles) const override {
        return !bHuriTenForRiichi;
    }

    virtual bool IsWinningInForm(const FHand& SortedHand) const override{
        return bIsTenPai;
    }

    bool bHuriTenForRiichi = false;
    bool bIsTenPai = false;
};
} // namespace

TEST_CASE("Riichi", "[Calls]") {
    auto [ServerSystem, GameView] = MakeDummyMahjong();

    auto& Hand = GameView.GameInfo.PlayerStates[0].Hand;
    Hand = {.PureHand = ParseTilesSpec("123s123p7799z8m"),
            .Exposures = {FExposure{
                .Type = ExposureType::ConcealedKong,
                .Tiles = ParseTilesSpec("3333m"),
                .OriginalTiles = ParseTilesSpec("3333m"),
            }}};
    SortHand(Hand);

    GameView.NextDiscardPlayer = 0;
    GameView.GameInfo.PlayerPersistentStates[0].Score = 2000;

    // This is a dummy
    auto WinMatch = std::make_unique<RiichiDummyWinMatcher>(GameView, WinMatcherOptions{});
    WinMatch->bIsTenPai = true;
    auto Call = std::make_unique<Riichi>(GameView, *WinMatch, RiichiOptions{});
    SECTION("GetAllowedEvents") {
        SECTION("Invalid hand (no-ten)") {
            WinMatch->bIsTenPai = false;
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Invalid hand (exposed)") {
            Hand.Exposures[0] = FExposure{
                .Type = ExposureType::Pung,
                .Tiles = ParseTilesSpec("333m"),
                .OriginalTiles = ParseTilesSpec("333m"),
                .FromPlayer = 1,
            };
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Valid hand") {
            SECTION("Normal") {
                CheckAllowedEventsPresent(Call->GetAllowedEvents(0, Hand));
            }

            SECTION("Prohibit if not next discard") {
                GameView.NextDiscardPlayer = 1;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit if not enough score") {
                GameView.GameInfo.PlayerPersistentStates[0].Score = 500;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit when no remaining tsumo") {
                GameView.GameInfo.WallIndex = GameView.GameInfo.TotalNumTiles -
                                              GameView.GameInfo.TotalRetainTiles -
                                              GameView.GameInfo.WallIndexBack - 3;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit when huriten is forbidden") {
                WinMatch->bHuriTenForRiichi = true;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit when already Riichi") {
                GameView.GameInfo.PlayerStates[0].bRiichi = true;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }
        }
    }

    SECTION("Handling calls") {
        const auto& Allowed = Call->GetAllowedEvents(0, Hand);
        REQUIRE(Allowed.Calls.size() > 0);

        SECTION("ValidateCall, ExecuteCall") {
            auto Event = Allowed.Calls[0].Event;
            CHECK(Call->ValidateCall(Event));
    
            GameView.RegisterCall(CallType::Riichi, std::move(Call));
            GameView.ExecuteCall(Allowed.Calls[0].Event, false);
            GameView.FinishDelayedCall();
            CHECK(GameView.GameInfo.PlayerStates[0].bRiichi);
            CHECK(GameView.Transcript.back().ScoreChanges == std::vector<int32>{-1000, 0, 0, 0});
            CHECK(GameView.GameInfo.CommonData.RiichiAmount == 1000);
        }

        SECTION("ApplyCall") {
            SECTION("Self event") {
                Call->ApplyCall(TileVisibility{0}, Allowed.Calls[0].Event);
                Call->ApplyCallSecondPhase(TileVisibility{0}, Allowed.Calls[0].Event);
                CHECK(GameView.GameInfo.PlayerStates[0].bRiichi);
            }

            SECTION("Others event") {
                Call->ApplyCall(TileVisibility{1}, Allowed.Calls[0].Event);
                Call->ApplyCallSecondPhase(TileVisibility{1}, Allowed.Calls[0].Event);
                CHECK(GameView.GameInfo.PlayerStates[0].bRiichi);
            }
        }
    }
}
