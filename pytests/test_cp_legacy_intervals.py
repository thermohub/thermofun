# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

"""Cp records of legacy databases: one segment with equal bounds, and segments without phase transition data."""
import json
import math
import os

import pytest
import thermofun as tf

HERE = os.path.dirname(os.path.abspath(__file__))
DB = os.path.join(HERE, "test-thermoengine-thermofun.json")


def segment(lower, upper, cp):
    return {"method": {"0": "cp_ft_equation"},
            "limitsTP": {"lowerT": lower, "upperT": upper, "range": True},
            "m_heat_capacity_ft_coeffs": {"values": [cp] + [0.0] * 10}}


def engine(tmp_path, methods):
    with open(DB) as f:
        d = json.load(f)
    cal = next(s for s in d["substances"] if s["symbol"] == "Cal")
    cal["TPMethods"] = methods
    cal.pop("m_phase_trans_props", None)
    path = tmp_path / "db.json"
    path.write_text(json.dumps(d))
    return tf.ThermoEngine(str(path))


def changes(eng, T, Tr=298.15):
    at = eng.thermoPropertiesSubstance(T, 1e5, "Cal")
    ref = eng.thermoPropertiesSubstance(Tr, 1e5, "Cal")
    return at, at.enthalpy.val - ref.enthalpy.val, at.entropy.val - ref.entropy.val


@pytest.mark.parametrize("T", [273.15, 298.15, 373.15])
def test_one_segment_with_equal_bounds(tmp_path, T):
    at, dH, dS = changes(engine(tmp_path, [segment(298.15, 298.15, 100.0)]), T)
    assert at.heat_capacity_cp.val == pytest.approx(100.0, abs=1e-12)
    assert dH == pytest.approx(100.0 * (T - 298.15), abs=1e-8)
    assert dS == pytest.approx(100.0 * math.log(T / 298.15), abs=1e-10)


def test_a_segment_with_equal_bounds_holds_its_own_temperature(tmp_path):
    eng = engine(tmp_path, [segment(298.15, 298.15, 100.0)])
    status = lambda T: eng.thermoPropertiesSubstance(T, 1e5, "Cal").gibbs_energy.sta[1]
    assert "Outside temperature bounds" not in status(298.15)
    assert "Outside temperature bounds" in status(300.0)


def test_segments_without_phase_transitions(tmp_path):
    eng = engine(tmp_path, [segment(298.15, 400.0, 100.0), segment(400.0, 600.0, 120.0)])
    at, dH, dS = changes(eng, 500.0)
    assert at.heat_capacity_cp.val == pytest.approx(120.0, abs=1e-12)
    assert dH == pytest.approx(100.0 * (400.0 - 298.15) + 120.0 * 100.0, abs=1e-8)
    assert dS == pytest.approx(100.0 * math.log(400.0 / 298.15) + 120.0 * math.log(500.0 / 400.0), abs=1e-10)


@pytest.mark.parametrize("methods", [[segment(400.0, 300.0, 100.0)],
                                     [segment(298.15, 298.15, 100.0), segment(298.15, 600.0, 120.0)],
                                     [segment(298.15, 300.0, 100.0), segment(320.0, 600.0, 120.0)]])
def test_other_empty_segments_stay_errors(tmp_path, methods):
    with pytest.raises(Exception, match="temperature intervals"):
        engine(tmp_path, methods).thermoPropertiesSubstance(350.0, 1e5, "Cal")


def test_the_reference_temperature_above_the_first_segment_is_an_error(tmp_path):
    """The integration starts at Tr with the first segment: Tr = 500 K beyond its end at 400 K would shift H and S at Tr."""
    with open(DB) as f:
        d = json.load(f)
    cal = next(s for s in d["substances"] if s["symbol"] == "Cal")
    cal["Tst"] = 500.0
    cal["TPMethods"] = [segment(298.15, 400.0, 100.0), segment(400.0, 600.0, 120.0)]
    cal.pop("m_phase_trans_props", None)
    path = tmp_path / "db.json"
    path.write_text(json.dumps(d))
    with pytest.raises(Exception, match="reference temperature is above the first segment"):
        tf.ThermoEngine(str(path)).thermoPropertiesSubstance(500.0, 1e5, "Cal")
