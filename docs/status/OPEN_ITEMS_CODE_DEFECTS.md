# Open items: code defects

Split from [OPEN_ITEMS.md](OPEN_ITEMS.md) on 2026-10-17 because that page passed the 60 KB bar. The section below is the former "Code defects" section of that page, moved verbatim; the register rules are unchanged (one line per item, each with its evidence).

## Code defects

Verified in the code (CAF section 2, the 2026-10-07 pass, or the ledger review of 2026-10-13)
unless marked suspected.

- **Max-duration cutoff on the residue grid.** `now - anchor >= processing.max_duration_s` compares floating seconds like the old seek, so a window ends on its limit or one epoch later by the sign of the epoch residue (a 7,200 s window runs 240 or 241 epochs; the 300 s smoke arms ran 11). Moving it to the millisecond grid changes the last epoch of existing arms, so it needs its own byte-identity decision. [QPR item 6](../record/cards/queues/QPR-ITEMS-5-8.md)

- **User-side steps owed ([UOMB](../record/refound/UOMB_user_object_model_continued_2026-10-31.md) sections 5 and 7).**
  - **UB4.** The complete reset leaves the code-bias, phase-clock and differential-ZWD families at zero variance. Size S. Field-inert: complete resets 0 in each of the 27 arms with counters, 1 logged on each of 4 SBF replay arms (core-only state). Built with UB13 (both or neither): 2026-12-31.
  - **UB5.** Huber R-inflation targets and the stuck-code-bias queue are cleared only by `KalmanFilter::beginEpoch`, which only the PPP driver calls. Size S; moves numbers. Field-live: 76 targets uncleared on `u_baseline`, 88 on each of `UA12` and `UA13`; the key defaults true and neither golden sets it, so the goldens' consumer runs it uncleared (count unmeasured). Next, gated as a change of the goldens' numbers.
  - **UB9.** Real-time slip orchestration on the shared verdict core: MW mandates dropped on a TurboEdit-repaired satellite, no satellite-wide re-inflation after an MW full reset, the MW tiebreak never reaches MW (SO-D1, SO-D2, P-D5). Size L. Field-live, unmeasured (no real-time run-end counters). After those counters and the live real-time branch, which edits `RealTimeEngineAdmit.cpp` and `RealTimeEngineEstimate.cpp`.
  - **UB10, UB11.** UB10 (S): the ATX-substituted ambiguity Q override exists only in the PPP driver (P-D3); `model_corrections.loosen_amb_q_for_substituted_atx` is off by default and in neither golden; `config/realtime_ppp_rtk_AR.json` sets it. Field-live and unmeasured on that configuration (real time has no per-epoch override and prints no counter); field-inert on both goldens and on the post-processing configurations. UB11 (XS): the PPP epoch summary prints the pre-AR position (P-D4); field-inert. Each with the next edit of its code.
  - **UB13 (baseline, S).** The complete-reset backstop cannot fire (K-D4); a non-pivot multi-band slip queues a junk key (K-D5); the sticky-pivot clear on any MW slip. Field-live, small: 1, 2 and 2 slips on `u_baseline`, `UA12`, `UA13`. Not with card DZW; own commit, 2026-12-31.
  - **UB8, UB12** belong to card NOM5 (step N6g): one frequency rule (BeiDou digit 1, QZSS L6, SBAS digit 2, GLONASS slots), and the code-bias seed's double subtraction of the seeded slant ionosphere (DD-D2).
  - **Filter key builders left by wave C** (nine ambiguity-key builds, four double-difference builds, hand splits in `PivotManager`, `DdPivotManager`, `Smoother`, the outlier response; three header comments of `filter/StateKeySchema.hpp` naming `PppUtils::getSystemString()`): string-identical conversions, field-inert, size S. With the next edit of those files.

## What the finished entries left open

The finished entries moved to [the record](../record/status/OPEN_ITEMS_CODE_DEFECTS_finished_2026-12-27.md) on
2026-12-27, word for word. Each point below was still open in one of them.

- **Fix and hold (`ambiguity_resolution.mode` 3).** All three callers (plain receiver, baseline, real time; read again on
  2026-12-27) install the fixed state before the hold, so the same pseudo-observation is applied twice and the fixed pairs are held
  at the weight of two. Holding on the float state is a change in the callers; the author's decision. The real-time caller never ran at mode 3, and the hour tables of 2026-10-17 came
  from a displaced vehicle and are to be made again.
- **VMF3.** One regenerated run of `tropo_vmf3_tight` at JPLM is owed before the mapping is trusted.
- **Five station coordinates of the registry** (IQQE00CHL, MTKA00JPN, SAMO00WSM, TSK200JPN, WGTT00NZL) are 35 to 96 mm off
  in height: their reference lacks the vertical part of the post-seismic term.
- **Downloads.** The login of `bootstrap_internal_data.py` and the content check of `DataDownloader` were never run against
  the live service.
- **The receipt check of a live stream** leaves out `discfrac`, `discscope` and the `pbhold` flags, so a change of one of them alone
  is not checked again.
- **The half-epoch back-off of start offsets** is no longer needed since e7a65b2. The rule in `CLAUDE.md`, `scripts/event_leg.py`,
  `scripts/chain_make_leg.py` and the shipped configurations still carry it; it does no harm.
- **Comments in `src/core/realtime/`** name `scripts/rt_seam_verify.py`, which is retired. With the next change there.
- **The centred GRAPHIC test** (`estimation.cycle_slip.graphic_trend_centred`): on [LEFT_OFF.md](../LEFT_OFF.md).
