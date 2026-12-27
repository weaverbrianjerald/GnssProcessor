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
  happens on the kept runs, reads what the users lose, and tests the floor as the cause with 21 user replays (section 10).
  No code.
- **dates:** 2026-12-21 (pre-registration, before any count, commit 5d87316; results of the same day in section 8); 2026-12-22 (the 21 replays, section 10).
- **code (read only):** `ringFixLargestSettledSet` (`src/core/network/ar/RingFix.cpp`), its caller
  `networkRingFixDecideSettled` (`src/core/network/ar/RingFixDecide.cpp`), the constant in
  `include/network/ar/RingFix.hpp`, the steps of an unmarked satellite in `products/NetworkProductEmitter`.
- **run dirs (read only):** listed in `D:/GnssProcessorSupport/gates/settled_floor_2026-12-21/inventory.txt`; tools and
  tables in the same folder.
- **source:** the managing session's orders of 2026-12-21; the integration session's reading of card PCE, section 13.

**Outcome.** Open. The four has no recorded reason. On the networks of record it never acts. On Oregon it takes the mark from
all of Galileo in 4 of 25 runs of day 316 and 5 of 8 of day 318, for 8 to 56 minutes, never from GPS. In every such spell
three satellites stayed tied to each other for nearly the whole time. A user cannot hold Galileo until the mark returns: a fixed
user keeps its GPS integers and stays near 2 cm; a user that starts inside the spell waits 49 to 110 minutes against 6.5 to 15. The replays name
the floor as the cause of that delay: with the mark kept and the phase counters still, the median first lasting hold falls from 49.0 to 18.5
minutes. Two thirds of the gain come from the counters alone, which step at every unmarked emission. Three of seven sites keep a delay of
another cause.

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

## 8. Results (2026-12-21)

Tables in the gate folder: `count_record.txt`, `count_oregon.txt`, `summary.txt`, `users_316_03.txt`, `users_hours_316.txt`,
`users_hours_318.txt`, `users_318_inflight.txt`. The recomputed marks equal the product's at every epoch of every run read
(107 rows of run and constellation, none differs), so the floor, the lead and the wait explain every loss of marks counted here.

### 8.1 How often

After a constellation's first mark; `exposed` is a view of four satellites or fewer.

| networks | rows | exposed | exposed and one or more unheld | rows that lose every mark | epochs lost, per row |
|---|---|---|---|---|---|
| of record, Galileo | 9 | 0 | 0 | 0 | |
| of record, GPS | 18 | 0 | 0 | 0 | |
| Oregon day 316, Galileo | 25 | 725 of 70,546 (1.03 %) | 93, in 4 rows | 4 | 16, 93, 98, 112 |
| Oregon day 318, Galileo | 8 | 64 of 22,583 (0.28 %) | 40, in 5 rows | 5 | 74, 74, 74, 74, 93 |
| Oregon both days, GPS | 47 | 0 | 0 | 0 | |

The smallest view is 24 satellites for Galileo and 30 for GPS on the networks of record, 4 and 6 on Oregon. Several of the 25 rows of
day 316 are repeats of one configuration, so the shares of rows are no probabilities. The sky gives each day one exposed window:
02:59:30 to 03:13:30 on day 316, 04:53:00 to 04:56:30 on day 318.

### 8.2 The spells

| network | spell | tied | unheld |
|---|---|---|---|
| PCE_LP6, day 316 | 02:59:30 to 03:45:30 | E23 E31 E33 | E26, then E16 and E12 as they rise |
| LAPa, day 316 | 02:59:30 to 03:48:00 | E23 E26 E33 | E31, then E16 and E12 |
| LAs, day 316 | 02:49:30 to 03:45:00 | three at most epochs, one for 3 minutes | E31 and others |
| LAr, day 316 | 02:59:30 to 03:07:00 | E26 E31 E33 | E23 |
| LAm, LE8, LN8, LP8, LV8, day 318 | 04:53:00 to 05:29:30 | E02 E34 E36 | E30, then E15 and E27 |
| LP8, day 318, a second one | 07:27:00 to 07:36:30 | E15 E27 E34 | E05 E09 E30 |

- **The exposed window is short, the spell is long.** The view is back at five after 4 to 15 minutes. The set reaches four only
  when the next rising satellite is held: 26 to 30 minutes after it enters the tree (E16, E15). Then come the five minutes of the wait.
- **The second spell of LP8 starts with six satellites in view and three unheld.** Few satellites are not the only way in.
- **The unheld satellite differs between networks of the same day** (E26, E31, E23), so the event is not one satellite's fault.
- **Broadcast clocks are not needed.** LAPa runs on precise clocks, without the clock tie.

### 8.3 What a floor of three would have marked

Same rule, lead and wait, recomputed: marks at every epoch of the spells of PCE_LP6, LAPa, LAr and all five networks of day 318, and at 96 of 112
of LAs. Elsewhere the number of marked satellites changes at 9 epochs of all rows. At the start of a run the first mark comes up to 12.5
minutes earlier (median 0.5 to 4.8 by group), in one row 0.5 later. This is a desk reading of the marks alone: whether those satellites' integers are
right is not read, and the network's own use of the settled set (re-attachment) could change with it.

### 8.4 What users lose: already fixed when the spell starts

Day 318, network LAm, seven users that started at 03:00. Five were fixed; P381 and TDLS had not fixed in the 113 minutes before.

- All Galileo satellites leave the held set at the first epoch of the spell, at every user that held any. They return 1.5 to
  4.5 minutes after the mark does; CABL, which held none before the spell, gains its first after 13.5.
- The GPS integers stay: every one of the five keeps a hold through all 74 epochs.
- 3D error, median of the five: 1.0 cm in the half hour before, 1.6 in the spell, 1.4 in the half hour after. The same five on OGE, which has no
  spell: 0.9, 1.2, 1.4.
- One epoch, 05:05:00, stands out at three users: COND 12.5 cm, UKIA 11.8, MCSO 9.0. The first two are the only held epochs over
  10 cm of that row's 49 starts (`gates/live_apriori_2026-12-17/LIVE_APRIORI_SPEC_2.md`, section 12.15). They fall in the spell; what moves that one epoch is not read.

### 8.5 What users lose: starting inside the spell

Day 316, start 03:00, seven users, minutes to the first lasting hold (median; users that never hold in three hours).

| network | spell | 03:00 | the six other starts |
|---|---|---|---|
| LP6 | none | 15.0 (0) | 7.5 to 13.0 (0) |
| LAm, LAa, LN6, LV6 | none | 8.0 each (0) | 7.5 to 11.0 (0) |
| OGE | none | 6.5 (0) | 7.0 to 10.5 (0) |
| PCE_LP6 | 46 min | 49.0 (1) | 8.0 to 10.5 (0) |
| LAPa | 49 min | 110.0 (3) | 7.0 to 10.5 (0) |
| OGP, GPS only | no Galileo | 28.0 (0) | 26.0 to 85.0 (0) |

LAs and LAr are left out: their users are late at most other starts (LAs) or hardly ever fix (LAr), so their networks have a fault of their own.

- **No Galileo hold before the mark returns:** none of the 14 users of PCE_LP6 and LAPa. The first come 1.5 minutes after it
  (COND, MCSO, OAKR of PCE_LP6). Without a spell the first Galileo hold comes with the first hold of all.
- **GPS alone carries three of the 14** (COND 32.0, MCSO 32.5, OAKR 40.0 minutes).
- **The delay outlasts the spell.** Four of the 14 never hold (TDLS on both, P381 and UKIA of LAPa), and P381 of PCE_LP6 holds
  after 146 minutes. At TDLS and P381 of PCE_LP6 the refused pairs named after the return are mostly GPS pairs (G12, G13, G25 against G11; G21 against
  G13).
- **They do worse than users with no Galileo at all** (row OGca on network OGP: 28.0 minutes, none without a hold). That comparison crosses
  networks (OGP is GPS only, on precise clocks with the clock tie), so it is a sign, not a proof, that more is lost than Galileo's integers.

### 8.6 The forecast

| forecast | result |
|---|---|
| tied set of 3 until E16 is held, last ten epochs the wait | met |
| record: never acts, view 20 and 25 or more | met |
| Galileo exposed 1 to 5 % on day 316, 0 to 5 % on 318 | met, at the low end (1.03 and 0.28 %) |
| GPS exposed never | met |
| day 316: a third or fewer of the other runs, 20 to 60 minutes | met in number (3 of 24); LAr's 8 minutes are shorter |
| day 318: a third or fewer of the runs | **not met: 5 of 8** |
| start inside a spell: later, GPS alone until the return | met for PCE_LP6 and LAPa |
| fixed user: keeps GPS, moves under 1 cm (median) | met (0.6 cm); the single epoch of 9 to 12.5 cm was not foreseen |

## 9. Is the floor the cause

- **Of the lost mark: yes.** Falsifiers (a) and (b) of section 6 did not occur.
- **Of the missing Galileo holds: yes.** The user's gate reads the mark, and all 14 users wait for it.
- **Of the whole delay: not shown.** Two readings stand against it: six of 14 users first hold an hour or more after the return or never, and
  GPS-only users do better. Falsifier (d) points the same way for two sites: P381 and TDLS also never hold from 03:00 on day 318, where no
  spell stands at their start.

What could add to the delay is the phase counter that steps at every unmarked emission: a user starts its Galileo ambiguities again every
30 seconds, where a GPS-only user has none. The replay test of section 6 (c) is therefore widened to separate the two. Copies of the
PCE_LP6 product, changed from 02:59:30 to 03:45:30 only, for E23, E31 and E33:

1. unchanged (must reproduce the 49.0 minutes);
2. counters held still, marks left down;
3. counters held still, marks up.

Reading: if copy 3 brings the median to 20 minutes or less, the floor is the cause of the delay. If copy 2 already does most of it, the
restart is what costs, not the missing mark. If copy 3 stays above 35 minutes, the floor is not the cause and the delay lies in
the GPS side of that product. Cost: 21 user runs, no build, no network run. Not run here: the order is desk only.

A value other than four is not proposed before that test. If the test names the floor, the next step is a key for the
number, default four, read on both Oregon days and on the first hour of the networks of record.

## 10. The 21 replays (2026-12-22): the floor is the cause, mostly through the stepping counter

Forecast frozen before the copies were made: `SSF_REPLAYS_FORECAST.md`; makers and reader `ssf_make.py`, `ssf_read.py`; output `out_ssf_read.txt`. Runs: `D:/GnssProcessorSupport/runs_ssf/`, seven sites, day 316 of 2026 from
03:00:00 for three hours, engine m1221r50, every exit code 0. The copies differ from the product of PCE_LP6 only for E23, E31 and E33 from 02:59:30 to 03:45:30.

First lasting hold in minutes (180 = never):

| site | run of record | copy 1: unchanged | copy 2: counters still, marks down | copy 3: counters still, marks up |
|---|---|---|---|---|
| CABL | 57.0 | 57.0 | 44.5 | 38.0 |
| COND | 32.0 | 32.0 | 20.0 | 13.0 |
| MCSO | 32.5 | 32.5 | 20.0 | 13.5 |
| OAKR | 40.0 | 40.0 | 20.0 | 13.5 |
| P381 | 146.0 | 146.0 | 29.0 | 18.5 |
| TDLS | 180.0 | 180.0 | 180.0 | 180.0 |
| UKIA | 49.0 | 49.0 | 40.0 | 41.5 |
| **median** | **49.0** | **49.0** | **29.0** | **18.5** |
| forecast | | 49.0 | 25 to 40 | 20 or less |

**By the reading fixed in section 9, both of its first two lines are met.** Copy 3 is under 20 minutes: the floor is the cause of the delay. Copy 2 already gives 20.0 of the 30.5 minutes: most of the cost is the restart of the
Galileo ambiguities at every emission, not the missing mark. Both follow from the floor, since a satellite steps because it is unmarked. Six sites hold earlier on copy 3 and one is unchanged (sign test, one-sided: 1 in 64).

**Not explained by the floor:** TDLS never holds on any copy, and CABL and UKIA still need 38 and 41.5 minutes with the mark kept, against 13 to 18.5 at the other four.

| other forecasts | result |
|---|---|
| copy 1 equal to the run of record | met: the trace equal byte for byte at 7 of 7 |
| first Galileo hold not before 46.0 minutes on copies 1 and 2; with the first hold of all on copy 3 | met: 47.0 at the earliest; the same minute at every site |
| P381 and TDLS hold within three hours on copy 3 (a guess) | P381 yes, 18.5; **TDLS no** |
| settled 3D within 5 mm between the copies at the sites that hold on all | met at four; **not at CABL** (1.1 to 1.7 cm) **nor at P381** (6.7 to 1.2 cm, better) |

**Two remedies, neither built.**

1. A key for the number, default four, as section 9 names it. The replays show only that three satellites would have served these seven users in this one spell. They do not show that a set of three is safe elsewhere: with three satellites a
   wrong integer among them has fewer others to contradict it.
2. The step at every emission leaves out satellites that are still tied to each other. The reason on record for the step is honesty: the level of a satellite that is not tied is not continuous (ledger, `network.ring_fix.unsettled_steps`). The three
   satellites of this spell stayed tied; they lost the mark for their number alone. The mark keeps its four, and this gives the larger part of the gain here.

One day, one region, one spell. The second is proposed first, since it does not change which integers a user may trust.
