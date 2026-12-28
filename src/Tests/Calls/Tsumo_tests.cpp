// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/Calls/Tsumo.h"
#include "Core/CommonMahjong.h"
#include "Tests/Calls/CallTests.h"

namespace {

void CheckEvent(const FTranscriptEvent& Event) {
    CHECK(Event.Type == TranscriptEventType::Call);
    CHECK(Event.Player == 0);

    const std::vector<int32> ExpectedData{static_cast<int32>(CallType::Tsumo)};
    CHECK(Event.Data == ExpectedData);
    CHECK(Event.Tiles.empty());
}

void CheckAllowedEventsPresent(const AllowedEvents& Allowed) {
    REQUIRE(Allowed.Calls.size() == 1);
    CheckEvent(Allowed.Calls[0].Event);
}

class TsumoDummyWinMatcher final : public DummyWinMatcher {
public:
    using DummyWinMatcher::DummyWinMatcher;

    virtual bool IsWinningInForm(const FHand& SortedHand) const override {
        return bIsWinningInForm;
    }

    virtual bool IsTsumoAllowed(int32 Player) const override {
        return bIsTsumoAllowed;
    }

    virtual bool IsTsumoAutomaticChonbo(int32 Player) const override {
        return bIsTsumoAutomaticChonbo;
    }

    virtual std::optional<WinningCombination> ScoreWin(
        int32 Player, const FHand& SortedHand, const std::optional<FTile>& LastTile,
        bool ExitEarly = false,
        const std::pair<FGameInfo, std::size_t>* WinSnapshot = nullptr) const override {
        if (bIsValidWin) {
            return WinningCombination{
                .BaseScore = 2000,
            };
        } else {
            return {};
        }
    }

    bool bIsWinningInForm = false;
    bool bIsValidWin = false;
    bool bIsTsumoAllowed = true;
    bool bIsTsumoAutomaticChonbo = false;
};
} // namespace

TEST_CASE("Tsumo", "[Calls]") {
    auto [ServerSystem, GameView] = MakeDummyMahjong();

    auto& Hand = GameView.GameInfo.PlayerStates[0].Hand;
    Hand = {.PureHand = ParseTilesSpec("123s123p77999z"),
            .Exposures = {FExposure{
                .Type = ExposureType::ConcealedKong,
                .Tiles = ParseTilesSpec("3333m"),
                .OriginalTiles = ParseTilesSpec("3333m"),
            }}};
    SortHand(Hand);

    GameView.NextDiscardPlayer = 0;

    // This is a dummy
    auto WinMatch = std::make_unique<TsumoDummyWinMatcher>(GameView, WinMatcherOptions{});
    WinMatch->bIsWinningInForm = true;
    WinMatch->bIsValidWin = true;
    auto Call = std::make_unique<Tsumo>(GameView, *WinMatch, TsumoOptions{});
    SECTION("GetAllowedEvents") {
        SECTION("Invalid hand (no-ten)") {
            WinMatch->bIsWinningInForm = false;
            WinMatch->bIsValidWin = false;
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Invalid hand (no true win)") {
            WinMatch->bIsValidWin = false;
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

            SECTION("Prohibit when prohibited") {
                WinMatch->bIsTsumoAllowed = false;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit when automatic chonbo") {
                WinMatch->bIsTsumoAutomaticChonbo = true;
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }
        }
    }

    SECTION("Handling calls") {
        const auto& Allowed = Call->GetAllowedEvents(0, Hand);
        REQUIRE(Allowed.Calls.size() > 0);

        auto Event = Allowed.Calls[0].Event;
        CHECK(Call->ValidateCall(Event));

        GameView.RegisterCall(CallType::Tsumo, std::move(Call));
        GameView.ExecuteCall(Allowed.Calls[0].Event, false);
        CHECK(GameView.GetPendingWins() == std::vector{Allowed.Calls[0].Event});
    }
}
