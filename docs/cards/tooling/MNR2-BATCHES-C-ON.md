# MNR2: the monolith refactor from batch C on (continuation of card MNR)

**STATUS**

- **id:** MNR2
- **topic:** tooling
- **status:** open
- **summary:** Continuation of card [MNR](MNR-NEW-MONOLITHS.md) at the 60 KB bar, from batch C on: the live user, the stop request, the
  byte sources and the station coordinates in files of their own (C); one owner for equal helpers (D); the long functions by steps
  (E); the run state of eight engine features as structs (F); the real-time engine's header (G); the comments of three network
  folders brought in line with the code. No key and no default changes, and no
  printed text or number but for two corner cases of batches E and F (section "batch E") and five run-end lines (last section). The rules,
  the survey and the ranking stay in card MNR.
- **dates:** 2026-12-21 (batches C and D: code, proofs, syntax check), 2026-12-22 (batches E, F and G: the same; C and D built in round 50c, E and F in round 50d, G in round 50e; the comments)
- **knobs / posture:** none. No configuration key, no ledger row, no reference file changes.
- **code (batch C):** branch `refactor/live-user-files-2026-12-21`, worktree `D:/GnssProcessorSupport/worktrees/refactor_cd`, cut from
  batch B's tip `36dde83`.
- **code (batch D):** branch `refactor/shared-helpers-2026-12-21`, the same worktree, on batch C.
- **code (batch E):** branch `refactor/long-functions-2026-12-21`, the same worktree, on batch D with `int` `4e04914` merged in.
- **code (batch F):** branch `refactor/run-state-structs-2026-12-21`, the same worktree, on batch E.
- **code (batch G):** branch `refactor/engine-header-2026-12-22`, worktree `D:/GnssProcessorSupport/worktrees/refactor_g`, on batch F.
- **code (the comments):** branches `refactor/comment-words-2026-12-22`, `refactor/entity-descriptions-2026-12-22` (both on `1992665`) and
  `refactor/comment-words-engine-2026-12-22` (on round 50e), worktrees `refactor_g`, `refactor_cd` and `pppmodel_split`.
- **code (the stations' first-epoch lines, five run-end lines):** branch `net/station-lines-in-order-2026-12-22`, on round 50e (`65fc056`), worktree `refactor_cd`.
- **run dirs:** `D:/GnssProcessorSupport/runs_setup6_*` (batch B), `runs_state2_*` (batches C and D), `runs_userEF_*` (fourteen arms for the
  round that takes batches E and F). Scripts, tables and logs: `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/`, a folder a batch.
- **source:** the managing session's orders of 2026-12-21 on batches B to F (card MNR, "the managing session's rulings"), and its
  order of the same evening on batches C and D.

**Outcome.** Batch C is committed with its proofs and was built in round 50c: `ApplicationRealtime.cpp` goes from 1,124 to 554 lines and
`StationInfoFile.cpp` from 1,238 to 913, and four concepts stand in files of their own. Batch D is committed with its proofs and was
built in round 50c: 24 copies of helpers and ten literals go, and their users name one owner. Both enter the integration branch after batch B,
in round 50c. Batch E, built in round 50d: twelve long functions are spines of named steps, the longest from
918 lines to 80, and four more share a helper. Batch F, built in round 50d: 59 members of the engine stand in eight structs, each in its feature's header. Batch G, built in round 50e:
`RealTimeEngine.hpp` goes from 2,750 to 1,943 lines and shows the steps of an epoch in their order. The comments of `network/state`, `network/driver`
and `network/solve` name no card any more; readers found 633 statements in them that the code contradicts, and 632 are mended (not merged yet).

> Results are appended TO THIS FILE, below the text, under dated headings.

---

## 2026-12-21 (evening): batch C, four concepts of the streaming runs and the station files

Branch d's `8ded847` to `df0d5b0`, laid on batch B's tip one by one. `4e63450` names the new files in three headers and waits:
`Application.hpp` among them has another writer.

| commit | class | content | proof |
|---|---|---|---|
| `94576a4` | move, change of scope | `trimCopy` goes to `products/TextTrim.hpp`: the next commit puts its two callers into two files | body equal |
| `469f8a8` | move | `StationCoordinates.cpp`: a station's coordinate at an epoch, out of `StationInfoFile.cpp` | 8 functions moved, all equal |
| `6d9b0c1` | move, change of scope | `StopRequest`: the stop flag of the streaming runs and its handler, out of `ApplicationRealtime.cpp` | 4 bodies equal; two functions and the flag are external now |
| `609bb84` | move, change of scope | `RealtimeStream`: the byte sources and the frame pump, out of the same file | 11 bodies equal, external now |
| `df06bd3` | move | `ApplicationClosedLoopLive.cpp`: the live user, out of the same file | 1 function (269 lines) equal |
| `c467032` | cut | `openAuxRtcmStream` was a template with one possible type; it is a plain function | equal once the template line goes and the type is written (`cut_C_proof.txt`) |
| `cf436d1` | comments, includes | banners and includes of the two streaming runs | equal with comments set aside |
| `537b45d` | comments | two banner lines held the byte 0x97, a Windows-1252 dash, which the compiler reported (C4828) | equal with comments set aside |
| `76ce0d4` | comments | the stop flag's header names everything that sets it | equal with comments set aside |
| `364266e` | pages, comments | three texts that named the old files name the new ones | no code |

The first form of the batch did not compile: branch d had never been compiled, the move tool compares text and not names, and
`trimCopy` had stayed behind. The syntax check found it, and `94576a4` was put in front. Every commit is now checked by itself.

Over the whole batch 1,728 of the 1,730 code lines of the two old files stand once each in the new set. The other two are the
template's head and its parameter line.

**The independent check.** Seven agents checked batches C and D together, on the first form of the commits; the patches are the same.
Five readers took one part each and were told to refute that the behaviour is the same. One more tried to refute their findings, and one
looked for what they had not examined. None found a change of behaviour. For batch C: the 227 string literals and the 69 log calls are
equal in text, level and order. The stop flag is still one object, set, cleared and read at the same places. No name binds to anything
else. `windows.h`, which only `StopRequest.cpp` includes now, has no macro that the other code uses. Two readers found the missing
`trimCopy` on their own, and noted that a unity build would have hidden it. The other findings are comments and pages that the moves had
made untrue. `76ce0d4` and `364266e` correct them, but for three headers that wait with `4e63450`.

| check | result | record under `batchCD/` |
|---|---|---|
| each commit is branch d's patch (the first move with one include more) | yes | `take_over_C.txt` |
| syntax check of each commit by itself, no precompiled header, one slot | all pass | `syntax_each.txt` |
| epoch lint, run-state check over the whole struct, configuration dump check, after each commit | all pass | `lints.txt`, `lints_2.txt` |

**Not done.** Not built, not linked, not run. The live user and the byte sources are reached by the SBF arms and the live arm `cl26`;
the station coordinates by every run with a station file.

## 2026-12-21 (evening): batch D, one owner for equal helpers

Branch d's `5532f72` to `7659f7e`, laid on batch C one by one, `d48ec5c` among them (released by the managing session on
2026-12-21).

| commit | what | copies that go | owner |
|---|---|---|---|
| `b1da73a` | the median that takes the upper middle value | `RingFixPostfit.cpp`, `PostFitCode.cpp`, `PostFitSlip.cpp`, `Vcf.cpp` | `medianCopy`, `network/qc/RobustStats.hpp` |
| `45bf40f` | the median that takes the mean of the two middle values | `PhaseFrameHold.cpp`, `DatumHold.cpp`, `MarkKeep.cpp`, `UnsettledFloat.cpp` | `RobustStats::median`, `math/RobustStats.hpp` |
| `ba9c6b5` | the speed of light | ten literals in nine files | `Constants::SPEED_OF_LIGHT` |
| `c7a0487` | a saved state's line, field parsers, time stamp and file replacement | they move out of `NetworkStateSnapshot.cpp` | new: `products/StateText` |
| `70a80c9` | the same for the user filter's state file | `RtStateSnapshot.cpp` | `products/StateText` |
| `e965885` | the same for the state blocks of the emitter and of the carried covariance | `NetworkProductEmitter.cpp`, `InvariantCarryDriver.cpp` | `products/StateText` |
| `8cbf794` | the run timers' accumulator | `SignalRoster.cpp`, `InvariantCarryDriver.cpp`, `LedgerEmit.cpp`, `NormalEquations.cpp` | new: `network/driver/ScopedAccum.hpp` |
| `8a22216` | the includes that went with the parsers | | |
| `87603cf` | comments: who uses the shared helpers, what the parsers accept | | |

**The proof** (`batchCD/one_owner_proof.py`). Each changed file, with its copies taken out and its calls renamed by the declared
rules, equals the new file token for token. In three files something is left over, and was read: the using-declarations, the time
stamp that is passed on to the new owner, and the two calls of the shared file replacement. The copied parsers equal the owner's
token for token. The medians and three of the four timers are other words for the same operations. A median differs from its copy
for an empty sample only, and each of the 17 calls has a guard or a filling that rules it out. As a control, 161 faults were put
into the new files one at a time (a name, a number, a sign or a word changed, or a statement dropped); the proof reported every
one.

**The independent check.** The same seven agents; none found a change of behaviour here either. The critic ran both versions of
every removed helper from their source text: 48,000 medians, 32,060 split lines, 159,900 parsed fields and 1,024 file replacements with
planned failures. They differ for an empty median sample only. In the objects of existing Release builds the removed copies of each
parser are the same machine code. Each of the 168 calls of a splitter or parser names the right one and acts on failure as before. The
findings were comments of the batch's own that claimed too much; `87603cf` corrects them.

**Left as they are.** The emitter keeps its integer parser: it refuses a value outside `int`, which the shared one would accept and
wrap. `SlipQc.cpp` keeps four literals of the speed of light while another line edits it, and `ModelGeometry.cpp` one, in metres per
millisecond. The check found more equal copies, for a later batch: the line splitter of `ChainMemory.cpp` and `StationMemory.cpp`, the
time stamp in `RunTraces.cpp` and the file replacement in `RxSatCodeBiasStore.cpp`.

The syntax check of each commit by itself and the three lints after each pass (`syntax_each.txt`, `lints.txt`, `lints_2.txt`). **Not
built, not linked, not run.** None of the 47 equality runs reads or writes a state file; the unit suite does, in thirty test files. A
short pair of runs, one that writes a state and one that starts from it, is prepared (`setup_arms/make_arms.py`, `state`).

## 2026-12-22: batches B, C and D at run time (round 50c)

Built in round 50c. Engine `gnss_processor_m1221r50c.exe` (sha256[:16] 5d2307984133e08d), a unity Release of the round's tip `75c9a70`,
against round 50b's engine (c6816564b4b96742).

| read | result | record |
|---|---|---|
| the round's equality, 47 runs | 0 differ, no line added | `gates/merge_r50c/check.log` |
| the three SBF arms | equal | `gates/merge_r50c/check_sbf.txt` |
| 15 setup arms (batch B) | 0 differ | `setup_arms/check_r50c.txt` |
| a network that writes its state, and one that starts from it (batch D) | 0 of 2 differ; the state files equal line for line but for the time of writing; 278 carries restored | `state_live/check.txt` |
| the live user at COVL, three hours (batch C) | equal, 360 epochs | the same file |

The last two rows fill gaps: no equality run of a round touches a state file, and no planned arm enters `runClosedLoopLive`. Batch C's
section is wrong on the second point: the SBF arms reach the byte sources, not the live user, and `cl26` is a replay user and reaches
neither. The managing session ordered both runs for this round, and the equality set of round 50d holds them. The round's Debug suite had not been read when
this was written.

## 2026-12-22: batch E, the long functions by steps

Branch d's `75f3408` to `695aca4`, laid on batch D after round 50b was merged into `int` (`4e04914`). `b4084b3` is left out: it changes
the order of two steps of the live user. `c10bdba` was cut again (`c4e93e8`), because round 50b had replaced the engine's twenty run-end
calls by one.

| commit | function | lines, before and after | steps made (longest) | statements in the same order, of all |
|---|---|---|---|---|
| `dd37411`, `3bb8ff8` | `detectAndRepairSlips`: the TurboEdit repair and the default resets; the repair moves to `RealTimeEngineTurboEdit.cpp` | 335, 81 | 3 (150) | 121 of 129 |
| `927b01f` | `runRealTime`: the consumer profile, the product file's opening, its contract check, its poll | 505, 213 | 5 (103) | 148 of 166 |
| `d676a0b` | `dropUnrecorded`: three signal rules, the missing records, the log lines, the readmitted satellites | 232, 33 | 6 (48) | 125 of 130 |
| `cd46242` | `testGrossRows_`: the inputs, the response, the trace | 232, 59 | 5 (91) | 158 of 164 |
| `801f4b6` | `networkSlipDrainGfArcJump`: the stations' step, the hybrid form's terms, each form's decision, the witness rule | 337, 126 | 6 (56) | 181 of 258 |
| `3728825`, `2ba82a2` | `emitToStore`: seven passes over the epoch, one writer a record kind; the file (1,654 lines) becomes three (1,005, 414 and 351) | 918, 80 | 15 (168) | 452 of 513 |
| `15f79de` | `fillStation`: a station record by its sections | 166, 17 | 7 (48) | 128 of 130 |
| `f24a08e` | the file ionosphere's two medians are `RobustStats::median` | | | 242 of 248 |
| `a7b41bb` | `pairCorrections` and `pairSameEpoch` share one loop | 38, 20 and 72, 54 | 1 (26) | 84 of 86 |
| `d7d4042` | `NetworkIonoConstraint::decide`: the pivots, the innovation test, the uses, the results, the rows | 204, 21 | 8 (64) | 129 of 150 |
| `49ba651` | `carryOnPhaseBiasDisc_` and `translatePhaseBiasStep_` read the wire through one function | 95, 69 and 117, 91 | 2 (28) | 97 of 101 |
| `c4e93e8` | `closedLoopUserOpen`, `processOne`, `closedLoopUserEnd` | 264, 148; 122, 73; 133, 58 | 8 (61) | 253 of 258 |
| `49c5e95`, `1a9d3af` | the onboarding page's rows; two pages of the mathematical report on the network's setup (no formula changed, the PDFs are not rebuilt) | | | |
| `2954179` | sixteen files name the setup's new files (the free part of `075f1a8`) | | | |
| `5eb3744`, `6e3442f`, `ac73a1d` | the words that the independent checks found untrue or loose; comments and documents only (the workbook's PDF is not rebuilt) | | | |
| `3c1a01e`, `c41b62d` | the witness rule's helper is named after what it returns, `gfFlagStands`; twelve lines wrapped at 120 columns | | | |

**The proof** (`batchE/expand_any.py`, printouts in `batchE/expand/`). Every helper is put back in the place of its call, its parameters
replaced by the arguments, and the statements are compared in order with the old function; ten lambdas that became functions are compared
with them directly. 2,118 of 2,333 statements are equal in order. The other 215 were read: bindings repeated at the head of a helper,
locals gathered in a struct (each with the same start value), guards turned into an early return, blocks moved as a whole. Also compared:
the braces each statement stands in, and everything outside functions. The control plants a fault in a helper or a call (another token, a
dropped or swapped statement, a moved brace, swapped arguments, a turned condition): 288 planted, 288 reported. The two moves and the
comment commits are equal with comments set aside, the wrapped lines token for token (`batchE/proof/`).

**The independent check** (seven agents, `batchE/review/`). Five read the old and the new text of the twelve cuts, one tried to refute
their nineteen findings, one looked for what nobody had read and compared every cut again with scripts of its own. No change of behaviour
for finite input. One known difference in a number remains, and one in printed error lines:

- **`f24a08e`, the one known difference of the batch:** for a sample of even size that holds a NaN the median is another value than before.
  Neither value means anything. No file or run is known to hold one, but neither the writer nor the reader of an `L` record refuses it
  (`NetworkProductIO.cpp`, `parseDoubleField` takes "nan"). The managing session ruled on 2026-12-22 that the shared function stays. Its
  documentation says what a NaN does (`include/math/RobustStats.hpp`), and a unit case pins the finite results for odd and even sizes
  against the replaced form, 1 to 41 values (`RobustStatsTest.MedianOfFiniteValuesEqualsTheSelectionForm`).
- Four steps fetch the logger again. It shows only where a log file cannot be created, and in unit tests that never initialize the log
  manager: one more error line for each fetch.

All other findings concerned words. They are repaired, but for 17 places that name a file or a function the code has left, in files that
other branches change too (`batchE/pointers_after_50c.py`, `pointers_last_headers.py`), and one line of `CLAUDE.md`. Found beside the
batch, not changed: under
`network.datum_change_mark_scope: clock` the probe `pendingMarkChannels` answers "every channel" also for a satellite whose biases the
emission leaves undeclared. Its readers, the phase-visible test and the phase-bias hold, are off in every reference file that arms the
clock scope.

**Added on the managing session's ruling of 2026-12-22: the live user by steps** (`87bdb2e`, `b4084b3` cut again).
`runClosedLoopLive` goes from 269 lines to 170. The wait for the product file's first record, an SBF block, an RTCM message and the run-end
lines are functions now (seven, the longest 25 lines), and the receiver side is one struct. The wait hands back the seconds it waited; the
caller removes the stop handler, writes the error line and returns 1, in the order they had. 112 of 178 statements are in the same order,
the other 66 were read (`batchE/expand/87bdb2e.txt`). The commit compiles by itself (`batchE/live_syntax.txt`). Two independent readers, one
for the stream and one for the ways out, compared both texts and found no change of behaviour. A third ran the old and the new function in
900 model situations with a small interpreter of its own: 0 of 1,800 runs differ in any call, line, wait or destruction. Of 543 faults it
planted as a control, 387 changed the events, 113 did not run, and it read the other 43 (`batchE/review/check_live.json`).

Each commit up to `3c1a01e` compiles by itself without the precompiled header (`batchE/syntax_each.txt`, `tip_syntax.txt`);
`6e3442f`, `c41b62d` and `ac73a1d` change words and line breaks only. The three lints pass at `c41b62d` (`tip_lints.txt`). **Not built, not linked, not run.**

## 2026-12-22: batch F, the run state of a feature is one struct

Branch d's `85ff7a5` to `336c236`, laid on batch E.

| commit | struct, in the feature's header | members gathered |
|---|---|---|
| `da6ca0e` | `DatumHoldState`, `DatumHold.hpp` | 8 |
| `f4959a4` | `MarkKeepState`, `MarkKeep.hpp` | 8 |
| `c168dd9` | `UnsettledFloatState`, `UnsettledFloat.hpp` | 10 |
| `7e6b4b6` | `GfJumpUserState`, `GfJumpUser.hpp` | 6 |
| `f1e8f28` | `ThreeCarrierUserState`, new `ThreeCarrierUser.hpp` | 4 |
| `b763a5d` | `GrossRowState`, `GrossRowTest.hpp` | 4 |
| `d2b7724` | `UserCarryState`, `PhaseCarry.hpp` | 9 |
| `de2380c` | `SignalRuleState`, `UnrecordedSatGate.hpp` | 10 |
| `fee4903`, `1914948`, `3de9172`, `c8a14ca`, `4755c19` | wrapped lines (two commits); the onboarding page; the headers' banners and field comments made exact (two) | |
| `e405876` | a cut: `keepUnsettledFloat_` by steps (samples, histories, the kept pair, the reset pair) | |

**The proof of the structs** (`batchF/rename_proof.py`, `rename_proof.txt`). The list of renames is read from the headers: each field has the
type and the start value of the member it replaces. The order is kept in seven of the eight structs; in `SignalRuleState` it is another,
and nothing depends on it. With the renames applied, every source and test is equal to the new one
token for token, and no old name is left in code or tests. The control (`rename_control.txt`) plants 72 faults, 72 are reported.
`e405876` was proven as batch E's cuts (`batchF/expand_e405876.txt`): 141 of 202 statements in the same order, the other 61 read.

**The independent check** (three agents, `batchF/review/`). One read the structs, one the cut, one challenged both with scripts of its own:
320 renamed uses, none left over; the eight sources and three tests equal in code and comments; all eight pieces of the cut equal; no
source gains a header that could redirect a call. No change of behaviour. The logger is fetched again in three steps, with the same effect
as in batch E. The findings were words and are repaired.

Each commit that changes code compiles by itself without the precompiled header (`batchE/tip_syntax.txt`). At the tip `1914948` all 92 sources
that changed in batches E and F, or include one of nine changed headers directly, compile (`batchE/tip_compile.txt`), and so do the seven
further tests that include `NetworkIonoConstraint.hpp`, which gained a function (`tip_compile_more.txt`). `NetworkProductEmitter.hpp`
changed in its private part only; its other users were not compiled. The three lints pass at the same commit (`tip_lints.txt`). On round 50c's tip the merge is clean and the unity scan sets no further source aside. **Not built, not linked, not run.** The members' places in the class change, so the objects cannot be equal; runs are the proof at
run time.

**Arms for the round that takes batches E and F** (`user_arms/`, forecast in `FORECAST.md` there). The planned runs of a round do not reach
the three signal rules, four outcomes of the unsettled float, the TurboEdit loops, the user's three-carrier test, the 1 s carry, the pair
form of the file ionosphere, the live run with a product file, the arc-jump drain's joint, hybrid and witness forms, and three tests of the
emitter. Thirteen short arms do. On round 50c's engine each ends as forecast and prints what it is for, and the
nine user and live arms are equal when they run twice (`check_reach.txt`, `check_ctl.txt`). A fourteenth, a live user on an RTCM stream, was
added for `87bdb2e`, whose RTCM half no other run enters. The round's own engine is to differ in none of them.

**What comes next for `RealTimeEngine.hpp`:** a design page, `batchF/DESIGN_engine_header.md`. 2,748 lines at `e405876`, 1,868 of them comment; five
steps with their gains; one choice for the maintainer.

## 2026-12-22: batches E and F at run time (round 50d)

Round 50d's engine (`m1222r50d_eq`, 7d47f39e620c72e4) against round 50c's (5d2307984133e08d). Round 50d changes two printed lines on purpose: the
union schedule's (`bcce07d`), which 17 of the 29 arms print, and the warning about an unreadable header file (`d308994`), which one prints.
Their new words were computed from each arm's settings and written into linked copies of the old runs (`named_lines.py`), so the bar stayed strict.

- **15 setup arms:** 0 differ. 273 files, 36,939 log lines, the setup's 4,935 character for character (`setup_arms/check_r50d_desk.txt`).
- **14 user, live and network arms:** no product, trace, table, record or log line differs (241 files, 719,444 lines). In the four network arms the
  same lines stand in another order: the 220 that the stations print at their first epoch inside the parallel loop. Each station's own lines and
  all others keep their order (`user_arms/order_check.py`). The control, forecast before it ran: round 50c's engine twice on the same four arms
  shows the same (`user_arms/order_ctl.txt`).
- **The round's own set:** 50 runs with the state pair and the live user, the SBF arms, `cl26`, K1 to K5, and the Debug suite, 7,159 cases,
  0 failed; its record is `gates/merge_r50d/`.

## 2026-12-22: batch G, the real-time engine's header

Steps 1 to 4 of `batchF/DESIGN_engine_header.md`, which the managing session released at 01:52. `RealTimeEngine.hpp` goes from 2,750 lines to
1,943; its comment from 1,870 to 1,241.

| commits | what | the header's lines |
|---|---|---|
| `17d4be3` | the long comments of 47 private functions stand at their definitions, a line or two stay; four section comments shrink to what a source's banner does not say | 2,353 |
| `1e8ba11`, `4c47601` | seven types leave: three are defined in the source that uses them, four stand in feature headers (`TurboEditEpoch.hpp` and `DeclaredRoster.hpp` are new) | 2,254 |
| `c29c651` | 21 run-end functions become private; the run-end lines stand in one block, in the report's order. Two stay public: the live user calls one, a test the other | 2,093 |
| `66c174b`, `ff07a35`, `2ebc87e`, `dbd97a0`, `a7601f9`, `2a110cb`, `4b832f2`, `90b2db2` | 89 loose members in 15 structs, each in its feature's header (six headers are new) | 1,892 |
| `0115b72`, `c418a61`, `8b71705`; `a04b511`, `ff76add` | the members by subject, the functions in the order of an epoch, under headings that name their files; words; the onboarding page (two) | 1,943 |

**Left as it was, against the design:** the getters that only tests read. One getter that returns a whole struct would open a feature's inner
state to every caller, for about 40 lines. The filter of the SSR input (three enumerations, three functions) stays as well: it is public, and
`Application` and the tests name it. The nine public functions without a caller stay until the author has decided, and so does step 5
(`FOR_THE_AUTHOR_engine_header.md`). Counted rightly, step 5 would take 61 helper functions and about 150 lines out of the header, not 125 and
300 (`batchG/own_file.py`; correction at the end of the design page).

**The proofs.** The comments (`batchG/comments_home.py`): in `17d4be3` 35 blocks stand whole in a source, the others were read sentence by sentence.
The control changes one word in each block, and each is reported. The structs (`batchG/gather_proof.py`, `proof/gather.txt`): the renames are read
from the headers, 89 members with the type and the start value they had; with the renames applied all 56 file versions are equal token for token
but for two forward declarations that an include replaces. The control plants 64 faults, 64 are reported
(`proof/gather_control.txt`). The three commits that order
the header (`batchG/same_declarations.py`, `proof/order.txt`): the same 318 declarations, the owned components in their order.

**What the text proofs did not show:** the engine's header lacked the includes of two new headers, and three headers named the wrong home of
`GnssTime`. Both were found while the compile check was being prepared and mended in the commits themselves, before anyone had the branch.

**The compile check** (no precompiled header, one slot): at `c418a61` all 98 sources that changed or include a changed header
(`proof/tip_compile.txt`); each of the 18 changed headers by itself (`proof/header_alone.txt`); and each commit's own sources, 97 file
checks over 18 commits (`proof/syntax_each.txt`): 0 failed. The three lints pass at `ff76add` (`proof/lints.txt`).
Round 50d's Debug build stopped at a test whose object passed the limit of 65,279 sections; four more network tests have 669 to 1,261 left and
include the engine's header. Batch G adds none to the two fullest (`batchG/sections_delta.py`, `proof/sections.txt`).

**The independent check** (six readers, `batchG/review/six_readers.txt`). One looked for what a token proof cannot see: lifetimes, pointers into the
structs, the order of destruction, what is set again at the start and at a restore. No change of behaviour; the regional wire stands again
after the two tables its fill can point into. The others read every new short line, every moved comment, the structs' words and two pages:
75 findings, some made by two readers, all about words and a third of them older than the batch. They are repaired, or reported below.

**Found beside the work, unchanged:** (1) at an epoch under the bar on fixing, `resolveAmbiguities` returns before it clears the rows of the hold
test's trace, so the replay and the live user write an earlier epoch's rows again under the new time; the solution does not read them.
(2) The per-satellite readout records two events, `|LVL` and `|EPH`, that no row of its file shows. (3) `held_epoch_time` is written and never read, the
counter `answered` of the presence edges is never raised, and `gpsToUtcTime` has no caller.

**Not built, not linked, not run.** The members' places in the class change, so the objects cannot be equal; runs are the proof at run time. The same
29 arms, the state pair and the live user are the bar, with no named line this time. On round 50d's tip the merge is clean and the unity scan sets no
further source aside.

## 2026-12-22: batch G at run time (round 50e)

Round 50e's engine (`gnss_processor_m1222r50e_eq.exe`, 261610bdcc739fe0) against round 50d's: **0 of 29 arms differ**, as forecast before the engine
existed (`user_arms/FORECAST.md`, section 10).

- **15 setup arms:** equal line for line (`setup_arms/check_r50e_desk.txt`). A first reading stopped on all fifteen: the copies of the forecast files
  had other line ends than the round's. Only the line ends differed; the first record is kept (`check_r50e_desk_first.txt`).
- **14 user, live and network arms:** ten equal line for line; in the four network arms the stations' first-epoch lines stand in another order, as
  between two runs of one engine (`user_arms/order_r50e.txt`).

The roots `runs_userEF_r50e` and `runs_setup6_r50e` are the next round's reference.

## 2026-12-22: the comments of three network folders

**Why.** Comments carry no card reference (the author, 2026-10-15). A search by the rule's shape (`comments/card_names.py`) finds 1,315 comment lines
with one in 202 files on round 50e. The names leave folder by folder, reworded in place with the file's line count kept. `network/state`,
`network/driver` and `network/solve` are done and stand at 0; on their branch 1,040 lines in 164 files are left.

**How a folder is done.** Two commits: the names, then what the readers found. A reader takes a group of files, checks the reworded places and then every
comment against the code, and gives the place, what is said, what is true, the evidence and a text of the same number of lines. A second reader tries
to refute each finding. The tables are made from their answers and applied by script (`comments/reword.py`, all or nothing). `network/solve` took eight
readers and eight second readers, `network/driver` three and three; in `network/state` only the changed paragraphs were read.

**What came out.** In `network/solve` and `network/driver` 604 statements that the code contradicts, one for every 39 lines of comment: 368 about what the
program does, 236 about names and places. With 29 found in `network/state` that is 633, and 632 are mended. The list with what each said and what is true,
the twenty that mislead most and eleven findings about the code itself: `comments_against_code/FOR_THE_AUTHOR.md` in the gates folder.

| commits | what |
|---|---|
| `62fc006`, `2b56fa2`, `4e93a6f`, `63cf258`, `50a63e7` | `network/state`: names, corrections, and seven comments with a wrong path of a document |
| `a70929e`, `e6c9aa6` | `network/driver`: 39 places with a name, 227 corrections |
| `2473db3`, `9208327`, `605c128`, `bd05a0d` | `network/solve`: 126 places with a name, 419 corrections |
| `e1b0a53` | eleven notes above a function's bindings name the lint that reads them, not a script that checks an old commit |
| `cf0e76e`, `1802ecb` (branch of their own) | four descriptions stand above the type or function they describe again |
| `bf056bc` (branch of its own) | five lines of batch G that had brought card names into `RealTimeEngine.hpp` |

**The proofs.** In every commit the code without its comments is the same line for line (`move_proof.py --comments`), the repository's
`scripts/comment_gate.py` passes on every changed file (same tokens, no key and no document name lost), added and removed lines are equal in number, and
every changed source compiles by itself (`comments/syntax_*.txt`). The lints pass (`comments/lint_tips.txt`). The two commits that move descriptions change
no word (`move_proof.py`: gone 0, new 0 but for one empty comment line).

**A check for the rounds** (`comments/new_card_lines.py`): the comment lines a range adds that carry a card's name, without those that were only moved. Rounds 50c
and 50d: none. Round 50e: five, all of batch G, mended in `bf056bc`.

**Pages for newcomers.** `docs/onboarding/names.md` and `names_user.md` give a sentence, the key and the file for the names that stay in the log and in
comments, `project_words.md` the words the project uses in a sense of its own: 253 rows on three pages, because one page would pass the 60 KB bar. Seven
readers wrote them from the code and seven others checked every sentence; a sentence corrected in the first round was read once more by another. The pages
are made by script from these answers (`comments/page_of_names.py`), which also checks that the loader reads every key named and that every file exists.

**Not done:** the numbers of steps (INC, N4, O, D, RTB), which come after the names; the other network folders; the two headers that wait for the review branch
of `main` (`NetworkConfigTypes.hpp`, `GnssCorrections.hpp`).

## 2026-12-22: the stations' first-epoch lines in station order

**Why.** Two runs of one engine wrote two different logs. A station's model writes two lines for each constellation at its first epoch, on its choice of signals
("Canonical signals decided for", "Canonical latch for"), and one at the first epoch after a resume that restores the choice ("Canonical signals audited for"). They
were logged inside the slip scan's parallel loop: in the threads' order, and without a time when a worker thread wrote them. The strict comparison of the
four network arms therefore ended with FAILED on a known cause, and a known cause can hide an unknown one (the managing session's order of this day). For the
third kind the same was found on 2026-11-19 (card NRF, section 125.4; card CAS, item 4 of the exact resume).

**What.** Three commits: `2177e38`, `620c8d1`, `42b0afa`. `PppModel::computeModels` takes an optional list for these lines, as it takes one for the drop reasons;
without it they are logged at once, as before, which is what every run of one receiver and the network's built-in user do. The scan gives each station its slot of
`PassABuffers`, and the new stage `passALogSignalNotes` logs them after the loop. No key, no default.

**What moves:** these three kinds of line, of the network's stations, in `main_log.log` and `stdout.txt`. They stand at the same place of the log, in the order of the
roster, each station's own lines in their old order, all with the epoch's time. Every other line, every product, trace, record and snapshot stays.

**Shown on runs that exist** (`station_lines/` in the gates folder). `in_station_order.py` rewrites a run's logs as the new engine will write them. Round 50c's engine
had run the four network arms twice: as they ran, 63 to 100 lines a file stand in another place; rewritten, both are equal line by line, in order and with
their time stamps, 10,551 to 10,613 lines an arm. So, wall-clock figures apart, the order of these lines is all in which two runs of one engine differ there, and the
rewritten log does not depend on the run it is made from. The rounds' comparison of 50 runs reads the lines as a set and without the time; it cannot see the change.

**Other lines from a parallel loop.** Four readers followed all 17 parallel loops of the engine to every log call they can reach, and a second reader checked each list:
355 calls in three of the loops, none in the other fourteen. In every run these two kinds, at a resume the third, and nothing else. With a setting that no reference file
has: the messages of the integer slip repair (`network.cycle_slip.turbo_edit`), one line on the CIO frame (`estimation.enable_cio_frame`), and the refusal of an old
broadcast record with a live broadcast store. All other calls belong to logs that are off unless `logging.enable_*` switches them on. A search for lines without a time
inside the epoch loop finds these three kinds and no other in 384 network runs, at most four from each run folder of the drive (7.4 million lines,
`station_lines/worker_lines_sample.txt`).

**The proofs so far.** Every source that changed or includes one of the three changed headers compiles by itself, 85 of 85 (`station_lines/tip_compile.txt`), the
extended test as well, and the three lints pass. Five unit cases (`StationSignalLines`): one text, two ways out; a second epoch adds nothing; the comparison with a
restored choice; the real scan with 24 stations on four threads against one thread; the first scanned station of the legacy datum. **Not built, not run.** The forecast for
the round that takes it, written before an engine exists: `station_lines/FORECAST.md` (0 of 29 arms differ once the old logs are rewritten; the four network arms run
twice are equal line by line; no line without a time inside the epoch loop).

## 2026-12-22: five run-end lines name what they counted

**Why.** The readers of the comments found eleven places where the code was wrong and not the sentence (section "the comments of three network folders"). Six of
them are ordered as one small commit (the managing session, this day): five numbers of the log that cannot be what their line says, and two functions
missing from the contract test. One of them matters before the earthquake response is armed for the first time.

**What** (`b4db0a4` and, after three readers had tried to refute it, `8d17c08`, on the branch of the stations' lines):

| line | was | is |
|---|---|---|
| the chain datum's slip row by cause | eight places for the nine causes of the free-epoch latch: an edge on an arc the earthquake response restarted was in the total and under no cause | nine places; "earthquake response" is the last. The place that only a test schedule's free of an arc fills says so; RAIM's consensus, which nothing sets, is named only when it counts |
| the common-band report | "split-referenced satellites mean 0.0 / max 0 of 0.0 anchored" on the chain, where nothing is counted | "split-referenced satellites not counted, no anchor election ran"; with an anchor election the line is the old one |
| the second phase channel's slip census | "freed by any tier", with RAIM's two tiers among the counts, which never write the latch; and "the per-signal tier is the only gap response" | the causes as above, "in the free-epoch latch", RAIM's refloats named as outside it; the row-level tier answers a gap of the whole satellite, the per-signal tier a gap of one signal |
| the anchor-slip handovers | a handover that found no successor was counted as inert, and its own counter could not rise | counted as what it is; it no longer sets off the warning of dead wiring |
| the held S-basis | an error, with "RETIRED, must be 0", on a run whose key keeps the erase on purpose (`network.phase_datum_held_cold_release`) | an information that names the key; a drift of the held value stays an error |

The causes of the latch, their number and their words have one home, `network/assembly/LatchCauses.hpp`, which the producer AR's lattice report uses as well. The enum of the causes ends with a
marker, so a new bit stops the compile until it is counted and named; the first form of the check, against the ninth bit, would have let a tenth pass. The contract test holds
the form of every function the epoch's spine calls with the epoch.

*2026-12-22: the marker is gone. A cause is a row of the table in `LatchCauses.hpp` and its bit is the row's place there; a unit case (`test_run_end_counts.cpp`) refuses a cause
whose bit is not taken from the table. The functions of the slip funnel that hand a cause on held it in eight bits, which would have cut a tenth cause to none: sixteen now.*

**What moves in the runs at hand:** the first two lines, once in `main_log.log` and once in `stdout.txt` of every network run on the chain datum: 6 of the round's 50 runs, 10 of the 29 arms.
The other three lines stand in none of these 79 runs: the second phase channel's key is in no reference file, the handover's is switched off by the loader under the chain, and the held basis
belongs to the frozen files and the BeiDou file, where its line goes from error to information. No estimate, product, trace, event row, manifest record or snapshot moves.

**Tests:** `tests/network/test_run_end_counts.cpp` (suite `RunEndCounts`, six cases: the words and the level of each line), a case for the ninth cause in the chain's oracle suite, the outcome of a
handover in `test_anchor_slip_handover.cpp`. **Not built, not run**; every changed source compiles by itself. The forecast and the lines by run: `station_lines/FORECAST.md` and
`FOR_ROUND_50F.md`; `check_station_order.py` there judges the order of the stations' lines in the round's own runs.

**Of the other findings:** the table of time windows (six windows in epochs are not in it) goes with the plan for a variable rate; code that only tests use is a removal of its
own; the two bounds for a satellite's position get one name with their folder; the sentence on observers in `docs/onboarding/where_new_code_goes.md` is mended with this card.

## 2026-12-27: code that nothing reads, and four small mends found by the same reading

Branches `refactor/unread-code-r51-2026-12-27` (offered to round 51) and `refactor/unread-code-2026-12-22` (the same with the second and third row of the table, which change numbers in the traces of every
network run and wait for their exact list over the runs of the record). Forecast `unread_code/FORECAST.md`; second readings `r51/SECOND_READER_unread.md` (a subagent of the writing session) and `r51/SECOND_READING_vrs-rover.md`.

| what | why | what it moves |
|---|---|---|
| the sum-to-zero phase gauges, fields that nobody reads and double includes go | no configuration reached the gauges and nothing read the fields | nothing |
| the wire coverage counts ask a satellite for its own signals only (`wireCoverageTally`) | every satellite was asked for the signals of all constellations: on 2026 day 143 a third of the phase biases read as missing, and the 56 real gaps at C5Q were hidden among them | counts and lines: `_rap_brdc_rts` 168 compared and 56 in disagreement became 112 and 0 |
| a prior parked at this epoch forms no innovation of the two monitors (`StashStatus.cpp`) | the stash keeps a parked entry at its old value, so carried less solved read as exactly zero | `network_carry_vce.csv`, `network_prior_residual.csv`, the PRIORRES rows of `network_events.csv`, and `prires_rows`, `prires_max_t`, `prires_n_reported`, `sigma0_global` of `network_epoch_status.csv` |
| product file names are recognized in any letter case | the upper-case names of an archive were refused | nothing with the files at hand; of two antenna files in one list the first is taken now, whatever its letters |
| the repair after a failed rank test anchors one phase bias for each open direction (`openDirectionColumns`) | it looked for a share above 0.3 in one eigenvector; a direction shared by twelve or more biases was never found and the epoch was withheld | nothing without a failed rank test; no run of the record has one |

**The arms.** 29 set-up arms (33 runs) of the branch against round 50g and against the tip that round 50h took: every product and every trace equal to the byte, but for wall times, run identity and the coverage
counts. The third row moves no arm, because none of them parks a code bias; it shows in the runs of the record.

**The repair has no run.** Its evidence is three unit cases and a numeric check by the second reader (2,000 random systems: wherever each open direction got a bias, the rank after the repair was right).
A direction in which no bias has a share above 0.001 still gets no anchor, and the epoch is withheld as before.

**One unit case of the third row was wrong twice** before it was right: the parked entry's case left the epoch's time at zero, and then expected no row of the parked satellite where the monitor pools its rows by
constellation. The code did not change for it.

## 2026-12-27: the two counts of the measuring code, and one function that opens the trace files

For round 54, without a key by the managing session's rulings of 2026-12-27. Built together on `trial/r54-refactor-1227`, engine `gnss_processor_mnr1227z.exe`. Forecast, masks and readings: `r54/` in the refactor's folder.

**The two counts** (second and third row of the table above) are on `fix/monitor-counts-2026-12-27`, cut from round 53. `r54/MASKS_monitor_counts.md` names every column and line that moves, with the numbers for one row of the record. Predicted before the run and read on 30 minutes of 2026 day 146 from a saved state, where one satellite (E18) leaves with one code bias:

| what | round 53 | now |
|---|---:|---:|
| phase biases asked of the wire, missing | 11,346, 3,782 | 7,564, 0 |
| code biases asked of the wire, missing | 11,346, 3,820 | 7,564, 38 |
| code-bias priors examined at the epoch of the park | 156 | 155 |

- The 38 were hidden among 3,820: E18's own code bias, from its park to the end of the run.
- The parked entry read as a residual of exactly zero and pulled the family's scale down. Without it the scale rises from 0.0100 to 0.0101 in that half hour, and one of 72 later reports falls under its bar.
- The code pin reads the same scale. In the detail of its events (`CB_PIN`, `single_leg`, `recouple`) the figure `t` becomes smaller, and its word can change from "moved" to "kept", never the other way.
- No product moves. Where no satellite leaves (day 145), the second count moves nothing.
- The page first missed three places that the short start showed: the live record's events, one line of the entities table and two totals of the global variance.

**The trace files** (small ruling 49, `refactor/trace-open-once-2026-12-27`): `openTraceFile` (`logging/TraceFile.hpp`) opens a trace, writes its header and warns when it cannot, in place of 86 blocks in the network's run traces, the built-in user, the real-time engine and the baseline. Five traces that failed without a word warn now. The second reader paired all 86 and found no other change.

**Proof.** Seven pairs against round 53's engine (`r54/read54.py`): starts of 30 minutes from saved states (two systems on 2026 days 145 and 146, GPS alone on day 143, the simulator, three systems), the Oregon network with a planted earthquake, and a real-time file with a login in its hosts. Products equal to the byte; every table, trace header and log line equal but for wall times, the lines of the settings table (card [CFA](../../refound/CFA_configuration_audit_set_2026-12-01.md)) and the places the masks page names. In the Oregon run a satellite leaves 24 times, and nothing else moves. The 15 setup arms, a state written and started from, a live user, a user of the record and three starting files hold the same. Unit cases: 2,295 passed, 21 skipped, 1 failed at a test's own setup and mended.

**Not shown.** The six-hour rows of the record are the round's own bar and were not run here.
