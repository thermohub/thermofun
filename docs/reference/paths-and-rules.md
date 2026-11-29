<!--
 SPDX-License-Identifier: LGPL-3.0-or-later
 Copyright (C) 2026 ThermoFun contributors
-->

# Paths and rules

**Related:** [Tutorial 2: Load data](../tutorials/02-load-data.md) · [Tutorial 3: Change the models](../tutorials/03-change-models.md) · [Add data](../how-to/add-data.md) · [Run a batch calculation](../how-to/make-tables.md) · [The v2 format](format-v2.md) and its [JSON Schema](format-v2-schema.md) · [Batch setups](batch.md)

A **path** names one value of a record, or of a batch setup. A **rule** chooses records by what they are, instead of by a list
of symbols.

## The path of a value of a record

`database.get(path)` reads a value, `database.set(path, value)` changes it, and `database.remove(path)` removes it. A path is a
JSON pointer ([RFC 6901](https://www.rfc-editor.org/rfc/rfc6901)):

```text
/<section>/<symbol>/<key>/<key or index>/...
```

| Part | What it is |
|---|---|
| `<section>` | `elements`, `substances` or `reactions` |
| `<symbol>` | The symbol of the record, as in the file: `Calcite`, `Ca+2`, `H2O@` |
| `<key>` | A key of the record in the [v2 format](format-v2.md), whatever format the file was in: `standard_state_properties`, `methods`, `parameters`, ... The [JSON Schema](format-v2-schema.md) lists all of them. |
| `<index>` | The place in a list, from 0: `methods/0` is the first method of the record. |

The path of a record alone (`/substances/Calcite`) gives the whole record. A `/` in a symbol is written `~1`, and a `~` is
written `~0`: the record `A/B` is `/substances/A~1B`.

```python
import thermofun as tf

database = tf.Database("aq17-thermofun.json")
print(database.get("/substances/Calcite/standard_state_properties/G"))
print(database.get("/substances/Ca+2/methods/0/method"), database.get("/substances/Ca+2/methods/0/parameters/omega"))
```

Output:

```text
-1129195.0
HKF88 123660.0078125
```

A value with an uncertainty is a mapping, `{value, uncertainty}`; a value without one can be a plain number. Ask for
`.../value` or `.../uncertainty` either way: `set` turns a plain number into a mapping when it needs to.

```python
database.set("/substances/Calcite/standard_state_properties/G/uncertainty", 500.0)
print(database.get("/substances/Calcite/standard_state_properties/G"))
```

Output:

```text
{'uncertainty': 500.0, 'value': -1129195.0}
```

- `get` gives Python objects: a number, a text, a list or a dict.
- `set` takes the same; it makes the keys that the path needs and the record does not have. The path of a record alone
  replaces the record, or adds it.
- `remove` removes a key, or an element of a list.
- An engine keeps the records it was made with: make the engine after the change.
- A path that is not there is an error: `The record Calcite has no value at /standard_state_properties/X.`

In C++ the same is `Database::value(path)`, `setValue(path, json)` and `removeValue(path)`, with JSON text.

## The path of a value of a batch setup

A [batch setup](batch.md) uses paths of the same form, from the top of the setup: `setup.get(path)` and `setup.set(path, value)`.

| Path | Value |
|---|---|
| `/database` | the database file (in Python, also a `Database` or an engine) |
| `/conditions/T`, `/conditions/T/values` | the temperatures |
| `/results/0/name` | the name of the first result |
| `/results/0/substances` | the substances of the first result: symbols, a rule, or both |
| `/output/units/G` | the unit of G in the output |

The keys are in [Batch setups](batch.md#the-keys).

## Rules that choose records

`substances` and `reactions` of a batch setup take a rule instead of a list of symbols, or a list with symbols and rules in it.
`tf.batch.select_substances(database, rule)` and `tf.batch.select_reactions(database, rule)` give the symbols that a rule chooses.

```python
print(tf.batch.select_substances(database, {"class": "aqueous_solute", "elements": ["Ca"]}))
print(tf.batch.select_substances(database, {"only_elements": ["Ca", "C", "O"], "aggregate_state": "crystal"}))
print(tf.batch.select_substances(database, {"match": "Ca*", "exclude": ["CaC*"]}))
print(tf.batch.select_reactions(tf.Database("minimal.yaml"), {"involving": ["Halite"]}))
```

The first rule takes the aqueous solutes with Ca; the second the crystals with no element but Ca, C and O (graphite and diamond
too); the third the symbols that start with `Ca` (case matters), but not with `CaC`; the fourth the reactions with halite.

Output:

```text
['Ca+2', 'CaCO3@', 'CaCl+', 'CaCl2@', 'CaHCO3+', 'CaHSiO3+', 'CaOH+', 'CaSiO3@']
['Aragonite', 'Calcite', 'Diamond', 'Graphite', 'Lime']
['Ca+2', 'CaHCO3+', 'CaHSiO3+', 'CaOH+', 'CaSiO3@', 'Calcite', 'Carpholite-Mg']
['Halite-dissolution']
```

| Key | For | Which records |
|---|---|---|
| `class` | substances | Of this class, or of one of a list: `component`, `gas_fluid`, `aqueous_solute`, `water_solvent`, `surface_species`, `site_moiety`, `other` ([Allowed words](vocabulary.md)). |
| `aggregate_state` | substances | In this state, or in one of a list: `gas`, `aqueous`, `crystal` and others ([Allowed words](vocabulary.md)). |
| `charge` | substances | With this charge, or one of a list. |
| `elements` | both | With all of these elements, and maybe others. |
| `only_elements` | both | With no other elements. The charge does not count. A reaction counts the elements of all its species. |
| `involving` | reactions | With all of these species. |
| `match` | both | With a symbol like this, or like one of a list: `Ca*`. `*` is any text, and `?` is one character. |
| `exclude` | both | Leaves out these symbols, with `*` and `?` too. |

- The keys of one rule must all hold: `{"class": "aqueous_solute", "elements": ["Ca"]}` is an aqueous solute **and** has Ca.
- A list gives the records of each of its parts: `[H2O@, {class: aqueous_solute, only_elements: [Ca, C, O, H]}]` is water and
  the aqueous Ca-C-O-H species.
- The symbols come in alphabetical order, and each comes once.
- A rule that chooses nothing is an error, and so is a misspelled key: the message gives the nearest word.

In YAML:

```yaml
results:
  - name: calcium
    substances: [H2O@, {class: aqueous_solute, only_elements: [Ca, C, O, H]}]
```

In C++: `ThermoFun::selectSubstances(database, rule)` and `selectReactions` (`ThermoFun/Batch/RecordRules.h`).
