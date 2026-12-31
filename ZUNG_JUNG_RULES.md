# 中庸麻雀 · Zung Jung v3.3

Choose **Zung Jung → Standard v3.3** when creating a web table. The preset uses Alan
Kwan's [v3.3 scoring rules](https://www.zj-mahjong.info/book_hk/1.0%20zj33_rules_hk.html)
and [playing conventions](https://www.zj-mahjong.info/book_hk/1.1%20Misc%20Rules.html).
The [Zung Jung Movement competition rules](https://zungjungmovement.org/tournament-rules/)
give additional detail on calls, the wall and tournament formats. The choices
specific to this project are collected [at the end](#decisions-for-libmajorca).

## What a win pays

Let **H** be the final hand value after scoring and limits. The winner always
collects **3H**. East pays and receives at the same rate as everyone else.
How the player won can change which patterns score. Once H is known, the
method of winning only determines who pays.

| Win | Payment by the three losers | Winner receives |
| --- | --- | ---: |
| Tsumo, or Ron with no responsible player | H each | 3H |
| Ron, H ≤ 25 | H each | 3H |
| Ron, H > 25 | 25 each from two players, 3H − 50 from the responsible player | 3H |

The 25-point threshold applies **per payer**. For an 80-point Ron the
three losers initially owe 25 each. That covers 75 of the 240 due. The
responsible player covers the remaining 165 as well, paying **190 in total**.
On Tsumo with the same hand value, each player pays 80.

### Who is responsible? 跟張免責

Normally the player who threw the winning tile pays the excess. Under
[same-turn immunity](https://zungjungmovement.org/tournament-rules/) (§2.3),
the winning discard and the discard that carries financial responsibility
can be different.

1. Start with the winner's most recent discard, **including that tile**.
   Read forward in play order through the winning discard.
2. Find the first discard of the **same tile kind** in that interval.
   Another tile completing the same wait does not qualify.
3. If the winner made that first discard, everyone pays H. Otherwise the
   first player to discard that tile is responsible, even if a later player
   supplied the winning tile.

Passing Ron remains legal. There is no furiten or temporary ban on a later
Ron. A call between discards does not start a new interval. The winner's
next discard does. Keep claimed discards in the history. Kwan's
[discussion of the exception](https://www.zj-mahjong.info/book_hk/8.1%20Prohibition.html)
also explains why the standard rule does not reconstruct the value of a
hypothetical earlier win.

### One hand, three different bills

Tile notation uses `m` for characters, `p` for dots, `s` for bamboos and
`z` for honors. The six suited terminals and seven honors are the 13
cardinal kinds in libmajorca.

East has `112233m 445566p 7s`, concealed. North throws `7s` and East
declares Ron. The best arrangement is `123m 123m 456p 456p 77s`.
Two pairs of identical sequences score 60, 平和 adds 5 and 門前清 adds 5.
The Seven Pairs reading would score only 30. East collects **210**.

| Discards in order, beginning with East's last discard | East | South | West | North |
| --- | ---: | ---: | ---: | ---: |
| East `9m`, South `2s`, West `3p`, North `7s` | +210 | −25 | −25 | −160 |
| East `9m`, South `7s` passed, West `3p`, North `7s` | +210 | −160 | −25 | −25 |
| East `7s`, South `2s`, West `3p`, North `7s` | +210 | −70 | −70 | −70 |

North's discard is taken in all three cases. In the last row the result is
still Ron. Equal payment does not turn it into Tsumo for scoring purposes.

## 平和 · Pin Hu

**Four sequences and a pair score 5 points.** The pair can be any tile,
including a dragon or the player's own wind. An open hand qualifies. So
do Ron, Tsumo, an edge wait, a closed wait and a wait on the pair itself.
The [v3.3 definition, §1.1](https://www.zj-mahjong.info/book_hk/1.0%20zj33_rules_hk.html)
has no other condition. 門前清 is a separate 5-point pattern.

For example, expose `123m` and hold `456m 345p 678s 7z`. Winning on a
second red dragon scores 5 for 平和, even by Ron. The dragon pair contributes
no value-honor points. With all four sequences concealed before winning,
the same ordinary hand scores 10. The winner collects 15 or 30 respectively.

## Playing a deal

Use [ZJM chapters 1 and 2](https://zungjungmovement.org/tournament-rules/)
for the following table procedures.

- Four seats, 136 tiles, four of each of the 34 ordinary kinds. No flowers,
  red fives, jokers, dora or riichi. East starts with 14 tiles and the other
  players with 13. East may win immediately, declare a concealed Kong or discard.
- Only the next seat may Chow. Any opponent may Pung, open Kong or Ron.
  Resolve valid Ron claims first, then Pung or Kong, then Chow. Only one
  player wins. Among competing Rons take the nearest in turn order from
  the actual discarder, even for Thirteen Orphans.
- After Chow or Pung, the caller may discard or declare a concealed or
  added Kong. A player may upgrade a Pung using a tile already held.
  An opponent's discard cannot upgrade one's exposed Pung.
- An added Kong can be robbed. The original Pung remains, the upgrade
  fails and the declaring player supplies the Ron tile. A concealed Kong
  is shown for verification and cannot be robbed, even for Thirteen Orphans.
- A successful Kong gives a replacement draw from the back. Draw it before
  another Kong. Keep 14 tiles in reserve, so each replacement uses up one
  live draw. No immediate Kong payment or four-Kong abort. Four Kongs
  still need a pair to win.
- Once the last live tile is drawn, no further Kong is legal. The final
  discard permits only Ron. If nobody wins, the deal ends at zero for
  everyone, without tenpai payments. Rotate the dealer after every deal,
  including East's wins and draws.

## How to score a hand

First validate the shape. Allow four sets and a pair, Seven Pairs, or
Thirteen Orphans. Count a Kong as one set. Fix all declared exposures.
For each legal arrangement of the remaining tiles, try each legal placement
of the winning tile and score that interpretation independently.

1. Add points directly. There is no fu, han multiplier or automatic base
   award. Take the highest matching pattern in each series. The exception
   is value honors, which score once per qualifying set. Different series
   stack, even when one implies another.
2. A legal ordinary hand with no pattern scores **1** (雞和). Kwan also
   describes a **5-point minimum** variant, which makes that hand ineligible.
3. Cap the sum of ordinary patterns at **320**. If a single pattern is
   worth at least 320, take only the highest such pattern at face value.
   A 480-point hand therefore collects 1,440.
4. Take the highest final value across arrangements. Never combine patterns
   from incompatible interpretations.

### All 44 patterns

Each row groups alternatives within one series. The values follow
[Kwan's scoring list](https://www.zj-mahjong.info/book_hk/1.0%20zj33_rules_hk.html)
and [ZJM §2.4](https://zungjungmovement.org/tournament-rules/). In this table
a triplet includes a Kong unless the distinction is explicit. A terminal
is a suited 1 or 9. Honors are winds and dragons.

| Series | Patterns and points | Test |
| --- | --- | --- |
| 1.1 | 平和 5 | Four sequences. Any pair. |
| 1.2 | 門前清 5 | Ordinary hand without an open set. Concealed Kongs and Ron are allowed. |
| 1.3 | 斷么九 5 | All tiles are suited 2–8. |
| 2.1 | 混一色 40 · 清一色 80 | One suit with honors, or one suit alone. |
| 2.2 | 九蓮寶燈 480 | Concealed `1112345678999` in one suit **before** the win, then any tile of that suit. |
| 3.1 | 番牌 10 each | Each dragon or seat-wind triplet. Round wind never scores. |
| 3.2 | 小三元 40 · 大三元 130 | Two dragon triplets and the third dragon as a pair, or three triplets. Add 3.1 separately. |
| 3.3 | 小三風 30 · 大三風 120 · 小四喜 320 · 大四喜 400 | Two wind triplets and a third wind pair, three triplets, three plus the fourth wind pair, or four triplets. |
| 3.4 | 字一色 320 | Honors only. |
| 4.1 | 對對和 30 | Four triplets. |
| 4.2 | 二暗刻 5 · 三暗刻 30 · 四暗刻 125 | Two, three or four concealed triplets. A triplet completed by Ron is open for this count. |
| 4.3 | 一槓 5 · 二槓 20 · 三槓 120 · 四槓 480 | Count declared Kongs, open or concealed. |
| 5.1 | 一般高 10 · 兩般高 60 · 一色三同順 120 · 一色四同順 480 | One matching pair of sequences, two disjoint matching pairs, three identical sequences, or four. Matching requires the same suit. |
| 6.1 | 三色同順 35 | The same sequence in all three suits. |
| 6.2 | 三色小同刻 30 · 三色同刻 120 | One rank across three suits, as two triplets and a pair or three triplets. |
| 7.1 | 一氣通貫 40 | Actual sequences 123, 456 and 789 in a single suit. |
| 7.2 | 三連刻 100 · 四連刻 200 | Triplets of three or four consecutive ranks in one suit. |
| 8.1 | 混全帶么 40 · 純全帶么 50 · 混么九 100 · 清么九 400 | Every set and pair contains a terminal or honor, every group contains a terminal, only terminals and honors, or only terminals. The last two allow Seven Pairs. Exclude Thirteen Orphans. |
| 9.1 | 海底撈月 10 · 河底撈魚 10 | Win on the last live draw or the final discard. |
| 9.2 | 嶺上開花 10 | Win on a Kong replacement. Add 海底撈月 if it also exhausts the live wall. |
| 9.3 | 搶槓 10 | Rob an added Kong. |
| 9.4 | 天和 155 · 地和 155 | East wins the initial deal, or another player wins on East's first discard. An opening Kong cancels both. |
| 10.1 | 十三么九 160 | All 13 cardinal kinds plus a duplicate of any one. The winning tile need not be the duplicate. |
| 10.2 | 七對子 30 | Seven pairs. Four identical undeclared tiles can supply two pairs. |

Special hands do not earn 門前清. Seven Pairs can combine with tile-content
and event patterns but cannot claim sets from another arrangement. Nine
Gates requires a distinct winning tile, so East cannot score it on the
initial deal, even if a program happens to store one of the 14 tiles last.

### Regression cases worth keeping

Use ordinary mid-deal wins unless a case specifies otherwise.

| Case | Expected result |
| --- | --- |
| Open `123m`, then `456s 789p 444p 22s` | 1 point. Illegal with the 5-point minimum. |
| `222m 666m 444p 888s 11p`, no declared sets | Tsumo on `8s` or Ron on `1p` scores 160. Ron on `8s` scores 65 because only three triplets are concealed. 門前清 still counts. |
| `11122233344455m` won by Tsumo | Four consecutive concealed triplets, full flush, all triplets and concealed hand reach the 320 cap. Do not add identical sequences. |
| Four wind triplets and a dragon pair | 400 alone. On ordinary Ron the responsible player pays 1,150 and the other two pay 25 each. |
| `1112345678999m` waiting, then `5m` | 480. With the same final tiles, winning on `1m` instead fails the pre-win shape test. |
| East starts with `114477m 225588p 33s` | 185 from 天和 and 七對子. No extra 5 for 門前清. |
| Pass `3s` on a `45s` wait, then Ron on `6s` | The earlier `3s` does not shift liability. A previous `6s` before the winner's latest discard would also be outside the window. |
| North discards `1m`, East discards `7s`, South discards `2s`, West discards `7s`. North and South both claim Ron on West's tile. | North wins by proximity to West. East pays the excess because East discarded the first `7s` since North's turn. |

## Decisions for libmajorca

These defaults apply to the web preset and the C++ rules.

- **Match format.** Start everyone at zero, allow negative scores and use
  four cycles of four deals by default. Offer a configurable cycle count.
  Preserve the seating order apart from dealer rotation. Rank by points,
  with shared ties. ZJM §3.4 has several session formats. Tournament clocks,
  reseating schedules and match-point conversions can stay separate.
- **Rule switches.** Start with the standard 1-point chicken hand. Offer
  the 5-point minimum and a configurable payment threshold defaulting to
  25. Keep same-turn immunity on by default. Reuse the existing call
  disclosure settings and keep them independent of claim priority.
- **Before the winner's first discard.** Search from the start of the deal.
  For a robbed added Kong, treat the attempted upgrade as the final source
  for the same search. The texts define the normal interval and classify
  robbery as Ron, but do not spell out both boundary cases separately.
- **Opening special hands.** [ZJM §2.4](https://zungjungmovement.org/tournament-rules/)
  describes series 9.4 as always including 門前清 for 160 points.
  Category 10 expressly excludes 門前清 on special hands.
  Follow that explicit exclusion and add 155 to the special shape instead.

### Implementation

- [ZungJungMahjong](src/Core/Rules/ZungJungMahjong.cpp) sets up the wall,
  match, calls and dealer rotation. A wall draw ends the deal directly.
- [ZungJungWinMatcher](src/Core/WinMatcher/ZungJungWinMatcher.cpp) uses
  the shared combination search and checks Thirteen Orphans separately.
  [ZungJungPatterns](src/Core/WinMatcher/Patterns/ZungJungPatterns.cpp)
  scores each interpretation. The winning value H goes in
  `WinningCombination::BaseScore`.
- The matcher keeps the actual supplier in `WinSourceIndex`. It scans the
  transcript separately to find the responsible payer. With a responsible
  payer and threshold T, each loser pays `min(H, T)` and the responsible
  player adds `3 × max(H − T, 0)`. Otherwise each pays H.
- [ZungJungAI](src/AI/ZungJungAI.cpp) takes legal wins, compares discards
  and calls by distance to a win and the number of unseen improving tiles,
  and gives weight to closed hands, open sequences and value honors. It
  estimates discard risk using the same responsibility check as settlement.
  It scores ordinary Ron waits with the real matcher, weighting each by
  its unseen copies. For defense it assumes a representative 60-point
  opponent hand and gives extra weight to exposed patterns such as a flush
  or two sequences of a straight. See the [arena results](src/AI/ZungJungTuning.md)
  for comparisons with the original bot.
- [Core regression tests](src/Tests/ZungJung_tests.cpp) exercise the examples
  above. The web tests cover the [payment display](src/Tests/WebView_tests.cpp)
  and a [complete four-deal match](src/Tests/FrontendWeb_tests.cpp).
