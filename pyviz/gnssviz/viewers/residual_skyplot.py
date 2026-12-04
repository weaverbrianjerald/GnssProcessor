"""Sky plot of code and phase residuals, for reading multipath by direction.

Reads ``measurement_residuals.csv`` (one post-fit residual per epoch, satellite and
signal) and ``satellite_status_trace.csv`` (elevation and azimuth per epoch and
satellite, written when ``logging.enable_sat_status_trace`` is true), joins them on
(epoch, satellite), and draws each residual at its satellite's direction:

  1. Code residuals (m): one polar panel per constellation, the signed residual
     through a diverging map with symmetric limits (98th percentile of the absolute
     residual over every panel), largest values drawn last so they stay on top.
  2. Phase residuals (mm), the same layout.
  3. Code residual RMS by direction: every constellation and signal pooled into one
     panel, one marker per cell of 15 deg azimuth by 5 deg elevation (cells with
     fewer than ``min_cell_rows`` rows left out).
  4. Phase residual RMS by direction, the same cells.

A reflector near the antenna repeats its geometry every sidereal day, so multipath
shows as a direction (an azimuth sector, usually at low elevation) with large
residuals on every satellite that passes through it; noise does not.

Reading notes
-------------
* Undifferenced residuals (PPP) belong to one satellite each.  A between-satellite
  row (PPP-RTK, satellite written ``<sat>-<pivot>``) is drawn at the first
  satellite, and the pivot's own error is in it too; the title says which.
* A dual-frequency PPP row of the ionosphere-free combination (signal written
  ``C1W_C2W``) carries about three times the code noise and multipath of one
  signal, so its metres are not comparable with an uncombined run's.
* The summary ranks direction cells twice: by RMS (dominated by low elevation)
  and by RMS over the median of the cell's elevation band (a direction effect).
* The first ``skip_first_s`` seconds (default one hour, the convergence) are left
  out when the run is at least twice that long, since early residuals carry the
  float states' convergence rather than the site.
* The scatter figures draw at most ``max_points`` rows each, taking every k-th
  epoch; the RMS cells and the summary use every row.
"""

from __future__ import annotations

import numpy as np
import pandas as pd

from ..colormaps import strip_colormap
from ..figures import Axes, ColorBar, Figure, PolarScatter
from ..io import load_trace, require_cols
from .base import Viewer, ViewerResult, ViewerSkip

_SYS_BY_LETTER = {"G": "GPS", "E": "Galileo", "R": "GLONASS",
                  "C": "BeiDou", "J": "QZSS", "S": "SBAS"}
_SYS_ORDER = ("GPS", "Galileo", "GLONASS", "BeiDou", "QZSS", "SBAS")
_UNIT = {"Code": ("m", 1.0), "Phase": ("mm", 1000.0)}
_AZ_CELL_DEG = 15.0
_EL_CELL_DEG = 5.0


# --------------------------------------------------------------------------- #
#  Build
# --------------------------------------------------------------------------- #
def build_residual_skyplot(ctx, *, skip_first_s: float = 3600.0,
                           max_points: int = 60000,
                           min_cell_rows: int = 10) -> ViewerResult:
    """Build the residual sky-plot figures.

    Parameters
    ----------
    ctx:
        The run's :class:`~gnssviz.trace_paths.TraceContext`.
    skip_first_s:
        Seconds from the first epoch left out (applied only when the run spans at
        least twice this); 0 keeps every epoch.
    max_points:
        Upper bound on the rows drawn in each scatter figure (every k-th epoch).
    min_cell_rows:
        Fewest rows a direction cell needs to be drawn in the RMS figures.
    """
    df, skipped_s, is_sd = _load_joined(ctx, skip_first_s)
    figures = []
    for meas in ("Code", "Phase"):
        sub = df[df["meas_type"] == meas]
        if sub.empty:
            continue
        figures.append(_scatter_figure(sub, meas, max_points, skipped_s, is_sd))
    for meas in ("Code", "Phase"):
        sub = df[df["meas_type"] == meas]
        if sub.empty:
            continue
        fig = _rms_figure(sub, meas, min_cell_rows, skipped_s, is_sd)
        if fig is not None:
            figures.append(fig)
    if not figures:
        raise ViewerSkip("no code or phase residual rows with a sky position")
    return ViewerResult(figures=figures,
                        summary=_summary(df, min_cell_rows, skipped_s, is_sd))


# --------------------------------------------------------------------------- #
#  Data
# --------------------------------------------------------------------------- #
def _load_joined(ctx, skip_first_s: float):
    """Residual rows with azimuth, elevation, system and Code/Phase type."""
    res = load_trace(ctx.path("measurement_residuals.csv"))
    require_cols(res, ("tow_s", "satellite", "signal", "residual_m"),
                 "measurement_residuals.csv")
    sky = load_trace(ctx.path("satellite_status_trace.csv"))
    require_cols(sky, ("tow_s", "satellite", "elevation_deg", "azimuth_deg"),
                 "satellite_status_trace.csv")
    if res.empty or sky.empty:
        raise ViewerSkip("measurement_residuals.csv or satellite_status_trace.csv has no rows")

    res = res.copy()
    sat = res["satellite"].astype(str)
    is_sd = bool(sat.str.contains("-", regex=False).any() or sat.str.contains("/", regex=False).any())
    res["sat1"] = sat.str.split(r"[-/]", n=1, regex=True).str[0]
    sig = res["signal"].astype(str)
    res["meas_type"] = np.where(sig.str.startswith("C"), "Code",
                                np.where(sig.str.startswith("L"), "Phase", ""))
    res["system"] = res["sat1"].str[0].map(_SYS_BY_LETTER).fillna("")
    res["key_t"] = np.round(res["tow_s"].to_numpy(float), 1)

    sky = sky[["tow_s", "satellite", "elevation_deg", "azimuth_deg"]].copy()
    sky["key_t"] = np.round(sky["tow_s"].to_numpy(float), 1)
    sky = sky.rename(columns={"satellite": "sat1"}).drop(columns="tow_s")
    sky["sat1"] = sky["sat1"].astype(str)
    sky = sky.drop_duplicates(["key_t", "sat1"])

    out = res.merge(sky, on=["key_t", "sat1"], how="inner")
    ok = (np.isfinite(out["residual_m"].to_numpy(float))
          & np.isfinite(out["elevation_deg"].to_numpy(float))
          & np.isfinite(out["azimuth_deg"].to_numpy(float))
          & (out["elevation_deg"].to_numpy(float) > 0.0)
          & (out["meas_type"] != "") & (out["system"] != ""))
    out = out[ok]
    if out.empty:
        raise ViewerSkip("no residual row matches a satellite position (epoch, satellite)")

    # Week roll-over safe elapsed time from the first epoch.
    t = out["tow_s"].to_numpy(float)
    if "week" in out.columns:
        t = t + 604800.0 * (out["week"].to_numpy(float) - float(out["week"].min()))
    t = t - t.min()
    out = out.assign(t_rel=t)
    skipped_s = 0.0
    if skip_first_s > 0 and t.max() >= 2.0 * skip_first_s:
        out = out[out["t_rel"] >= skip_first_s]
        skipped_s = float(skip_first_s)
    return out.reset_index(drop=True), skipped_s, is_sd


def _scaled(sub: pd.DataFrame, meas: str) -> np.ndarray:
    return sub["residual_m"].to_numpy(float) * _UNIT[meas][1]


def _subtitle(skipped_s: float, is_sd: bool) -> str:
    parts = []
    if skipped_s > 0:
        parts.append(f"first {skipped_s / 3600.0:g} h left out (convergence)")
    parts.append("between-satellite rows, drawn at the first satellite (pivot share included)"
                 if is_sd else "undifferenced rows")
    return "; ".join(parts)


def _polar_axes(title: str, cmap, clim, bar_label: str) -> Axes:
    return Axes(projection="polar", title=title, theta_zero="N", theta_dir=-1,
                rlim=(0.0, 90.0), rticks=[0, 30, 60, 90],
                rtick_labels=["90", "60", "30", "0"], cmap=cmap, clim=clim,
                x_is_datetime=False, colorbar=ColorBar(label=bar_label))


# --------------------------------------------------------------------------- #
#  Figures 1-2: signed residual per row, one panel per constellation
# --------------------------------------------------------------------------- #
def _scatter_figure(sub: pd.DataFrame, meas: str, max_points: int,
                    skipped_s: float, is_sd: bool) -> Figure:
    unit = _UNIT[meas][0]
    lim = float(np.quantile(np.abs(_scaled(sub, meas)), 0.98))
    lim = lim if np.isfinite(lim) and lim > 0 else 1.0
    cmap = strip_colormap("vik", 256)

    # Thin by epoch (every k-th) so a day of multi-system rows stays drawable.
    epochs = np.sort(sub["key_t"].unique())
    k = max(1, int(np.ceil(len(sub) / float(max(1, max_points)))))
    if k > 1:
        sub = sub[sub["key_t"].isin(epochs[::k])]

    systems = [s for s in _SYS_ORDER if (sub["system"] == s).any()]
    axes = []
    for s in systems:
        d = sub[sub["system"] == s]
        v = _scaled(d, meas)
        order = np.argsort(np.abs(v))           # largest drawn last, on top
        ax = _polar_axes(s, cmap, (-lim, lim), f"{meas} residual ({unit})")
        ax.traces = [PolarScatter(theta_deg=d["azimuth_deg"].to_numpy(float)[order],
                                  r=90.0 - d["elevation_deg"].to_numpy(float)[order],
                                  c=v[order], size=5.0)]
        axes.append(ax)
    sub_txt = _subtitle(skipped_s, is_sd) + (f"; every {k}th epoch drawn" if k > 1 else "")
    # The note goes on a second title line: a figure subtitle is hidden when the
    # first panel has a title of its own (the constellation name).
    return Figure(name=f"Sky plot - {meas.lower()} residuals",
                  title=f"Sky plot colored by {meas.lower()} residual ({unit})\n{sub_txt}",
                  axes=axes, width=6.5, height=4.6 * len(axes) + 0.8, link_x=False)


# --------------------------------------------------------------------------- #
#  Figures 3-4: residual RMS per direction cell, all constellations pooled
# --------------------------------------------------------------------------- #
def _cell_table(sub: pd.DataFrame, meas: str) -> pd.DataFrame:
    """RMS and row count per (azimuth, elevation) cell, with the cell centres."""
    az0 = np.floor(sub["azimuth_deg"].to_numpy(float) % 360.0 / _AZ_CELL_DEG) * _AZ_CELL_DEG
    el0 = np.floor(sub["elevation_deg"].to_numpy(float) / _EL_CELL_DEG) * _EL_CELL_DEG
    v = _scaled(sub, meas)
    t = pd.DataFrame({"az0": az0, "el0": el0, "sq": v * v})
    g = t.groupby(["az0", "el0"], as_index=False).agg(n=("sq", "size"), ms=("sq", "mean"))
    g["rms"] = np.sqrt(g["ms"])
    g["az_c"] = g["az0"] + 0.5 * _AZ_CELL_DEG
    g["el_c"] = g["el0"] + 0.5 * _EL_CELL_DEG
    return g


def _rms_figure(sub: pd.DataFrame, meas: str, min_cell_rows: int,
                skipped_s: float, is_sd: bool):
    unit = _UNIT[meas][0]
    g = _cell_table(sub, meas)
    g = g[g["n"] >= min_cell_rows]
    if g.empty:
        return None
    hi = float(np.quantile(g["rms"], 0.98))
    clim = (0.0, hi if np.isfinite(hi) and hi > 0 else float(g["rms"].max()))
    ax = _polar_axes("All constellations and signals", strip_colormap("viridis", 256),
                     clim, f"{meas} residual RMS ({unit})")
    ax.traces = [PolarScatter(theta_deg=g["az_c"].to_numpy(float),
                              r=90.0 - g["el_c"].to_numpy(float),
                              c=g["rms"].to_numpy(float), size=40.0)]
    return Figure(name=f"Sky plot - {meas.lower()} RMS by direction",
                  title=(f"{meas} residual RMS ({unit}) by direction: "
                         f"{_AZ_CELL_DEG:g} deg azimuth by {_EL_CELL_DEG:g} deg elevation\n"
                         + _subtitle(skipped_s, is_sd) + f"; cells with at least {min_cell_rows} rows"),
                  axes=[ax], width=7.0, height=6.6, link_x=False)


# --------------------------------------------------------------------------- #
#  Summary
# --------------------------------------------------------------------------- #
def _summary(df: pd.DataFrame, min_cell_rows: int, skipped_s: float, is_sd: bool) -> str:
    out = ["=== Residual sky plot ===", _subtitle(skipped_s, is_sd), ""]
    out.append(f"{'System':<9} {'Type':<6} {'Rows':>8} {'RMS':>10} {'Unit':>5}")
    out.append("-" * 42)
    for s in [x for x in _SYS_ORDER if (df["system"] == x).any()]:
        for meas in ("Code", "Phase"):
            d = df[(df["system"] == s) & (df["meas_type"] == meas)]
            if d.empty:
                continue
            v = _scaled(d, meas)
            out.append(f"{s:<9} {meas:<6} {len(d):>8} {np.sqrt(np.mean(v * v)):>10.3f} "
                       f"{_UNIT[meas][0]:>5}")
    for meas in ("Code", "Phase"):
        sub = df[df["meas_type"] == meas]
        if sub.empty:
            continue
        g = _cell_table(sub, meas)
        g = g[g["n"] >= min_cell_rows].copy()
        if g.empty:
            continue
        # The residual grows toward the horizon everywhere; a reflector shows as a
        # cell above the other cells of its own elevation band.
        g["ratio"] = g["rms"] / g.groupby("el0")["rms"].transform("median")
        unit = _UNIT[meas][0]
        out.append("")
        out.append(f"{meas}: the five direction cells with the largest RMS ({unit})")
        for _, r in g.sort_values("rms", ascending=False).head(5).iterrows():
            out.append(_cell_line(r))
        out.append(f"{meas}: the five cells furthest above the median of their elevation band")
        for _, r in g.sort_values("ratio", ascending=False).head(5).iterrows():
            out.append(_cell_line(r) + f"  {r.ratio:4.2f} x band median")
    return "\n".join(out)


def _cell_line(r) -> str:
    return (f"  azimuth {r.az0:5.0f}-{r.az0 + _AZ_CELL_DEG:<4.0f} "
            f"elevation {r.el0:3.0f}-{r.el0 + _EL_CELL_DEG:<3.0f} "
            f"RMS {r.rms:9.3f}  rows {int(r.n)}")


viewer = Viewer(name="residual_skyplot", title="Sky plot of code and phase residuals",
                required_csvs=("measurement_residuals.csv", "satellite_status_trace.csv"),
                build=build_residual_skyplot)
