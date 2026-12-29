# Playing styles and matchups

## Wait quality and opponent reads

This run predates the blocked-sequence bonus and Riichi improvement search.\nThe comparison used the previous Balanced policy from before the wait quality,
dora, reserve and river changes. Both versions ran against the same engine.
Each seed used four seat rotations. Odd seeds included red fives.

| Seeds | Lineup in seat order | Average placement in the same order |
|---|---|---|
| 32000-32191 | Previous × 2, Balanced × 2 | 2.515, 2.485 |
| 33000-33063 | Previous, Aggressive, Balanced, Defensive | 2.500, 2.605, 2.387, 2.508 |

Across the first 768 matches, the new version averaged 0.030 places better
with a paired standard error of 0.046 across seeds. That leaves the strength
difference uncertain. In the 256 mixed matches, Aggressive, Balanced and
Defensive lost 14.52, 10.53 and 8.52 Ron claims per 100 hands respectively.
The previous version was compiled separately for this comparison.

## Earlier profiles

These benchmarks predate the early honor adjustment and the concealed honor
kong fix. The replay commands use the same seeds with the current code.

The new balanced policy gives extra credit to wide waits in tenpai. The
aggressive and defensive profiles share that change. [Profile settings and
commands](README.md) describe how to play them.

## Changes tested

I ran 1,408 exploratory matches with four rotations per seed, splitting
each batch evenly between regular and red-five walls. In the first two
batches (15000–15095), pushing more when behind near tenpai, discounting
early call risk and smoothing the ukeire bonus gave no clear placement gain.

In two further batches (16000–16079), I tested wider waits, more dama
and adjusting caution by shanten. The wait bonus looked most promising.
The bot now awards 0.16 per unseen winning copy, up to eight, in
non-furiten tenpai. This avoids increasing the reward for staying one or
more shanten away. Unseen copies include tiles in other hands and the dead wall.

On 640 fresh matches (17100–17259), the new bot averaged 2.461 versus
2.539 for the previous balanced bot. The placement difference was −0.078
(95% interval −0.162 to +0.006). Win rate rose from 17.78% to 19.15% and
Ron claims paid rose from 10.18 to 10.60 per 100 hands. Most of the
placement gain came on red-five tables. The bonus is a promising default,
with an override for testing. The extra dama preference is specific to
the defensive profile.

## Two profiles at a time

Each comparison uses 448 matches, with the same 112 seeds (22100–22211).
Seat two adjacent copies of each policy and rotate through all four seats.
Every policy plays for itself. Lower average placement is better.

| Pair | First profile | Second profile | First minus second (95% interval) |
|---|---:|---:|---:|
| Aggressive vs Balanced | 2.547 | 2.453 | +0.094 (−0.035 to +0.223) |
| Aggressive vs Defensive | 2.473 | 2.527 | −0.054 (−0.192 to +0.085) |
| Balanced vs Defensive | 2.471 | 2.529 | −0.058 (−0.173 to +0.057) |

## Mixed tables

All three profiles play together. Each profile occupies the extra seat in
turn, opposite its other copy. Each table uses seeds 23100–23163, giving
768 matches and 1,024 seat entries per profile in total.

| Profile | Place | First | Last | Wins | Ron claims paid | Riichi |
|---|---:|---:|---:|---:|---:|---:|
| Aggressive | 2.469 | 26.95% | 25.20% | 20.29 | 12.58 | 35.11 |
| Balanced | 2.479 | 26.17% | 25.59% | 18.92 | 11.15 | 31.44 |
| Defensive | 2.553 | 21.88% | 24.22% | 17.58 | 8.96 | 23.95 |

Wins, Ron claims paid and Riichi are counts per 100 hands played by that
profile. Multiple winners can charge more than one Ron to a single discard.

| Repeated profile | Aggressive place | Balanced place | Defensive place |
|---|---:|---:|---:|
| Aggressive | 2.502 | 2.445 | 2.551 |
| Balanced | 2.441 | 2.504 | 2.551 |
| Defensive | 2.430 | 2.461 | 2.555 |

Balanced finished ahead of Aggressive with two aggressive players. The order
reversed with two balanced players. The change in their relative placement
was 0.119 with a 95% interval of −0.131 to +0.369. That leaves considerable
uncertainty about the effect of table composition. The data also leave
room for real differences in playing strength. Each profile trades off
hand wins, Ron losses and finishing position differently.

## Reproduction

Use a Release arena build. These experiments used MinGW on Windows. The
first command replays the 640-match wait comparison and the second runs
the 2,112 profile matches. Use new file names for the CSV outputs.

```powershell
python src/AI/tuning.py build/bin/majorca-arena.exe build/wait-replay.csv --jobs 4 --batches wide
python src/AI/tuning.py build/bin/majorca-arena.exe build/matchup-replay.csv --jobs 4 --matchups
```

The script uses the same starting wall sequence for each rotation and
across lineups sharing a seed. Odd seeds include red fives. Choices can
change the subsequent draws and match length. Placement intervals use a
two-sided Student t interval on paired differences by seed. On mixed
tables, average the placements of all seats occupied by a profile across
the three lineups within each seed before comparing profiles. The change
in relative placement uses the difference of the two paired differences
within each seed. Intervals are descriptive, without a correction for
multiple comparisons.

Only the selected policies are retained in the arena. The exploratory
variants were temporary. In the screening CSV, `balanced` means the old
baseline. In the first two batches, `push` reduced caution near tenpai
when trailing, `early` discounted ordinary call risk and `curve` changed
the ukeire bonus. In the next two, `waits` added the wait bonus, `dama`
favored staying silent and `ready` reduced caution in tenpai while raising
it at two or more shanten. In each pair of batches, `both` combined the
first two changes for the initial screening and the wait and readiness
changes for the tenpai screening. `all` combined all three changes.
