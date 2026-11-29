# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

"""Checks added before the release of 2.0 (owner, 2026-11-29): a reference value left out of tf.methods.Reference that the method
uses is an error (it counted as 0); a reaction with methods has one base method (ReactionCpPolynomial alone gave log K 0 with no
message); errors propagate with the factors of the formula (the error of V counted the same at every pressure, and the
coefficients of a defining reaction were left out)."""

import math

import pytest
import thermofun as tf


def test_a_reference_value_the_method_uses_must_be_given():
    method = tf.methods.substanceMethod("ConstantCp")
    with pytest.raises(ValueError, match="uses the reference value H"):
        method.evaluate(400.0, 1e5, tf.methods.Reference(T=298.15, P=1e5, G=-1129195.0, S=92.68, Cp=83.47))
    result = method.evaluate(400.0, 1e5, tf.methods.Reference(T=298.15, P=1e5, G=-1129195.0, H=-1207405.0, S=92.68, Cp=83.47))
    assert result.H.val == pytest.approx(-1207405.0 + 83.47 * (400.0 - 298.15))   # V is not used: it can be left out


def test_a_reaction_with_only_a_heat_capacity_method_is_refused():
    records = {"substances": {"A": {"formula": "Ca", "standard_state_properties": {"G": -1000.0}},
                              "B": {"formula": "Ca", "standard_state_properties": {"G": -2000.0}}},
               "reactions": {"R": {"equation": "A = B", "reaction_properties": {"logK": 2.0, "dH": 100.0},
                                   "methods": [{"method": "ReactionCpPolynomial", "parameters": {"a": 5.0}}]}}}
    with pytest.raises(RuntimeError, match="V2-MTH-012.*R has no base method"):
        tf.Database(records)
    records["reactions"]["R"]["methods"].insert(0, {"method": "LogKConstantCp"})
    assert tf.Database(records).containsReaction("R")


def test_the_error_of_the_volume_adds_to_G_with_the_pressure_difference():
    database = tf.Database({"substances": {"X": {"formula": "CaO", "class": "component", "aggregate_state": "crystal",
        "standard_state_properties": {"G": {"value": -604000.0, "uncertainty": 30.0}, "H": -635000.0, "S": 38.0, "Cp": 42.0,
                                      "V": {"value": 1.67e-5, "uncertainty": 1e-7}},
        "methods": [{"method": "ConstantCp"}, {"method": "ConstantVolume"}]}}})
    engine = tf.ThermoEngine(database)
    for P in (1e5, 1e8, 5e8):
        G = engine.thermoPropertiesSubstance(298.15, P, "X").gibbs_energy
        assert G.err == pytest.approx(math.hypot(30.0, (P - 1e5) * 1e-7), rel=1e-12)


def test_a_substance_from_its_reaction_weights_the_errors_by_the_coefficients():
    database = tf.Database({
        "substances": {"A": {"formula": "Ca", "standard_state_properties": {"G": {"value": -1000.0, "uncertainty": 3.0}}},
                       "B": {"formula": "Ca2", "defining_reaction": "R", "preferred_property_source": "reaction"}},
        "reactions": {"R": {"equation": "2 A = B", "reaction_properties": {"dG": {"value": -500.0, "uncertainty": 4.0}},
                            "methods": [{"method": "ConstantReactionProperties"}]}}})
    G = tf.ThermoEngine(database).thermoPropertiesSubstance(298.15, 1e5, "B").gibbs_energy
    assert G.val == pytest.approx(-2500.0)
    assert G.err == pytest.approx(math.hypot(4.0, 2 * 3.0), rel=1e-12)   # was hypot(4, 3): the coefficient 2 was left out
