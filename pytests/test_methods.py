# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

"""The method objects run alone from Python, with no database and no engine."""
import glob
import json
import math
import os

import pytest
import thermofun as tf


REF = tf.methods.Reference(T=298.15, P=1e5, G=-1129178.0, H=-1207600.0, S=91.7, Cp=83.47)


def test_constant_properties():
    reference = tf.methods.Reference(T=298.15, P=1e5, G=-1129178.0, H=-1207600.0, S=91.7, Cp=83.47, V=3.6934e-5)
    r = tf.methods.ConstantProperties().evaluate(500.0, 1e7, reference)
    assert r.G.val == -1129178.0 and r.Cp.val == 83.47 and r.V.val == 3.6934e-5
    with pytest.raises(ValueError, match="uses the reference value V"):   # it counted as 0
        tf.methods.ConstantProperties().evaluate(500.0, 1e7, REF)


def test_constant_cp():
    m = tf.methods.ConstantCp()
    assert m.id == "ConstantCp"
    r = m.evaluate(500.0, 1e5, REF)
    assert r.S.val == pytest.approx(91.7 + 83.47 * math.log(500.0 / 298.15), rel=1e-14)
    assert r.H.ddt == pytest.approx(83.47, rel=1e-12)


def test_cp_polynomial_and_parameters():
    a = [99.7, 0.027, -2148800.0, 0, 0, 0, 0, 0, 0, 0]
    m = tf.methods.CpPolynomial([(273.15, 2000.0)], a)
    assert m.parameterValues() == a
    r = m.evaluate(600.0, 1e5, REF)
    assert r.H.ddt == pytest.approx(r.Cp.val, rel=1e-10)
    assert r.Cp.val == pytest.approx(99.7 + 0.027 * 600 - 2148800.0 / 600**2, rel=1e-14)
    assert not r.extrapolated and m.evaluate(3000.0, 1e5, REF).extrapolated

    # a parameter derivative against finite differences; the original does not change
    d = m.parameterDerivative(1, 600.0, 1e5, REF)
    up = m.withParameter(1, a[1] + 1e-3).evaluate(600.0, 1e5, REF)
    assert d["G"] == pytest.approx((up.G.val - r.G.val) / 1e-3, rel=1e-6)
    assert m.parameterValues() == a


def test_cp_polynomial_with_a_transition():
    a = [100.0] + [0.0] * 9
    m = tf.methods.CpPolynomial([(273.15, 800.0), (800.0, 2000.0)], a + a, [tf.methods.PhaseTransition(800.0, dS=2.5, dH=2000.0, dV=1e-6)])
    assert m.evaluate(900.0, 1e5, REF).V.val == pytest.approx(1e-6)
    assert m.evaluate(900.0, 1e5, REF).H.val - m.evaluate(700.0, 1e5, REF).H.val == pytest.approx(100.0 * 200 + 2000.0)


def test_engine_runs_records_on_method_objects():
    # the substances with only methods that have code run on the new path, the others on the old one
    here = os.path.dirname(os.path.abspath(__file__))
    with_code = {"cp_ft_equation", "standard_entropy_cp_integration", "mv_constant", "mv_pvnrt", "solute_hkf88_gems", "solute_hkf88_reaktoro", "solute_aknifiev_diamond03", "landau_holland_powell98", "mv_eos_murnaghan_hp98", "mv_equation_berman88", "mv_equation_dorogokupets88", "mv_eos_birch_murnaghan_gott97", "fluid_prsv", "fluid_comp_redlich_kwong_hp91", "fluid_sterner_pitzer", "fluid_peng_robinson78", "fluid_churakov_gottschalk", "fluid_soave_redlich_kwong"}
    new_path = 0
    for path in glob.glob(os.path.join(here, "..", "Resources", "databases", "*.json")):
        engine = tf.ThermoEngine(path)
        with open(path) as f:
            data = json.load(f)
        for record in data["substances"]:
            names = {list(m["method"].values())[0].strip() for m in record.get("TPMethods") or []}
            base = {"cp_ft_equation", "standard_entropy_cp_integration", "solute_hkf88_gems", "solute_hkf88_reaktoro"} & names
            try:
                route = engine.thermoPropertiesSubstance(298.15, 1e5, record["symbol"]).info.route
                steps = route.methods if route.by == "methods" else []
            except RuntimeError:  # the record has invalid parameters: the old engine raises the same error
                with pytest.raises(RuntimeError):
                    engine.thermoPropertiesSubstance(298.15, 1e5, record["symbol"])
                continue
            if names <= with_code and len(base) == 1:
                assert steps, record["symbol"]
                new_path += 1
            elif not names <= with_code and not any(n.startswith("water_") for n in names):   # the water is by its methods too
                assert steps == [], record["symbol"]
    assert new_path > 2000


def test_constant_volume_adds_the_error_of_the_volume():
    here = os.path.dirname(os.path.abspath(__file__))
    path = os.path.join(here, "mines16-thermofun.json")
    with open(path) as f:
        record = next(r for r in json.load(f)["substances"] if r["symbol"] == "Fluorite")
    err_g = record["sm_gibbs_energy"]["errors"][0]
    err_v = record["sm_volume"]["errors"][0]  # J/bar
    engine = tf.ThermoEngine(path)
    assert engine.thermoPropertiesSubstance(298.15, 1e5, "Fluorite").info.route.methods
    # G gains V (P - Pr): the error of V (J/bar, 1e-5 m3/mol) adds with the factor P - Pr; at Pr it adds nothing (before, it
    # added without the factor, the same at every pressure)
    assert engine.thermoPropertiesSubstance(298.15, 1e5, "Fluorite").gibbs_energy.err == pytest.approx(err_g, rel=1e-14)
    P = 1e8
    tps = engine.thermoPropertiesSubstance(298.15, P, "Fluorite")
    assert tps.gibbs_energy.err == pytest.approx(math.hypot(err_g, (P - 1e5) * err_v * 1e-5), rel=1e-12)


def test_the_route_gives_the_contribution_of_each_method():
    here = os.path.dirname(os.path.abspath(__file__))
    engine = tf.ThermoEngine(os.path.join(here, "test-thermoengine-thermofun.json"))
    route = engine.thermoPropertiesSubstance(400.0, 1e7, "Quartz").info.route
    if route.methods:
        assert route.methods[0].method == "CpPolynomial"
        assert route.total()["G"] == pytest.approx(engine.thermoPropertiesSubstance(400.0, 1e7, "Quartz").gibbs_energy.val, rel=1e-12)


def test_the_route_of_a_result_says_how_it_came():
    engine = tf.ThermoEngine(os.path.join(os.path.dirname(os.path.abspath(__file__)), "test-aq17-gem-lma-thermofun.json"))
    plain = engine.thermoPropertiesSubstance(373.15, 1e6, "Ca+2")
    route = plain.info.route
    assert route.by == "methods"
    assert [m.method for m in route.methods] == ["HKF88"]
    assert route.methods[-1].contribution["G"] == pytest.approx(plain.gibbs_energy.val)
    assert route.conversions == []
    assert engine.thermoPropertiesSubstance(373.15, 1e6, "H+").info.route.by == "hydrogen_ion"
    assert engine.thermoPropertiesSubstance(373.15, 1e6, "H2O@").info.route.by == "methods"
    defined = engine.thermoPropertiesSubstance(373.15, 1e6, "H4SiO4@").info.route
    assert defined.by == "reaction" and defined.needs[0].role == "defining_reaction" and defined.needs[0].route.symbol == "H4SiO4@" and defined.methods == []
