# Hosting a table

One server runs one four-player Riichi match in memory. Restart it to start a fresh
match. The host runs the match, the C++ player for each seat and any bots. The
browser only renders its own table and submits choices. The existing terminal
frontend can join the same table or continue running its original offline game.

[`Network`](../Network) provides the shared event codec and the native client's
connection to a remote game. `FrontendWeb` owns the HTTP listener, WebSocket
API, table host, browser views, choices and [static assets](assets).
The terminal frontend links only the network library for online play.

## Build

Use the project's C++20 toolchain and initialize the repository submodules.
Install Boost 1.81+ with its CMake package, Beast, Asio, UUID and the static
Boost.JSON library. Tested with Boost 1.87 on MinGW. Set `CMAKE_PREFIX_PATH`
if Boost is outside the normal search path.

```sh
cmake -S . -B build
cmake --build build --target majorca-server frontend network_tests web_tests
ctest --test-dir build -R "(network|web)_tests" --output-on-failure
```

If curses is unavailable, configure with `-DMAJORCA_CLI=OFF` and omit
`frontend` from the build command. Without Boost the offline build remains
available. Use `-DMAJORCA_NETWORK=OFF` to skip the dependency check explicitly.
Use `-DMAJORCA_WEB=OFF` to keep the network client and omit the web server.
No npm installation or WebAssembly build is needed.

Keep the generated `web` directory next to the server executable. The server
loads its web assets at launch. Rebuild the target and restart after editing
them, or run from the repository root with `--assets src/FrontendWeb/assets` and restart.

## Start and join

The default command `./build/bin/majorca-server` starts a solo game at
[http://127.0.0.1:8080/](http://127.0.0.1:8080/). For two people and two
bots on a trusted LAN, substitute the host's actual LAN address for the
example address below.

```sh
./build/bin/majorca-server --bind 192.168.1.23 --port 8080 --humans 2
```

Each person opens `http://192.168.1.23:8080/` in a fresh browser tab or uses
the terminal client from the same build.

```sh
./build/bin/frontend --connect 192.168.1.23 8080
```

Seats are assigned on arrival. Winds are randomized by the match. Play starts
when the requested number of people have joined. New connections cannot take
an occupied seat. The remaining seats use the aggressive, balanced and
defensive profiles in that order.

| Server option | Default | Effect |
| --- | --- | --- |
| `--bind IP` | `127.0.0.1` | Numeric address on which to serve HTTP and WebSockets |
| `--port PORT` | `8080` | Shared port, 1 through 65535 |
| `--humans N` | `1` | Wait for 1 through 4 network players |
| `--bot-ms MS` | `500` | Delay between visible bot plays, 0 through 60000 ms |
| `--manual-tenpai` | Off | Ask eligible players to declare at an exhaustive draw |
| `--reveal-no-ten` | Off | Reveal hands declared no-ten |
| `--optional-oya` | Off | Let the dealer decline an eligible repeat |
| `--assets DIR` | `web` beside executable | Directory containing the browser files |

**Use a trusted host and network.** Traffic is plain HTTP and WebSocket.
Anyone who can reach the server can claim a vacant seat. There are no user
accounts, TLS, public matchmaking or persistent saves. Native clients trust
the host to send semantically valid game events. Do not expose the port to
the public Internet.

The browser keeps a private seat token in session storage and reconnects
on refresh or a temporary outage. Keep that tab open. If the terminal
client detects a disconnect during play, it prints a private browser link
to recover the same seat while the host is still running. Anyone with the
token can resume the disconnected seat. A disconnected seat waits for
its owner. Losing the token permanently can require restarting the match.

## Automatic play

Both options below the hand reset at the start of every deal, including a
dealer repeat. Reloading the same tab during a deal preserves your choices.

- **Auto win** declares Ron or Tsumo when offered.
- **No exposure** skips Chow, Pung and open kong. If Ron is also available,
  the browser still offers Ron and Pass unless Auto win is enabled. Concealed
  and added kongs and riichi stay available.

After riichi the browser automatically discards a draw if that is the only
available action. You still choose the declaration discard.

## Tile artwork

Open **Tiles** in the table header to choose Classic (the default), Black or
Labeled. The browser saves the preference locally. Classic and Black use a
blank white dragon. Labeled keeps the original corner labels and framed dragon.

[`riichi.svg`](assets/riichi.svg) bundles the Regular and Black face layers from
[FluffyStuff's Riichi Mahjong Tiles](https://github.com/FluffyStuff/riichi-mahjong-tiles/tree/26e127ba2117f45cdce5ea0225748cc0cfad3169),
released under [CC0 1.0](https://github.com/FluffyStuff/riichi-mahjong-tiles/blob/26e127ba2117f45cdce5ea0225748cc0cfad3169/LICENSE.md).
The sprite groups the faces by tile code, namespaces internal references
and omits editor metadata. The table draws the tile bodies and backs in CSS.

## Transport and protocol v1

[Boost.Beast](https://www.boost.org/doc/libs/latest/libs/beast/doc/html/beast/introduction.html)
handles both HTTP and WebSockets on a single Asio event loop. A turn-based
table needs ordered, reliable messages. Browser WebSockets give the native
client and the browser a shared transport. A WebAssembly port would still
need a [browser-compatible networking API](https://emscripten.org/docs/porting/networking.html).
The hosted C++ player also keeps hand analysis and rule checks out of JavaScript.

The HTTP listener serves only `/`, `/style.css`, `/app.js`, `/tiles.js` and `/riichi.svg`.
Upgrade `/play` to a WebSocket. Browser origins must match the HTTP host.
Native clients omit Origin. Each message is one UTF-8 JSON text frame.
Incoming messages are limited to 64 KiB. Connections have timeouts and bounded
write queues. The table processes actions serially and sends state after
each synchronous backend operation has finished.

1. Send `{"type":"join","version":1,"token":""}`. A fresh native client adds
   `"native":true`. A browser resuming a seat supplies its previous token.
2. The server sends `welcome` with `player` (0 to 3), `version`, `token` and
   the three rule switches. A `lobby` message reports `joined` and `needed`.
3. A `state` message holds the seat's `turn`, `events` since the previous
   update and `actions`. For browsers it also contains a fresh `view` with
   scores, hands, exposures, rivers, indicators and the hand result. A
   reconnect gets the current view and choices, without event replay.
   Browser actions have a label, tiles, a `kind` (`win`, `exposure`, `pass`,
   `discard` or `manual`) and an optional `discard` index into the unsorted
   hand. Native actions contain the exact candidate events.
4. Send e.g. `{"type":"act","turn":12,"index":0}` to select the first offered
   action for prompt 12. Only use the actual turn and zero-based index in
   the latest state. The connection identifies the player. The server
   consumes the prompt once, validates the action through the backend and
   returns `error` with a code and message for invalid requests. A `stale`
   code means a newer state already superseded the prompt. An empty action
   list means wait for the next update.

[Protocol.cpp](../Network/Protocol.cpp) maps the eight fields of `FTranscriptEvent` to
`type`, `player`, `tiles`, `data`, `scores`, `drawn`, `source` and `disqualified`.
Each wire tile is `[suit, rank, type]`. The numeric C++ enum ordinals are part
of version 1. Bump the version if their meanings or the event layout change.
Rank zero hides a tile. Red fives retain their type. Only the event already
filtered for that seat by `MahjongServer::SendEvent` enters its stream.

The browser's display strings are separate from the event codec. For example,
`0p` is a red five of dots, `1z` is East and `?` is a tile back. The native
client feeds decoded events into its own `RiichiMahjongPlayer` and matches
frontend inputs to the choices on the wire.
