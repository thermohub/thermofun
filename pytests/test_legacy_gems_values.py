# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

# Two rules for files of the old format, as GEMS and ThermoFun 0.x use them (owner, 2026-11-30):
# - a record that is not a gas does not get the ideal gas volume, even if it names mv_pvnrt (LEG-QRK-014);
# - the value 7777777 is used as given: GEMS databases give it where no value was measured (LEG-QRK-013).

import json
import math

import pytest

import thermofun as tf


def record(symbol, class_, state, methods, G, V):
    return {"symbol": symbol, "formula": "NaCl", "formula_charge": 0, "name": symbol, "Tst": 298.15, "Pst": 100000,
            "class_": class_, "aggregate_state": state, "TPMethods": [{"method": m} for m in methods],
            "sm_gibbs_energy": {"values": [G], "units": ["J/mol"]}, "sm_enthalpy": {"values": [G], "units": ["J/mol"]},
            "sm_entropy_abs": {"values": [50.0], "units": ["J/(mol*K)"]},
            "sm_heat_capacity_p": {"values": [40.0], "units": ["J/(mol*K)"]},
            "sm_volume": {"values": [V], "units": ["J/bar"]}}


def engine(tmp_path):
    data = {"elements": [], "reactions": [],
            "substances": [record("Surf", {"4": "SC_SURFSPECIES"}, {"4": "AS_AQUEOUS"}, [{"40": "mv_pvnrt"}], -100000.0, 0.5),
                           record("Nodata", {"0": "SC_COMPONENT"}, {"3": "AS_CRYSTAL"}, [], 7777777.0, 0.5)]}
    path = tmp_path / "legacy.json"
    path.write_text(json.dumps(data))
    return tf.ThermoEngine(tf.Database(str(path)))


def test_a_surface_species_keeps_its_volume(tmp_path):
    r = engine(tmp_path).thermoPropertiesSubstance(298.15, 1e5, "Surf")
    assert r.volume.val == 0.5e-5          # the record: 0.5 J/bar, not RT/P = 0.0248 m3/mol
    assert r.gibbs_energy.val == -100000.0


def test_7777777_is_used_as_given(tmp_path):
    r = engine(tmp_path).thermoPropertiesSubstance(298.15, 1e5, "Nodata")
    assert r.gibbs_energy.val == 7777777.0
    assert r.enthalpy.val == 7777777.0


# - in a reaction, the empty marker of GEMS (the smallest float or double) is a missing value, not 0 (LEG-QRK-015): a record
#   with only log K then has a constant log K, also with the implementation gems, where a given dH and dS win (CaSiO2(OH)2(aq)
#   of cemd26, Am(OH)3(cr) of TestTHERE)
GEMS_LOGK = ["LogKPolynomial", "LogKNordstromMunoz88", "LogKConstant", "LogKZeroEntropy", "LogKVantHoff", "LogKConstantCp"]


def logk_only(tmp_path, dH, dS):
    reaction = {"symbol": "AB", "Tst": 298.15, "Pst": 100000, "TPMethods": [{"method": {"7": "logk_3_term_extrap"}}],
                "logKr": {"values": [4.0]}, "drsm_gibbs_energy": {"values": [-22832.168124], "units": ["J/mol"]},
                "drsm_enthalpy": {"values": [dH], "units": ["J/mol"]}, "drsm_entropy": {"values": [dS], "units": ["J/(mol*K)"]},
                "drsm_heat_capacity_p": {"values": [1.1754943508222875e-38], "units": ["J/(mol*K)"]},
                "reactants": [{"coefficient": -1, "symbol": "A"}, {"coefficient": 1, "symbol": "AB"}]}
    path = tmp_path / "logk.json"
    path.write_text(json.dumps({"elements": [], "substances": [], "reactions": [reaction]}))
    e = tf.ThermoEngine(tf.Database(str(path)))
    e.preferences.method_implementation = {m: "gems" for m in GEMS_LOGK}
    return e


def test_the_empty_markers_of_a_reaction_are_missing_values(tmp_path):
    e = logk_only(tmp_path, 2.2250738585072014e-308, 1.1754943508222875e-38)
    for T in (298.15, 323.15, 473.15):
        assert e.thermoPropertiesReaction(T, 1e5, "AB").log_equilibrium_constant.val == pytest.approx(4.0, abs=1e-9)


def test_a_tiny_value_that_is_not_the_marker_is_a_value(tmp_path):
    # the same record with dH and dS given as (near) 0: with gems, the given values win, so dG = dH - T dS = 0 and log K = 0 at 50 C
    e = logk_only(tmp_path, 1e-20, 1e-20)
    assert abs(e.thermoPropertiesReaction(323.15, 1e5, "AB").log_equilibrium_constant.val) < 1e-6


# - a reaction without dH, dS or dCp takes them from the records of the substance it defines and of its other substances, where all
#   give them, as GEMS recalculates a reaction from its species (CaSiO2(OH)2(aq) of cemd26 had them only on the species)
def defined_with_species_values(tmp_path, species_H):
    def substance(symbol, G, H, S, Cp, reaction=None):
        s = {"symbol": symbol, "formula": "Ca", "formula_charge": 0, "name": symbol, "Tst": 298.15, "Pst": 100000,
             "class_": {"2": "SC_AQSOLUTE"}, "aggregate_state": {"4": "AS_AQUEOUS"},
             "sm_gibbs_energy": {"values": [G]}, "sm_enthalpy": {"values": [H]}, "sm_entropy_abs": {"values": [S]},
             "sm_heat_capacity_p": {"values": [Cp]}}
        if reaction:
            s["reaction"] = reaction
        else:
            s["TPMethods"] = [{"method": {"0": "cp_ft_equation"}, "m_heat_capacity_ft_coeffs": {"values": [Cp]},
                               "limitsTP": {"lowerT": 273.15, "upperT": 1000.0}}]
        return s
    A = substance("A", -100000.0, -90000.0, 20.0, 30.0)
    AB = substance("AB", -122832.168, species_H, 108.31, 452.97, reaction="AB")
    reaction = {"symbol": "AB", "Tst": 298.15, "Pst": 100000, "TPMethods": [{"method": {"7": "logk_3_term_extrap"}}],
                "logKr": {"values": [4.0]}, "drsm_enthalpy": {"values": [2.2250738585072014e-308]},
                "drsm_entropy": {"values": [1.1754943508222875e-38]}, "drsm_heat_capacity_p": {"values": [1.1754943508222875e-38]},
                "reactants": [{"coefficient": -1, "symbol": "A"}, {"coefficient": 1, "symbol": "AB"}]}
    path = tmp_path / "defined.json"
    path.write_text(json.dumps({"elements": [], "substances": [A, AB], "reactions": [reaction]}))
    return tf.ThermoEngine(tf.Database(str(path)))


@pytest.mark.parametrize("implementation", ["default", "gems"])
def test_a_reaction_takes_missing_values_from_its_substances(tmp_path, implementation):
    # dS = 108.31 - 20 = 88.31, dCp = 452.97 - 30 = 422.97; H of AB missing (empty marker): dH = dG + Tr dS
    e = defined_with_species_values(tmp_path, 2.2250738585072014e-308)
    if implementation == "gems":
        e.preferences.method_implementation = {m: "gems" for m in GEMS_LOGK}
    r25 = e.thermoPropertiesReaction(298.15, 1e5, "AB")
    assert r25.log_equilibrium_constant.val == pytest.approx(4.0, abs=1e-9)
    assert r25.reaction_entropy.val == pytest.approx(88.31, rel=1e-6)
    assert r25.reaction_heat_capacity_cp.val == pytest.approx(422.97, rel=1e-6)
    dG = -8.31451 * 298.15 * 2.302585093 * 4.0
    assert r25.reaction_enthalpy.val == pytest.approx(dG + 298.15 * 88.31, rel=1e-5)
    assert e.thermoPropertiesReaction(373.15, 1e5, "AB").log_equilibrium_constant.val != pytest.approx(4.0, abs=1e-3)


def test_a_reaction_with_its_own_values_keeps_them(tmp_path):
    e = defined_with_species_values(tmp_path, 2.2250738585072014e-308)
    path = tmp_path / "defined.json"
    doc = json.loads(path.read_text())
    doc["reactions"][0]["drsm_entropy"] = {"values": [50.0]}
    path.write_text(json.dumps(doc))
    assert tf.ThermoEngine(str(path)).thermoPropertiesReaction(298.15, 1e5, "AB").reaction_entropy.val == pytest.approx(50.0)


def test_a_substance_at_other_reference_conditions_is_calculated_at_those_of_the_reaction(tmp_path):
    """A has Tst 308.15 K, the reaction 298.15 K: the reaction's reference conditions apply, so A is calculated with its own
    Cp (30) at 298.15 K: S = 20 + 30 ln(298.15/308.15), dS = 108.31 - S, dCp = 452.97 - 30."""
    defined_with_species_values(tmp_path, 2.2250738585072014e-308)
    path = tmp_path / "defined.json"
    doc = json.loads(path.read_text())
    doc["substances"][0]["Tst"] = 308.15
    path.write_text(json.dumps(doc))
    r = tf.ThermoEngine(str(path)).thermoPropertiesReaction(298.15, 1e5, "AB")
    assert r.reaction_entropy.val == pytest.approx(108.31 - (20.0 + 30.0 * math.log(298.15 / 308.15)), rel=1e-6)
    assert r.reaction_heat_capacity_cp.val == pytest.approx(452.97 - 30.0, rel=1e-6)


def test_the_defined_substance_takes_the_reference_conditions_of_its_reaction(tmp_path):
    """The record of AB says Tst 308.15 K; its values are used as they are, at the 298.15 K of the reaction."""
    defined_with_species_values(tmp_path, 2.2250738585072014e-308)
    path = tmp_path / "defined.json"
    doc = json.loads(path.read_text())
    doc["substances"][1]["Tst"] = 308.15
    path.write_text(json.dumps(doc))
    assert tf.ThermoEngine(str(path)).thermoPropertiesReaction(298.15, 1e5, "AB").reaction_entropy.val == pytest.approx(88.31, rel=1e-6)


def test_the_values_from_the_substances_carry_their_uncertainty(tmp_path):
    """u(dS) = sqrt(3^2 + 4^2) = 5 from the standard uncertainties of S of A and AB."""
    defined_with_species_values(tmp_path, 2.2250738585072014e-308)
    path = tmp_path / "defined.json"
    doc = json.loads(path.read_text())
    doc["substances"][0]["sm_entropy_abs"]["errors"] = [3.0]
    doc["substances"][1]["sm_entropy_abs"]["errors"] = [4.0]
    path.write_text(json.dumps(doc))
    r = tf.ThermoEngine(str(path)).thermoPropertiesReaction(298.15, 1e5, "AB")
    assert r.reaction_entropy.val == pytest.approx(88.31, rel=1e-6)
    assert r.reaction_entropy.err == pytest.approx(5.0, rel=1e-9)
