# MCR bot

## Choosing a hand

The original bot ranked discards primarily by shanten. It gave some credit for
pairs, tiles of one suit, runs from 1 to 9, and similar chows. It could reuse
tiles already tied up in a pung when estimating a straight. It checked whether
an actual win was legal but did not check the score of a prospective wait.

The current bot reevaluates plans after each draw and possible call. It
considers the best discard after a chow or pung and compares it with passing.
For a kong it evaluates the remaining hand before the replacement draw.

* For Mixed Shifted Chows it tests all six suit orders and all five starting
  ranks. It also checks Mixed Straight (花龙), Mixed Triple Chow, Pure Straight
  and both step sizes of Pure Shifted Chows. An exposed chow can fill its
  exact slot. Two unrelated fixed sets leave too little room. Overlapping
  chows need separate copies, and a missing tile with no copies left rules
  out that route.
* All Types needs characters, dots, bamboos, winds and dragons. The bot tries
  each family as the pair and estimates the cheapest attainable meld in each
  other family. For example, with `12m 56689p 789s 1145z` it discards North to
  keep the lone white dragon. If the other three white dragons are out, it
  discards the dragon.
* The bot also considers Half Flush, Full Flush, All Pungs and Seven Pairs.
  It credits the strongest route and 18% of the next one. The minimum,
  exposed sets and possible supporting fan influence the cost of opening.
  These are planning estimates. They do not award actual fan.
* Distance includes seven pairs with quads, Thirteen Orphans,
  Knitted Straight and Honors and Knitted Tiles. It counts unseen copies of
  tiles that advance the shape. A claimed discard is counted once.
* In tenpai the bot scores prospective ordinary Ron and Tsumo with the real
  MCR matcher under the active rules. It weighs qualifying waits by unseen
  copies and points. The projection does not assume a future bonus for
  robbing a kong, drawing its replacement or winning on the last draw.
  When offered an actual declaration, the bot checks the actual score.

## Defense

A live qualifying wait gets very little defensive pressure. With a distant
hand and a short wall the bot favors tiles that are less useful to opponents.
It looks for flushes and missing chows in exposed sets, counts remaining
copies, and discounts recent discards. MCR has no furiten, so a passed tile
can still deal in. Against four exposed sets only a pair wait is possible.
On the final discard the bot has no future draw to protect.

The bot uses the player's view of the table. Unseen tiles include opponents'
hands and hidden kongs. It does not model exact opponent hands, simulate
later turns or adjust for match standings.

## Arena

Use `--mcr` for the World preset, optionally with `--hand` for one deal.
The default label is `tuned`. The five custom weights control pattern plans,
defense, opening cost, improving tiles and wait width, and winning points,
in that order. The default is `mcr:1:1:1:0.8:1.25`.
For example, this compares the tuned player with defense disabled.

```powershell
.\build\bin\majorca-arena.exe --mcr --seed 50000 --seeds 128 --players tuned mcr:1:0:1:0.8:1.25 tuned mcr:1:0:1:0.8:1.25
```

Each seed is played four times with the players rotated. Reported errors
use the seed as the independent observation. Pattern columns are percentages
of wins, and a win can belong to several columns. The mixed-chow column
covers Mixed Shifted Chows, Mixed Triple Chow and Mixed Straight. The flush
column covers Half Flush and Full Flush. Average fan includes flowers.


## Tuning results

Short trials varied the reward for pursuing a plan, the cost of opening,
the value of improving tiles and scoring waits, and the defensive weight.
A very low opening cost led to more deal-ins. The defaults keep a modest
preference for high-scoring waits while preserving several possible hands.

For the final comparison, two copies of the original bot and two of the
tuned bot sat in alternating seats. Seeds 50000–50127 were held out from
tuning. Four rotations per seed gave 512 full World matches of 16 deals,
or 16,384 player-hands per bot. The original bot was saved separately for
the benchmark. It is not an arena option.

| Metric | Original | Tuned |
| --- | ---: | ---: |
| Mean finish | 3.129 | 1.871 |
| Mean points per match | −87.49 | +87.49 |
| Win rate | 14.33% | 32.53% |
| Deal-in rate | 20.34% | 12.90% |
| Mean fan per win | 16.24 | 14.89 |
| Mixed-chow wins per player-hand | 3.43% | 14.16% |
| Pure Straight wins per player-hand | 1.29% | 1.92% |
| All Types wins per player-hand | 0.23% | 2.55% |
| Half or Full Flush wins per player-hand | 1.73% | 1.68% |

The paired gain was 174.97 points per match with a standard error of 7.61.
These results describe this particular matchup. The pattern rows above use
all player-hands as the denominator so that a rise in total wins does not
obscure how often a player actually completes each pattern.

Two further comparisons helped narrow down the effects.

* With the same match setup and seeds, defense enabled versus disabled
  yielded 17.14% versus 17.90% deal-ins and 24.54% versus 24.68% wins.
  The points difference was −1.23 per match with a standard error of 4.18.
  The case for defense is a small reduction in deal-ins. Its effect on
  total points remains uncertain.
* A stronger flush preference over 4,608 single deals (seeds 73000–74151)
  raised the flush share of wins from 4.18% to 6.64%. All Types fell from
  8.00% to 6.47% and mixed chows from 42.9% to 40.9%. The gain of 0.36
  points per deal had a standard error of 0.35. The default keeps the
  moderate flush preference.
