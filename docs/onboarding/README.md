# Onboarding

This path leads from an empty machine to a merged change. The pages are read in order.
Each page ends with a working result.

| # | Page | Result | Time |
| --- | --- | --- | --- |
| 1 | [Setup](01_setup.md) | Code built, one PPP position solution, unit tests passing | ½ day |
| 2 | [Code tour](02_code_tour.md) | A map of the PPP, real-time and baseline paths stage by stage, the tables a run prints, where new code goes, and a reading list | 1 to 2 days |
| 3 | [Worked example](03_worked_example.md) | One complete small change: code, test, data run, LaTeX, commits | 1 to 2 days |
| 4 | [Git workflow](04_git_workflow.md) | The branch, commit and merge-request loop | 1 hour |
| 5 | [Debugging](05_debugging.md) | The IDE opened on the project, launch arguments set, a breakpoint hit in the epoch loop | 2 hours |
| 6 | [First tasks](06_first_tasks.md) | A list of small open tasks, each with its files and a definition of done | as needed |
| 7 | [Network tour](07_network_tour.md) | One network run read from its tables: what it estimates, its eight stages, where a quantity lives | 1 day, when a task touches the network |
| 8 | [Adding a network parameter](08_adding_a_network_parameter.md) | The recipe for a new per-station state of the network producer, with the wet delay as the worked example | ½ day, when a task adds a station state |
| 9 | [The chain datum and the ring fix](09_chain_and_ring_fix.md) | The chain datum's and the ring fix's seams in the order a run reaches them, the identities they key on, and every rule with its key, its ledger verdict and the function that applies it | ½ day, when a task touches the chain or the ring fix |
| 10 | [Workbook: network theory](workbook/workbook.pdf) | A course of 43 progressive questions with an answer key, from one receiver to the real network: the estimation theory and reference (S-basis) choices of the network, with answers derived by hand, read from the code or read from extracts of finished runs (LaTeX source `workbook/workbook.tex`) | about 7 hours, after page 7 |

Afterwards, [CONTRIBUTING.md](../../CONTRIBUTING.md) is the one-page reference: the five
rules, the merge-request checklist, and a table that maps each kind of change to its
code, test and reference files.

## Processing own observation files

A contributor who processes their own RINEX files with PPP, from a built checkout or from a
binaries folder, reads page 1 (or, without a build, the binaries page) and then these pages:

| Page | Result |
| --- | --- |
| [Own RINEX files](own_rinex.md) | Own files and products placed, a config copied and edited (static or kinematic, the antenna checked), a run, its log checked, a position series plotted |
| [High latitude and multipath](high_latitude_multipath.md) | The settings that bear on low-elevation and multipath data, what each does, what the PPP path reports about multipath, residuals by elevation |
| [Preparing files](file_tools.md) | Decompressing downloads, a RINEX file's summary, time window and header edits, decimating and merging, the products of a day fetched without an account |
| [Analysis tools](analysis_tools.md) | The existing tools for a RINEX file and for PPP and PPP-RTK user runs: code multipath per signal without a run, the HTML report, two runs side by side, the user-run traces |
| [Multipath study plan](multipath_study_plan.md) | The Nome sample file, its code multipath by signal, elevation and direction, the research questions mapped to runs, data and tools, the data to request |
| [Binaries hand-over](binaries_handoff.md) | What a folder of compiled programs contains, the script that assembles it, how it runs on a machine without build tools |

Their trial: [handoff_trial_2026-11-30.md](handoff_trial_2026-11-30.md).

### The first hour

A check-list from an empty folder to a plotted Nome position series and the products of a
second day. Each step names what a correct result looks like.

1. **Get the programs.** Either
   - the binaries folder, unpacked anywhere: in the three files of `config\`,
     `files.internal_data_root` is set to the absolute path of the folder's own `data\`
     (forward slashes) ([binaries](binaries_handoff.md#using-the-folder)); or
   - the source:
     ```powershell
     git clone https://gitlab.com/weaverb/gnssprocessor.git C:\GnssProcessor
     ```
     built with `scripts\vs2026_build.ps1 -Config x64-Release`, with Visual Studio 2026 and
     vcpkg installed as on [Setup](01_setup.md). The Release build took 427 s on a prepared
     machine (2026-12-03). The clone has no `data\static\`: the bootstrap
     ([Setup, step 6](01_setup.md#step-6-download-the-test-data), Earthdata login) fills it, or
     the binaries folder's `data\static\` is copied in.
2. **Check the CPU** (binaries folder):
   `powershell -ExecutionPolicy Bypass -File check_cpu.ps1` prints `AVX2 supported: True`
   (Windows PowerShell 5.1 of a new machine or PowerShell 7; `-ExecutionPolicy Bypass` lets
   the one script run where scripts are disabled).
3. **Run the Nome day**; `logs\` is written in the folder the run starts from:
   - binaries folder: `bin\gnss_processor.exe config\ppp_start_dual.json`, started in the
     binaries folder itself (the sample's `observation_path` is relative to it);
   - source: the Nome products fetched into the repository's tree
     (`python scripts\fetch_products.py 2024 94 --root data`), `NOME0940.24O` copied to
     `data\2024-094\obs\nome\`, `config\ppp_start_dual.json` copied and its two paths set
     (own_rinex.md, step 5), then `build\x64-Release\gnss_processor.exe config\<copy>.json`.

   A correct run ends with exit code 0 after about a minute (55.7 s for the binaries folder,
   2026-12-03). Its console summary shows `code rows excluded : 0`, and `logs\main_log.log`
   shows `Resolved 10 product files into config`. Kinematic hours 2 to 23 have a median 3D
   offset of 1.70 cm from the station's 24 h static solution
   ([own_rinex.md](own_rinex.md), step 5).

   The best Nome result of the shipped configs comes from `config\ppp_rtk_start.json`
   (PPP-RTK with integer ambiguity fixing, four systems, every band), run the same way:
   median 3D 1.15 cm in hours 2 to 23, integers fixed at 25 % of those epochs, the first fix
   after 40 min. Each run rewrites `logs\`; renaming the folder first keeps the earlier run.
4. **Find the outputs** in `logs\` of the folder the run started from:
   - `state_trace.csv`: the positions, one row per epoch;
   - `measurement_residuals.csv`: the residuals;
   - `main_log.log`: the run log;
   - `gnss_config.log`: the settings as read.

   The columns are listed in [own_rinex.md](own_rinex.md#the-outputs). A plot (Python 3.13
   with `pyviz\requirements.txt`): `python pyviz\run_report.py logs`.
5. **Fetch another day**, without an account:
   `python tools\fetch_products.py <year> <doy> --root <data root>` (in a clone, `scripts\`
   in place of `tools\`). It fills the day and its neighbours; final products appear about two
   weeks after the day. The observation file goes to `<data root>\<YYYY-DOY>\obs\<station>\`
   and `files.observation_path` is set to it ([own_rinex.md](own_rinex.md), steps 3 and 5;
   [file_tools.md](file_tools.md) for decompressing and editing RINEX files).

## Reference pages

These pages are looked up, not read in order.

| Page | Content |
| --- | --- |
| [Build toolchain](build_toolchain.md) | The Visual Studio 2026 migration record, the traps behind the build wrapper, the disk placement background |
| [Building on Linux](linux_build.md) | The build on the OSU engineering cluster: what differs from Windows, the scripts, what has been checked so far |
| [Data files](data_files.md) | How RINEX files and products are located, downloaded and bootstrapped |
| [Event legs](event_legs.md) | Resumed runs from one seed: the tool, the matched null, what a leg can be compared with |
| [Warm start](warm_start.md) | A network run resumed at a chosen time from a saved state: one command, the checks that say the start is sound, what crosses the seam |
| [Where new code goes](where_new_code_goes.md) | The decision trees of the network producer and the real-time engine, at full length |
| [Names in the comments and in the log](names.md) | What `D2`, `Q3`, `IF-TD` or `RTB-7` stand for: a sentence, the key and the file for each; with [the product file, the live service and the user](names_user.md) |
| [The project's own words](project_words.md) | Arm, posture, seam, gauge and the numbers of steps, in a sentence or two each; worth reading once |
| [Network dashboard](network_view.md) | One network run on one interactive page in layers (receivers, satellites, slips, stochastic model, ...): making it, making a run that can be viewed, comparing two runs, reading it; the live monitor that follows a running engine |
| [CLAUDE.md history](claude_md_history.md) | Descriptive and historical text cut from `CLAUDE.md` |

## Suggested schedule

| When | Task |
| --- | --- |
| Day 1 | Page 1. First run completed and tests passing. A failed install step is reported to a maintainer right away. |
| Days 2 to 3 | Page 2. The headers on the reading list are read next to the matching chapters of `docs\report\main.pdf`. `ppp_internal.json` and `ppp_rtk_internal.json` are run, and the CSV output is inspected and plotted. |
| Days 4 to 5 | Pages 3 and 4. The worked example is re-created on a personal branch and compared with `example/stochastic-model`. |
| Week 2 | Page 5, then a first task from [page 6](06_first_tasks.md), agreed with a maintainer. |

## The three kinds of documentation

| Document | Question answered |
| --- | --- |
| The onboarding pages and `CONTRIBUTING.md` | How is work done in this project? |
| `docs\report\main.pdf`, the LaTeX mathematical reference | What does the code compute, and why? |
| Doxygen comments in `include\` | What does a given function take and return? |

## Out of scope at the start

About two thirds of the repository belongs to a multi-station network research program:
`docs\refound\`, `docs\cards\`, `docs\record\`, most of `config\` and `scripts\`, every
file under `include\network\`, `src\core\network\` and `tests\network\`, and `CLAUDE.md`. It is a careful scientific record, but it is not
the starting point. The [code tour](02_code_tour.md#what-to-skip) lists what to skip. When a
task does touch the network, the [network tour](07_network_tour.md) is the entry point; the
network code is being reorganized so that this tour covers more of it with every step.
