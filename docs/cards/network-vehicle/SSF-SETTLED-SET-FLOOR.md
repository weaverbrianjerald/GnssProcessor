# SSF: the settled set's floor of four satellites

**STATUS**

- **id:** SSF
- **topic:** network-vehicle
- **status:** open
- **summary:** Pre-registered 2026-12-21 on the managing session's order after card
  [PCE](PCE-APRIORI-PRODUCT-CHANGE.md), section 13. The network marks a constellation's phase biases as integer only
  while at least four of its satellites are tied to each other through held integers (`kRingFixSettledMinSats`). In a
  regional network few satellites are up: on Oregon's day 316 four Galileo satellites were left, one could not be held,
  and the three others, tied to each other, lost the mark with it for 46 minutes. The card counts how often this
  happens on the kept runs, reads what the users lose, and states what would falsify the floor as the cause. Desk only,
  no code.
- **dates:** 2026-12-21 (pre-registration, before any count).
- **code (read only):** `ringFixLargestSettledSet` (`src/core/network/ar/RingFix.cpp`), its caller
  `networkRingFixDecideSettled` (`src/core/network/ar/RingFixDecide.cpp`), the constant in
  `include/network/ar/RingFix.hpp`, the steps of an unmarked satellite in `products/NetworkProductEmitter`.
- **run dirs (read only):** listed in `D:/GnssProcessorSupport/gates/settled_floor_2026-12-21/inventory.txt`; tools and
  tables in the same folder.
- **source:** the managing session's orders of 2026-12-21; the integration session's reading of card PCE, section 13.

**Outcome.** Open: pre-registered, nothing counted yet.

## 1. Where the four comes from

Card NRF, [part 7](../../refound/NRF_network_ring_fixing_2026-11-14_part7.md), section 58 (2026-11-16) compares two rules for the
integer mark: the satellites tied to the network's datum receiver, and the largest set of satellites tied to each other. It
then proposes the second "once it holds at least 4 satellites", with a lead of 2 before another set may replace the marked
one. [Part 8](../../refound/NRF_network_ring_fixing_2026-11-14_part8.md), section 61, builds it so.

- **No reason and no measurement for the number is on record.** The passage next to it counts changes of the largest set: all
  fall in the first half hour, while that set holds 4 to 8 satellites. A floor under those sizes would not prevent them.
- **The beds were worldwide networks,** with 20 satellites and more of each constellation tied after the first hour. No
  regional network existed then, so the floor was never tested where few satellites are up.
- **It is a constant, not a key.** Rule "largest" and its wait of ten emissions are armed in the reference files.

## 2. What the floor does

At each epoch the held links of one constellation, and the tree edges that entered the tree as held links, join
receivers and satellites into pieces. The piece with the most satellites is the tied set. If it has three satellites or
fewer, no satellite of the constellation is marked. Three consequences follow from the code:

1. **The whole constellation goes, not the missing satellite.** Three satellites tied to each other have two exact
   between-satellite integers. The floor discards them.
2. **Every unmarked satellite steps its phase counter at each emission.** A user that reads the counter starts those
   ambiguities again every 30 seconds, so it cannot carry a float through the spell.
3. **The return takes longer than the cause.** The wait counts from zero for all satellites once the set reaches four again:
   the mark comes back ten emissions later, five minutes at 30 seconds.

## 3. Definitions for the count

All per epoch and constellation, from `network_chain_edges.csv`, `network_ring_fix.csv` and `products.txt`:

- **view:** the satellites in the tree of the family's first signal;
- **tied set:** the size of the largest piece, recomputed by the engine's rule without the floor;
- **marked:** the satellites whose phase bias carries the integer mark in the product;
- **the floor acts:** none is marked although the tied set holds 2 or 3 satellites, after the constellation's first mark
  of the run (the start of a network is counted apart);
- **the wait's tail:** none is marked although the tied set holds 4 or more, directly after such an epoch;
- **exposed:** the view holds four satellites or fewer, so that one unheld satellite is enough;
- **exposed and one unheld:** exposed, and the tied set is smaller than the view.

Check of the recomputation: the marked set must equal the recomputed one, with floor, lead and wait, at every epoch of a run.

Runs: the 18 networks of record (`runs_rr17`, GPS + Galileo and GPS only, eight 2026 days and the simulator) and every kept 24-hour
network of Oregon's 2026 days 316 and 318. Runs of one lineage share their observations, so days, not runs, are the
independent cases; the runs show how much the held set varies on the same sky.

## 4. Known before the count

From card PCE, section 13, and its tables, on day 316 with broadcast clocks. Key off: Galileo is never without a mark after 00:29:30.
Key on: none marked from 02:59:30 to 03:45:30. GPS keeps its mark in both. The seven users that start at 03:00:00 have
their first lasting hold after 15.0 minutes (median, key off) and 49.0 (key on); six other start hours move by 2.5
minutes at most.

One thing in those tables does not fit the floor as the only cause: three of the seven users hold before Galileo's mark
returns (32.0, 32.5 and 40.0 minutes), and two hold long after it (146 minutes, and never in three hours).

## 5. Forecast (written before any count)

| quantity | forecast | confidence |
|---|---|---|
| tied set in the 46 minutes of day 316, key on | 3 (E23, E31, E33) at every epoch until E16 is held; the last ten epochs are the wait | likely |
| networks of record, after the first mark | the floor never acts; the smallest view is 20 or more for Galileo, 25 or more for GPS | likely |
| Oregon, Galileo exposed | 1 to 5 % of the epochs of day 316, the same in every run; day 318 between 0 and 5 % | a guess |
| Oregon, GPS exposed | never | likely |
| Oregon, the floor acts, day 316 | in the key-on run and in a third or fewer of the other 24-hour runs, for 20 to 60 minutes a time | a guess |
| Oregon, the floor acts, day 318 | in a third or fewer of the runs | a guess |
| a user that starts inside a spell | its first lasting hold comes later than in a run without the spell; it rests on GPS alone until the mark returns | likely |
| a user already fixed when a spell starts | it loses its Galileo integers and keeps its GPS ones; its position moves by less than 1 cm (median) | a guess |

## 6. What would falsify "the floor is the cause"

**At the network.** (a) The recomputed tied set holds fewer than three satellites in most of the 46 minutes: then the held
integers were missing and the floor discarded nothing. (b) The marked set differs from the recomputed one: then something else lowers the
mark.

**At the user.** (c) The replay test: a copy of the key-on product in which the tied satellites keep their mark and their
counter through the spell, and nothing else changes, replayed by the same seven users. If their first lasting hold stays near 49
minutes, the floor is not what they lose. Forecast: 20 minutes or less in the median. The control copy keeps the mark on all four, E26 included, and must
not be better by more than the between-copy spread. The test needs 14 user runs of about ten seconds and no code; it is stated here and not run, because the
order is desk only.

(d) Without a run: if users that start inside a spell are as late in runs whose Galileo keeps its mark at that hour, the
delay belongs to the hour.

## 7. What this card does not decide

Whether the floor should be 3, 2 or a test of another kind. A smaller floor marks smaller pieces at the start of a network,
where section 58 saw the largest set change its identity, so any new value is to be read at the start as well. No code
and no key is written here.
