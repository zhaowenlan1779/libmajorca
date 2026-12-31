# Riichi bots

For MCR, see the [hand planning and arena results](MCRTuning.md).
For Zung Jung, see the [arena and tuning results](ZungJungTuning.md).
For Sichuan Blood Battle, see the [Sichuan arena and tuning results](SichuanTuning.md).

The CLI seats Aggressive, Balanced and Defensive at player indices 0, 1 and 3.
The human plays index 2. Use `--bots` to choose all three opponents in that
order. Profiles can repeat. For automated games, build
`majorca-arena` with the same CMake configuration. A Release build is faster for batches.

```powershell
cmake --build build --target frontend majorca-arena tests
ctest --test-dir build --output-on-failure
.\build\bin\frontend.exe --bots defensive balanced aggressive
.\build\bin\majorca-arena.exe --hand --seed 42 --trace 0 2> decisions.txt
.\build\bin\majorca-arena.exe --seed 1000 --seeds 32 --players balanced attack balanced efficiency
```

## End-of-hand prompts

Run `.\build\bin\frontend.exe --manual-tenpai --optional-oya` to try both
prompts. The switches are independent. By default the game determines tenpai
automatically and follows its usual dealer repeat rules.

- At an exhausted wall, `--manual-tenpai` offers tenpai if the hand qualifies.
  You can always choose no-ten when prompted. Riichi hands are automatic.
- Declaring tenpai reveals the hand to all players. Use `--reveal-no-ten`
  to reveal no-ten hands too. This applies to automatic and manual declarations.
- With `--optional-oya`, a dealer eligible to repeat chooses whether to continue
  after closing the results dialog. Other players just acknowledge the result.
- Select **No Game (Nine Nines)** on an eligible opening turn to reveal your
  hand and end the hand. Four Riichi reveals all hands. Each no-ten Riichi
  incurs Chonbo. The test is structural, so exhausted waits alone are legal.

## Choosing opponents

| Profile | Caution | Approach |
|---|---:|---|
| `aggressive` | 0.55 | Pushes more often while still accounting for dangerous tiles and responsibility. |
| `balanced` | 1.00 | Uses the standard push and fold thresholds. |
| `defensive` | 1.45 | Folds more often and sometimes stays dama to keep the option to change waits or fold. |

During the first five discards, before any exposure or Riichi, the three profiles
prefer to release lone winds and dragons while opponents are less likely to
have a pair. The opening bonus favors winds that have no value to the player.
It skips dora, pairs and discards that leave tenpai. The normal call penalty
returns gradually after the second discard. Ron and responsibility penalties
remain in effect. In the trace, `early_honor` is the bonus and `call` shows
the adjusted risk.

The defensive player prefers dama with a scoring wait when at most 15 tiles
remain, or when the wait scores at most 3.5 weighted copies and estimated value
is at least 2.5 in the bot's scoring units. This extra preference is disabled
when chasing from third or fourth in the final hand. All three bots take
legal wins and use the same responsibility penalty.

In C++, pass `RiichiAI::Style::Balanced` and one of
`RiichiAI::Profiles::Aggressive`, `Balanced` or `Defensive` to the frontend.
The arena also retains two benchmarks, `attack` and `efficiency`. The
`attack` benchmark ignores opponent danger. The aggressive profile estimates
it, just as the other two profiles do.

See [the profile comparisons](Matchups.md) for head-to-head and mixed results.

## Reading the results

The arena uses a regular four-player wall with four copies of each tile. Use `--red` for one red five per numbered suit, as in the CLI. A seed determines starting seats and the wall shuffle sequence.
Each seed runs four times, rotating the lineup through the player indices. Choices can
change draw order, repeats and match length. Use the same build, seeds and lineup to
reproduce a result. Use fresh seeds to evaluate changes after tuning.

- `--hand` runs a one-hand match with dealer repeats disabled. Omit it to test full matches.
- `--players` takes exactly four styles. The last command above shows the default arena lineup.
- `entries` counts seats played by that style across all matches. `hands` counts their
  individual hands. A style occupying two seats has twice the entries.
- Lower average placement is better. Average points are changes from the starting score.
  Ron losses count each winning claim, so a double Ron can count twice.
  `exposures_per_100` counts Chow, Pung and open Kong calls per 100 hands.
  The final comparison is relative to the first style, with standard error
  calculated from paired placement differences across seeds.
- `--trace P` prints the ranked discards for player index P (0 to 3) to stderr.
  The asterisk marks the selected tile and an `r` suffix marks a red five.
  Value, danger and utility use heuristic units. `wait` weights winning copies
  by how likely the tile looks to be discarded. `shape` projects that quality
  after an improving draw and the next discard for the top three candidates
  at one shanten. `future` rewards access to dora, sanshoku and straights.
  `reserve` is the cost of spending a last safe tile. Unused terms are zero.

## Tuning

Use `balanced:CAUTION:VALUE:UKEIRE[:WAIT]` to set discard multipliers per player.
Each accepts a finite number from 0 to 10. The default for each multiplier is 1.
Caution scales the Ron and call penalties together. The responsibility penalty
stays fixed. Value scales the estimated hand value bonus. Ukeire scales the
bonus for improving tiles, capped at 40 copies before weighting. Wait scales
a separate bonus of 0.16 per unseen winning copy up to eight, only in
non-furiten tenpai. Set it to 0 to disable the bonus. The separate
call response policy is unchanged. In C++, pass `RiichiAI::Weights` to
`Frontend`, `RankDiscards` or `Decide`.

```powershell
.\build\bin\majorca-arena.exe --seed 9000 --seeds 16 --players balanced balanced balanced:0.55:1:1 balanced:0.55:1:1
```

The arena groups entries by the exact label. For two copies of each policy,
seat them together as above. Alternating them duplicates rotations.
See [the tuning results](Tuning.md) for the lineups, seed ranges and replay script.

## Policies

**Efficiency** takes wins and pursues shanten and ukeire while staying closed.
**Attack** also considers hand value, wait quality, exposures and the choice between
Riichi and dama. **Balanced** adds opponent threats and adjusts risk tolerance for
the turn, dealer status, standings and final hand.

`RankDiscards` exposes the alternatives for a local player. `Decide` handles a
single ready command. `Frontend` holds the latest command so callers can poll
`TakeAction` after event delivery finishes. The policy reads the player's local
view, the public rules and the configured tile inventory. It has no access to the
server's shuffled wall. Its results are deterministic.

The hand calculator uses a 34-kind count array and cached suit decompositions for
ordinary hands, Seven Pairs and Fourteen Cardinals. The core Riichi matcher uses
the distance to skip impossible tenpai searches and keeps the general search for
the actual waits and for wildcard hands.

Wait quality starts with unseen copies. The bot subtracts its own tiles,
discards, exposures, indicators and transparent tiles, counting called tiles
once. It favors honors, terminals and outside suji traps. A numbered wait
gets a small bonus if every sequence containing it is blocked. For example,
all four 7s being visible makes an 8s easier to release, though an opponent
can still hold a pair or pung.

With four or fewer winning copies, the bot considers postponing Riichi for
a better wait. It tries each unseen nonwinning draw and keeps its best
tenpai-preserving discard. The new wait must be wider and free of furiten.
The scorer compares ordinary Riichi on both shapes, including PinHu and
visible dora. A draw counts in proportion to the quality gain, capped at
three extra weighted copies, with a 20% adjustment per han up to two han.
The bot waits if the weighted improving draws reach 1.5 times the current
winning copies. With full availability, 46s can improve on 3s or 7s, while
24s usually has only 5s. This preference fades over the final 32 tiles and
stops at 16 tiles or against an existing Riichi.

Wide waits
can justify pushing even a cheap hand. Dealer status and dora accounted for in
our own hand or in unclaimed discards also favor pushing. Before a threat
develops, a bot at least two shanten away tries to save a safe discard. This
preference grows with the profile's caution.

The order of discards can suggest a flush, a player folding against riichi,
or a relatively safe outside tile. Against riichi, same-suit ranks three away
from the declaration discard get a 12% increase in residual Ron risk, and ranks
one or two away get 8%. These adjustments preserve genbutsu and blocked waits.
The bot uses the original declaration even if the discard was called.

Opponent danger combines wait shapes, remaining copies, passed tiles, exposures,
possible yaku and responsibility triggers. A genbutsu tile can still feed a call.
For four known sets, the bot checks the remaining pair through the scorer. For
three sets pointing to yakuhai back, it tries both completing a value Pung and
completing the pair next to a concealed value Pung.

These are rule-based estimates designed for standard Riichi. Full wildcard play,
inference of opponents' concealed combinations and exact opponent win probabilities
are outside this version.
The responsibility term estimates the risk of enabling a future payment. The
engine calculates the actual payment when scoring the win.
