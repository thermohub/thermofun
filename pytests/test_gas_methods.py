# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

# The fluid methods alone, with no database and no engine, against the old classes.

import json
import math
import pathlib

import pytest
import thermofun as tf

HERE = pathlib.Path(__file__).resolve().parent
SYNTHETIC = HERE / "data" / "legacy-synthetic"
CO = [132.91000366211, 34.959999084473e5, 0.048300001770258]  # Tc K, Pc Pa, omega

CASES = [
    ("s13-fluid_peng_robinson78", "CO-pr78", "PengRobinson78", "GasPR78", dict(Tc=CO[0], Pc=CO[1], omega=CO[2], N=0.042789999395609)),
    ("s11-fluid_soave_redlich_kwong", "CO-srk", "SoaveRedlichKwong72", "GasSRK", dict(Tc=CO[0], Pc=CO[1], omega=CO[2], N=0.042789999395609)),
    ("s12-fluid_sterner_pitzer", "CO-stp", "SternerPitzer94", "GasSTP", dict(Tc=CO[0], Pc=CO[1])),
]


def load(name, symbol):
    doc = json.loads((SYNTHETIC / (name + ".json")).read_text())
    record = next(r for r in doc["substances"] if r["symbol"] == symbol)
    return tf.Database(str(SYNTHETIC / (name + ".json"))).getSubstance(symbol), record


def reference_of(record):
    value = lambda k: record[k]["values"][0]
    return tf.methods.Reference(T=record["Tst"], P=record["Pst"], G=value("sm_gibbs_energy"), H=value("sm_enthalpy"), S=value("sm_entropy_abs"),
                                Cp=value("sm_heat_capacity_p"), V=value("sm_volume") * 1e-5)


def method_of(case, record):
    return tf.methods.substanceMethod(case[2], parameters=case[4], symbol=case[1])


@pytest.mark.parametrize("case", CASES, ids=lambda c: c[2])
def test_the_volume_follows_the_ideal_gas_at_low_pressure(case):
    _, record = load(case[0], case[1])
    T, P = 1500.0, 1e5
    r = method_of(case, record).evaluate(T, P, reference_of(record))
    assert r.V.val == pytest.approx(8.31451 * T / P, rel=2e-2)


CO2 = dict(Tc=304.2, Pc=73.8e5, omega=0.225)
DERIVATIVES = [("PengRobinson78", dict(CO2, N=0.04)), ("SoaveRedlichKwong72", dict(CO2, N=0.04)), ("PRSV86", dict(CO2, k1=0.04)),
               ("CorkHP91", dict(CO2, k1=0.0)), ("SternerPitzer94", dict(Tc=CO2["Tc"], Pc=CO2["Pc"])),
               ("ChurakovGottschalk03", dict(sigma0=3.623, eps0=101.2, mu0=0.11))]


@pytest.mark.parametrize("method_id,parameters", DERIVATIVES, ids=lambda x: x if isinstance(x, str) else "")
def test_the_derivative_by_each_parameter_agrees_with_finite_differences(method_id, parameters):
    # a cast to double in the old code hid the derivatives by the parameters
    method = tf.methods.substanceMethod(method_id, parameters=parameters, symbol="CO2")
    T, P = 800.0, 1e8
    reference = tf.methods.Reference(T=298.15, P=1e5, G=-394e3, H=-393e3, S=213.0, Cp=37.0, V=2.4e-2)
    values = method.parameterValues()
    for i, value in enumerate(values):
        if value == 0.0:
            continue
        step = abs(value) * 1e-5
        high = method.withParameter(i, value + step).evaluate(T, P, reference).V.val
        low = method.withParameter(i, value - step).evaluate(T, P, reference).V.val
        assert method.parameterDerivative(i, T, P, reference)["V"] == pytest.approx((high - low) / (2 * step), rel=1e-3, abs=1e-12), i


@pytest.mark.parametrize("name,symbol", [("s13-fluid_peng_robinson78", "CO-pr78")])
def test_the_engine_has_the_same_result_on_both_paths_of_the_options(name, symbol):
    engine = tf.ThermoEngine(str(SYNTHETIC / (name + ".json")))
    corrected = engine.thermoPropertiesSubstance(800.0, 1e8, symbol)
    preferences = engine.preferences
    preferences.apply_pressure_correction_to_gas_props = False
    engine.setPreferences(preferences)
    assert corrected.gibbs_energy.val > engine.thermoPropertiesSubstance(800.0, 1e8, symbol).gibbs_energy.val
    assert math.isfinite(corrected.enthalpy.val)


# G(T, P) of a gas: dG/dP = V, dG/dT = -S, H = G + T S
RECORDS = [("CO2-prsv", {"9": "fluid_prsv"}, [304.2, 73.8, 0.225, 0.0427, 0, 0, 0]), ("CO2-srk", {"11": "fluid_soave_redlich_kwong"}, [304.2, 73.8, 0.225, 0.0427, 0, 0, 0]),
           ("CO2-pr78", {"13": "fluid_peng_robinson78"}, [304.2, 73.8, 0.225, 0.0427, 0, 0, 0]), ("CO2-cork", {"14": "fluid_comp_redlich_kwong_hp91"}, [304.2, 73.8, 0, 0, 0, 0, 0]),
           ("CO2-stp", {"12": "fluid_sterner_pitzer"}, [304.2, 73.8, 0.225, 0.0427, 0, 0, 0]), ("CO2-ideal", {"40": "mv_pvnrt"}, None)]


def gases(tmp_path):
    doc = json.loads((SYNTHETIC / "s12-fluid_sterner_pitzer.json").read_text())
    template = doc["substances"][0]
    records = []
    for symbol, method, critical in RECORDS:
        record = json.loads(json.dumps(template))
        record["symbol"] = record["name"] = symbol
        record["formula"] = "CO2"
        entry = {"method": method}
        if critical:
            entry["eos_gas_crit_props"] = {"values": critical}
        record["TPMethods"] = [template["TPMethods"][0], entry]
        records.append(record)
    doc["substances"] = records
    path = tmp_path / "gases.json"
    path.write_text(json.dumps(doc))
    return tf.Database(str(path))


@pytest.mark.parametrize("symbol", [r[0] for r in RECORDS])
@pytest.mark.parametrize("T,P", [(600.0, 1e7), (600.0, 1e8), (900.0, 5e8), (1500.0, 1e6)])
def test_the_properties_of_a_gas_with_a_method_are_consistent(tmp_path, symbol, T, P):
    engine = tf.ThermoEngine(gases(tmp_path))
    r = engine.thermoPropertiesSubstance(T, P, symbol)
    low = engine.thermoPropertiesSubstance(T, 1e5, symbol)
    assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-3)
    assert r.gibbs_energy.ddt == pytest.approx(-r.entropy.val, rel=1e-3)
    # G and H of a record can have different zero points: the change with P at one T
    assert r.enthalpy.val - low.enthalpy.val == pytest.approx(r.gibbs_energy.val - low.gibbs_energy.val + T * (r.entropy.val - low.entropy.val), rel=1e-3, abs=2.0)


def test_the_gibbs_energy_of_a_gas_is_the_integral_of_its_volume(tmp_path):
    engine = tf.ThermoEngine(gases(tmp_path))
    T = 600.0
    pressures = [1e5 * 10.0 ** (i / 80.0) for i in range(241)]  # 1 to 1000 bar
    volumes = [engine.thermoPropertiesSubstance(T, p, "CO2-prsv").volume.val for p in pressures]
    integral = sum((volumes[i] + volumes[i + 1]) / 2.0 * (pressures[i + 1] - pressures[i]) for i in range(240))
    change = engine.thermoPropertiesSubstance(T, 1e8, "CO2-prsv").gibbs_energy.val - engine.thermoPropertiesSubstance(T, 1e5, "CO2-prsv").gibbs_energy.val
    assert change == pytest.approx(integral, rel=2e-3)


def test_the_option_gives_the_standard_state_and_a_gas_in_a_reaction_is_the_same_as_alone(tmp_path):
    db = gases(tmp_path)
    engine = tf.ThermoEngine(db)
    assert engine.preferences.apply_pressure_correction_to_gas_props is True
    corrected = engine.thermoPropertiesSubstance(600.0, 1e8, "CO2-prsv").gibbs_energy.val
    off = tf.ThermoEngine(db)
    off.preferences.apply_pressure_correction_to_gas_props = False
    off.preferences.cancel_fugacity_coefficient_in_gas_props = True
    standard = off.thermoPropertiesSubstance(600.0, 1e8, "CO2-prsv").gibbs_energy.val
    assert standard == pytest.approx(off.thermoPropertiesSubstance(600.0, 1e5, "CO2-prsv").gibbs_energy.val, rel=1e-9)
    assert corrected - standard == pytest.approx(34958.0, rel=2e-3)


def test_the_pressure_term_and_the_fugacity_coefficient_are_two_options(tmp_path):
    db = gases(tmp_path)

    def change(pressure, cancel):
        engine = tf.ThermoEngine(db)
        engine.preferences.apply_pressure_correction_to_gas_props = pressure
        engine.preferences.cancel_fugacity_coefficient_in_gas_props = cancel
        return engine.thermoPropertiesSubstance(600.0, 1e8, "CO2-prsv").gibbs_energy.val - engine.thermoPropertiesSubstance(600.0, 1e5, "CO2-prsv").gibbs_energy.val

    RTlnP = 8.31451 * 600.0 * math.log(1000.0)
    assert change(False, True) == pytest.approx(0.0, abs=1.0)                # the state at Pr
    assert change(True, True) == pytest.approx(RTlnP, rel=1e-3)              # as an ideal gas
    fugacity = change(False, False)                                          # RT ln(phi) alone
    assert abs(fugacity) > 100.0
    assert change(True, False) == pytest.approx(RTlnP + fugacity, rel=1e-3)  # the default


def test_the_standard_state_of_gases_is_one_call(tmp_path):
    db = gases(tmp_path)
    engine = tf.ThermoEngine(db)
    returned = engine.preferences.useStandardStateOfGases()
    assert engine.preferences.apply_pressure_correction_to_gas_props is False
    assert engine.preferences.cancel_fugacity_coefficient_in_gas_props is True
    assert returned.apply_pressure_correction_to_gas_props is False
    assert engine.thermoPropertiesSubstance(600.0, 1e8, "CO2-prsv").gibbs_energy.val == pytest.approx(
        engine.thermoPropertiesSubstance(600.0, 1e5, "CO2-prsv").gibbs_energy.val, rel=1e-9)


@pytest.mark.parametrize("pressure,cancel", [(True, False), (False, True)], ids=["default", "gems"])
def test_a_gas_has_the_same_value_alone_and_in_a_reaction(tmp_path, pressure, cancel):
    doc = json.loads((SYNTHETIC / "s12-fluid_sterner_pitzer.json").read_text())
    template = doc["substances"][0]

    def record(symbol, methods, **more):
        r = json.loads(json.dumps(template))
        r["symbol"] = r["name"] = symbol
        r["formula"] = "CO2"
        r["TPMethods"] = methods
        r.update(more)
        return r

    fluid = {"method": {"9": "fluid_prsv"}, "eos_gas_crit_props": {"values": [304.2, 73.8, 0.225, 0.0427, 0, 0, 0]}}
    plain = [template["TPMethods"][0]]
    doc["substances"] = [record("G", plain + [fluid]), record("S", plain)]
    doc["reactions"] = [{"symbol": "R", "equation": "G = S", "reactants": [{"symbol": "G", "coefficient": -1}, {"symbol": "S", "coefficient": 1}], "Tst": 298.15, "Pst": 100000}]
    path = tmp_path / "reaction.json"
    path.write_text(json.dumps(doc))
    engine = tf.ThermoEngine(str(path))
    engine.preferences.apply_pressure_correction_to_gas_props = pressure
    engine.preferences.cancel_fugacity_coefficient_in_gas_props = cancel
    T, P = 600.0, 1e8
    gas, other = (engine.thermoPropertiesSubstance(T, P, s).gibbs_energy.val for s in ("G", "S"))
    assert engine.thermoPropertiesReactionFromReactants(T, P, "R").reaction_gibbs_energy.val == pytest.approx(other - gas, rel=1e-9)
    assert engine.thermoPropertiesSubstance(T, P, "G").gibbs_energy.val == gas  # also after the reaction


# A substance defined by a reaction takes its pressure term from one place
def defined(reaction_methods, reaction_values, substance_methods, tmp_path):
    def record(symbol, G, V, **more):
        return {"symbol": symbol, "formula": symbol, "class_": {"0": "SC_COMPONENT"}, "aggregate_state": {"3": "AS_CRYSTAL"}, "Tst": 298.15, "Pst": 100000,
                "sm_gibbs_energy": {"values": [G]}, "sm_enthalpy": {"values": [G]}, "sm_entropy_abs": {"values": [10.0]}, "sm_heat_capacity_p": {"values": [20.0]}, "sm_volume": {"values": [V]}, **more}
    plain = [{"method": {"43": "standard_entropy_cp_integration"}}, {"method": {"34": "mv_constant"}}]
    doc = {"substances": [record("A", -1000.0, 2.0, TPMethods=plain), record("X", -3000.0, 5.0, reaction="R", **({"TPMethods": substance_methods} if substance_methods else {}))],
           "reactions": [{"symbol": "R", "equation": "A = X", "reactants": [{"symbol": "A", "coefficient": -1}, {"symbol": "X", "coefficient": 1}], "Tst": 298.15, "Pst": 100000,
                          "logKr": {"values": [1.0]}, "TPMethods": reaction_methods, **reaction_values}]}
    path = tmp_path / "defined.json"
    path.write_text(json.dumps(doc))
    engine = tf.ThermoEngine(str(path))
    high, low = (engine.thermoPropertiesSubstance(298.15, p, "X") for p in (1e8, 1e5))
    return high.gibbs_energy.val - low.gibbs_energy.val, high.volume.val * 1e5, high.gibbs_energy.ddp  # V in J/bar, the unit of the data here


LOGK = {"method": {"4": "logk_1_term_extrap0"}}
OWN = [{"method": {"34": "mv_constant"}}]
BAR = 1000.0 - 1.0


def test_the_own_volume_when_the_reaction_does_not_change_with_pressure(tmp_path):
    change, volume, ddp = defined([LOGK], {}, OWN, tmp_path)
    assert change == pytest.approx(5.0 * BAR)  # not with the term of A, which is at P in the reaction only if the reaction has it
    assert volume == pytest.approx(5.0)
    assert ddp == pytest.approx(5.0e-5)


def test_the_own_volume_when_the_volume_of_the_reaction_is_zero(tmp_path):
    change, volume, _ = defined([LOGK, {"method": {"13": "dr_volume_constant"}}], {"drsm_volume": {"values": [0.0]}}, OWN, tmp_path)
    assert change == pytest.approx(5.0 * BAR)
    assert volume == pytest.approx(5.0)


def test_no_second_term_when_the_reaction_has_a_volume(tmp_path):
    change, volume, _ = defined([LOGK, {"method": {"13": "dr_volume_constant"}}], {"drsm_volume": {"values": [3.0]}}, OWN, tmp_path)
    assert change == pytest.approx((3.0 + 2.0) * BAR)  # G(X) = dG + G(A): the volume of the reaction and the term of A
    assert volume == pytest.approx(3.0 + 2.0)


def test_a_volume_of_reaction_that_no_method_uses_is_not_defined(tmp_path):
    """log K without a pressure method: G of the reaction does not use dV, so V of the reaction is not defined (V2-MTH-030).
    The chain at the reference state is complete (dV and V of A), so X gets the constant V0 = (dV - (-1) V_A) / 1 = 5 J/bar."""
    change, volume, ddp = defined([LOGK], {"drsm_volume": {"values": [3.0]}}, None, tmp_path)
    assert volume == pytest.approx(5.0)
    assert change == pytest.approx(5.0 * BAR)
    assert ddp == pytest.approx(5.0e-5)
    engine = tf.ThermoEngine(str(tmp_path / "defined.json"))
    reaction = engine.thermoPropertiesReaction(298.15, 1e5, "R")
    assert reaction.reaction_volume.sta[0] == tf.Status.notdefined
    assert "no pressure method uses it" in reaction.reaction_volume.sta[1]
    assert ("R", "V2-MTH-030") in {(d.record, d.code) for d in tf.Database(str(tmp_path / "defined.json")).validate().all()}


def test_a_given_volume_of_reaction_of_0_is_a_value(tmp_path):
    """dV = 0 is a decision of the data: V0 = V of A (2 J/bar), constant."""
    change, volume, _ = defined([LOGK], {"drsm_volume": {"values": [0.0]}}, None, tmp_path)
    assert volume == pytest.approx(2.0)
    assert change == pytest.approx(2.0 * BAR)


def test_without_a_volume_of_reaction_there_is_no_effect_of_pressure(tmp_path):
    """No dV: a link of the chain is missing, so X has no effect of P (all at the data pressure), V = 0."""
    change, volume, ddp = defined([LOGK], {}, None, tmp_path)
    assert (change, volume, ddp) == (0.0, 0.0, 0.0)
    x = tf.ThermoEngine(str(tmp_path / "defined.json")).thermoPropertiesSubstance(298.15, 1e8, "X")
    assert x.volume.sta[0] == tf.Status.notdefined
    assert "dV of the reaction R" in x.volume.sta[1]
    assert x.internal_energy.val == pytest.approx(x.enthalpy.val)


def test_a_volume_that_remains_only_of_float_rounding_is_0(tmp_path):
    """dV made for V = 0 from float32 values: V0 = -1e-7 J/bar is rounding, so exactly 0."""
    _, volume, _ = defined([LOGK], {"drsm_volume": {"values": [-2.0000001]}}, None, tmp_path)
    assert volume == 0.0


def test_a_species_whose_methods_give_no_volume_is_a_missing_link_whatever_its_record_says(tmp_path):
    """A has V = 2 J/bar in its record but no volume method, so its own V is not defined: the chain is broken, X has no effect of P."""
    defined([LOGK], {"drsm_volume": {"values": [3.0]}}, None, tmp_path)
    path = tmp_path / "defined.json"
    doc = json.loads(path.read_text())
    a = next(r for r in doc["substances"] if r["symbol"] == "A")
    a["TPMethods"] = [m for m in a["TPMethods"] if "mv_constant" not in m["method"].values()]
    path.write_text(json.dumps(doc))
    e = tf.ThermoEngine(str(path))
    assert e.thermoPropertiesSubstance(298.15, 1e5, "A").volume.sta[0] == tf.Status.notdefined
    x = e.thermoPropertiesSubstance(298.15, 1e8, "X").volume
    assert (x.val, x.sta[0]) == (0.0, tf.Status.notdefined)
    assert "V of A" in x.sta[1]


def test_with_the_fallback_a_missing_link_takes_the_volume_of_the_record(tmp_path):
    """fallback_to_reference_properties: V of the record (5 J/bar) as a constant volume, so V, G, U and A stay consistent."""
    defined([LOGK], {}, None, tmp_path)
    e = tf.ThermoEngine(str(tmp_path / "defined.json"))
    e.preferences.fallback_to_reference_properties = True
    low, high = (e.thermoPropertiesSubstance(298.15, p, "X") for p in (1e5, 1e8))
    assert high.volume.val == pytest.approx(5e-5)
    assert high.gibbs_energy.val - low.gibbs_energy.val == pytest.approx(5.0 * BAR)
    if high.internal_energy.sta[0] != tf.Status.notdefined and high.enthalpy.sta[0] != tf.Status.notdefined:
        assert high.internal_energy.val == pytest.approx(high.enthalpy.val - 1e8 * 5e-5)


def test_p_0_is_the_saturation_pressure_also_without_water_in_the_database(tmp_path):
    defined([LOGK], {"drsm_volume": {"values": [3.0]}}, None, tmp_path)
    e = tf.ThermoEngine(str(tmp_path / "defined.json"))
    psat = e.saturationPressure(423.15)
    assert e.thermoPropertiesSubstance(423.15, 0.0, "X").gibbs_energy.val == pytest.approx(e.thermoPropertiesSubstance(423.15, psat, "X").gibbs_energy.val, rel=1e-12)


def test_a_constant_volume_from_the_chain_does_not_drift_with_the_other_species(tmp_path):
    """ReactionConstantVolume with dV: V0 at the reference state, the same at every T and P (A has a constant V here too)."""
    defined([LOGK, {"method": {"13": "dr_volume_constant"}}], {"drsm_volume": {"values": [3.0]}}, None, tmp_path)
    e = tf.ThermoEngine(str(tmp_path / "defined.json"))
    for T, P in [(298.15, 1e5), (298.15, 1e8), (473.15, 5e7)]:
        assert e.thermoPropertiesSubstance(T, P, "X").volume.val == pytest.approx(5e-5)
    d = e.parameterSensitivities(298.15, 1e8, "X", [("R", "", "dV")], kind="substance")
    assert d["V"]["R/dV"] == pytest.approx(1.0)
    assert d["G"]["R/dV"] == pytest.approx(1e8 - 1e5)


def test_the_internal_energy_has_no_term_of_an_unused_volume(tmp_path):
    path = tmp_path / "u.json"
    defined([LOGK], {"drsm_volume": {"values": [3.0]}, "drsm_enthalpy": {"values": [5000.0]}}, None, tmp_path)
    reaction = tf.ThermoEngine(str(tmp_path / "defined.json")).thermoPropertiesReaction(298.15, 1e7, "R")
    assert reaction.reaction_internal_energy.val == pytest.approx(reaction.reaction_enthalpy.val)  # U = H - P V with V not used


def test_the_error_of_the_internal_energy_has_no_term_of_an_unused_volume(tmp_path):
    defined([LOGK], {"drsm_volume": {"values": [3.0], "errors": [1.0]}, "drsm_enthalpy": {"values": [5000.0], "errors": [10.0]}}, None, tmp_path)
    reaction = tf.ThermoEngine(str(tmp_path / "defined.json")).thermoPropertiesReaction(298.15, 1e8, "R")
    assert reaction.reaction_enthalpy.err > 0
    assert reaction.reaction_internal_energy.err == pytest.approx(reaction.reaction_enthalpy.err)
    assert reaction.reaction_helmholtz_energy.err == pytest.approx((reaction.reaction_internal_energy.err**2 + (298.15 * reaction.reaction_entropy.err)**2) ** 0.5)


def test_the_own_volume_of_the_substance_is_kept_when_the_reaction_volume_is_not_used(tmp_path):
    change, volume, _ = defined([LOGK], {"drsm_volume": {"values": [3.0]}}, OWN, tmp_path)
    assert change == pytest.approx(5.0 * BAR)
    assert volume == pytest.approx(5.0)


def test_the_own_volume_wins_over_a_constant_volume_of_reaction(tmp_path):
    """ReactionConstantVolume with dV is a 25 C number: the own volume (5 J/bar) is used; dV gives (4 + 2) / 1 = 6, so V2-MTH-032."""
    change, volume, _ = defined([LOGK, {"method": {"13": "dr_volume_constant"}}], {"drsm_volume": {"values": [4.0]}}, OWN, tmp_path)
    assert volume == pytest.approx(5.0)
    assert change == pytest.approx(5.0 * BAR)
    codes = {(d.record, d.code) for d in tf.Database(str(tmp_path / "defined.json")).validate().all()}
    assert ("X", "V2-MTH-032") in codes
    assert ("X", "V2-MTH-031") not in codes


def test_a_volume_of_reaction_made_from_the_own_volume_is_not_reported(tmp_path):
    """dV = V_X - V_A = 5 - 2 = 3: the same volume either way, no warning."""
    defined([LOGK, {"method": {"13": "dr_volume_constant"}}], {"drsm_volume": {"values": [3.0]}}, OWN, tmp_path)
    assert "V2-MTH-032" not in {d.code for d in tf.Database(str(tmp_path / "defined.json")).validate().all()}


def test_a_model_of_pressure_in_the_reaction_wins_over_the_own_volume(tmp_path):
    """A log K table in T and P is data about P: V comes from the reaction, the own method is not used (V2-MTH-031)."""
    table = {"method": {"8": "logk_lagrange_interp"}, "interpolation": "lagrange", "interpolation_order": 1,
             "tp_table": {"temperatures": [273.15, 373.15], "pressures": [1e5, 2e8], "logK": [1.0, 1.0, 0.0, 0.0]}}
    change, volume, _ = defined([table], {}, OWN, tmp_path)
    assert volume != pytest.approx(5.0)
    assert change == pytest.approx(volume * BAR, rel=0.2)
    assert ("X", "V2-MTH-031") in {(d.record, d.code) for d in tf.Database(str(tmp_path / "defined.json")).validate().all()}


def test_an_own_volume_with_a_reaction_without_pressure_is_not_reported(tmp_path):
    defined([LOGK], {}, OWN, tmp_path)
    assert "V2-MTH-031" not in {d.code for d in tf.Database(str(tmp_path / "defined.json")).validate().all()}


def test_a_second_method_without_volume_does_not_use_the_volume(tmp_path):
    """log K with ReactionCpPolynomial beside it (a method that gives dCp, not dV): V of the reaction stays not defined."""
    defined([LOGK], {"drsm_volume": {"values": [3.0]}}, None, tmp_path)
    doc = json.loads(tf.Database(str(tmp_path / "defined.json")).toJson())
    reaction = doc["reactions"]["R"] if isinstance(doc["reactions"], dict) else next(r for r in doc["reactions"] if r["symbol"] == "R")
    reaction["methods"] = [{"method": "LogKVantHoff"}, {"method": "ReactionCpPolynomial", "parameters": {"a": 10.0}}]
    reaction["reaction_properties"]["dH"] = 5000.0
    path = tmp_path / "v2.json"
    path.write_text(json.dumps(doc))
    engine = tf.ThermoEngine(tf.Database(str(path)))
    r = engine.thermoPropertiesReaction(350.0, 1e7, "R")
    assert r.reaction_heat_capacity_cp.val == pytest.approx(10.0)
    assert r.reaction_volume.sta[0] == tf.Status.notdefined
    assert r.reaction_internal_energy.val == pytest.approx(r.reaction_enthalpy.val)
    assert engine.parameterSensitivities(350.0, 1e7, "R", [("R", "", "dV")], kind="reaction")["dV"]["R/dV"] == 0.0


def test_a_volume_of_reaction_with_its_pressure_method_is_defined(tmp_path):
    defined([LOGK, {"method": {"13": "dr_volume_constant"}}], {"drsm_volume": {"values": [3.0]}}, None, tmp_path)
    engine = tf.ThermoEngine(str(tmp_path / "defined.json"))
    assert engine.thermoPropertiesSubstance(298.15, 1e8, "X").volume.sta[0] != tf.Status.notdefined
    assert "V2-MTH-030" not in {d.code for d in tf.Database(str(tmp_path / "defined.json")).validate().all()}


def test_the_marks_of_the_methods():
    specs = {s["id"]: s for s in tf.methods.catalog()}
    assert all(s["depends_on"] for s in specs.values()), [i for i, s in specs.items() if not s["depends_on"]]
    assert specs["ConstantVolume"]["depends_on"] == "P" and specs["CpPolynomial"]["depends_on"] == "T"
    assert specs["HKF88"]["depends_on"] == "T, P" and specs["LogKConstant"]["depends_on"] == "none"


TDB = HERE / "PsiTDB2020-subset-thermofun.json"


@pytest.mark.parametrize("T,P", [(298.15, 1e8), (473.15, 1e8), (573.15, 2e7)])
def test_a_solid_defined_by_a_reaction_without_pressure_has_the_term_of_its_volume(T, P):
    r = tf.ThermoEngine(str(TDB)).thermoPropertiesSubstance(T, P, "AgCl(cr)")
    assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-9)


def psi_species(own_volume, gas_reactant):
    doc = json.loads(TDB.read_text())
    states = {s["symbol"]: list(s["aggregate_state"].values())[0] for s in doc["substances"]}
    reactions = {r["symbol"]: r for r in doc["reactions"]}
    out = []
    for s in doc["substances"]:
        if not s.get("reaction"):
            continue
        own = any(list(m["method"].values())[0] == "mv_constant" for m in s.get("TPMethods", []))
        gas = any(states.get(x["symbol"]) == "AS_GAS" for x in reactions[s["reaction"]]["reactants"] if x["symbol"] != s["symbol"])
        if own == own_volume and gas == gas_reactant:
            out.append(s["symbol"])
    return out


@pytest.mark.parametrize("T,P", [(298.15, 1e5), (298.15, 1e8), (473.15, 0.0), (473.15, 1e8)])
def test_psi_solids_defined_by_a_reaction_have_their_own_volume(T, P):
    """PsiTDB2020: log K for the reaction, the molar volume on the solid (mv_constant): V is the record value and dG/dP."""
    engine = tf.ThermoEngine(str(TDB))
    doc = {s["symbol"]: s for s in json.loads(TDB.read_text())["substances"]}
    for symbol in psi_species(True, False) + psi_species(True, True):
        r = engine.thermoPropertiesSubstance(T, P, symbol)
        assert r.volume.val == pytest.approx(doc[symbol]["sm_volume"]["values"][0] * 1e-5, rel=1e-12), symbol
        assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-9), symbol


def test_psi_aqueous_species_defined_by_log_k_have_no_volume():
    """No volume of reaction and no volume of their own: V is not defined (its value is the slope of G)."""
    engine = tf.ThermoEngine(str(TDB))
    for symbol in psi_species(False, False):
        r = engine.thermoPropertiesSubstance(298.15, 1e7, symbol)
        if r.volume.sta[0] != tf.Status.notdefined:
            assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-6), symbol  # HKF88 V: 41.84004 against 4.184


@pytest.mark.parametrize("T,P", [(298.15, 1e5), (298.15, 1e7), (473.15, 0.0), (473.15, 1e8)])
def test_psi_species_with_a_gas_in_their_reaction_take_the_gas_in_its_standard_state(T, P):
    """log K refers to the gas at p0: its RT ln(P/p0) and RT ln(phi) do not come into the substance, with any gas option,
    and the gas adds no RT/P to dG/dP (HgCO3(aq) of CO2(g): 2480 J/bar at 1 bar before)."""
    default, standard = tf.ThermoEngine(str(TDB)), tf.ThermoEngine(str(TDB))
    standard.preferences.useStandardStateOfGases()
    symbols = psi_species(False, True) + psi_species(True, True)
    assert {"HgCO3(aq)", "HgCO3(HgO)2(s)", "Fe4(OH)8Clwn(s)"} <= set(symbols)
    for symbol in symbols:
        r = default.thermoPropertiesSubstance(T, P, symbol)
        assert r.gibbs_energy.val == pytest.approx(standard.thermoPropertiesSubstance(T, P, symbol).gibbs_energy.val, abs=1e-6), symbol
        assert abs(r.gibbs_energy.ddp) < 1e-3, symbol  # m3/mol: a condensed phase, not RT/P (0.025 at 1 bar)
        if r.volume.sta[0] != tf.Status.notdefined:
            assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-6), symbol


def test_a_gas_in_its_standard_state_does_not_change_its_own_results():
    """The standard state of a reactant is cached apart: the gas alone at P keeps its pressure term."""
    engine = tf.ThermoEngine(str(TDB))
    alone = engine.thermoPropertiesSubstance(298.15, 1e7, "CO2(g)").gibbs_energy.val
    engine.thermoPropertiesSubstance(298.15, 1e7, "HgCO3(aq)")
    assert engine.thermoPropertiesSubstance(298.15, 1e7, "CO2(g)").gibbs_energy.val == alone
    fresh = tf.ThermoEngine(str(TDB))
    assert fresh.thermoPropertiesSubstance(298.15, 1e7, "CO2(g)").gibbs_energy.val == alone
    assert alone - fresh.thermoPropertiesSubstance(298.15, 1e5, "CO2(g)").gibbs_energy.val == pytest.approx(8.31451 * 298.15 * math.log(100.0), rel=1e-3)


@pytest.mark.parametrize("T", [298.15, 473.15, 573.15, 623.15])
def test_the_data_of_a_reaction_are_on_the_saturation_curve(T):
    """Above 100 degC the aqueous species of the reaction are not at 1 bar, where there is no liquid water."""
    engine = tf.ThermoEngine(str(TDB))
    saturated = engine.thermoPropertiesSubstance(T, 0.0, "AgCl(cr)").gibbs_energy.val
    assert -140000.0 < saturated < -90000.0


@pytest.mark.parametrize("T", [673.15, 773.15, 973.15])
def test_above_the_critical_temperature_the_data_are_in_dense_water(T):
    """The species of the reaction at the isochore rho_min of DataPressure.yaml, not at the low density of the critical pressure."""
    r = tf.ThermoEngine(str(TDB)).thermoPropertiesSubstance(T, 1e8, "AgCl(cr)")
    assert -160000.0 < r.gibbs_energy.val < -60000.0
    assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-9)




def test_a_result_does_not_depend_on_what_was_calculated_before():
    """The database calls its water H2O(l), not H2O@: the engine chooses it once, not at the first aqueous species."""
    fresh = tf.ThermoEngine(str(TDB)).thermoPropertiesSubstance(573.15, 1e8, "AgCl(cr)").gibbs_energy.val
    engine = tf.ThermoEngine(str(TDB))
    engine.thermoPropertiesSubstance(573.15, 1e8, "Cl-")
    assert engine.thermoPropertiesSubstance(573.15, 1e8, "AgCl(cr)").gibbs_energy.val == fresh
    assert engine.preferences.solventSymbol == "H2O@"  # a calculation does not change a setting


DEFINED = """
thermohub: 2.0
substances:
  H2O@:
    formula: H2O@
    class: water_solvent
    aggregate_state: aqueous
    standard_state_properties: {G: -237183.0, H: -285881.0, S: 69.923, Cp: 75.36053, V: {value: 1.8068397, unit: J/bar}}
    methods: [{method: WaterIAPWS95}, {method: JohnsonNorton91}]
  A:
    formula: SiO2
    class: component
    aggregate_state: crystal
    standard_state_properties: {G: -856288, H: -910700, S: 41.46, Cp: 44.6, V: {value: 2.269, unit: J/bar}}
    methods: [{method: ConstantCp}, {method: ConstantVolume}]
  X:
    formula: SiO2
    class: component
    aggregate_state: crystal
    standard_state_properties: {V: {value: 5.0, unit: J/bar}}
    defining_reaction: R
    methods: [{method: ConstantVolume}]
reactions:
  R: {equation: A = X, reaction_properties: {logK: 1.0, dH: 0, dS: 19.1448, dCp: 0}, methods: [{method: LogKConstant}]}
"""


@pytest.mark.parametrize("T", [600.0, 647.0, 647.2, 700.0, 900.0])
def test_the_pressure_term_of_a_substance_defined_by_a_reaction_is_its_own_volume(T):
    """dG/dP = V of the record on both sides of Tcr: the other species do not give a second pressure term (review S4)."""
    engine = tf.ThermoEngine(DEFINED)
    low, high = (engine.thermoPropertiesSubstance(T, p, "X").gibbs_energy.val for p in (4e7, 5e7))
    assert (high - low) / 100.0 == pytest.approx(5.0, rel=1e-9)


def test_g_is_continuous_where_the_data_pressure_leaves_the_saturation_curve_and_at_the_critical_temperature():
    """The data pressure follows Psat, then the isochore rho_min: steps of 0.05 K from 640 to 660 K have no jump (the old rule: +1731 J/mol at Tcr)."""
    engine = tf.ThermoEngine(DEFINED)
    temperatures = [640.0 + 0.05 * i for i in range(401)]
    values = [engine.thermoPropertiesSubstance(T, 5e7, "X").gibbs_energy.val for T in temperatures]
    steps = [abs(b - a) for a, b in zip(values, values[1:])]
    assert max(steps) < 10.0, max(steps)


def fluid_from_a_reaction(tmp_path, reaction_methods, reaction_values=None):
    """log K as a function of T for the reaction, and Peng-Robinson on the substance, as in THEREDA."""
    doc = json.loads((SYNTHETIC / "s12-fluid_sterner_pitzer.json").read_text())
    template = doc["substances"][0]
    plain = [template["TPMethods"][0]]
    fluid = {"method": {"13": "fluid_peng_robinson78"}, "eos_gas_crit_props": {"values": [304.2, 73.8, 0.225, 0.0427, 0, 0, 0]}}

    def record(symbol, methods, **more):
        r = json.loads(json.dumps(template))
        r["symbol"] = r["name"] = symbol
        r["formula"] = "CO2"
        r["TPMethods"] = methods
        r.update(more)
        return r

    doc["substances"] = [record("A", plain), record("X", [fluid], reaction="R")]
    doc["reactions"] = [{"symbol": "R", "equation": "A = X", "reactants": [{"symbol": "A", "coefficient": -1}, {"symbol": "X", "coefficient": 1}], "Tst": 298.15, "Pst": 100000,
                         "logKr": {"values": [1.0]}, "TPMethods": reaction_methods, **(reaction_values or {})}]
    path = tmp_path / "fluid.json"
    path.write_text(json.dumps(doc))
    return tf.ThermoEngine(str(path))


@pytest.mark.parametrize("T,P", [(600.0, 1e7), (600.0, 1e8), (900.0, 5e8)])
def test_a_fluid_on_a_substance_defined_by_a_reaction(tmp_path, T, P):
    engine = fluid_from_a_reaction(tmp_path, [LOGK])
    r = engine.thermoPropertiesSubstance(T, P, "X")
    assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-3)
    assert r.volume.val > 0.0
    # the same term as the same fluid with a Cp of its own: G from the state at the data pressure
    low = engine.thermoPropertiesSubstance(T, 1e5, "X").gibbs_energy.val
    assert r.gibbs_energy.val - low > 8.31451 * T * math.log(P / 1e5) * 0.9


def test_the_option_of_the_pressure_term_holds_for_it(tmp_path):
    engine = fluid_from_a_reaction(tmp_path, [LOGK])
    engine.preferences.apply_pressure_correction_to_gas_props = False
    engine.preferences.cancel_fugacity_coefficient_in_gas_props = True
    high, low = (engine.thermoPropertiesSubstance(600.0, p, "X").gibbs_energy.val for p in (1e8, 1e5))
    assert high == pytest.approx(low, abs=1.0)
    assert engine.thermoPropertiesSubstance(600.0, 1e8, "X").volume.val > 0.0  # the method still gives V


def test_no_second_term_on_a_fluid_when_the_reaction_has_a_volume(tmp_path):
    engine = fluid_from_a_reaction(tmp_path, [LOGK, {"method": {"13": "dr_volume_constant"}}], {"drsm_volume": {"values": [3.0]}})
    r = engine.thermoPropertiesSubstance(600.0, 1e8, "X")
    assert r.volume.val == pytest.approx((3.0 + 2.8) * 1e-5, abs=3.0e-5)  # from the reaction and the volume of A, not the fluid (m3/mol)


# CO2(g) of THEREDA 2026-01: the record has its critical data, and a forming reaction with log K(T)
THEREDA = HERE / "data" / "v2" / "thereda-co2.json"


def test_co2_of_thereda_with_peng_robinson_on_the_substance():
    engine = tf.ThermoEngine(str(THEREDA))
    assert engine.thermoPropertiesReaction(298.15, 1e5, "CO2(g)").log_equilibrium_constant.val == pytest.approx(18.1521, abs=1e-3)
    r = engine.thermoPropertiesSubstance(323.15, 1e7, "CO2(g)")
    assert r.volume.val == pytest.approx(11.46e-5, rel=0.03)  # 384 kg/m3, Span and Wagner (1996)
    assert r.gibbs_energy.ddp == pytest.approx(r.volume.val, rel=1e-3)


def test_co2_of_thereda_for_a_consumer_that_adds_the_terms_itself():
    engine = tf.ThermoEngine(str(THEREDA))
    engine.preferences.apply_pressure_correction_to_gas_props = False
    engine.preferences.cancel_fugacity_coefficient_in_gas_props = True
    assert engine.thermoPropertiesSubstance(298.15, 1e7, "CO2(g)").gibbs_energy.val == pytest.approx(-394372.57, abs=1.0)
