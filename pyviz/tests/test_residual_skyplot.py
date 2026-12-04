"""Build-time tests for the residual sky-plot viewer (synthetic CSVs, no rendering).

Exercises ``build_residual_skyplot``: the join of residual rows to satellite
directions, the four figures, the between-satellite row drawn at its first
satellite, the convergence skip, the direction-cell summary and the
:class:`ViewerSkip` path when no row has a direction.
"""
import numpy as np
import pytest

from gnssviz.figures import PolarScatter
from gnssviz.trace_paths import TraceContext
from gnssviz.viewers.base import ViewerSkip
from gnssviz.viewers.residual_skyplot import build_residual_skyplot

_RES_HEAD = ("week,tow_s,satellite,signal,innovation_m,residual_m,residual_std_m,"
             "standardized_residual,redundancy,w_test,mdb_m")
_SKY_HEAD = ("week,tow_s,satellite,system,status,status_code,elevation_deg,azimuth_deg,"
             "n_signals_used,n_signals_total")


def _write(tmp_path, n_epochs=12, dt=30.0, sat_label=lambda s: s, sky_sats=("G05", "E03")):
    """G05 at azimuth 100 / elevation 15 with large residuals, E03 at 250 / 60, small."""
    res, sky = [_RES_HEAD], [_SKY_HEAD]
    geo = {"G05": (15.0, 100.0, 2.0, 0.020), "E03": (60.0, 250.0, 0.2, 0.002)}
    for k in range(n_epochs):
        tow = 259200.0 + dt * k
        sign = 1.0 if k % 2 else -1.0
        for sat, (el, az, code, phase) in geo.items():
            res.append(f"2308,{tow:.3f},{sat_label(sat)},C1C,0,{sign * code:.6f},1,0,nan,nan,nan")
            res.append(f"2308,{tow:.3f},{sat_label(sat)},L1C,0,{sign * phase:.6f},0.01,0,nan,nan,nan")
            if sat in sky_sats:
                sky.append(f"2308,{tow:.3f},{sat},X,Clean,0,{el:.3f},{az:.3f},2,2")
    (tmp_path / "measurement_residuals.csv").write_text("\n".join(res) + "\n", encoding="utf-8")
    (tmp_path / "satellite_status_trace.csv").write_text("\n".join(sky) + "\n", encoding="utf-8")


def _ctx(tmp_path):
    return TraceContext(log_dir=str(tmp_path))


def test_residual_skyplot_four_polar_figures(tmp_path):
    _write(tmp_path)
    res = build_residual_skyplot(_ctx(tmp_path), skip_first_s=0.0)
    assert len(res.figures) == 4
    code_fig, phase_fig, code_rms, phase_rms = res.figures
    assert [a.title for a in code_fig.axes] == ["GPS", "Galileo"]
    for fig in res.figures:
        for ax in fig.axes:
            assert ax.projection == "polar"
            assert ax.colorbar is not None
            assert any(isinstance(t, PolarScatter) for t in ax.traces)
    # Code in metres with symmetric limits; phase in millimetres.
    lo, hi = code_fig.axes[0].clim
    assert lo == -hi and hi == pytest.approx(2.0, rel=0.05)
    gps_phase = phase_fig.axes[0].traces[0]
    assert np.max(np.abs(gps_phase.c)) == pytest.approx(20.0)


def test_residual_skyplot_point_at_satellite_direction(tmp_path):
    _write(tmp_path)
    res = build_residual_skyplot(_ctx(tmp_path), skip_first_s=0.0)
    gps = res.figures[0].axes[0].traces[0]
    assert np.allclose(gps.theta_deg, 100.0)
    assert np.allclose(gps.r, 90.0 - 15.0)          # radius is the zenith angle


def test_residual_skyplot_between_satellite_rows_use_first_satellite(tmp_path):
    _write(tmp_path, sat_label=lambda s: f"{s}-G99")
    res = build_residual_skyplot(_ctx(tmp_path), skip_first_s=0.0)
    gps = res.figures[0].axes[0].traces[0]
    assert np.allclose(gps.theta_deg, 100.0)
    assert "between-satellite" in res.figures[0].title
    assert "between-satellite" in res.summary


def test_residual_skyplot_convergence_skip(tmp_path):
    # 4 h of 600 s epochs: the first hour (6 epochs) is left out.
    _write(tmp_path, n_epochs=24, dt=600.0)
    res = build_residual_skyplot(_ctx(tmp_path), skip_first_s=3600.0)
    gps = res.figures[0].axes[0].traces[0]
    assert len(gps.c) == 24 - 6
    assert "first 1 h left out" in res.summary
    # A run shorter than twice the skip keeps every epoch.
    res_short = build_residual_skyplot(_ctx(tmp_path), skip_first_s=3.0 * 3600.0)
    assert len(res_short.figures[0].axes[0].traces[0].c) == 24


def test_residual_skyplot_summary_cells(tmp_path):
    _write(tmp_path)
    res = build_residual_skyplot(_ctx(tmp_path), skip_first_s=0.0, min_cell_rows=5)
    s = res.summary
    assert "GPS       Code" in s and "Galileo   Phase" in s
    assert "azimuth    90-105  elevation  15-20" in s      # the G05 cell
    assert "x band median" in s


def test_residual_skyplot_skips_without_directions(tmp_path):
    _write(tmp_path, sky_sats=())
    with pytest.raises(ViewerSkip):
        build_residual_skyplot(_ctx(tmp_path), skip_first_s=0.0)
