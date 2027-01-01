# Mahjong Competition Rules (国标麻将)

The web table menu has three presets under **MCR**. Each preset initializes ordinary options. Changing one ruling leaves the
other defaults intact. Server validation, scoring, the player view and bots must all
use the same resolved options.

Run `frontend --mcr 1998`, `frontend --mcr mil` or `frontend --mcr wmo` for a
local CLI match. The web editor also supports custom settings. Proposed calls
are announced by default, with their tile details hidden until confirmed.

## 1. Presets and disputed rulings

| Decision | China 1998 (literal reading) | 1998 + MIL 2025 trial | Modern WMO |
| --- | --- | --- | --- |
| Below-minimum win, by seat from the declarer | -30 / +10 / +10 / +10 | -40 / 0 / 0 / 0 | -30 / +10 / +10 / +10 |
| Seven Pairs with the nine disputed patterns below | No | Yes | Yes |
| One melded and one concealed kong, exactly two kongs | 1 + 2 separately | 5 together | 6 together |
| Two concealed kongs | 6 | 6 | 8 |
| Two melded kongs | 4 | 4 | 4 |
| All Green with Half Flush | No | No | Yes |
| All Terminals with Double Pung | No | No | Yes |
| All Terminals with Triple Pung | Off by default, see below | Yes | Yes |
| Self-drawn Seven Pairs, ordinary draw | Self-Drawn (1) | Self-Drawn (1) | Fully Concealed Hand (4) |

The editor treats the following as **nine separate permissions** on the Seven Pairs
interpretation of a hand. The 1998 definitions describe a regular hand in terms
of chows, pungs and a pair, or require pungs specifically. MIL Appendix A.2
expressly admits Seven Pairs. The modern preset uses the tile-content reading.

| Fan | Strict 1998 test | Permissive test on Seven Pairs |
| --- | --- | --- |
| 绿一色 All Green | Regular form | Only 23468 bamboo and green dragons |
| 清幺九 All Terminals | Terminal pungs and pair | Only suited 1s and 9s |
| 字一色 All Honors | Honor pungs and pair | Only honors |
| 混幺九 All Terminals and Honors | Terminal and honor pungs and pair | Both terminals and honors, nothing else |
| 全大 / 全中 / 全小 Upper / Middle / Lower Tiles | Regular form | Only 789 / 456 / 123 respectively |
| 大于五 / 小于五 Upper / Lower Four | Regular form | Only 6789 / 1234 respectively |

A quad in the concealed tiles can count as two pairs and earn Tile Hog. A declared
kong cannot. This matters for All Green and All Terminals, each of which has only
six eligible tile kinds. Seven Pairs may still earn ordinary tile properties such
as Full Flush, Half Flush, All Types, Reversible Tiles, All Simples and Tile Hog
where applicable. It has no designated pair for Single Wait and no melds for
Outside Hand, All Pungs or All Even Pungs. Seven Shifted Pairs replaces Seven
Pairs and excludes Full Flush. If the same tiles also make a regular hand, score
it independently even when a Seven Pairs permission is off.

**Two test hands** assume a normal discard win, with no flowers or event bonuses.
Here `m`, `p`, `s` stand for characters, dots and bamboo, and `z` for honors.

| Tiles | Strict 1998 | MIL and WMO |
| --- | --- | --- |
| `11223344556677z` | Seven Pairs = 24 | Seven Pairs + All Honors = 88 |
| `445566m 4455p 4466s` | Seven Pairs + All Simples = 26 | Seven Pairs + Middle Tiles = 48. Middle Tiles absorbs All Simples. |

### Other configurable rulings

* **Concealment.** Use an explicit list of fans that disallow Fully Concealed
  Hand on Tsumo. MIL A.1 lists Nine Gates, Seven Shifted Pairs, Thirteen Orphans,
  Four Concealed Pungs, Seven Pairs and both Honors and Knitted Tiles forms.
  For 1998, the preset also uses this list, with individual overrides for unclear
  cases such as Four Concealed Pungs. WMO allows the 4-point award on self-draw.
  Never add the 1 point for Self-Drawn on top of those 4.
* **Kongs.** Configure mixed-kong scoring separately from the value of Two
  Concealed Kongs. MIL A.5 permits at most one kong fan and one concealed-pung
  fan. Two Concealed Kongs absorbs Two Concealed Pungs, but a third concealed
  pung can still earn Three Concealed Pungs. For WMO, allow the specified
  concealed-kong additions to Three/Four Kongs. Test each open/concealed split
  separately. Keep the strict 1998 preset conservative on extra kong bonuses.
* **Terminal pungs.** The old exclusion of 同刻 under 清幺九 is ambiguous about
  Triple Pung. Expose Double Pung and Triple Pung independently. For Nine Gates,
  MIL A.12 allows one terminal-pung point on 2, 5 or 8 only. WMO excludes that
  point. Make the old interpretation selectable too.
* **Waits.** Test the complete pre-win shape, including alternatives worth less
  than 8 and alternative special forms. Do not remove a wait just because the
  copies are on the table. MIL A.10 even counts a hypothetical fifth copy in
  the shape. All three presets use that interpretation without a separate toggle.
  This affects wait bonuses only. It can never create a fifth physical tile.
* **Knitted Straight.** Allow All Chows when the ordinary set is a chow and
  the pair is suited. MIL A.9 also allows a unique wait to earn a wait point
  when the winner can place that tile in either the knitted or ordinary part.
  Keep these rulings independent.

The strict column is a literal reading of the original text. Later commentary
and tournament clarifications do not always agree. In particular the 3-point
mixed-kong total and the scope of 同刻 are decisions to check, not claims that
the 1998 booklet spells out every case.

## 2. Riichi-style matchers

The matchers follow [RiichiPatterns.h](src/Core/WinMatcher/Patterns/RiichiPatterns.h)
and [RiichiPatterns.cpp](src/Core/WinMatcher/Patterns/RiichiPatterns.cpp).

1. Each structural or situational fan has a small named `PatternMatcher`
   with target combination types, a value and a predicate. Chicken Hand and
   Flower Tiles are calculated after comparing complete interpretations.
2. `MCRWinMatcher` derives from `CombinationWinMatcher`. It uses
   `SearchCombinations` for four sets and a pair and for seven pairs with
   identical pairs allowed. `SearchFourteenCardinals` handles Thirteen Orphans.
   The knitted search tries all six permutations of 147/258/369 across suits.
   It covers a knitted straight with a normal set and pair (including
   one exposed set), and the 14 distinct tiles of the two 不靠 forms.
3. The [special-hand search](src/Core/WinMatcher/CombinationWinMatcher.h)
   supports multiple decompositions and winning-tile placements. Existing
   rule families keep their single-result hook. The knitted group retains
   its identity and cannot count as three chows.
4. `RunPatternMatcher(..., false)` collects each match with its combination
   indices. Pure Straight targets three chows and checks for 123, 456, 789
   in one suit. Pure Double Chow targets two identical chows. Full Flush
   inspects the whole hand. The scorer decides which matches can coexist.
5. The scorer keeps supporting set indices during selection and returns the
   selected fan IDs and points. The win snapshot supplies wind, visibility,
   event and draw data. A discard completing a pung makes that pung exposed
   for counting concealed pungs, without opening the rest of the hand.

## 3. Selecting a legal score

For each interpretation, apply the five principles before comparing totals.
The order in which matchers are registered must have no effect.

| Principle | How the scorer enforces it |
| --- | --- |
| 不重复计分 | Record mandatory exclusions in the relation table. Full Flush absorbs No Honors. Big Four Winds absorbs seat and prevalent wind points. Scope exclusions to the affected sets where appropriate. |
| 不拆移 | Fix one decomposition and winning-tile placement throughout a candidate score. Never borrow a pung from a competing chow interpretation. |
| 不得相同 | A set cannot participate twice in the same relationship fan. Two disjoint Pure Double Chows can score twice. |
| 就高不就低 | Compare the totals of all legal selections across all forms. Use a stable tie-break for equal totals. |
| 套算一次 | When adding a related set pattern, introduce a new set and reuse at most one set already counted in those relationships. Check that a legal ordering exists. |

The last two reuse restrictions concern relationships **between sets**.
Do not globally mark a set as spent. A concealed kong can contribute to a
kong fan, a concealed-pung fan and a suit or rank pattern. A wind pung that
is both the seat and prevalent wind earns both awards unless explicitly excluded.

Use the existing topologically sorted relations for unconditional exclusions.
For competing occurrences, search the small number of compatible subsets on
the actual set indices. Track which sets each repeated fan has used. Check
the following examples against MIL A.8 and A.11.

* `123m 456m 789m 123m` earns Pure Straight (16) plus **one** 1-point
  relationship involving the fourth chow. It cannot collect Pure Double Chow,
  Short Straight and Two Terminal Chows together. The subtotal is 17 before
  independent fans.
* With one chow exposed, `123m 123m 456m 456m` can earn two Pure Double Chows and one Short Straight.
  A fourth relationship would connect already counted sets. The subtotal is 3.
  With all chows concealed and a pair of fives in dots, Seven Pairs wins the comparison.
* A four-chow principal fan leaves no additional two-chow relationship.
  With no principal fan, three chows allow at most two such points and four
  chows at most three.
* Big Three Winds suppresses generic terminal/honor pung points on those winds.
  An unrelated terminal pung can still score. Seat and prevalent wind points
  remain available. Big Four Winds has a stronger exclusion.
* Award at most one of Edge, Closed and Single Wait. Last Tile (和绝张)
  needs the other three copies publicly accounted for before the winning
  tile. Count a called discard once and keep concealed kongs hidden. Robbing
  the Kong excludes Last Tile.

## 4. Fan coverage

Use the following 81 IDs across editions, with a separate ID for 明暗杠 when
scored together. Values below use the 1998 grouping. Move 双暗杠 to 8 for WMO.

| Points | Count | Fans |
| ---: | ---: | --- |
| 88 | 7 | 大四喜、大三元、绿一色、九莲宝灯、四杠、连七对、十三幺 |
| 64 | 6 | 清幺九、小四喜、小三元、字一色、四暗刻、一色双龙会 |
| 48 | 2 | 一色四同顺、一色四节高 |
| 32 | 3 | 一色四步高、三杠、混幺九 |
| 24 | 9 | 七对、七星不靠、全双刻、清一色、一色三同顺、一色三节高、全大、全中、全小 |
| 16 | 6 | 清龙、三色双龙会、一色三步高、全带五、三同刻、三暗刻 |
| 12 | 5 | 全不靠、组合龙、大于五、小于五、三风刻 |
| 8 | 9 | 花龙、推不倒、三色三同顺、三色三节高、无番和、妙手回春、海底捞月、杠上开花、抢杠和 |
| 6 | 7 | 碰碰和、混一色、三色三步高、五门齐、全求人、双暗杠、双箭刻 |
| 4 | 4 | 全带幺、不求人、双明杠、和绝张 |
| 2 | 10 | 箭刻、圈风刻、门风刻、门前清、平和、四归一、双同刻、双暗刻、暗杠、断幺 |
| 1 | 13 | 一般高、喜相逢、连六、老少副、幺九刻、明杠、缺一门、无字、边张、坎张、单钓将、自摸、花牌 |

## 5. Playing and settling a deal

* Four players, 136 ordinary tiles plus eight flowers, no dead wall.
  **Flower replacement is optional.** Before East discards, players with
  flowers privately choose Flower or Pass in dealer order. Each Flower
  exposes one tile and draws one replacement from the back. A player can
  stop after any replacement, including a draw of another flower.
  These use ordinary Flower calls and replacement picks. Each seat ends
  with the same Pass event, automatic when there is no flower to replace.
* On a later draw, a player may replace any held flower, keep it, or discard
  it like an ordinary tile. Passing never reveals the tile. A discarded
  flower cannot be claimed. When the wall is empty no replacement is offered.
  Only exposed flowers score. Bots choose to replace whenever possible.
  On the web, Auto flower starts off and can be enabled while deciding
  whether to replace an opening flower. It stays enabled across deals at
  the same table until the player turns it off.
* Distinguish a kong draw from a subsequent flower
  replacement. Only the former qualifies for 杠上开花. A final kong draw can
  also be 妙手回春.
* Use the common call system. Win outranks pung/kong, then chow. Only the next
  player may chow. Resolve simultaneous wins by seat order from the discarder.
  Allow robbing an added kong before committing it. No Riichi furiten or dora.
* Require **8 non-flower points** by default (`MinimumPoints`). If the best legal non-flower score is
  exactly zero, award Chicken Hand (8). Hands worth 1–7 cannot decline their
  points to qualify under the default minimum. Chicken Hand stays worth 8 even
  when the minimum changes. Only after qualifying add one point per flower.
* For a final score of F, all three losers pay `BasePayment` (default 8). On Ron the discarder also
  pays F. On Tsumo each loser also pays F. At F = 10 the payments are
  18/8/8 or 18/18/18. The dealer gets no multiplier. A wall draw pays zero.
* At the end of every deal, including wall draws, turn all concealed kongs
  face up. They still count as concealed for scoring. This reveal does
  not expose the remaining tiles in a non-winner’s hand.
* Advance the dealer after every deal, including a win by East or a wall draw.
  Default to four rounds of four deals. Apply tournament seat rotation between
  rounds and test the full seat schedule, including the wind used by the scorer.

### Below-minimum declarations

The player counts the hand. Ron and Tsumo offers give no indication of
whether the minimum is met. Auto win accepts every offered declaration
and incurs the same penalties as manual play. Bots count their own hands.
The server reveals the offender's hand, applies `ChonboChanges` and leaves the
player in the draw and discard rotation, unable to call or win for that deal.
An invalid Tsumo still needs a discard. An invalid Ron does not take the tile.
The deal continues until a win, an exhaustive draw or all four hands are dead.
The hand reveal applies across rulesets. Subsequent draws stay private and
the web history retains the revealed tiles.

The four changes apply to the offender, then the next, opposite and previous
players in seat order. MIL section 9.3 deducts 40 from the offender only.
The 1998 and WMO presets pay 10 to each other player. The editor offers both,
a custom vector and prevention of under-minimum declarations (empty vector).
A nonzero deduction leaves the match and creates no Riichi deposits.

## 6. Code and tests

* [Table rules and match rotation](src/Core/Rules/MCRMahjong.cpp)
* [Fan predicates and exclusions](src/Core/WinMatcher/Patterns/MCRPatterns.cpp)
  and [hand search, score selection and payments](src/Core/WinMatcher/MCRWinMatcher.cpp)
* [Bot](src/AI/MCRAI.cpp) using distance, tile connections, flushes, pairs,
  straights and mixed triple chows. It checks wins with the active rules.
  It does not yet plan specifically for knitted hands.
* [Core tests](src/Tests/MCR_tests.cpp) and
  [web preset and gameplay tests](src/Tests/FrontendWeb_tests.cpp)
* [Independent scoring comparisons and reproduction steps](tools/mcr/README.md)

## References and precedence

* [1998 rules and commentary, fan table and questions 51–59, 66, 74–75](https://sheauhaw.com/old_blogs/tools/rules/GB98-EC.pdf#page=63).
  Use the original definitions for the strict preset and record later
  interpretations separately.
* MIL MCR Supplementary Rules, Trial Version 2025, v1.0, supplied PDF,
  Appendix 1, pp. 11–12, A.1–A.14. These rulings override the 1998 defaults
  only in the MIL preset.
* [WMO multilingual Green Book, §§3.6–3.9](https://ooyamaneko.net/download/mahjong/mcr/MCR_20141120_CEJ.pdf)
  and [2021 Chinese/English edition, False Hu and Appendix 4](https://mahjongclublausanne.ch/wp-content/uploads/2024/03/Greenbook2021_Chinese-EN.pdf)
  for the modern scoring definitions and seat rotation.
* [Beyond the Green Book, §§4–5](https://ooyamaneko.net/download/mahjong/mcr/Beyond_the_Green_Book_en.pdf)
  for worked examples of reuse and kong ambiguities. Treat this as commentary.
