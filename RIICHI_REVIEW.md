# Four-player Riichi review

The game supports several house rules. The comparison below uses the
[WRC 2025 rulebook](https://www.worldriichi.org/s/WRC-Rules-2025-42fx.pdf)
as a reference for hand formation, calls, furiten, scoring and settlement.
The [EMA 2016 rules](https://mahjong-europe.org/portal/images/docs/Riichi-rules-2016-EN.pdf)
illustrate different choices for multiple Ron and late Riichi.

## Defaults worth checking before a match

| Decision | Project default | WRC 2025 |
| --- | --- | --- |
| Starting scores and duration | 25,000 each, target 30,000, possible West extension | 30,000 each, East and South |
| Red fives | One per suit in the CLI, optional in the arena | None |
| Riichi | At least four live tiles and funds for the 1,000-point stake | At least one live tile, borrowing allowed |
| Multiple Ron | Double Ron pays both, triple Ron aborts | Nearest winner |
| Abortive draws | Nine Nines, Four Winds, Four Riichi and Four Kongs enabled | Disabled |
| Yakuman | Double and combined yakuman enabled, responsibility list empty | Combined yakuman, no wait-based doubles, responsibility for big dragons, big winds and four kongs |

These are deliberate configuration choices. In particular, the default
responsibility list means the bots still see a threatening hand but add no
separate liability cost. Set `WinOptions.YakumanResponsibility` using
`ToPatternID` to enable those payments for the scorer and the bots.

## Competing calls

`CommonMahjongOptions` controls what players learn about a call that can lose
priority. All three switches default to `false`.

| Option | When enabled |
| --- | --- |
| `bDisclosePreemptableCallsImmediately` | Announce a validated call as soon as it is submitted if another player can preempt it. |
| `bDisclosePreemptedCallsAfterResolution` | Announce losing calls after the accepted call. Immediate disclosure takes precedence. |
| `bDiscloseProposedTiles` | Include the proposed tiles in an announcement. Otherwise only the caller and call type are public. |

For example, if South calls Chow while West can Pung, immediate disclosure
lets West see the Chow before deciding. Delayed disclosure shows the Chow
only if West takes priority. If West passes, the Chow proceeds normally.

The same timing applies to Ron claims suppressed by `AllowOne` or the winner
processing limit. With delayed disclosure, accepted Ron declarations appear
first, followed by all preempted calls, then settlement. Announcing a Ron
never reveals the hand.

The CLI marks proposals with `?`. A `CallAnnouncement` is recorded only in
`FullTranscript`. It leaves the discard, pending responses, interruptions and
scoring unchanged. The accepted call is recorded as usual.

## Regression cases

- **Discards** — The CLI, AI and Riichi declaration check use
  `GetValidDiscards(Player)`. Each single-tile action includes its orientation,
  whether it came from the draw, and any penalty. Disallowed actions are
  omitted. The server validates submitted actions with the same rules.
- **Calls** — With three existing exposures and 2344m, calling 1m for 123m
  would leave only 4m. If sliding is disallowed, the offer and the submitted
  call are both rejected. Each exposure is checked separately. A penalty setting
  still permits the call and applies the penalty on discard. Open kongs have
  a replacement draw and do not use this immediate-discard check.
- **Riichi** — A taken declaration tile requires a replacement sideways
  discard. After that, further discards stay upright. Exposed Riichi
  (`Riichi.bAllowRiichiAfterExposure`) normally requires a later draw.
  Also enable `Riichi.bAllowRiichiImmediatelyAfterExposure` to allow it
  on the discard required by an exposure. Its sideways discard must satisfy both the
  declaration and exposure rules. No tile counts as freshly drawn.
- **Temporary furiten** — Passing Ron blocks another Ron on any wait until
  the player's turn resumes. A missed Ron after Riichi remains binding.
  The optional `bTsumoHuriTenByRecentRound` checks the interval just before
  the winning draw. A completed kong starts a new interval before its
  replacement draw.
- **Waits** — Riichi defaults to a four-copy limit in both the pure hand and
  the whole hand. Set `WinOptions.WaitOptions.LimitNumRealTilesInHand` to
  `-1` to use only `LimitNumRealTilesInPureHand`. With a pung of white dragons
  and one more in the pure hand, a single wait on white counts as tenpai
  under the pure-hand rule. The whole-hand rule excludes it.
  Both limits count physical tiles before assigning wildcards. The combination
  search also limits each tile to four copies after wildcard assignments.
  `bWaitingInFormUsesVirtualTiles` (default `true`) excludes the hypothetical
  winning tile from this last count only. Actual wins still use the full
  assigned count. The wall rule can separately require a live wait.
  Optional Tsumo furiten checks the hand before adding the winning tile.
- **Kongs** — Preserving form after Riichi also preserves the wait set.
  The wait-only rule can allow a kong of 2p with 222333444p 77m 67s,
  since it retains the 5s and 8s waits. The stricter rule forbids it because
  the three 234p chows disappear.
  Disabling the Four Kongs draw still leaves only four replacement tiles.
  The explicit fifth-kong variant retains its Ron window.
- **Scoring** — Mixing pungs and kongs preserves three-suit pungs and the
  dragon and wind yakuman. Bonus tiles cannot provide a common yaku across
  waits. A completed Riichi before a final live draw does not cancel haitei.

The regression cases live in [CoreRegression_tests.cpp](src/Tests/CoreRegression_tests.cpp),
[NoGame_tests.cpp](src/Tests/NoGame_tests.cpp) and [AI_tests.cpp](src/Tests/AI_tests.cpp).
Run `ctest --test-dir build --output-on-failure` after building.

## AI and remaining boundaries

Pass the same `RiichiMahjongOptions` to the server, the local player and
the bot. The bot evaluates tenpai with the Riichi matcher. It checks
furiten per wait, estimates the payment including honba and deposits, and
uses the declaration price, minimum han, and abortive draw settings when
choosing actions. An optional dealer repeat takes the target and extension
limit into account.

Away from tenpai the bot estimates likely yaku, danger and placement.
It can miss speculative routes, especially with strict ato-zuke or high
minimum han. Its shanten and visibility estimates assume the standard 34
tile kinds. Wildcard strategy, three-player strategy and tournament standings
are outside this review. The core declares `HakoShitaLimit` and `HakoShita`
but does not apply a negative-score payment cap. Scores can therefore go
below that configured limit. The match-end threshold is separate.
