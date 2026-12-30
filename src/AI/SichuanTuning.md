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
