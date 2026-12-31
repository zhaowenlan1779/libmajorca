# libmajorca

The (hopefully) best Mahjong library.

## Play in a browser

Build with C++20, CMake and Boost 1.81 or later, including the Boost.JSON library.
From a checkout with submodules initialized, run

```sh
cmake -S . -B build
cmake --build build --target majorca-server
./build/bin/majorca-server
```

Open [http://127.0.0.1:8080/](http://127.0.0.1:8080/), choose a rule preset and
select **Create table**. You can fill the other seats with bots or invite friends
by table code. **Table rules** includes nagashi mangan and an optional nuki tile picker.
Select a tile to discard it. Calls and other decisions appear below the table.
On Windows the executable is `build\bin\majorca-server.exe`.

For LAN play, terminal clients, configuration and the event protocol, see
[Hosting a table](src/FrontendWeb/README.md). The server defaults to loopback.

## Sichuan Mahjong

Choose **Sichuan · Blood Battle** in the browser. Select three tiles of the same
suit and confirm the exchange, then choose a suit to clear. The table continues
after each win until three players have won or the wall runs out. Both opening
steps are optional. See [Sichuan rules and scoring](SICHUAN_RULES.md) for the
defaults and worked payments.

## Mahjong Competition Rules (MCR)

Choose **MCR** in the web lobby or run `frontend --mcr 1998`,
`frontend --mcr mil` or `frontend --mcr wmo` locally. The web editor
has independent minimum and base-payment settings, Chonbo penalties and
disputed scoring options. See [MCR rules and implementation](MCR_PLAN.md)
for the 81 fans, mixed kongs and examples of set reuse.

## Zung Jung

Choose **Zung Jung · Standard v3.3** for four cycles of four deals. Each
winner collects three times the hand value. On Ron, each opponent pays up
to 25 points and the responsible player covers the rest. See the
[Zung Jung rules and scoring](ZUNG_JUNG_RULES.md) for all 44 patterns,
same-turn immunity and worked examples.

## Other documentation

See [Riichi bots and the match runner](src/AI/README.md) for play styles, benchmarks and discard traces.
See the [four-player Riichi review](RIICHI_REVIEW.md) for rule defaults, regression cases and remaining limitations.
