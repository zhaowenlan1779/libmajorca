# Zung Jung bot experiments

The web bot still takes a legal win immediately. The change is in how it
chooses calls and discards before it can win. It pursues a half or full
flush, All Simples, All Triplets, Seven Pairs, a straight or Three Similar
Sequences when the hand already has much of the shape. A visible fourth copy
can rule out a missing sequence tile. Once ready, the bot scores each live
ordinary Ron with the real matcher, weighted by unseen copies.

For defense, two exposed sets can suggest a flush, a triplet hand or a
specific missing sequence. The bot increases the risk estimate for tiles
that fit, using the same responsibility check as the payment code. The
estimate assumes a 60-point opposing hand. It does not infer exact waits.

## Test on fresh deals

Each seed generates a 16-deal match played four times, rotating the lineup
one seat each time. Every player scores individually. In the main comparison
two original bots sat next to each other and two tuned bots sat next to each
other. Seeds 71000 through 71383 produced 1,536 matches and 24,576 deals
including rotations. All seeds in this comparison were held out of tuning.

| Standard rules | Original | Tuned |
| --- | ---: | ---: |
| Net points per match | −13.60 | +13.60 |
| Mean finishing place | 2.586 | 2.414 |
| Deals won | 26.91% | 22.87% |
| Mean hand value on a win, before multiplying by three | 8.86 | 12.28 |
| Chicken hands as a share of wins | 28.5% | 17.7% |
| Open calls per 100 deals | 115.5 | 114.7 |
| Winning Ron tiles supplied per 100 deals | 18.56 | 19.62 |
| Excess Ron payments per deal | 1.13 | 0.91 |

The difference was **+27.2 points per match** for the tuned bot. The paired
standard error was 3.24 points, treating each seed as one observation. The
bot supplied winning tiles a little more often but paid less above the
shared threshold. The tile supplier and the responsible payer can differ.

With one tuned bot against three original bots, the tuned seat averaged
+22.48 points and the other seats averaged −7.50. The difference was
+29.98 points with a standard error of 5.14 over 192 seeds starting at 73000.
These are self-play comparisons. They do not measure strength against people.

## What mattered

The early comparisons used seed blocks starting at 61000 through 67000.
Strongly favoring closed hands or heavily penalizing risky discards cost
too many wins. Doubling down on a single pattern was also unreliable.
Moderate preferences for several patterns worked better together. The
individual weights are approximate and interact with the other players.

## Five-point minimum

A closed ordinary hand earns five points automatically. The bot therefore
puts a cost on opening without a scoring set or a route to All Sequences.
It discounts this cost as a different pattern takes shape, for example when
a Chow keeps every tile simple. Once ready it counts only waits that can
win on an ordinary Ron. An actual winning offer still uses all situational
bonuses. With chicken hands enabled, a one-point wait is legal and the bot
becomes more willing to take it late in a deal.

Two tuned and two original bots played 288 fresh seeds starting at 85000
under the minimum. The tuned bot averaged +16.27 points and place 2.410
against −16.27 and 2.590 for the original. The paired difference was
+32.55 points with a standard error of 4.04. Win rate fell from 25.37% to
23.97%, while mean hand value rose from 11.55 to 14.32.

To isolate the effect of discounting the opening cost, another comparison
kept all other weights identical. On the same 288 seeds, the discount raised
open calls from 88.6 to 102.1 per 100 deals. The point difference was
+3.29 with a standard error of 2.81. A repeat on 512 different seeds starting
at 86000 found −0.65 points with a standard error of 2.46. Both runs showed
the change in calling behavior. Neither established a clear score advantage
from this adjustment alone. The default keeps the adjustment so a viable
open scoring route, such as All Simples, can justify a call.

## Reproduce

Use a Release build of `majorca-arena`. With no lineup specified,
`--zung-jung` uses four copies of the web bot. Add `--hand` for a single
deal per rotation. The examples below use full matches.

```powershell
$arena = '.\build\bin\majorca-arena.exe'
$old = 'zj:1:1:1:0:1:0:0:0:0'
$fixed = 'zj:1:1:1:1:1:0.65:1:1:1:0'
& $arena --zung-jung --seed 71000 --seeds 384 --players $old $old tuned tuned
& $arena --zung-jung --seed 73000 --seeds 192 --players $old $old $old tuned
& $arena --zung-jung --minimum-five --seed 85000 --seeds 288 --players $old $old tuned tuned
& $arena --zung-jung --minimum-five --seed 85000 --seeds 288 --players $fixed $fixed tuned tuned
& $arena --zung-jung --minimum-five --seed 86000 --seeds 512 --players $fixed $fixed tuned tuned
```

The custom format is `zj:CAUTION:CLOSED:VALUE:FLUSH:SPEED:CHOWS:GROUPS:READ:SIMPLES[:OPEN]`.
Weights accept 0 through 10. The optional final weight defaults to 1.
The original weights above turn off all new pattern and exposure estimates.

| Weight | Default | Effect |
| --- | ---: | --- |
| CAUTION | 1 | Overall cost of discard risk |
| CLOSED | 1 | Keeping the hand closed |
| VALUE | 1 | Honor sets, sequence potential and the value of live waits |
| FLUSH | 1 | Concentration in one suit |
| SPEED | 1 | Distance from a win |
| CHOWS | 0.65 | Straight and Three Similar Sequences |
| GROUPS | 1 | All Triplets and Seven Pairs |
| READ | 1 | Extra risk from opponents' exposed patterns |
| SIMPLES | 1 | Potential for All Simples |
| OPEN | 1 | How much a possible pattern offsets the cost of opening under the five-point minimum |
