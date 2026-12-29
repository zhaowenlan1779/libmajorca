# Original balanced bot experiments

These results predate the extra tenpai wait bonus, the early honor adjustment
and the concealed honor kong fix. The replay script sets
the wait multiplier to zero for these batches. See [the later profile
experiments](Matchups.md) for subsequent changes.

The primary measure is average finishing place in a full four-player match.
Lower is better. Each seed runs four rotations so every player gets every seat.
Bots share the table, and decisions can change the course and length of the game.
For each seed, take the candidate's average place minus the default's. The
intervals below use the mean of these differences and a two-sided 95% Student
t interval across seeds. Wins and Ron claims paid are per 100 hands played by
each policy. A double Ron can count twice.

## Screening

Each table played 256 matches using seeds 3100–3163, with red fives from
3132 onward. Each row changes one multiplier. Compare each variant with the
default at its own table because the other players differ.

| Table | Setting | Place | Point change per match | Wins | Ron claims paid |
|---|---|---:|---:|---:|---:|
| A | Default | 2.324 | +3,045 | 20.68 | 8.86 |
| A | Caution × 0.55 | 2.230 | +3,822 | 22.19 | 10.90 |
| A | Value × 0.5 | 2.320 | +1,564 | 20.57 | 9.92 |
| A | Ukeire × 1.7 | 3.125 | −8,697 | 9.56 | 10.34 |
| B | Default | 2.508 | −925 | 18.62 | 10.64 |
| B | Caution × 1.65 | 2.539 | −698 | 16.58 | 8.04 |
| B | Value × 1.8 | 2.520 | −69 | 18.44 | 10.36 |
| B | Ukeire × 0.55 | 2.434 | +1,443 | 19.95 | 10.29 |

High ukeire weight can reward moving away from tenpai. For example, on
seed 3100, table A, rotation 3, move 114, discarding 1p left three shanten
and 48 improving tiles. Discarding 7z left two shanten and 11 improving
tiles. The first option got an extra `(40 − 11) × 0.075 × 1.7 = 3.70`
for ukeire, more than the 3.1 penalty for an extra shanten. The default
difference is 2.18. The two options had identical hand value estimates.

## Fresh seeds

Two promising settings went on to separate tests. Each table had two
adjacent copies of the default and two of the candidate, except for the
mixed table, which seated default, Attack, candidate and Efficiency.
Odd seeds used red fives. Each interval describes one comparison. Treat
the screening results as exploratory.

| Setting | Seeds | Matches | Default place | Candidate place | Difference (95% interval) |
|---|---|---:|---:|---:|---:|
| Ukeire × 0.55 | 7200–7327 | 512 | 2.469 | 2.531 | +0.063 (−0.048 to +0.173) |
| Ukeire × 0.55, mixed | 8400–8463 | 256 | 2.371 | 2.391 | +0.020 (−0.240 to +0.279) |
| Caution × 0.55 | 9000–9191 | 768 | 2.526 | 2.474 | −0.052 (−0.143 to +0.039) |
| Caution × 0.55, repeat | 10000–10383 | 1,536 | 2.515 | 2.485 | −0.031 (−0.097 to +0.036) |

## Decision

Keep the balanced defaults. In 3,584 matches covering 39,161 hands, raising
ukeire sharply hurt performance and reducing it did not improve placement on
fresh seeds. Neither value change gave a clear advantage.

Lower caution looks promising for a player seeking first place. Across the two
fresh caution batches (2,304 matches, 576 seeds), its placement difference was
−0.038 with an approximate 95% interval of −0.091 to +0.016. The second batch
was added after looking at the first, so the pooled estimate is descriptive.
The smaller average placement gain with red fives (0.020 vs 0.056 without)
is also uncertain.

| Policy | Place | Points per match | First | Last | Wins | Ron claims paid | Riichi per 100 hands |
|---|---:|---:|---:|---:|---:|---:|---:|
| Default | 2.519 | −370 | 24.02% | 24.70% | 18.55 | 10.19 | 29.40 |
| Caution × 0.55 | 2.481 | +271 | 25.98% | 25.30% | 20.16 | 12.68 | 33.23 |

A useful next experiment would reduce caution only when the bot is close to
tenpai and behind in the standings. Test whether that keeps the additional
wins while limiting last-place finishes against both balanced and mixed tables.

## Reproduction

Build `majorca-arena` in Release mode. The original runs used MinGW on Windows.
[The optional replay script](tuning.py) uses the Python 3 standard library.
It writes a new CSV and reports the paired average placement differences
and standard errors. Use `--batches screenA` to run only the first table.

```powershell
python src/AI/tuning.py build/bin/majorca-arena.exe build/replay.csv --jobs 4
.\build\bin\majorca-arena.exe --seed 3100 --players balanced:1:1:1:0 balanced:0.55:1:1:0 balanced:1:0.5:1:0 balanced:1:1:1.7:0 --trace 0 2> trace.txt
```

The CSV contains a row per label and seed. For the two-against-two
comparisons, each label has eight entries across four matches. Divide the
sum of all labels' `hands` by four to count hands played at the table.
To combine rates, first recover the count for each row with
`round(rate × hands / 100)`, then divide the total count by the total
seat-hands for the label.
