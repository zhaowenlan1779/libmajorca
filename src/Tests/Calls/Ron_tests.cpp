// Copyright 2025 Pengfei Zhu
// Refer to LICENSE file included.

#include <catch2/catch_test_macros.hpp>
#include "Core/Calls/Ron.h"
#include "Core/CommonMahjong.h"
#include "Tests/Calls/CallTests.h"

namespace {

void PrepareTranscript(MahjongGameView& GameView, int32 Player, const FTile& DiscardTile) {
    GameView.GameInfo.WallIndex =
        GameView.GameInfo.TotalNumTiles - GameView.GameInfo.TotalRetainTiles - 16;
    GameView.GameInfo.WallIndexBack = 1;

    GameView.Transcript.clear();
    for (int32 i : {0, 1, 2, 3}) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = i});
    }
    for (int32 i : {0, 1, 2, 3}) {
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = i});
        GameView.Transcript.emplace_back(
            FTranscriptEvent{.Type = TranscriptEventType::Discard, .Player = i});
    }
    GameView.Transcript.emplace_back(
        FTranscriptEvent{.Type = TranscriptEventType::Pick, .Player = Player});
    GameView.Transcript.emplace_back(
        FTranscriptEvent{.Type = TranscriptEventType::Discard,
                         .Player = Player,
                         .Tiles = {DiscardTile},
                         .Data = {static_cast<int32>(TileOrientation::Normal)}});
}

void CheckEvent(const FTranscriptEvent& Event) {
    CHECK(Event.Type == TranscriptEventType::Call);
    CHECK(Event.Player == 0);

    const std::vector<int32> ExpectedData{static_cast<int32>(CallType::Ron)};
    CHECK(Event.Data == ExpectedData);
    CHECK(Event.Tiles.empty());
}

void CheckAllowedEventsPresent(const AllowedEvents& Allowed) {
    REQUIRE(Allowed.Calls.size() == 1);
    CheckEvent(Allowed.Calls[0].Event);
}

class RonDummyWinMatcher final : public DummyWinMatcher {
public:
    using DummyWinMatcher::DummyWinMatcher;

    virtual bool IsWinningInForm(const FHand& SortedHand) const override {
        return bIsWinningInForm;
    }

    virtual bool IsRonAllowed(int32 Player) const override {
        return bIsRonAllowed;
    }

    virtual bool IsRonAutomaticChonbo(int32 Player) const override {
        return bIsRonAutomaticChonbo;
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
    bool bIsRonAllowed = true;
    bool bIsRonAutomaticChonbo = false;
};
} // namespace

TEST_CASE("Ron", "[Calls]") {
    auto [ServerSystem, GameView] = MakeDummyMahjong();

    PrepareTranscript(GameView, 1, FTile{
        .Suit = TileSuit::Characters,
        .Rank = 3,
    });

    auto& Hand = GameView.GameInfo.PlayerStates[0].Hand;
    Hand = {.PureHand = ParseTilesSpec("123s123p77999z"),
            .Exposures = {FExposure{
                .Type = ExposureType::ConcealedKong,
                .Tiles = ParseTilesSpec("3333m"),
                .OriginalTiles = ParseTilesSpec("3333m"),
            }}};
    SortHand(Hand);

    GameView.NextDiscardPlayer = -1;
    GameView.NextPickPlayer = 2;

    // This is a dummy
    auto WinMatch = std::make_unique<RonDummyWinMatcher>(GameView, WinMatcherOptions{});
    WinMatch->bIsWinningInForm = true;
    WinMatch->bIsValidWin = true;
    auto Call = std::make_unique<Ron>(GameView, *WinMatch, RonOptions{});
    SECTION("CheckCall, GetAllowedEvents") {
        SECTION("Invalid hand (no-ten)") {
            WinMatch->bIsWinningInForm = false;
            WinMatch->bIsValidWin = false;
            CHECK(!Call->CheckCall(0, Hand));
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Invalid hand (no true win)") {
            WinMatch->bIsValidWin = false;
            CHECK(!Call->CheckCall(0, Hand));
            CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
        }

        SECTION("Valid hand") {
            SECTION("Normal") {
                CHECK(Call->CheckCall(0, Hand));
                CheckAllowedEventsPresent(Call->GetAllowedEvents(0, Hand));
            }

            SECTION("Prohibit when prohibited") {
                WinMatch->bIsRonAllowed = false;
                CHECK(!Call->CheckCall(0, Hand));
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            // Note: this is necessary to avoid multiple Rons from the same player, 
            // because of how WinMatcher ignores the final Ron Calls
            SECTION("Prohibit when the transcript has Ron") {
                GameView.Transcript.emplace_back(FTranscriptEvent{
                    .Type = TranscriptEventType::Call,
                    .Player = 0,
                    .Data = {static_cast<int32>(CallType::Ron)},
                });
                CHECK(!Call->CheckCall(0, Hand));
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }

            SECTION("Prohibit when automatic chonbo") {
                WinMatch->bIsRonAutomaticChonbo = true;
                CHECK(!Call->CheckCall(0, Hand));
                CHECK(Call->GetAllowedEvents(0, Hand).Calls.empty());
            }
        }
    }

    SECTION("Handling calls") {
        const auto& Allowed = Call->GetAllowedEvents(0, Hand);
        REQUIRE(Allowed.Calls.size() > 0);

        auto Event = Allowed.Calls[0].Event;
        CHECK(Call->ValidateCall(Event));

        GameView.RegisterCall(CallType::Ron, std::move(Call));
        GameView.ExecuteCall(Allowed.Calls[0].Event, false);
        CHECK(GameView.GetPendingWins() == std::vector{Allowed.Calls[0].Event});
    }
}
