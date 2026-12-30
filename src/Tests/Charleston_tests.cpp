#include "Core/Charleston/CharlestonRound.h"
#include "Tests/CoreTestTable.h"

namespace {
// Pass one tile to the next seat, then send the received tile back.
class TwoPasses final : public Charleston {
public:
    void StartCharleston(std::size_t Players) override {
        Rounds = {CharlestonRound(Players, {.ExchangeCount = 1, .SeatOffset = 1}),
                  CharlestonRound(Players, {.ExchangeCount = 1, .SeatOffset = 3})};
        Current = 0;
        Complete = false;
        Prompt = Command::ReadyForExchange;
    }

    std::optional<CharlestonRoundOptions> GetExchangeOptions(int32 P) const override {
        return Rounds[Current].GetOptions(P);
    }
    bool ProcessInput(CommonMahjong& Game, FTranscriptEvent E) override {
        return Rounds[Current].ProcessInput(Game, std::move(E));
    }
    void ApplyEvent(MahjongGameView& View, const FTranscriptEvent& E, TileVisibility V) override {
        auto& Round = Rounds[Current];
        Round.ApplyEvent(View, E, V);
        Prompt = Command::None;
        if (Round.IsComplete()) {
            Complete = ++Current == Rounds.size();
            if (!Complete)
                Prompt = Command::ReadyForExchange;
        }
    }

private:
    std::vector<CharlestonRound> Rounds;
    std::size_t Current = 0;
};

TEST_CASE("Charleston rounds can be composed without starting play between passes",
          "[Charleston]") {
    struct Game : CommonMahjong {
        using CommonMahjong::CommonMahjong;
        using CommonMahjong::ProcessInput;
        void Start() {
            Rules.Opening = std::make_unique<TwoPasses>();
            BeginCharleston();
        }
    };
    Table T;
    T.PrepareTurn();
    Game G(T.Match, T.Game().GameInfo);
    for (int P = 0; P < 4; ++P)
        G.GameInfo.PlayerStates[P].Hand.PureHand = {{.Suit = TileSuit::Dots, .Rank = P + 1}};
    const auto Remaining = G.GetNumRemainingTiles();
    G.Start();
    for (int Pass = 0; Pass < 2; ++Pass) {
        for (int P : {2, 3, 1, 0}) {
            CHECK(G.NextDiscardPlayer == -1);
            const auto Exchange = G.GetExchangeOptions(P);
            REQUIRE(Exchange);
            CHECK(Exchange->ExchangeCount == 1);
            const auto& Tiles = G.GameInfo.PlayerStates[P].Hand.PureHand;
            CHECK(Tiles.at(0).Rank == (P + 4 - Pass) % 4 + 1);
            REQUIRE(G.ProcessInput(P, {.Type = Event::CharlestonDiscard, .Player = P, .Tiles = Tiles}));
            if (P != 0)
                CHECK_FALSE(G.GetExchangeOptions(P));
        }
    }
    CHECK(G.NextDiscardPlayer == 0);
    CHECK(G.GetNumRemainingTiles() == Remaining);
    for (int P = 0; P < 4; ++P) {
        const auto& Hand = G.GameInfo.PlayerStates[P].Hand.PureHand;
        REQUIRE(Hand.size() == 1);
        CHECK(Hand.front().Rank == P + 1);
    }
}
} // namespace
