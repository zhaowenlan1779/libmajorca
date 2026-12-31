# Sichuan bot tuning

Build `majorca-arena` in Release mode for long runs. The Sichuan mode uses the
same filtered player views and decision function as the web table. With no
lineup specified, all four seats use the web default (`tuned`). Each seed
runs four rotations of an eight-deal match. Add `--hand` for single deals.

```powershell
.\build\bin\majorca-arena.exe --sichuan --seed 51000 --seeds 512
.\build\bin\majorca-arena.exe --sichuan --extra-han --seed 52000 --seeds 512 --players tuned tuned sc:0.5:1:1.5:2:1:2:1 sc:0.5:1:1.5:2:1:2:1
```

For custom players use `sc:CAUTION:PAIRS:FLUSH:PUNG:PASS:WAIT[:CLEAR]`.
Each weight accepts 0 through 10. Omitting CLEAR uses the default of 1.

| Weight | Previous | Tuned | Effect |
| --- | ---: | ---: | --- |
| Caution | 1 | 0.5 | Discard danger, including the risk of feeding a Kong |
| Pairs | 1 | 1 | Value of keeping duplicates |
| Flush | 1 | 1.5 | Bonus for a reachable full flush |
| Pung | 1 | 2 | Value of calling Pung, including a potential upgrade |
| Pass | 1 | 1 | Value of continuing after an early Ron offer |
| Wait | 0 | 3 | Value per unseen winning copy in tenpai |
| Clear | 0 | 1 | Urgency of clearing the excluded suit |

Wait counts up to 12 unseen winning copies and fades over the final 12 wall
tiles. Unseen copies can be in other hands. Clear estimates remaining turns
from the wall and active seats. It reserves two extra turns for interruptions
and draws in the excluded suit. It also applies when players choose which
suit to drop during play. These preferences leave legal discards unchanged.

## Selection

The initial screen varied one weight at a time over 240 seeds starting at
41000. Follow-up comparisons of combinations used 260 seeds starting at
43000 and 250 starting at 45500. Moderate Pung bonuses beat very high ones.
Giving more credit to live waits increased Tsumo frequency. Passing Ron more
often increased deal-ins, so the default keeps the existing threshold.
The exact optimum for each weight is uncertain.

## Historical results on fresh seeds

The original policy has been retired. The comparisons below used its
previous weights (the second column above) against the current defaults.

Placement averages tied places. First and last credit is split among tied
players. Scores are per seat per match. Win and flower pig rates use all
seat-deals, including deals that ended before wall settlement. A single
discard can give more than one opponent a win. The arena computes differences
against the first player label and estimates standard errors across seeds,
keeping all rotations and duplicates of a policy together.

Each row below covers 512 fresh seeds and 2,048 matches. The first two rows
have 32,768 seat-deals per policy. The last row has 16,384 for the tuned bot
and 49,152 for the previous bot. Differences are tuned minus the previous bot with one
standard error in parentheses.

| Tsumo rule and lineup | Previous place | Tuned place | Place difference | Point difference | Previous win rate | Tuned win rate | Flower pigs, previous / tuned |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Extra point, two of each | 2.705 | 2.295 | -0.409 (0.037) | +6.39 (0.57) | 63.49% | 70.68% | 281 / 0 |
| Extra han, two of each | 2.684 | 2.316 | -0.368 (0.034) | +6.97 (0.57) | 63.33% | 70.54% | 273 / 0 |
| Extra point, one tuned | 2.608 | 2.177 | -0.431 (0.042) | +6.57 (0.62) | 63.39% | 71.46% | 502 / 0 |

Two additional checks isolate the flower pig preference.

```powershell
.\build\bin\majorca-arena.exe --sichuan --seed 54000 --seeds 512 --players sc:0.5:1:1.5:2:1:3:0 sc:0.5:1:1.5:2:1:3:0 tuned tuned
.\build\bin\majorca-arena.exe --sichuan --seed 55000 --seeds 512 --players sc:1:1:1:1:1:0:1 sc:1:1:1:1:1:0:1 tuned tuned
```

* Turning off Clear on the tuned bot yielded 66 flower pigs against zero
  with Clear. The point advantage for Clear was +0.63 (0.38), so its
  precise effect on score is uncertain.
* Giving only Clear to the previous bot eliminated flower pigs in this
  comparison too. The full tuned bot still led by 3.88 (0.46) points per
  match and averaged 2.374 against 2.626.

These results apply to these opponents and default Blood Battle settings
with the stated Tsumo rule. A zero count in these samples does not guarantee
the bot can always clear the suit in time.

## Competitive doubles

Use `--sichuan --teams` for the competitive preset. The arena assigns the
four policies to starting winds after the match shuffles the players.
Positions one and three are partners, as are two and four. The web table
still chooses partners at random. This example compares two teams with
different wait weights.

```powershell
.\build\bin\majorca-arena.exe --sichuan --teams --seed 61000 --seeds 128 --players tuned sc:0.5:1:1.5:2:1:4 tuned sc:0.5:1:1.5:2:1:4
```

In this mode, placement runs from 1 to 2 and ties count as half a match
win. Each partner reports the team's balance. The deal-in column counts
paying Rons only. With an alternating lineup, rotations three and four
repeat the first two matchups. Use the seed as the independent sample.

* A declared missing suit or two suits already in exposures rule out
  the missing suit. The first six discards and repeated exposures in one
  suit provide weaker evidence. Only active opponents contribute danger.
  An otherwise safe tile is especially useful to discard when a partner
  might pung or kong it.
* A partner Ron pays nothing. The bot usually passes. A poor wait and a
  credible self-draw threat can justify going out to save a second payment.
  Robbing a partner or refunding their kong income is avoided. On the last
  discard the bot keeps its tenpai for wall payments.
* On the last deal the bot starts with the reported team balance, which
  already includes public kong refunds. For each hidden win it estimates
  the hand from exposed groups and the public winning discard, applies
  the actual situational bonuses and counts active payers at the win.
  An ordinary concealed hand can be worth much more than this estimate.
* In a close finish the bot prioritizes speed and wide waits. A deficit
  increases the appeal of flushes, seven pairs, pungs and kongs. In tenpai
  it compares prospective Ron and Tsumo payments to the deficit. Once its
  partner has won, the bot may turn down a win that would end the match
  behind, provided there is still time to improve.

### Match comparison

After tuning, the revised team played the previous bot over 2,048 new
seeds (61000–63047), with the standard competitive rules, four rotations
and eight deals per match. Each team used two identical players, giving
4,096 distinct seed and team arrangements. The old implementation was
compiled separately for this comparison.

| Metric | Previous | Revised |
| --- | ---: | ---: |
| Match wins, ties split | 47.63% | 52.37% |
| Mean team score per match | −0.34 | +0.34 |
| Wins per player-hand | 56.10% | 57.74% |
| Self-draws per player-hand | 23.45% | 25.13% |
| Paying Ron losses per 100 player-hands | 31.27 | 32.17 |

The revised team's match win rate had a standard error of 0.66 percentage
points by seed. The paired score difference was +0.67 with a standard
error of 0.39 points. The match results give stronger evidence for
improvement than the average point totals.
