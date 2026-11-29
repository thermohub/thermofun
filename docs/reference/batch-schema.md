# The JSON Schema of a batch setup

Generated. Do not edit by hand: run `python -m thermofun.docs generate docs/reference`.

**Related:** [Batch setups](batch.md) · [Paths and rules](paths-and-rules.md) · [Tutorial 5: Batch calculations](../tutorials/05-batch-calculations.md)

The schema is `ThermoFun/Batch/batch.schema.json` (JSON Schema 2020-12), and `tf.batch.schema()` gives it. ThermoFun checks a setup with the same table of keys: a key that is not here is an error that names the nearest key. A word in **bold** is the default. To have the keys completed and checked in VS Code with the YAML extension, make this the first line of a setup file:

```text
# yaml-language-server: $schema=https://raw.githubusercontent.com/thermohub/thermofun/master/ThermoFun/Batch/batch.schema.json
```

## setup

A batch setup: with what to calculate (database, engine), where (conditions), what (results) and how to give the results (output).

| Key | Type | Note |
|---|---|---|
| `database` | string | The database file, found next to the setup file. In Python, also a Database or an engine. |
| `template` | string or list of string | A template or a list of templates: they go under the setup, a later one over an earlier one, and the setup over them. |
| `from_templates` | string or list of string | The templates a saved setup was made from (written by save; information only). |
| `engine` | [engine](#engine) | With what to calculate: the options and conventions of the engine, the sources of single records. |
| `conditions` | [conditions](#conditions) | Where: T and P. |
| `results` | list of [result](#result) | What: one entry for each result table. |
| `output` | [output](#output) | How to give the results: units, digits, layout, file. |

## engine

The engine of the setup, of a result or of a comparison.

| Key | Type | Note |
|---|---|---|
| `options` | object | The options of the engine by their names (docs/reference/engine-preferences.md): solvent_symbol, property_source, round_to_uncertainty, physical_constants, method_implementation, ... |
| `conventions` | object | The conventions of the results (docs/reference/conventions.md). |
| `property_sources` | mapping to string | Where the properties of single records come from: {Calcite: reaction, R1: reactants}. |

## conditions

T and P.

| Key | Type | Note |
|---|---|---|
| `T` | [values](#values) | The temperatures: a list, {values, unit} or {from, to, step, unit}. Default unit K. |
| `P` | [values](#values) | The pressures: a list, {values, unit} or {from, to, step, unit}; the word saturation is the saturation pressure of water. Default unit Pa. |
| `points` | **grid**, pairs | grid: every T with every P; pairs: the first T with the first P, and so on. |
| `vary_first` | **P**, T | The condition that changes from one row to the next. |

## values

A list of values, {values, unit} or {from, to, step, unit}.

| Key | Type | Note |
|---|---|---|
| `values` | list of number or string | The values; saturation in P. |
| `from` | number | The first value. |
| `to` | number | The last value. |
| `step` | number | The step. |
| `unit` | string | The unit: K, degC, Pa, bar, MPa, ... |

## result

One result table: its records, properties and comparisons; its own engine, conditions or output replace those of the setup key by key.

| Key | Type | Note |
|---|---|---|
| `name` | string | The name of the result table. |
| `description` | string | A text. |
| `substances` | [substances](#substances) | Symbols, a rule, or a list of symbols and rules (docs/reference/paths-and-rules.md). |
| `reactions` | [reactions](#reactions) | Symbols or equations, a rule, or a list of them. |
| `properties` | list of string or [property](#property) | A name, or {name, show, unit, digits, number_format, label}. Substance: G, H, S, Cp, Cv, V, U, A. Reaction: logK, lnK, dG, dH, dS, dCp, dCv, dV, dU, dA. Water: density, epsilon, bornZ, ... Route: contribution:<method>:<property>, terms:<method>:<name>, variables:<method>:<name>. |
| `compare` | list of [compare](#compare) | The result once for each entry, each with its own columns. |
| `compare_difference` | boolean | For each property, a column with the difference of each entry to the first one. |
| `engine` | [engine](#engine) | The engine of this result. |
| `conditions` | [conditions](#conditions) | The conditions of this result. |
| `output` | [output](#output) | The output of this result. |

## property

A property of a result.

| Key | Type | Note |
|---|---|---|
| `name` | string | The property. |
| `show` | **value**, uncertainty, ddt, ddp, status | What to show of it. |
| `unit` | string | Its unit. |
| `digits` | integer | Its decimals. |
| `number_format` | **floating**, fixed, scientific | Its number format. |
| `label` | string | The head of its column. |

## compare

One entry of compare: it starts from the setup and changes only what it gives.

| Key | Type | Note |
|---|---|---|
| `label` | string | The name of its columns. |
| `database` | string | Another database file. |
| `replace` | mapping to mapping to string or object or list of string or object | Other methods for some records: {record: {old method: new method}}, or {record: [methods]} for all its methods. |
| `engine` | [engine](#engine) | Other options or conventions. |

## output

How to give the results.

| Key | Type | Note |
|---|---|---|
| `file` | string | The file; its extension says the format, unless file_format does. |
| `file_format` | **csv**, md, tex | The format of the file. |
| `number_format` | **floating**, fixed, scientific | The number format. |
| `digits` | integer or mapping to integer | The decimals: one number, or for each property, T and P. |
| `units` | mapping to string | The unit of a property whose entry gives none, of T and of P: {G: kJ/mol, T: K}. |
| `layout` | **long**, wide, grid | long: a row for each record and condition; wide: a column for each record; grid: a grid for each property. |
| `grid_across` | **P**, T | For grid: the condition across. |
| `rows_by` | **substance**, condition | For long: the rows of one record together, or of one condition. |
| `csv_separator` | string | The separator of a CSV file. |
| `undefined` | string | The text for a value that is not defined (NaN), or number: the number the calculation gave. |
| `provenance` | **header**, file, none | header: lines first in the file; file: <file>.provenance.yaml with the whole setup; none. |

## substances

The substances of a result: a symbol, a rule, or a list of symbols and rules.

## reactions

The reactions of a result: a symbol, a rule, or a list of symbols and rules.

## substance_rule

A rule that chooses substances: all its keys must hold.

| Key | Type | Note |
|---|---|---|
| `class` | string or list of string | Of this class, or of one of a list: component, gas_fluid, aqueous_solute, water_solvent, surface_species, site_moiety, other. |
| `aggregate_state` | string or list of string | In this state, or in one of a list: gas, aqueous, crystal and others. |
| `elements` | list of string | With all of these elements, and maybe others. |
| `only_elements` | list of string | With no other elements; the charge does not count. |
| `charge` | number or list of number | With this charge, or one of a list. |
| `match` | string or list of string | With a symbol like this, or like one of a list: * is any text, ? one character. |
| `exclude` | string or list of string | Leaves out these symbols, with * and ? too. |

## reaction_rule

A rule that chooses reactions: all its keys must hold.

| Key | Type | Note |
|---|---|---|
| `elements` | list of string | With all of these elements (of all its species). |
| `only_elements` | list of string | With no other elements (of all its species). |
| `involving` | list of string | With all of these species. |
| `match` | string or list of string | With a symbol like this, or like one of a list: * is any text, ? one character. |
| `exclude` | string or list of string | Leaves out these symbols, with * and ? too. |
