# GnssProcessor: Mathematical Reference

The equations the engine solves, with pointers to the code that solves them. `main.pdf` is the whole reference. Every
chapter also has a PDF of its own. The title page names the commit the text describes.

## Build

A TeX distribution with `latexmk` and `biber` is needed: MiKTeX or TeX Live on Windows, MacTeX on macOS, `texlive-full`
on Linux. In this directory:

    latexmk                      # the combined volume and every chapter
    latexmk main.tex             # the combined volume
    latexmk slip_detection.tex   # one chapter

`build.ps1` (Windows) and `build.sh` (Unix) build everything. `-Regen` or `--regen` first rewrites the generated tables,
`-Clean` or `--clean` first removes earlier output. `latexmk -c` removes the intermediate files, and `latexmk -C` removes the
PDFs as well.

The PDFs are tracked in git, so that a reader needs no LaTeX. A change to a chapter is committed with its rebuilt PDF and
with `main.pdf`.

## Files

| File | Content |
| --- | --- |
| `main.tex` | Combined volume: introduction, parts, bibliography |
| `gnssreport.sty` | Packages, TikZ styles, macros of the symbols that chapters share, `\dcref`, `\codenote`, `\deviation` |
| `foundations.tex` | First chapter group. It reads the four files below |
| `notation.tex` | Indices, symbols and signs |
| `state_vector.tex` | State vector, families and keys, parameters of a network station |
| `observation_equations.tex` | Code and phase equations, choice of signals, the terms of a row and its variance |
| `bssd_dd.tex` | Differences between satellites, double differences of a baseline |
| `frames_time.tex` | Ellipsoid, local frame, time scales, leap seconds, Earth orientation |
| `reference_frames.tex` | Terrestrial frames, epochs, station coordinates |
| `product_evaluation.tex` | Orbits and clocks from precise products and broadcast records |
| `atmosphere.tex` | Troposphere and ionosphere |
| `site_displacement.tex` | Solid Earth tide, ocean tide loading, pole tides, atmospheric tide, settings and checks |
| `observation_physics.tex` | Antennas, satellite attitude, wind-up, relativity, satellite biases |
| `kalman_smoother.tex` | Kalman filter and smoother |
| `stochastic_qc.tex` | Observation weights and residual tests |
| `estimator_infrastructure.tex` | First values of the states, data gaps, pivot satellite |
| `slip_detection.tex` | Cycle slips |
| `ambiguity_resolution.tex` | Integer ambiguity resolution at one receiver |
| `imu_aiding.tex` | Inertial aiding |
| `ssr_corrections.tex` | Orbit, clock and bias corrections at the user |
| `realtime_engine.tex` | Streams, decoding, one epoch in real time |
| `network.tex` | The network: run, model, datum, elimination of the stations |
| `network_example.tex` | Two receivers and four satellites in numbers |
| `network_carry.tex` | Information carried between epochs |
| `network_vehicle.tex` | Float ambiguities of the stations, the satellite clock anchor |
| `network_integers.tex` | Integer fixing in the network |
| `network_qc.tex` | Tests on epochs, satellites, and lines of sight |
| `network_stations.tex` | Tests on whole stations, the estimated station position, the earthquake response |
| `network_wire.tex` | Responses to events, the emitted product |
| `network_user.tex` | The user of the network's corrections |
| `pipeline_diagrams.tex` | Figures of the data flow |
| `generated_tables.tex`, `generated/` | Appendix: tables written from the code |
| `linear_algebra.tex` | Appendix: linear algebra with numerical examples |
| `references.bib` | Bibliography |

## Rules

- A chapter is a subfile. The lines before `\section` and after the last paragraph let it build alone.
- `\Cref` refers to a label of the same file. `\dcref{label}{readable name}` refers to another file: the combined volume
  prints the section number, a chapter's own PDF prints the name.
- A symbol that two chapters share is defined in `gnssreport.sty`.
- `\codenote{...}` closes a group of paragraphs and names the functions behind it. Paths are relative to `src/core/` or
  `include/`. Line numbers are left out.
- `\deviation{...}` marks a place where the code differs from the equation in the text. The sentence goes when the code is
  corrected.
- `\reportcommit` and `\reportcodedate` in `gnssreport.sty` name the code the text describes. A revision changes them there
  and nowhere else.
- The text uses American spelling, the active voice, and short sentences, without em-dashes and with few semicolons.
- `docs/onboarding/workbook/` uses `gnssreport.sty` and `references.bib` of this folder. A change to either is followed by
  a build of the workbook.
- The figures of `pipeline_diagrams.tex` are drawn by hand and change with the pipeline.

## Generated tables

`scripts/gen_report_tables.py` writes the four files of `generated/` from the code. They are not tracked. The build creates
them when one is missing. `python scripts/gen_report_tables.py --check` rewrites them and fails when one has changed.

The API pages come from Doxygen: `scripts\vs2026_build.ps1 -Config x64-Release -Target docs`.
