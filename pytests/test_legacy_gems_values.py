# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

# Two rules for files of the old format, as GEMS and ThermoFun 0.x use them (owner, 2026-11-30):
# - a record that is not a gas does not get the ideal gas volume, even if it names mv_pvnrt (LEG-QRK-014);
# - the value 7777777 is used as given: GEMS databases give it where no value was measured (LEG-QRK-013).

import json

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
