# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

# A log K table in T and P, as GEM-Selektor writes it (logk_lagrange_interp): one row of log K in T for each pressure,
# Lagrange of order 1 in T and in P (bilinear), as LagranInterp of GEMS. Outside the table it is an error, as in GEMS.

import json

import pytest
import thermofun as tf

T = [300.0, 400.0, 500.0]
P = [1e5, 1e8]                                  # Pa
ROWS = [[1.0, 2.0, 4.0], [0.0, 1.0, 2.0]]       # log K at each P, in T


def reaction(table, interpolation=True):
    method = {"method": {"8": "logk_lagrange_interp"}, "tp_table": table}
    if interpolation:
        method.update({"interpolation": "lagrange", "interpolation_order": 1})
    return {"symbol": "AB", "Tst": 298.15, "Pst": 100000, "TPMethods": [method],
            "reactants": [{"coefficient": -1, "symbol": "A"}, {"coefficient": 1, "symbol": "AB"}]}


def engine(tmp_path, *reactions):
    path = tmp_path / "logk.json"
    path.write_text(json.dumps({"elements": [], "substances": [], "reactions": list(reactions)}))
    return tf.ThermoEngine(tf.Database(str(path)))


def logk(e, T, P):
    return e.thermoPropertiesReaction(T, P, "AB").log_equilibrium_constant.val


def test_the_nodes_of_the_table_are_reproduced(tmp_path):
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": P, "logK": ROWS[0] + ROWS[1]}))
    for j, p in enumerate(P):
        for i, t in enumerate(T):
            assert logk(e, t, p) == pytest.approx(ROWS[j][i], abs=1e-12), (t, p)


def test_between_the_nodes_it_is_bilinear(tmp_path):
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": P, "logK": ROWS[0] + ROWS[1]}))
    Pm = (P[0] + P[1]) / 2
    assert logk(e, 350.0, P[0]) == pytest.approx(1.5, abs=1e-12)
    assert logk(e, 400.0, Pm) == pytest.approx(1.5, abs=1e-12)
    assert logk(e, 450.0, Pm) == pytest.approx((3.0 + 1.5) / 2, abs=1e-12)


def test_outside_the_pressures_of_the_table_is_an_error(tmp_path):
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": P, "logK": ROWS[0] + ROWS[1]}))
    with pytest.raises(Exception, match="Pressure outside"):
        logk(e, 400.0, 2e8)


def test_a_table_in_t_only_is_used_at_every_pressure(tmp_path):
    e = engine(tmp_path, reaction({"temperatures": T, "logK": ROWS[0]}))
    assert logk(e, 350.0, 1e5) == pytest.approx(1.5, abs=1e-12)
    assert logk(e, 350.0, 5e7) == pytest.approx(1.5, abs=1e-12)


def test_the_legacy_writer_keeps_the_table_and_its_interpolation(tmp_path):
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": P, "logK": ROWS[0] + ROWS[1]}))
    written = json.loads(e.database().toLegacyJson(False))
    method = written["reactions"][0]["TPMethods"][0]
    assert method["tp_table"]["logK"] == ROWS[0] + ROWS[1]
    assert method["tp_table"]["pressures"] == P
    assert (method["interpolation"], method["interpolation_order"]) == ("lagrange", 1)
    again = tmp_path / "again.json"
    again.write_text(json.dumps(written))
    assert logk(tf.ThermoEngine(tf.Database(str(again))), 450.0, 5.005e7) == pytest.approx(2.25, abs=1e-12)


def substance(symbol, methods, G, V, reaction=None):
    s = {"symbol": symbol, "formula": "Ca", "formula_charge": 0, "name": symbol, "Tst": 298.15, "Pst": 100000,
         "class_": {"0": "SC_COMPONENT"}, "aggregate_state": {"3": "AS_CRYSTAL"}, "TPMethods": [{"method": m} for m in methods],
         "sm_gibbs_energy": {"values": [G], "units": ["J/mol"]}, "sm_enthalpy": {"values": [G], "units": ["J/mol"]},
         "sm_entropy_abs": {"values": [50.0], "units": ["J/(mol*K)"]},
         "sm_heat_capacity_p": {"values": [40.0], "units": ["J/(mol*K)"]}, "sm_volume": {"values": [V], "units": ["J/bar"]}}
    if reaction:
        s["reaction"] = reaction
        s["thermo_calculation_type"] = {"1": "REACDC"}
    return s


def test_a_substance_of_a_table_in_t_and_p_gets_its_pressure_from_the_table_only(tmp_path):
    # the product has its own volume method; the table in P already holds the effect of P, so it is not added again
    A = substance("A", [{"0": "cp_ft_equation"}, {"34": "mv_constant"}], -1e5, 0.0)
    A["TPMethods"][0]["m_heat_capacity_ft_coeffs"] = {"values": [40.0]}
    A["TPMethods"][0]["limitsTP"] = {"lowerT": 273.15, "upperT": 2000.0}
    AB = substance("AB", [{"34": "mv_constant"}], 0.0, 10.0, reaction="AB")
    path = tmp_path / "logk.json"
    path.write_text(json.dumps({"elements": [], "substances": [A, AB],
                                "reactions": [reaction({"temperatures": T, "pressures": P, "logK": ROWS[0] + ROWS[1]})]}))
    e = tf.ThermoEngine(tf.Database(str(path)))
    G = lambda p: e.thermoPropertiesSubstance(400.0, p, "AB").gibbs_energy.val
    dlogK = ROWS[1][1] - ROWS[0][1]
    assert G(P[1]) - G(P[0]) == pytest.approx(-8.31451 * 2.302585093 * 400.0 * dlogK, rel=1e-4)


def test_a_first_row_at_p_0_is_on_the_saturation_curve(tmp_path):
    # in GEMS P = 0 means the saturation pressure of water (at least 1 bar): the first row is there
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": [0.0, 1e8], "logK": ROWS[0] + ROWS[1]}))
    psat = e.saturationPressure(450.0)          # 9.3 bar
    assert logk(e, 450.0, 0.0) == pytest.approx(3.0, abs=1e-9)
    assert logk(e, 450.0, psat) == pytest.approx(3.0, abs=1e-9)
    assert logk(e, 450.0, 1e5) == pytest.approx(3.0, abs=1e-9)      # below the saturation pressure: the first row
    mid = (psat + 1e8) / 2
    assert logk(e, 450.0, mid) == pytest.approx((3.0 + 1.5) / 2, abs=1e-9)
    assert logk(e, 350.0, 1e5) == pytest.approx(1.5, abs=1e-12)     # below 100 C: the first row is at 1 bar


R_LN10 = 8.31451 * 2.302585093


def numeric(f, x, h):
    return (f(x + h) - f(x - h)) / (2 * h)


@pytest.mark.parametrize("first", [1e5, 0.0])
def test_the_derivatives_follow_the_table(tmp_path, first):
    # also with a first row on the saturation curve, whose pressure moves with T
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": [first, 1e8], "logK": ROWS[0] + ROWS[1]}))
    t, p = 450.0, 5e7
    r = e.thermoPropertiesReaction(t, p, "AB")
    K = lambda T_, P_: e.thermoPropertiesReaction(T_, P_, "AB")
    dKdP = numeric(lambda x: K(t, x).log_equilibrium_constant.val, p, 1e3)
    dKdT = numeric(lambda x: K(x, p).log_equilibrium_constant.val, t, 1e-3)
    assert r.log_equilibrium_constant.ddp == pytest.approx(dKdP, rel=1e-6)
    assert r.log_equilibrium_constant.ddt == pytest.approx(dKdT, rel=1e-6)
    assert r.reaction_volume.val == pytest.approx(numeric(lambda x: K(t, x).reaction_gibbs_energy.val, p, 1e3), rel=1e-6)
    assert r.reaction_gibbs_energy.ddp == pytest.approx(r.reaction_volume.val, rel=1e-9)
    assert r.reaction_enthalpy.val == pytest.approx(R_LN10 * t * t * dKdT, rel=1e-6)
    assert r.reaction_enthalpy.ddt == pytest.approx(r.reaction_heat_capacity_cp.val, rel=1e-6)
    assert r.reaction_gibbs_energy.ddt == pytest.approx(-r.reaction_entropy.val, rel=1e-9)


def test_two_pressures_with_one_row_is_an_error(tmp_path):
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": P, "logK": ROWS[0]}))
    with pytest.raises(Exception, match="not usable"):
        logk(e, 400.0, 1e5)


def test_pressures_that_do_not_increase_are_an_error(tmp_path):
    e = engine(tmp_path, reaction({"temperatures": T, "pressures": [1e5, 1e5], "logK": ROWS[0] + ROWS[1]}))
    with pytest.raises(Exception, match="must increase"):
        logk(e, 400.0, 1e5)


@pytest.mark.parametrize("first", [1e5, 0.0])
def test_a_negative_interpolation_order_is_an_error(tmp_path, first):
    record = reaction({"temperatures": T, "pressures": [first, 1e8], "logK": ROWS[0] + ROWS[1]})
    record["TPMethods"][0]["interpolation_order"] = -1
    e = engine(tmp_path, record)
    with pytest.raises(Exception, match="interpolation order"):
        logk(e, 450.0, 5e7)


@pytest.mark.parametrize("pressures, sensitive", [(P, False), (None, False), ("volume method", True)],
                         ids=["in T and P", "in T only", "in T only with ReactionConstantVolume"])
def test_the_reference_volume_counts_only_with_a_method_in_p(tmp_path, pressures, sensitive):
    # a table in P gives the volume itself; a table in T only does not change with P, so the volume of the record is not
    # used (V not defined, V2-MTH-030) unless a pressure method takes it
    in_p = isinstance(pressures, list)
    table = {"temperatures": T, "logK": ROWS[0] + ROWS[1] if in_p else ROWS[0]}
    if in_p:
        table["pressures"] = pressures
    record = dict(reaction(table), drsm_volume={"values": [2.0]})
    if pressures == "volume method":
        record["TPMethods"] = record["TPMethods"] + [{"method": {"13": "dr_volume_constant"}}]
    e = engine(tmp_path, record)
    d = e.parameterSensitivities(400.0, 5e7, "AB", [("AB", "", "dV")], kind="reaction")["dV"]["AB/dV"]
    assert (d != 0.0) == sensitive
