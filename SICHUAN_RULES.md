# Sichuan Mahjong · 血战到底

Select **Sichuan · Blood Battle** for individual play or
[Competitive 2v2](#competitive-2v2) for pairs. The individual defaults combine
local play with competition rules. The C++ entry points are
[SichuanMahjongOptions, SichuanMahjongMatch and SichuanMahjongPlayer](src/Core/Rules/SichuanMahjong.h).
Use the same options for the match and all four player views. The terminal
frontend still uses Riichi rules. Run the [arena](src/AI/SichuanTuning.md)
with `--sichuan` to play the current bot against itself or custom weights.

The opening uses the shared Charleston phase. `CharlestonDiscard` submits
three tiles and `CharlestonPick` delivers the incoming tiles. Other seats
see only masked tiles. For `CharlestonOption`, submit one suit index in
`Data` (characters 0, bamboos 1, dots 2). The server publishes the four suit
indices in player order once everyone has committed. Neither step draws
from the wall. Each stage can be disabled separately.

The [Sichuan bots](src/AI/SichuanAI.cpp) compare one exchange per eligible
suit, removing weak tiles first. During play they prioritize tenpai and
value pairs, potential Kongs and attainable flushes. Opponents' missing
suits and visible copies affect both tile value and discard risk. The bots
favor waits with more unseen winning tiles, giving safety more weight as
the wall runs out. They budget time to clear their excluded suit to avoid
a flower pig. Without suit declarations they choose a suit to clear from
those they have yet to expose.

The bots always take Tsumo. They may pass an early Ron with several live
outs and multiple opponents. They estimate the value of a later win and
possible concealed Kongs using the table's scoring options. These estimates
use public tiles and their own hand. They do not reconstruct opponents'
hidden hands or predict the exact order in which players will go out.

## Competitive 2v2

Select **Sichuan · Competitive 2v2** or use `SichuanMahjongOptions::CompetitiveDoubles()`.
The match shuffles seats once. Opposite seats are partners, and moving the
dealer rotates all four seats together. Both partners see the same balance,
even after winning. Ron and Tsumo payments appear at deal end by default. Score
events carry that balance change at both seat indices. Use one index per
team when displaying totals.

Partners may claim each other's tiles, including Ron, but never pay each
other. Each active opponent pays separately for Tsumo, concealed Kongs and
immediate added Kongs. For example, with everyone active a concealed Kong
earns 4 for the pair. When one opponent has won it earns 2. An open Kong
on a partner's discard earns zero. Dealing in immediately after a Kong
refunds the original payment once, including on multiple Ron. By default
only the most recent Kong is refunded. Wall refunds exclude money already
returned.

Resolve all wins on the same tile together. As soon as both members of a
pair have won, finish the deal without wall payments, even on the last
discard. If one member of each pair wins, play continues. At wall exhaustion
only opposing seats settle tenpai and flower pig payments.

The preset uses the [2025 SBR doubles supplement](https://www.sanbaiman.com/old_blogs/tools/rules/MIL-SBR.pdf#page=42)
for passing Ron, playing without a declared missing suit and early completion.
There is no exchange. Winning still requires at most two suits. A player
holding all three suits after discarding only one suit is treated as ordinary
no-ten. The [SBR scoring table](https://www.sanbaiman.com/old_blogs/tools/rules/MIL-SBR.pdf#page=19)
supplies the three-han cap, one extra point per Tsumo payer and Kong refunds.
Optional hand and opening bonuses are off. The dealer rotates each deal as
in [T/TFMJ 01–2024](https://www.ttbz.org.cn/Home/PdfFileStreamGet/c3QsMTEyODcw).

This is a single-table preset. It keeps the configurable eight-deal length,
table flower pig payments and tied scores. It does not run duplicate tables,
award tournament match points or impose referee penalties.

## Deal and match

Use four seats and 108 numbered tiles. Play a fixed number of deals, initially
eight. Each deal counts once, even if the dealer stays or the wall runs out.
By default the first winner deals next. If the first wins are simultaneous,
the discarder deals next. A later multiple Ron cannot change that decision.
With no winner, the dealer stays. Under **Match → Next dealer**, you can
also choose the first winner in resolution order even on a tie, or rotate
to the next seat after every deal.

Deal 14 tiles to the dealer and 13 to everyone else. Enable these stages
independently, in this order, with both on by default.

1. **换三张**. Each player commits three tiles of one suit privately. Once all
   four have committed, choose a single random direction for the table
   (left, right or across) and exchange simultaneously. Each player learns
   only their own outgoing and incoming tiles.
2. **定缺**. Players choose a suit privately and reveal together. By default
   they may discard any suit. Enable **Require discarding the missing suit first**
   (`bRequireExcludedSuitFirst`) to force that suit whenever held, including
   later draws. In either mode, never claim or win with that suit. Pungs and
   Kongs of the other suits remain legal while clearing it.
   With this stage off, players can change plans freely but must still be
   missing a suit to win.

This ordering follows the [Zhejiang Game Hall rules, section III](https://www.hzbianqu.com/game/1100.html).
The [MIL introduction](https://mahjong-mil.org/wp-content/uploads/2024/08/Brief_Introduction_to_Bloody_Mahjong-1.pdf)
uses a missing suit without the opening exchange.

Allow Pung and Kong at equal priority below Ron. No Chow calls. Draw Kong
replacements from the front of the live wall. Allow Pung on the last
discard, but no Kong without a replacement tile. An added Kong can be robbed.
A robbed Kong earns nothing and leaves the Pung intact.

Allow multiple Rons. Winners leave play and stop participating in new payments.
Resume after the winner, or after the last winner in turn order from the
discarder on simultaneous Rons. End after three winners or wall exhaustion.
Only wall exhaustion with at least two active players triggers wall settlement.
See the [2025 SBR rules, articles 7–10](https://www.sanbaiman.com/old_blogs/tools/rules/MIL-SBR.pdf#page=14).

## Han and win payments

`bDeferWinScoreDisclosure` delays public Ron and Tsumo payments until the
end of the deal, including any Kong income transferred by the win. Ordinary
Kong payments stay visible. The option defaults to on in Competitive 2v2
and off in Blood Battle. It is also available in `CommonMahjongOptions` for other rulesets.

An ordinary win requires four sets and a pair, or seven pairs. A concealed
quad may supply two pairs. Include all exposures when checking suits.
Choose the best legal interpretation of the hand.

| Pattern | Default han | Counting rule |
| --- | ---: | --- |
| 平胡 | 0 | No minimum han to win |
| 根 | 1 each | Four identical tiles, including a Kong, counted once |
| 大对子 | 1 | Four Pungs or Kongs |
| 金钩钓 | 2 | Four declared sets including concealed Kongs, waiting for the pair. Replaces 大对子 |
| 清一色 | 2 | Full flush |
| 七对 | 2 | A quad can also earn a Root |
| 杠上花, 杠上炮, 抢杠, 海底 | 1 each | Replacement win, immediate post-Kong deal-in, robbed added Kong, last tile |
| 带幺九 | 2 | Every set and the pair contain a 1 or 9 |
| 将对 | 3 | All Pungs using only 2, 5 and 8. Replaces 大对子 |
| 天胡 | 3 | Dealer wins on the initial hand after opening choices |
| 地胡 | 2 | Nondealer wins on the first uninterrupted personal draw |
| 门清, 中张 | Off | Closed hand and all simples, each worth 1 when enabled |

Make the last five rows independently configurable per pattern, including
their han values. Allow 地胡 to include the dealer's first discard as a
variant. The [MIL table](https://mahjong-mil.org/wp-content/uploads/2024/08/Brief_Introduction_to_Bloody_Mahjong-1.pdf)
provides the basic values. Local tables differ on [opening wins](https://static.laiyouxi.com/games/12.html)
and [extra patterns](https://www.hzbianqu.com/game/1100.html). Use the
underlying patterns for combinations such as 清七对 to avoid counting the same
bonus twice.

**大番** defaults to **off**. The [Chengdu description](https://zh.wikipedia.org/wiki/四川麻將#成都麻將)
specifies one extra han per pattern except 平胡 and 根. Independent support
for that interpretation is weak. Offer both scopes below.

- **Hand patterns only** applies the extra han to structural patterns.
- **Include situational patterns** also increases 杠上花, 杠上炮, 抢杠, 海底,
  天胡 and 地胡. Use this scope when enabling the documented broad variant.

Golden Hook (金钩钓) earns 3 han under either big-han setting. It can
combine with 2-5-8 Pungs (将对) when enabled.

Neither changes the Tsumo payment rule or Kong income. With a high enough
cap, 大对子 plus 杠上花 scores 2, 3 or 4 han respectively under off, hand
patterns only or the broad variant, before counting Roots.

**Maximum han** defaults to 3. Ron costs the discarder `2^min(han, cap)`
for each winner. On Tsumo each active opponent pays that amount plus 1 point
by default. The alternative adds 1 han before capping. A three-han Tsumo
at a three-han cap therefore costs each payer 9 or 8 points respectively.

**过手胡** defaults to blocking equal or lower han until the player's next
draw. Compare the best han available on the missed Ron with the new Ron,
across all waits. Keep the highest missed value. Tsumo remains legal.
Provide options to block all subsequent Rons until that draw or disable the
restriction. The higher-han exception appears in
[T/TFMJ 01–2024, §9.3.5](https://www.ttbz.org.cn/Home/PdfFileStreamGet/c3QsMTEyODcw#page=12).

## Kong payments

Set each amount independently. Pay only after the Kong succeeds.

| Kong | Payer | Default points per payer |
| --- | --- | ---: |
| Open | Discarder | 2 |
| Concealed | Each other active player | 2 |
| Added using the tile just drawn | Each other active player | 1 |
| Delayed added | Each other active player | 0 |

Track each Kong's original payers and amounts separately from win payments.
The following choices affect those payments only.

| Choice | Default | Alternatives |
| --- | --- | --- |
| Deal-in immediately after a Kong | Transfer to winner | Keep or refund original payers |
| Consecutive Kongs by the same player before discarding | Entire uninterrupted chain | Last Kong only |
| Multiple Rons on the discard | Split equally, round each share up at the discarder’s expense | Nearest winner only, or full amount per winner |
| No-ten at wall exhaustion | Refund Kong income to original payers | Keep |
| Transfer followed by a required wall refund | Undo transfer, then refund original payers | Leave transfer final and refund only untransferred income |

The defaults follow [Sichuan Tianfu New Area Mahjong Sports Association,
§§9.3.3–9.3.5 and 10.4.1](https://www.ttbz.org.cn/Home/PdfFileStreamGet/c3QsMTEyODcw#page=12).
The [MIL rules](https://www.sanbaiman.com/old_blogs/tools/rules/MIL-SBR.pdf#page=19)
refund the relevant Kong instead. [Zhejiang Game Hall](https://www.hzbianqu.com/game/315.html)
uses the nearest winner and [Laiyouxi](https://static.laiyouxi.com/games/12.html)
pays each winner in full. A [Chengdu player explanation](https://jingyan.baidu.com/article/f96699bbb552d2c84e3c1bc6.html)
also distinguishes chain scope and what happens if the declarer finishes no-ten.

**Example.** With four active players, a concealed Kong earns 6 and an
immediate added Kong on the replacement draw earns 3. Two players Ron the
next discard. Transfer 5 to each under the default, with the declarer funding
the extra point. Last Kong only would transfer 2 to each. If the declarer
later finishes no-ten under the default, reverse both transfers, including
rounding, and return 3 to each original payer. The Ron payments stand.

## Wall settlement

Classify remaining players as tenpai, no-ten or 花猪. With 定缺 enabled,
holding any tile of the declared suit makes a player 花猪. Otherwise use
the presence of all three suits. Players who have won skip this check.

For each tenpai hand, score its best theoretical completion. Exclude
situational bonuses and Tsumo adjustments. Following the
[2025 SBR examples](https://www.sanbaiman.com/old_blogs/tools/rules/MIL-SBR.pdf#page=22),
exclude fifth copies in the pure hand by default. Each ordinary no-ten
player pays each tenpai player that hand's capped value.

**花猪 recipients** default to every remaining non-花猪 player, including
ordinary no-ten. Offer tenpai only, and independently allow previous winners
to receive payment. [Game Tea](https://www.gametea.com/ask/201701/4753.html)
exempts 花猪 from a second ordinary no-ten payment.
[Jade Tables](https://www.jadetables.com/zh-cn/sichuan/rules) limits payments
to active opponents. [Other local descriptions](https://www.sohu.com/a/328014360_120099903)
include winners. The tournament treatment of an unavoidable 花猪 as ordinary
no-ten is a separate optional exemption, off by default.

**花猪 amount** replaces the payer's ordinary payment to each recipient. Let
`h` be the recipient's best theoretical han, zero for ordinary no-ten,
or the winning hand's structural han for a previous winner.

- **Minimum han** defaults to the current cap. Pay `2^min(cap, max(h, minimum))`.
- **Double** pays `2^min(cap, h + 1)`. With a zero-han base, ordinary
  no-ten receives 2 points. This is the table convention for the combination
  of doubling and allowing no-ten recipients.

Example with a three-han cap, one previous winner, one 花猪, one ordinary
no-ten and one one-han tenpai player. Under the default the 花猪 pays 8 to
each active opponent. The ordinary no-ten player separately pays 2 to
tenpai. Net changes in that order are `0, -16, +6, +10`. With doubling,
they become `0, -6, 0, +6`. Both examples exclude Kong adjustments.
