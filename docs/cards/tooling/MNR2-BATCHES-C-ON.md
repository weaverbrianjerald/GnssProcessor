# MNR2: the monolith refactor from batch C on (continuation of card MNR)

**STATUS**

- **id:** MNR2
- **topic:** tooling
- **status:** open
- **summary:** Continuation of card [MNR](MNR-NEW-MONOLITHS.md) at the 60 KB bar, from batch C on: the live user, the stop request, the
  byte sources and the station coordinates in files of their own (C); one owner for equal helpers (D); the long functions by steps
  (E); the run state of eight engine features as structs (F). No key, no default, no printed text and no number changes. The rules,
  the survey and the ranking stay in card MNR.
- **dates:** 2026-12-21 (batch C: code, proofs and syntax check, not built)
- **knobs / posture:** none. No configuration key, no ledger row, no reference file changes.
- **code (batch C):** branch `refactor/live-user-files-2026-12-21`, worktree `D:/GnssProcessorSupport/worktrees/refactor_cd`, cut from
  batch B's tip `36dde83`.
- **run dirs:** none yet. Scripts, tables and logs: `D:/GnssProcessorSupport/gates/refactor_monoliths_2026-12-21/batchCD/`.
- **source:** the managing session's orders of 2026-12-21 on batches B to F (card MNR, "the managing session's rulings"), and its
  order of the same evening on batches C and D.

**Outcome.** Batch C is committed with its proofs and is not built: `ApplicationRealtime.cpp` goes from 1,124 to 554 lines and
`StationInfoFile.cpp` from 1,238 to 913, and four concepts stand in files of their own. It enters the integration branch after
batch B, in round 50c.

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
