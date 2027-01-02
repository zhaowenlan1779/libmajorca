# Hosting a table

One server hosts independent Riichi, Sichuan, Zung Jung and MCR matches in memory. The host
runs each match, the C++ player for each seat and any bots. The browser
renders its own table and submits choices. The default table also accepts
the terminal client, which can still run offline.

[`Network`](../Network) provides the shared event codec and the native client's
connection to a remote game. `FrontendWeb` owns the HTTP listener, WebSocket
API, table host, browser views, choices and [static assets](assets).
The terminal frontend links only the network library for online play.

## Build

Use the project's C++20 toolchain and initialize the repository submodules.
Install Boost 1.81+ with its CMake package, Beast, Asio and the static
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

Run `./build/bin/majorca-server`. Windows opens the menu in your default
browser after the server starts listening. On other platforms, or if the
browser stays closed, open the address printed in the console. The default
is [http://127.0.0.1:8080/](http://127.0.0.1:8080/). Keep the server running
while you play.

Pick a preset, adjust the rules, choose how many people will play and select
**Create table**. A solo match starts immediately. For multiplayer, share
the four-digit code (including any leading zeros). They open the same server
and select **Join table**. After final standings choose **Main menu** to
start a new match.

One server can host up to 64 independent custom tables alongside its default
table. Each custom table has its own rules and a unique active code from 0000
to 9999. The listener also has a shared limit of 256 connections. The short
code is for finding a table. Keep your private seat recovery code separate.

For two people and two bots on a trusted LAN, substitute the host's actual
LAN address for the example address below.

```sh
./build/bin/majorca-server --bind 192.168.1.23 --port 8080 --humans 2
```

For a mixed browser and terminal game, browser players choose **Join table**
then **Join server’s default table** (or visit `http://192.168.1.23:8080/#join`).
This unnamed table uses the command-line settings. Custom rooms require
the browser because the native client runs its own standard rules.

```sh
./build/bin/frontend --connect 192.168.1.23 8080
```

Seats are assigned on arrival. Winds are randomized by the match. Play starts
when the requested number of people have joined. Reclaiming an occupied seat requires a credential and confirmation. The remaining seats use the aggressive, balanced and
defensive profiles in that order.

| Server option | Default | Effect |
| --- | --- | --- |
| `--bind IP` | `127.0.0.1` | Numeric address on which to serve HTTP and WebSockets |
| `--port PORT` | `8080` | Shared port, 1 through 65535 |
| `--no-browser` | Off | Skip opening the default browser on Windows |
| `--humans N` | `1` | Wait for 1 through 4 network players |
| `--bot-ms MS` | `500` | Delay between visible bot plays, 0 through 60000 ms |
| `--bot-after N` | `0` | Default table only. Wait indefinitely at 0, or substitute a bot after 1 to 3600 seconds offline |
| `--public-origin URL` | Off | Require an HTTPS origin and matching host behind a reverse proxy. Suppress local browser launch |
| `--manual-tenpai` | Off | Ask eligible players to declare at an exhaustive draw |
| `--reveal-no-ten` | Off | Reveal hands declared no-ten |
| `--optional-oya` | Off | Let the dealer decline an eligible repeat |
| `--assets DIR` | `web` beside executable | Directory containing the browser files |

## Returning to a match

The server keeps each seat's C++ player running. Upon reconnecting, the
browser gets its current private view and outstanding choices. It never
resubmits an uncertain action. If the browser has no traffic for 15 seconds
it pings the server and reconnects after another 15 seconds without a reply.

- Refresh the tab to resume automatically. After closing the tab or restarting
  the browser, choose **Resume a table** on the same site. Use the same
  browser profile. The server sets a 30-day anonymous, HttpOnly, SameSite=Lax
  cookie and refreshes it when the menu page loads. The tab also keeps its seat
  token in session storage. No account or password is needed.
- For another device, save the private code from **My seat**. On that device
  select **Join table → Use a private recovery code**. Share only the short
  table code with opponents. Anyone with the private code can play as you.
  The browser asks for confirmation before taking over a live connection.
  Transferring to another browser profile or replacing a live connection
  rotates the code. Use **My seat** again to save the new one.
- A disconnected terminal client prints a private browser recovery link.
  The native client still needs the opening deal to play.
- Before play starts a connection loss reserves the seat for 60 seconds.
  Choosing **Main menu** in the waiting room releases it immediately.
- During play, by default the table waits indefinitely when the missing
  player needs to act. Other players can finish earlier actions. The creator
  can instead select a delay under **When a player disconnects**. It runs
  from when the server detects a disconnection. The seat indicator shows
  **Offline**, then **Bot playing** when a substitute starts. Rejoining
  immediately restores control. Actions the bot already took stand.
- When everyone disconnects, play stops even with bot substitution enabled.
  An empty match expires after 30 minutes. Empty waiting rooms expire after
  one minute. Completed tables are released when empty or after five minutes
  with the standings open. The default table is then available for a new
  match. Closing a solo match via **Menu** releases it immediately.
- Only live tables keep seat associations. Restarting the server loses
  all matches. Losing both credentials in an indefinite-wait game can
  require starting a new table.

## HTTPS and secure WebSockets

For local play, plain HTTP and WebSocket are intended for trusted networks.
For remote browser play, use the supplied [Caddyfile](Caddyfile) on the
same machine as the server. Change `mahjong.example.com` to your own domain
in the file and the following command. Point DNS to the proxy and allow
public access to ports 80 and 443. Keep the backend on loopback. From
the repository root run these in separate terminals.

```sh
./build/bin/majorca-server --public-origin https://mahjong.example.com
caddy run --config src/FrontendWeb/Caddyfile
```

Open `https://mahjong.example.com/`. Caddy handles [automatic HTTPS](https://caddyserver.com/docs/automatic-https)
and [WebSocket upgrades](https://caddyserver.com/docs/caddyfile/directives/reverse_proxy).
The backend checks the configured host on HTTP and the exact HTTPS origin on
WebSocket upgrades. Include any non-default port and omit the trailing slash.
It ignores forwarded scheme headers. The cookie uses the Secure flag and
`__Host-` prefix. Originless native connections are unavailable in this mode.

### Using another HTTPS port

For example, to serve the browser on port 8443, allow incoming traffic on
8443 and use this [site address](https://caddyserver.com/docs/caddyfile/concepts#addresses)
in the Caddyfile.

```caddyfile
https://mahjong.example.com:8443 {
    reverse_proxy 127.0.0.1:8080
}
```

```sh
./build/bin/majorca-server --public-origin https://mahjong.example.com:8443
```

Open `https://mahjong.example.com:8443/`. The browser connects to
`wss://mahjong.example.com:8443/play` automatically. The backend port is
independent. To change it, set `--port` and update the `reverse_proxy` target.

For public certificates Caddy can still use port 80 for HTTP validation.
If neither 80 nor 443 is reachable, configure a
[DNS challenge](https://caddyserver.com/docs/automatic-https#dns-challenge)
or supply a certificate and key.

Anyone with access can still create tables and join vacant seats with the
room code. To restrict access, put additional authentication at the proxy
or limit access to a private network. Avoid logging cookies or WebSocket
payloads. See the OWASP guidance on [WebSocket security](https://cheatsheetseries.owasp.org/cheatsheets/WebSocket_Security_Cheat_Sheet.html)
and [session management](https://cheatsheetseries.owasp.org/cheatsheets/Session_Management_Cheat_Sheet.html).

## Match score sheet

After the first deal, open **Scores** in the table controls or **Score sheet**
on the results screen. Hover, focus or tap a deal to inspect its winning tiles,
exposures, scoring patterns, indicators and settlement notes. Use the up and
down arrow keys to move between deals. The latest completed deal is selected
when the sheet opens.

The layout follows [MCR Appendix 5, Score Sheet for a Game Session](https://tool.xdean.cn/tool/guobiao/2014%E7%89%88%E9%BA%BB%E5%B0%86%E7%AB%9E%E8%B5%9B%E8%A7%84%E5%88%99%28%E8%8B%B1%E6%96%87%E7%89%88%29.pdf#page=72).
Columns stay in opening wind order and show each net change above the running
balance. The preview uses the actual winds for the selected deal. Partners
share one column in Sichuan 2v2. Repeats get separate rows, and a final
Riichi deposit award appears separately. Only completed deals are recorded.
The sheet survives browser reconnects for the lifetime of the match.

## Presets and scoring

**Mixed rules · Gauntlet** shuffles Riichi, Zung Jung, Sichuan Blood Battle
and four-player MCR across East, South, West and North. Select one individual
preset per family. The defaults are House, Standard v3.3, Blood Battle and
1998 + MIL 2025. **No Chicken Hand** requires at least 5 points to win in
Zung Jung. **No exchange** skips the Sichuan three-tile exchange and keeps
the missing-suit declaration.

Each player deals once per wind, with Riichi repeats. Players change seats
according to the MCR schedule between winds. Bots and substitutes use the
active family's AI.

Everyone starts at zero. Only payments count, with no placement bonuses,
bankruptcy stop or extra wind. Players may declare Riichi at any balance.
Any unclaimed Riichi sticks return to their owners when that cycle ends.
The center shows the active ruleset. Help shows its conversion rate.
The score sheet covers the whole gauntlet, with global balances and changes.
Winning hands retain their pattern values in the original units.

| Payment | Default global points |
| --- | ---: |
| 100 Riichi points | 1 |
| 1 Zung Jung point | 1 |
| 1 Sichuan point | 10 |
| 1 MCR point | 1 |

Set each rate independently to a whole number from 1 through 1,000.

**Sichuan · Blood Battle** plays a fixed number of deals with a 108-tile
wall. Select three tiles of one suit, confirm the exchange, then declare
a missing suit. The buttons follow rack order (characters, dots, bamboos)
and highlight every suit tied for the smallest count. Under **Match** you can disable either step or require players
to discard their missing suit first. An icon by each score shows the declared
suit. Your own tiles of that suit are dimmed. Each Ron winner displays the claimed
tile face up, and a Tsumo winner turns the draw sideways. Winners sit out
until the deal ends, when all winning hands are revealed together.

**Sichuan · Competitive 2v2** assigns random partners at match start.
Opposite seats share a score and remain paired across deals.
A partner's discard can win a hand for zero points. Once both partners
win, the deal ends without wall settlement. A deal-in after a Kong refunds
the original payers. The preset skips the exchange and suit declaration.
See [Sichuan rules and payments](../../SICHUAN_RULES.md#competitive-2v2).

**Zung Jung · Standard v3.3** uses 136 tiles. Choose how many four-deal
cycles to play, whether a one-point chicken hand can win, the shared Ron
payment limit and whether same-turn immunity applies. The result shows the
winning arrangement's pattern points, the tile supplier and who pays any
excess. A wall draw ends immediately at zero. See the
[Zung Jung scoring guide](../../ZUNG_JUNG_RULES.md).

**House** starts with the server's ordinary four-player Riichi configuration.
The other Riichi presets target untimed four-player play. Choosing another
preset resets the edits.

| Preset | Points in / return | Uma | Multiple Ron | Nagashi |
| --- | --- | --- | --- | --- |
| [Mahjong Soul ranked](https://mahjongsoul.com/news/46/) | 25k / 25k | 15–5 | Pay all | Yes |
| [Tenhou ranked, open tanyao and red fives](https://tenhou.net/man/) | 25k / 30k | 20–10 | Pay two, abort three | Yes |
| [WRC 2025](https://www.worldriichi.org/wrc-rules) | 30k / 30k | 15–5 | Nearest only | No |

The online presets award honba and deposits to the first Ron, stop a leading
last dealer at the target, and break ties by initial seats. Both delay open
and added kong indicators and allow a change of form in riichi if waits stay
the same. Mahjong Soul allows thirteen orphans to rob a concealed kong and
uses the most valuable winning tile for a heavenly hand. Tenhou applies
responsibility to the entire hand. Final results in parentheses include
the return adjustment, oka and placement bonus in raw points.

WRC has no red fives, abortive draws, bankruptcy or extension. Riichi
can be declared late or below 1,000 points. WRC preserves hand structure
on riichi kongs, rounds 1,920 up to mangan, counts a double wind pair as
2 fu, and sets standalone renhou to five han. Under **Scoring & dora**,
choose a different han value or enter zero to disable renhou. The engine
compares renhou alone with the ordinary hand including its bonuses.
Each must independently meet the yaku minimum. WRC splits tied placement
bonuses and leaves end deposits on the table. The server uses receipt
order for competing meld calls, with
Ron always taking priority. It cannot judge simultaneous spoken calls.
Match clocks, tournament bells, physical table penalties and account
rankings are outside these presets.

Under **Match → Tied scores**, choose the earlier or later seat in East 1,
or split ties. With **Split ties**, joint leaders count as first for dealer
stop decisions. Tied players share their placement bonuses, including any
oka for first place. If the table awards remaining deposits, joint leaders
share those too. Indivisible points go in opening seat order.

### Nagashi mangan

Each player with at least one discard, all terminals or honors and none
taken, receives a separate tsumo payment. Calling another player's discard
is allowed. Base points default to 2,000. Both online presets replace
tenpai payments, use tenpai for dealer continuation and carry deposits
forward without paying honba. The editor lets you change each choice
independently. With several qualifying players, the configured winner order
starts from the final discard by default. Only the first gets any awarded
deposits. The multiple-Ron fee setting controls honba.

### Flowers and nuki

Choose any of the 34 ordinary tile kinds in **Flowers & nuki**. Selecting a
five includes its red copy. Selecting nothing disables nuki. The C++ options
also accept actual flower tiles in a custom wall via `Flower.NukiTiles`.
Extraction is optional and preserves a closed hand. After riichi only the
draw can be extracted. A successful extraction draws a replacement. After
the four standard replacement tiles are used, further replacements come
from the front to protect the dora and ura indicators. Extracted tiles sit
in a separate row at a fixed size. Above four, the row shows the latest
tile and total count. Hover over it for the complete list.

The editor accepts han in steps of 0.5. The engine stores half-han units
in `WinOptions.HalfHanPerFlower` and truncates the total once. Three flowers
at 0.5 give one bonus han. Like dora, these bonuses cannot satisfy a yaku
requirement and do not add to yakuman. `FuPerFlower` applies before ordinary
fu rounding and adds directly to the fixed 25 fu of seven pairs. You may
independently enable rinshan on the replacement draw, Ron on the extraction
and chankan on that Ron.

## Call visibility

Zung Jung and both Sichuan presets offer **Calls**. Riichi has the same switches in
**Calls & riichi**. All three default to off.

- **Show pending calls immediately** announces a claim while a higher-priority
  response can still displace it. The dotted bubble stays visible until the
  claim is resolved. An accepted call turns solid, and displaced calls disappear.
- **Announce preempted calls** shows displaced claims after the winning call
  is accepted. Immediate announcements take precedence so each claim appears once.
- **Include proposed tiles** shows the disclosed tiles in the proposed call bubble.
  This switch alone never announces a claim.

For example, if someone requests Pung and another player declares Ron, the
table can show the Pung immediately, after the Ron, or keep it private.
In every case only the Ron takes effect.

## Win payment visibility

All three rulesets offer **Hide Ron and Tsumo payments until deal end** in their
scoring settings. Competitive 2v2 enables it by default. The other presets
show payments immediately by default. When enabled,
everyone sees who won, and scores exclude win payments until the winning
hands are revealed. Kong payments and riichi deposits remain visible when
made. The setting leaves scoring and winner priority unchanged.

## Discarding

On a touchscreen, tap a tile to raise it, then tap the same tile again to
discard it. There is no time limit between taps. Tap another tile to change
the selection or tap the table to cancel. Mouse clicks and keyboard activation
still discard immediately. This also applies to both rows of two-hand MCR.

## Automatic play

In MCR, **Auto flower** carries over between deals at the same table,
including in two-hand play. Other automatic play options reset at the start
of every deal, including a dealer repeat. Reloading the same tab during a
deal preserves your choices.

- **Auto win** declares every offered Ron or Tsumo. In MCR a declaration
  below the table minimum can incur Chonbo even with Auto win enabled.
- **Auto flower** in MCR replaces each offered flower during the opening
  and on later draws, including a flower drawn as a replacement. In two-hand
  play, a possible win in the other hand does not pause Auto flower.
- **No exposure** skips Chow, Pung and open kong. If Ron is also available,
  the browser still offers Ron and Pass unless Auto win is enabled. Concealed
  and added kongs and riichi stay available.
- **Auto discard excluded suits** appears in Sichuan after declaring a suit.
  It discards the leftmost legal tile of that suit in the displayed rack.
  The separated draw comes last. A win or kong choice pauses discarding.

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

All three sets use illustrations by [Cangjie6](https://commons.wikimedia.org/wiki/User:Cangjie6)
from Wikimedia Commons for the seasons
([春](https://commons.wikimedia.org/wiki/File:MJh1-.svg),
[夏](https://commons.wikimedia.org/wiki/File:MJh2-.svg),
[秋](https://commons.wikimedia.org/wiki/File:MJh3-.svg),
[冬](https://commons.wikimedia.org/wiki/File:MJh4-.svg))
and flowers
([梅](https://commons.wikimedia.org/wiki/File:MJh5-.svg),
[蘭](https://commons.wikimedia.org/wiki/File:MJh6-.svg),
[菊](https://commons.wikimedia.org/wiki/File:MJh7-.svg),
[竹](https://commons.wikimedia.org/wiki/File:MJh8-.svg)).
These eight symbols retain their [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/)
license. We extracted the face artwork without the tile bodies and use lighter
inks on Black tiles.

## Transport and protocol v1

[Boost.Beast](https://www.boost.org/doc/libs/latest/libs/beast/doc/html/beast/introduction.html)
handles both HTTP and WebSockets on a single Asio event loop. A turn-based
table needs ordered, reliable messages. Browser WebSockets give the native
client and the browser a shared transport. A WebAssembly port would still
need a [browser-compatible networking API](https://emscripten.org/docs/porting/networking.html).
The hosted C++ player also keeps hand analysis and rule checks out of JavaScript.

The HTTP listener serves a fixed set of bundled assets.
Upgrade `/play` to a WebSocket. Locally, browser origins must match the HTTP
host and native clients may omit Origin. Only same-origin browser connections
can use the device cookie. Each message is one UTF-8 JSON text frame.
Incoming messages are limited to 64 KiB. Connections have timeouts and bounded
write queues. The table processes actions serially and sends state after
each synchronous backend operation has finished.

1. Send `{"type":"menu"}` for field definitions and presets. The `sichuan`,
   `sichuan2v2` and `zungjung` presets supply their own `fields` in place of the top-level Riichi fields.
   Create a room
   with e.g. `{"type":"create","version":1,"humans":2,"preset":"soul","rules":{"nuki":["4z"],"halfHan":1}}`.
   Alternatively send `{"type":"join","version":1,"token":""}`, adding
   `room` for a named table. A fresh native client adds
   `"native":true`. An optional integer `botAfter` on create sets the delay
   in seconds. The default 0 disables substitution. A browser resuming a seat
   supplies its previous token or sends an empty token with the zero-based
   `resume` player index from its authenticated menu. A `connected` error
   asks the user to confirm before repeating the join with `takeover:true`.
   The displaced socket receives `replaced` and closes.
2. The server sends `welcome` with `player` (0 to 3), `room`, `version`, `token` and
   `botAfter` alongside `startScores` and the three rule switches. A `lobby` message reports
   `joined` and `needed`. Browser-only `presence` messages list `offline`
   entries with `player` and `bot`. A `ping` gets a `pong`. Neither changes
   the action prompt.
3. A `state` message holds the seat's `turn`, `events` since the previous
   update and `actions`. For browsers it also contains a fresh `view` with
   scores, hands, exposures, rivers, indicators and the hand result. A
   reconnect gets the current view and choices, without event replay.
   The optional top-level `deals` array contains newly settled score sheet
   entries. Reset the sheet at `welcome`. On reconnect the first browser
   state includes all completed deals, including those played by a substitute.
   For `gauntlet`, use the browser view. The raw per-cycle `events` array
   stays empty. The view includes `family` and `rate`. Each sheet entry
   includes its own `family`. Index entries by the match-wide `deal` number
   and replace an existing row if a final stick refund revises it.
   In doubles each player has a `partner` index. Both partners carry the same
   team score and changes, so display each pair once in the standings.
   Browser actions have a label, tiles, a `kind` (`win`, `exposure`, `pass`,
   `discard`, `exchange`, `suit`, `patterns` or `manual`) and an optional `discard` index into the unsorted
   hand. A suit choice includes the numeric `suit` ID (0 for characters,
   1 for bamboos, 2 for dots). An exchange offers one action with a tile count (`count`) and a
   `sameSuit` flag. Native Riichi actions contain the exact candidate events.
4. Send e.g. `{"type":"act","turn":12,"index":0}` to select the first offered
   action for prompt 12. Only use the actual turn and zero-based index in
   the latest state. For an exchange include `"indices":[1,3,6]` with distinct
   zero-based positions in your unsorted hand. The server checks the selection
   against the round rules. The connection identifies the player. The server
   consumes the prompt once, validates the action through the backend and
   returns `error` with a code and message for invalid requests. A `stale`
   code means a newer state already superseded the prompt. An empty action
   list means wait for the next update.
   On browser-only `twohand` tables, set `rules.seats` to 2 or 3. Rows are
   local to the browser. A `win` offer indicates a possible shape somewhere
   in the pool. Preview a row with
   `{"type":"checkHand","turn":12,"index":0,"revision":3,"selection":[8191,0]}`.
   The two integers are bit masks over the unsorted hand and exposure list.
   Omit shared flowers and the offered Ron tile. The private `handCheck`
   reply echoes the turn and revision with a boolean `valid`. It checks
   shape only and leaves the action pending. To commit, pass the same
   pair as `indices` in `act`. The server validates the selection again.
   The `view.twoHand` list contains public settlements. A hand number of
   zero records a failed claim.
5. For manual MCR scoring, send the chosen pattern IDs in a `"patterns"`
   array in selection order. Repeat an ID for each copy. If these claims
   conflict, the `patterns` error includes `"rejected"` with zero-based
   positions in that array. The server checks each claim against the valid
   claims preceding it. Correct the list and resubmit on the same turn.

[Protocol.cpp](../Network/Protocol.cpp) maps the eight fields of `FTranscriptEvent` to
`type`, `player`, `tiles`, `data`, `scores`, `drawn`, `source` and `disqualified`.
With `deferWinScores` enabled, `Win` carries an empty `scores` array for
every seat. The corresponding `RevealWinSnapshot` carries the payment when
the deal ends. The C++ player restores the original win in both transcripts
and applies each payment once.
Each wire tile is `[suit, rank, type]`. The numeric C++ enum ordinals are part
of version 1. Bump the version if their meanings or the event layout change.
Rank zero hides a tile. Red fives retain their type. Only the event already
filtered for that seat by `MahjongServer::SendEvent` enters its stream.

The browser's display strings are separate from the event codec. For example,
`0p` is a red five of dots, `1z` is East and `?` is a tile back. The native
client feeds decoded events into its own `RiichiMahjongPlayer` and matches
frontend inputs to the choices on the wire.
