# Two-hand MCR · implementation plan

Working title **Two-hand MCR / 双手国标**. This is a variant under MCR in
the web lobby. Use 1998 + MIL 2025 scoring as the starting preset, with the existing
MCR pattern switches available. Ordinary MCR tables keep their current defaults.

## 1. What a player can do

Use the normal 144-tile MCR wall. Deal 27 tiles to each of two or three players
and one extra to East. Keep the existing optional opening and in-play flower
replacements. A kong counts as three toward hand size. Set-aside flowers
count as zero. An unexposed flower occupies a slot and cannot complete a hand.

Until the first win, **the two rows are a private arrangement of one pool**.
Neither row has to be ready or even the right size between actions. Any loose
tile can move to either row. A chow, pung or kong moves as a unit and retains
its type, supplier, sideways tile and concealment. An added kong upgrades the
original pung. Moving an exposure never makes it possible to break it up.

| Moment | Active tiles, counting a kong as three | Available win |
| --- | ---: | --- |
| Before the first win, between turns | 27 | Ron with 13 from the pool and the offered tile |
| After drawing | 28 | Tsumo with a complete 14 from the pool |
| Immediately after the first win | 14 | Win again now, or discard to 13 |
| After that discard | 13 | Ron with all 13 and the offered tile |
| Next draw | 14 | Tsumo with the remaining hand |

All calls use the whole active pool, even if the ingredients are in different
rows. Chow is legal from the preceding seat, including heads-up. Keep normal
MCR priorities, restrictions on the last discard, and robbing an added kong.
Only the nearest valid Ron wins. A first win has the same priority as a second.
Cap active non-flower exposures at **eight before the first win and four
after it**. A kong counts as one set. Check the combined limit when calling,
independent of the current row split. At the cap, upgrading an existing
pung is still legal if a replacement is available. Each winning hand must
individually satisfy the normal MCR shape rules.

**First win.** Commit exactly one chosen hand. Reveal and score it immediately.
The other tiles stay private, and the winner has the next decision without
another draw. On Ron, remove 13 effective tiles from 27 and take the offered
tile into the revealed hand. On Tsumo, remove 14 from 28. In either case the
remaining 14 may win immediately. Otherwise discard one from those 14.
After a first Tsumo the winner may also declare a kong or replace a flower
and draw a replacement. After a first Ron neither is allowed. The next
discard opens an ordinary reaction window, and play continues from the new
discarder. No one may reuse an exposure or tile in a completed hand.

**Second win.** Score it and end the deal immediately. When both rows can
Tsumo, the player chooses which to score first. On Ron, the hand using the
offered tile must come first. The order is strategically
important because the second award is doubled. If the wall runs out first,
finish the last legal reactions and keep all awards already earned. As in MCR,
there is no additional payment for being ready.

## 2. Winning source and scoring

Represent the winning method separately from the particular tile, if any,
that completed this hand. A real tile means the actual copy, even when another
identical copy is present.

| Declaration | Required tiles | Scoring context for this hand |
| --- | --- | --- |
| Ron | 13 plus the exact discard or robbed tile | Normal MCR Ron, with the real source |
| Tsumo using the draw | 13 plus the exact draw | Normal MCR self-draw, including eligible waits and draw bonuses |
| Tsumo leaving the draw in the other row | 14 held tiles | Self-draw without a winning tile |
| After Chow or Pung | Discard required | No Tsumo, even if a different selection is complete |
| Immediate second win | Remaining 14 | Use the original draw only if still present. Otherwise self-draw without a winning tile |

After Ron the offered tile is spent, so an immediate second win cannot also
be Ron. After a draw, the player can put the actual draw into either hand.
If it is a kong replacement, only the hand using that replacement can score
杠上开花, even if the kong itself belongs to the other hand. Preserve the
original draw context across the first win and any manual declarations.

Without a winning tile, retain 自摸 and 不求人 when eligible, subject to normal
exclusions. Suppress 边张, 坎张, 单调将, 九莲宝灯, 和绝张, 妙手回春, 杠上开花 and bonuses
requiring a discard or robbed kong. Never nominate a convenient held tile as
the winning tile. With a real tile, evaluate the wait on the selected hand
alone, using MCR's existing hypothetical fifth-copy convention.

Evaluate openness, concealed pungs, four-of-a-kind patterns, suit composition
and exclusions on the selected hand. Public information is table-wide. For
和绝张, include live public exposures and earlier revealed hands, counting
each physical tile once. A claimed discard cannot also count in the river.
Evaluate both immediate wins against what was visible when the tile arrived,
so revealing the first hand cannot retroactively create a bonus on that draw.

| Setting | Variant default | Ordinary MCR default |
| --- | ---: | ---: |
| Minimum before flowers | 12 | 8 |
| Base B | 24 | 8 per opponent |
| 无番和 · Chicken Hand | 12 | 8 |
| 七对 · Seven Pairs | 10 | 24 |

All four numbers are configurable. Keep ordinary exclusions and choose the
best legal interpretation using the configured values. A player cannot create
无番和 by omitting other patterns. The minimum applies separately to each
hand before flowers and before doubling. Freeze each score when awarded.
All flowers exposed by the first win can score again on the second. Flowers
exposed later contribute only to the second win. In manual mode a single
花牌 declaration claims all eligible flowers for that win.

Only the winner gains points, once per hand, independent of the player count
or who discarded. If X is the credited fan total including flowers, award
**B + X** for the first win and **2 × (B + X)** for the second. No opponent
loses points for a win. For example, with two exposed flowers, 12 non-flower
points followed by 16 score 38 and 84, for a total of 122. A first win by
another player does not change either multiplier.

Use East and South seats heads-up, adding West with three players. Rotate
the dealer once per deal. A round has one deal per seat. Keep all four
round winds, including North. The default match is therefore eight or
twelve deals. Use the existing MCR tie policy and no placement payments.

### Chonbo and manual scoring

* An invalid selection (wrong size, wrong source or impossible form) cannot
  be committed. In manual scoring, incompatible or nonexistent named patterns
  trigger the existing red highlights and a retry on the same locked hand.
  Neither error costs points.
* A valid shape below the minimum incurs **only a configurable point penalty**.
  Start with −40 to the declarer, zero for everyone else. This penalty is
  independent of the win multiplier. Show only the attempted hand, including
  any selected concealed kong. Keep the active pool intact, keep earlier
  awards and do not advance the win count or disqualify the player.
* A failed Ron relinquishes this player's claim. Leave the source available
  for the next claimant. Resolve any other outstanding calls in priority
  order, or finish the added kong if nobody robs it. A failed Tsumo requires
  a discard from the unchanged active pool, including after a failed immediate second win. No second attempt on the same opportunity.
  The player can win again at the next opportunity.
* In manual mode require the declaration step even on an under-minimum
  hand. Preserve the current treatment of omissions and the explicit
  **Accept Chonbo** control. The locked tile selection remains available
  even when the pattern list is empty.

## 3. How the web table should work

Show a **Two-hand MCR / 双手国标** preset with a two- or three-seat selector.
Choose humans separately and fill the remaining seats with bots. Show the
other player opposite in a two-player game, and the next and previous players
on the right and left in a three-player game. Logical seat order governs
Chow, wind scoring and call priority regardless of screen position.

An example after drawing, with both rows complete, in the Chinese UI

```text
  甲   [一万二万三万 四筒五筒六筒 七条八条九条 东东]          [碰 中中中]   14   [和]
  乙   [四万五万六万 四筒五筒六筒 四条五条六条 南南南 白]  [摸 白]          14   [和]
```

Choosing 甲 first leaves the drawn 白 available for 乙 to claim 单调将 if
eligible. Choosing 乙 first spends the draw. The immediate second win with
甲 has no winning tile. Only the first order doubles 乙's score.

* Deal into rows of 14 and 13, with East's extra tile in the separate draw
  slot beside the shorter row. Treat the last tile of East's initial deal
  as the draw until replaced or discarded. Show effective counts and keep
  the draw slot at the right edge of its row's loose tiles. Drag the drawn tile vertically
  between slots. It cannot be inserted among the loose tiles, even when a
  matching copy is already there. A row may win with 14 held tiles while the
  draw stays in the other row.
* Allow drag and drop with mouse or touch, including between turns. Auto
  Arrange sorts **within** a row and still allows changes of row. When off,
  preserve manual ordering. Keep the latest exposures leftmost within a row.
  Treat all parts of a kong as one drag target. Use a common flower strip.
  A drag never discards. Preserve row choices across draws, new exposures,
  language switches and reconnects to the same deal where possible.
* Show the offered discard or robbable tile once, outside the rows. Put
  **和** next to each row that can win with that tile. With two eligible rows,
  the player chooses one. The offered tile can be consumed only once. On a
  draw, check each row using the draw only in its assigned slot. Use **和**
  for calls, **点和** and **自摸和** for the resulting hands. Keep English
  labels available.
* A possible Ron anywhere in the pool keeps the prompt open, even with no
  eligible row. Show the source tile, an invitation to rearrange, **Pass**
  and the usual legal alternatives. Never treat an invalid layout, slow
  response, auto-arrange, or the no-exposure setting as a pass. An explicit
  pass or another committed choice relinquishes the Ron. A higher-priority
  resolution can close the prompt under the usual MCR rules.
* Provide no score hints before commitment. If Chonbo is enabled, a complete
  shape can be declared even if under the minimum. Keep manual pattern
  declaration available, including rejection highlights and the explicit
  Chonbo confirmation. Lock the hand and source on confirmation of 和.
  Corrections can change only the named patterns. Each win has its own list.
* Show the scored first hand face up with its number and award. Keep the
  active row usable and private. Give opponents one visible completed hand
  and the normal view of the remaining pool. A non-blocking detail view
  shows each win's fan breakdown. Final results list all wins in order,
  including two by the same player. The first hand stays visible if the
  second is never completed.

## 4. Engine and protocol design

### A. Share MCR rules and keep row layout local

Add a variant configuration to `MCRMahjongOptions`. Keep standard MCR at
four players. Resolve player count, deal size, scoring, match length and
penalties in one place. Use the existing `GetStartingHandSize` hook and
`NumPlayers` / `NumGamesPerSet`. Replace the fixed four-seat rotation only
for this variant. Audit the web lobby, client array iteration, bot turns,
seat offsets, result vectors and final standings for four-player assumptions.

Keep `FPlayerInfo::Hand` as the active pool. No permanent top/bottom field
is needed in the rules or in public events. Track the real draw separately
for the current decision. Keep the completed hand, its exposures, method,
source, flowers at scoring and award as an immutable win record. Share the
same state transitions in server, player and replay paths. Count completed
hands per player and reset them at the next deal.

Use a small private selection describing the loose tile occurrences, whole
exposures and use of the real draw. Resolve these references against the
current unarranged player view and turn. Check ownership, uniqueness, size,
phase and source on the server. The server supplies the Ron tile itself.
Never accept tile faces, bonus flags or computed totals from the browser.
Translate validated references to an unambiguous replay record that can also
be applied when an opponent's concealed tiles are represented by backs.

### B. Separate two different questions about a win

1. **Could any selection win?** Before passing a discard or robbable kong,
   check the pool without consulting the two rows. Return as soon as one
   legal selection exists. Apply this to added-kong robbery as well. Use
   the same test for a player's own win offer.
2. **Can this row win now?** Construct only the selected hand, attach the
   exact source when required and check it with the normal MCR matcher.
   Use the same check on final submission. Never silently substitute a
   different, higher-scoring selection.

For the first question, enumerating 14 physical positions out of 28 can
produce 40,116,600 subsets. Instead, work from tile counts. Select zero to
four complete exposures, then build a pair and the missing chows or pungs
from the available counts in canonical order. Extra tiles can remain unused.
Require the offered Ron tile to participate, including when another copy
exists in the pool. Consider draw-used and draw-unused cases separately.

Cover Seven Pairs (a quad may supply two pairs), Thirteen Orphans, Greater
and Lesser Honors and Knitted Tiles, and the six suit assignments of Knitted
Straight with their legal remainders. A regular-only shortcut would miss
legal Ron offers. Deduplicate equivalent candidates and cache the existence
result for the current pool and source. For selection legality, stop at a
valid shape with Chonbo enabled. Where below-minimum wins are prohibited,
continue to a qualifying score. Never cap the legal search by time or by
the number of candidates. The second hand needs only a normal hand check.

Use variant-specific win call handling alongside the existing `Ron` and
`Tsumo` handlers, which currently check one whole hand. Keep their ordinary
event contracts intact. Offer one opportunity per method, not thousands of
concrete actions. Send a private, read-only row check after a drop, tagged
with the current turn and layout revision. Return eligibility only. Ignore
stale replies. Row checks cannot consume a turn, extend a resolved prompt,
announce a call or alter the transcript. Discard and exposure choices still
refer to pool positions, independent of visual order.

### C. Score the chosen hand through the MCR matcher

Give `MCRWinMatcher` a scoring context containing the selected `FHand`,
method, optional actual winning tile, original event index and public
visibility at that moment. Today several paths reconstruct the whole hand
or infer self-draw from the last transcript event. Both fail after a first win. Use the context for automatic scoring, manual declarations,
rejected-pattern diagnosis, bot choices, and result reconstruction. Do not
fabricate a pick or add a tile to the wall history.

Keep MCR's decomposition and pattern compatibility code. Make the values
of 无番和 and 七对 come from a shared configuration in the pattern matcher,
automatic fallback, manual fallback and sorted declaration menu. Check the
minimum before adding flowers. The scoring function returns a vector of
the actual table size with only the winner's entry increased for a win.

### D. Commit exactly one hand and continue correctly

Resolve competing claims using the existing priority and pending-win
mechanism. Hold each selection privately until its turn. A proposed or
preempted win must not reveal the private pool or its allocation. If a nearer
claim incurs Chonbo, check the next eligible claim on the same source.
Keep lower-priority responses pending until a valid win is settled or all
win claims fail. Respect an explicit pass even if a later message repeats
the same source. Never auto-pass a possible Ron to speed up play.

For a penalty, use a partial reveal of the locked selection. The ordinary
`PlayerChonbo` calls `RevealHand`, which would expose the entire pool and
replace an observer's copy of the active hand. Show the attempted tiles in
the penalty record without transferring them. A failed Ron does not take
the source. Keep the original exposure and river references so that a tile
cannot be counted twice for 和绝张.

On success, snapshot only the selected hand for scoring and display. Publish
the selected faces and exposure identities, including concealed kongs in
that hand. Remove them from the live pool, preserving shared flowers. Mark
the Ron discard taken, or cancel the robbed kong, exactly once. Concealed
kongs remaining in play stay hidden until their normal reveal. Use stable
exposure identity when reconciling later reveals because moving a kong into
a completed hand changes the live exposure indices.

The shared `Win` path currently snapshots a whole game, can mark the winner
skipped and cancels the player prompt. Add a narrow continuation path for
this variant. After the first win, clear resolved calls, keep the winner
active, suppress automatic draws, and issue a fresh decision for the
remaining 14. After the second, finish the deal exactly once. Reconnect and
replay must restore the same decision, source, scores and public reveals.

## 5. Implementation sequence and acceptance tests

1. **Rules and scoring.** Add the preset, player count, rotation, configurable
   fan values and selected-hand scoring. Use the same hand with an actual
   winning tile and without one. Check identical copies split across rows,
   different-row kongs, a replacement that is also the last draw, and
   concealment when the unselected row is open. Test a 10-point 七对 Ron
   with only one extra point and several flowers against the 12-point minimum.
   Verify 无番和 qualifies at 12 and cannot be manufactured by underclaiming.
2. **Search and turn flow.** Compare the fast existence check with a slow
   exhaustive selection oracle on small or exposure-heavy pools. Generate
   full pools with known winning selections, including every special form.
   Measure time on dense, ambiguous and losing pools. Test Chow with two
   players, calls spanning rows, eight exposures followed by a legal upgrade
   or a rejected ninth set, competing Rons, robbing a kong, a first
   Ron followed by a discard that another player wins on, a failed Ron
   followed by another player's valid Ron or Pung, a failed immediate
   second win followed by a forced discard and a later valid win, an immediate
   double win in either order, final-wall play and a deal with several first
   wins but no second win.
3. **Events and visibility.** Replay each fixture from the server and every
   seat. Assert tile conservation, correct next decision, unchanged opponent
   scores and no private tiles in pending calls or public snapshots. Check
   malformed selections, repeated indices, stale submissions and reconnects
   during rearrangement, manual scoring and the immediate second decision.
4. **Bots and web play.** Provide a legal bot for mixed tables. Reuse the
   exact candidate checks, prefer an immediate double win and compare both
   award orders. Otherwise weigh a first win against the quality of the
   remainder. Use a bounded set of promising row splits for discard strategy.
   Reuse ordinary MCR evaluation only on hand-sized inputs, with player-count
   assumptions removed. Strategy estimates must never prune human Ron offers.
5. **Browser and regression checks.** Exercise both languages at desktop and
   phone widths with mouse and touch. Confirm two valid buttons, no valid
   row despite a possible Ron, switching the draw between rows, moving a
   whole added kong, passing, stale previews, manual correction, partial reveal
   and double-win results. Run complete seeded bot matches at both seat counts
   and the existing suite for all rule families.

## 6. Defaults

* Use the working name and 1998 + MIL 2025 preset above. Keep the existing
  optional flower replacement, call announcements and manual scoring
  switches. Show first-win awards immediately.
* Start with the −40 Chonbo penalty above. Count public tiles for 和绝张 at
  the source event, before either hand of an immediate double win is revealed.
* Pause automatic win while the player has two active hands. Choosing a row
  can change both the remaining hand and the eventual award. Likewise,
  never automatically trigger the immediate second win in place of the
  player's decision. Restore ordinary auto-win behavior after the first
  post-win discard.
* Target the shared C++ engine, replay, bots and web frontend first. A
  two-hand match cannot be created or joined through the CLI.
