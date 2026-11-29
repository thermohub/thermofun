# SPDX-License-Identifier: LGPL-3.0-or-later
# Copyright (C) 2026 ThermoFun contributors

"""Record templates (ThermoFun/RecordTemplates.h, ThermoFun/IO/V2/Templates): each one, filled in, reads and calculates; one not
filled in is refused with the paths of its placeholders (V2-TPL-001); a method template has the parameters of the catalog."""

import json
import pathlib
import re

import pytest
import yaml
import thermofun as tf

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLACEHOLDER = re.compile(r"<[^<>]*>")

# the values that fill each template: the symbols and texts it needs, and a number for each other placeholder
FILLED_TEXT = {"<symbol>": "X", "<symbol, for example Ca+2>": "Xa+2", "<symbol, for example CO2(g)>": "Xg", "<symbol, for example Ca>": "Ca",
               "<formula>": "CaO", "<charge>": "2", "<name>": "calcium", "<atomic number>": "20", "<name of the dataset>": "test",
               "<short name of the dataset>": "test", "<version>": "\"1.0\"", "<symbol of the reaction>": "R",
               "<for example Calcite = Ca+2 + CO3-2>": "Calcite = Ca+2 + CO3-2", "<log K>": "-8.48"}


def filled(text):
    bounds = iter(["273.15", "2000"] * 10)   # t_min and t_max of a segment
    return PLACEHOLDER.sub(lambda m: next(bounds) if m[0] == "<K>" else FILLED_TEXT.get(m[0], "1.5"), text)


def test_the_catalog_lists_the_templates_of_the_library():
    names = {row["name"]: row for row in tf.records.catalog()}
    assert set(names) == {p.stem for p in (ROOT / "ThermoFun" / "IO" / "V2" / "Templates").glob("*.yaml")}
    assert names["database"]["kind"] == "database" and names["substance-aqueous"]["kind"] == "substance"
    assert names["reaction-logk"]["kind"] == "reaction" and names["element"]["kind"] == "element"
    assert all(row["summary"] and row["source"] == "library" for row in names.values())
    with pytest.raises(ValueError, match="There are: database"):
        tf.records.template("nothing")


@pytest.mark.parametrize("name", [p.stem for p in sorted((ROOT / "ThermoFun" / "IO" / "V2" / "Templates").glob("*.yaml"))])
def test_a_template_not_filled_in_is_refused_with_its_paths_and_filled_in_it_reads(name, tmp_path):
    text = tf.records.template(name)
    assert PLACEHOLDER.search(text)
    (tmp_path / "t.yaml").write_text(text)
    with pytest.raises(RuntimeError, match="V2-TPL-001") as error:
        tf.Database(str(tmp_path / "t.yaml"))
    assert "V2-MTH" not in str(error.value)      # only the placeholders, not what follows from them
    (tmp_path / "t.yaml").write_text(filled(text))
    database = tf.Database(str(tmp_path / "t.yaml"))
    assert not [d for d in database.validate().all() if d.code.startswith("V2-TPL")]
    schema = json.loads((ROOT / "ThermoFun" / "IO" / "V2" / "thermohub.schema.json").read_text())
    jsonschema = pytest.importorskip("jsonschema")
    document = yaml.safe_load(filled(text))
    jsonschema.Draft202012Validator(schema).validate(document)   # a document, or a file of one record


def test_a_filled_mineral_calculates():
    text = filled(tf.records.template("substance-mineral"))
    record = yaml.safe_load(text)
    record.pop("record_type")
    database = tf.Database({"substances": {record["symbol"]: record}})
    result = tf.ThermoEngine(database).thermoPropertiesSubstance(400.0, 1e5, "X")
    assert result.heat_capacity_cp.val == pytest.approx(1.5 + 1.5 * 400 + 1.5 / 400**2 + 1.5 / 400**0.5)


def test_a_method_template_has_the_parameters_of_the_catalog():
    text = tf.methods.template("HKF88")
    method = yaml.safe_load(text)
    row = tf.methods.catalog("HKF88")
    required = [p["name"] for p in row["parameters"] if p["required"] and not p.get("model_parameter")]
    assert method["method"] == "HKF88" and list(method["parameters"]) == required
    assert method["parameters"]["omega"] == "<J/mol>"
    piecewise = yaml.safe_load(tf.methods.template("CpPolynomial"))   # the parameters of each T interval
    assert list(piecewise["segments"][0]["parameters"]) == ["a0"] and piecewise["segments"][0]["t_min"] == "<K>"
    assert "a9 (J/(mol.K^1.5))" in tf.methods.template("CpPolynomial")
    with pytest.raises(ValueError, match="no method"):
        tf.methods.template("NoSuchMethod")


def test_your_own_record_templates(tmp_path, monkeypatch):
    (tmp_path / "records").mkdir()
    (tmp_path / "records" / "our-mineral.yaml").write_text("# Our minerals\nrecord_type: substance\nsymbol: <symbol>\n")
    monkeypatch.setenv("THERMOFUN_TEMPLATE_PATH", str(tmp_path))
    row = tf.records.catalog("our-mineral")
    assert row["summary"] == "Our minerals" and row["kind"] == "substance" and row["source"].endswith("our-mineral.yaml")
    assert "our-mineral" not in [r["name"] for r in tf.batch.catalog()]   # a record template is not a batch template


def test_parameters_of_a_piecewise_method_without_segments_are_one_segment_over_all_T():
    # CpPolynomial with parameters and no segments: before, the parameters were not read and Cp was the reference value
    record = {"formula": "CaO", "class": "component", "aggregate_state": "crystal",
              "standard_state_properties": {"G": -604000.0, "H": -635000.0, "S": 38.0, "Cp": 42.0, "V": 1.67e-5},
              "methods": [{"method": "CpPolynomial", "parameters": {"a0": 49.95, "a1": 0.004887, "a2": -652000.0}}]}
    database = tf.Database({"substances": {"Lime": record}})
    engine = tf.ThermoEngine(database)
    for T in (250.0, 400.0, 3000.0):          # also outside any interval: there is none
        result = engine.thermoPropertiesSubstance(T, 1e5, "Lime")
        assert result.heat_capacity_cp.val == pytest.approx(49.95 + 0.004887 * T - 652000.0 / T**2, rel=1e-12)
        assert "outside" not in result.heat_capacity_cp.sta[1].lower()
    written = database.get("/substances/Lime/methods/0")
    assert written["segments"] == [{"parameters": {"a0": 49.95, "a1": 0.004887, "a2": -652000.0}}]
    segmented = dict(record, methods=[{"method": "CpPolynomial", "segments": [{"t_min": 200, "t_max": 4000, "parameters": record["methods"][0]["parameters"]}]}])
    same = tf.ThermoEngine(tf.Database({"substances": {"Lime": segmented}})).thermoPropertiesSubstance(400.0, 1e5, "Lime")
    assert same.gibbs_energy.val == pytest.approx(engine.thermoPropertiesSubstance(400.0, 1e5, "Lime").gibbs_energy.val, rel=1e-14)
