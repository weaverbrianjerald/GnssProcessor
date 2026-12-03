# Preparing files: decompressing, editing RINEX, fetching products

This page lists the tools that get a contributor's files ready for a run: decompressing
downloads, inspecting and editing RINEX observation files, and fetching the precise products
of a day. The run itself is on [own_rinex.md](own_rinex.md); the analysis tools are on
[analysis_tools.md](analysis_tools.md).

| Task | Tool | Needs |
| --- | --- | --- |
| Decompress `.gz` | the Python one-liner below | Python only |
| Decompress `.zip` | PowerShell `Expand-Archive`, or Explorer, "Extract All" | Windows |
| Read `.Z`, Hatanaka (`.crx`, `.YYd`) | `scripts\rinex_edit.py` | the `hatanaka` package of `requirements.txt` |
| Show a RINEX file's header and span | `scripts\rinex_trim.py <file>` | Python only |
| Cut a time window | `scripts\rinex_trim.py --start --end` | Python only; RINEX 3 |
| Change the antenna type, marker name or antenna height | `scripts\rinex_trim.py --antenna --marker --delta` | Python only |
| Decimate, merge hourly files | `scripts\rinex_edit.py --rate`, or `processing.gnss_rate_s` in the config | Python only for plain files |
| Fetch the products of a day without an account | `scripts\fetch_products.py` | Python only, internet access |

"Python only" means a standard Python 3.9 or later with no package installed. A Python environment
created with `python -m venv` and filled with `pip install` lives in the user's folder and needs
no administrator rights ([Setup, step 4](01_setup.md#step-4-create-the-python-environment)); on
a laptop without administrator rights, the python.org installer is run with "Install for all
users" and "Install launcher for all users" left unticked (not tried on such a laptop). A
binaries folder ships `fetch_products.py` and `rinex_trim.py` in `tools\`; `rinex_edit.py` is
copied from `scripts\` of the repository together with `rinex_ids.py`, which it imports.

## Decompressing

**`.gz`** (one file compressed with gzip, the usual form of IGS products and RINEX files):

```powershell
python -c "import gzip,shutil,sys; shutil.copyfileobj(gzip.open(sys.argv[1]), open(sys.argv[1][:-3],'wb'))" COD0MGXFIN_20240940000_01D_05M_ORB.SP3.gz
```

writes the file without `.gz` next to it. `fetch_products.py` (below) decompresses its own
downloads.

**`.zip`** (several files in one archive): `Expand-Archive data.zip -DestinationPath data`.

**`.Z`** (Unix compress, found in older archives) and **Hatanaka** compression (`.crx`, or `d` as
the last letter of a RINEX 2 name, `.24d`): neither is read by the Python standard library or by
the processor. `scripts\rinex_edit.py` reads both through the `hatanaka` package
(`pip install -r requirements.txt`) and writes plain RINEX; with one input and no `--rate` it
only decompresses:

```powershell
python scripts\rinex_edit.py NOME00USA_R_20240940000_01D_30S_MO.crx.gz -o NOME0940.24O
```

This route was not exercised: the trial machines had no `hatanaka` package.

## Inspecting and editing RINEX observation files

The processor reads RINEX 2 and RINEX 3 observation files as they are. Three cases need an edited
copy, because the config has no key for them: a run over part of a day (a post-processing run
has no start or end time), an antenna type that the header states wrongly (the antenna-type
override key acts on the real-time path only), and a missing or wrong antenna height.

```powershell
python scripts\rinex_trim.py NOME0940.24O
```

prints the header fields that matter (marker, receiver, antenna, position, antenna height,
interval, first and last epoch), the observables of each system and, for RINEX 3, the number of
epochs and their span. With `-o` it writes an edited copy:

```powershell
python scripts\rinex_trim.py NOME0940.24O -o NOME0940.24O.06-12 --start 2024-04-03T06:00 --end 2024-04-03T12:00
python scripts\rinex_trim.py ADEL3080.26O -o ADEL3080.26O.ant --antenna "TRM59800.00 SCIS"
python scripts\rinex_trim.py NOME0940.24O -o NOME0940.24O.h --delta 1.500 0 0
```

- `--start` is inclusive and `--end` exclusive, in the file's time system (RINEX 3 only).
- `--antenna` takes the model and the radome as two words and writes them in the IGS columns
  (model in 1 to 16, radome in 17 to 20 of the field); the antenna file matches on that form.
- `--delta H E N` sets the antenna height above the marker and its east and north offsets in
  metres.
- The input is never changed, an existing output is refused, `TIME OF FIRST OBS` and `TIME OF
  LAST OBS` follow the cut, and `COMMENT` lines record each edit and the old value.
- The processor takes the day from the file name when the name follows the RINEX pattern
  (`NOME0940.24O`: 2024 day 094). A copy keeps the pattern at the start of its name, as in the
  examples, or the config states the day in `data_download.year` and `data_download.doy`.

Checked on the Nome file (2026-12-01): the cut copy of 06:00 to 12:00 holds 720 epochs whose
lines are identical to those of the original, and the header differs only in the edited lines and
the added comments.

**Decimating and merging.** `scripts\rinex_edit.py` keeps the epochs on a coarser interval and
joins several files (hourly sessions) into one, carrying loss-of-lock flags from dropped epochs
to the next kept one; RINEX 2, 3 and 4. `python scripts\rinex_edit.py NOME0940.24O --rate 300 -o
NOME0940.24O.300s` gave 288 epochs. Inside a run, `processing.gnss_rate_s` decimates without a
copy (PPP path; the baseline modes ignore it).

**Conversions outside the project.** Septentrio's `sbf2rin` (part of Septentrio's RxTools)
converts the receiver's SBF files to RINEX; the Nome file was made with it. A conversion between
RINEX 2 and 3 is not needed for processing, since the processor reads both; `rinex_multipath.py`
reads RINEX 3 only.

## Fetching the products of a day

```powershell
python scripts\fetch_products.py 2024 94 --root D:\gnss_study\data
```

fills `<root>\<YYYY-DOY>\products\` for the day before, the day and the day after, as the
processor reads them:

| File | Days | From |
| --- | --- | --- |
| `COD0MGXFIN_..._05M_ORB.SP3`, `..._30S_CLK.CLK` (orbits and clocks of GPS, Galileo, BeiDou, GLONASS, QZSS) | D-1, D, D+1 | CODE, University of Bern (`www.aiub.unibe.ch/download/CODE_MGEX/`) |
| `COD0MGXFIN_..._OSB.BIA` (code and phase biases), `..._12H_ERP.ERP` (Earth orientation) | D | the same |
| `COD0OPSFIN_..._GIM.INX` (ionosphere map; `--no-gim` skips it) | D | CODE (`www.aiub.unibe.ch/download/CODE/`) |
| `BRDC00IGS_R_..._MN.rnx` (broadcast navigation; `--no-brdc` skips it) | D | IGS, BKG mirror (`igs.bkg.bund.de`) |

None of these servers needs an account. The compressed files stay in `<root>\download_cache\`,
and a file found there is not fetched again; `--dry-run` prints the addresses only. CODE final
products appear about two weeks after the day. The static files (antenna file, tide loading,
troposphere grid) come from `scripts\bootstrap_internal_data.py` or a binaries folder's
`data\static\` ([data files](data_files.md)).

Checked on 2026-12-01 for 2024 day 094: ten files, 130 MB decompressed. The orbits hold 121
satellites (GPS 32, Galileo 25, BeiDou 38, GLONASS 23, QZSS 3). A rebuild from the cache was
byte-identical to the first download.

The route through NASA CDDIS (`scripts\bootstrap_internal_data.py`, or `"data_source":
"production"`) gives the same CODE products and needs an Earthdata account
([own_rinex.md](own_rinex.md#getting-products-for-a-date)).
