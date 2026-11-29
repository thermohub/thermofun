# Glossary

Generated. Do not edit by hand: run `python -m thermofun.docs generate docs/reference`. The words are in `docs/reference/vocabulary.yaml`.

Each word has one meaning in these pages. The source is the standard that defines the word (NEA TDB guidelines, IUPAC Green Book GB4, ISO 80000-5, GUM, CODATA), or ThermoFun for a word of the software.
A link in `code` goes to the key of the [JSON Schema](reference/format-v2-schema.md) of the v2 format.

```{glossary}
Base method
  A method that gives all the properties of a record. A record has one.

  *Source:* ThermoFun. *See:* [`method_application`](reference/format-v2-schema.md#method_application) · [How methods combine](reference/how-methods-combine.md)

Batch calculation
  Many records at many conditions at once, from a batch setup. `tf.batch(setup)` gives the results, one result table for each entry of `results`.

  *Source:* ThermoFun. *See:* [Batch setups](reference/batch.md) · [Tutorial 5](tutorials/05-batch-calculations.md)

Batch setup
  What a batch calculation does, in four blocks: `database` and `engine`, `conditions`, `results`, `output`. A dict, a YAML file or a `BatchSetup`.

  *Source:* ThermoFun. *See:* [The keys of a setup](reference/batch.md#the-keys) · [JSON Schema of a batch setup](reference/batch-schema.md)

Batch template
  A file with some blocks of a batch setup. A **fragment** has one block only, such as the conditions. `blank` has a placeholder `<...>` for each value to give.

  *Source:* ThermoFun. *See:* [Batch templates](reference/batch.md#batch-templates) · [Tutorial 6](tutorials/06-batch-templates.md)

Canonical convention
  The convention that the engine calculates in. `benson_helgeson`, molality, 1 bar, `hydrogen_ion`, and the anchor of water of the dataset.

  *Source:* ThermoFun. *See:* [Conventions](reference/conventions.md)

Catalog
  The list of all methods of the library, with their parameters, model parameters, terms and variables. `tf.methods.catalog()` gives it.

  *Source:* ThermoFun. *See:* [List of methods](reference/methods/index.md)

Coefficient
  The multiplier of a term in a formula (the Cp coefficients a, b, c), and a part of the name of some physical quantities (activity coefficient). Not a value of a model (that is a model parameter).

  *Source:* NEA TDB-4

Constant
  A physical constant, such as R, F or NA. The engine option `physical_constants` chooses the set.

  *Term of the standard:* fundamental physical constant. *Source:* CODATA. *See:* [Options of the engine](reference/engine-preferences.md)

Contributes to
  What a method does to each property of a record: `sets` the whole value, `adds` an increment, or `uses` it as an input. The page of each method gives it.

  *Source:* ThermoFun. *See:* [How methods combine](reference/how-methods-combine.md)

Contribution
  What one method adds to (or replaces in) G, H, S, Cp, V of a result. The result is the sum of the contributions and the changes of the conversions.

  *Source:* ThermoFun. *See:* [Routes](reference/routes.md)

Convention
  How values are defined. The standard state (standard pressure, concentration scale) and the energy reference (of the elements, of water, of the ions).

  *Source:* ThermoFun. *See:* [`standard_state`](reference/format-v2-schema.md#standard_state) · [`energy_reference`](reference/format-v2-schema.md#energy_reference) · [Conventions](reference/conventions.md)

Conversion
  A change after the source of the values, on the route of a result. A convention (a method in another convention, the conventions of the results), an option of gases, the fallback to the values of the record, the rounding to the uncertainty.

  *Source:* ThermoFun. *See:* [Routes](reference/routes.md) · [Conventions](reference/conventions.md)

Data source
  Where a record comes from. `data_sources` is a list of reference codes of the NEA form (`92GRE/FUG`) or texts.

  *Term of the standard:* reference code. *Source:* NEA TDB-5 1.11. *See:* [`data_source`](reference/format-v2-schema.md#data_source)

Dataset
  The information about a database. Symbol, name, version, conventions. The key is `thermodataset`.

  *Source:* ThermoFun. *See:* [`thermodataset`](reference/format-v2-schema.md#thermodataset)

Defining reaction
  The reaction that gives the properties of a substance.

  *Source:* ThermoFun. *See:* [`substance`](reference/format-v2-schema.md#substance) · [`reaction`](reference/format-v2-schema.md#reaction)

Derivation
  How a value of a record was obtained (`quantity.derivation`), whatever its origin.

  *Source:* ThermoFun. *See:* [`quantity`](reference/format-v2-schema.md#quantity)

Dielectric model
  A method that gives the dielectric constant of water and the Born functions.

  *Source:* ThermoFun. *See:* [List of methods](reference/methods/index.md) · [Choose water models](how-to/choose-water-models.md)

Electron
  With `ions: hydrogen_ion`, the electron of the standard hydrogen electrode. H+ + e- = 1/2 H2(g) with ΔrG° = 0 at every T, so G(e-) = 1/2 G(H2, g) - G(H+).

  *Term of the standard:* electron, standard hydrogen electrode. *Source:* NEA TDB-5 1.7.e. *See:* [Conventions](reference/conventions.md)

Energy reference
  From what zero G, H and S of a record are counted. `elements` (such as `benson_helgeson`), `water` (the anchor) and `ions` (`hydrogen_ion`).

  *Source:* ThermoFun. *See:* [`energy_reference`](reference/format-v2-schema.md#energy_reference) · [Conventions](reference/conventions.md)

Engine
  The object that calculates. `ThermoEngine`. Its summary (`engine.summary()`) names what the results depend on.

  *Source:* ThermoFun. *See:* [Options of the engine](reference/engine-preferences.md)

Equation of state of water
  A method that gives the density of water and its properties as a substance.

  *Source:* ThermoFun. *See:* [List of methods](reference/methods/index.md) · [Choose water models](how-to/choose-water-models.md)

Expanded uncertainty
  U = k u. The 95 % intervals of the NEA reviews are read as expanded uncertainties with k = 1.96.

  *Term of the standard:* expanded uncertainty. *Source:* GUM; GB4 5.1; NEA TDB-3. *See:* [`uncertainty`](reference/format-v2-schema.md#uncertainty) · [Uncertainties](reference/uncertainty.md)

Fluid
  A gas or a supercritical fluid with an equation of state, such as CORK.

  *Source:* ThermoFun. *See:* [List of methods](reference/methods/index.md)

HKF
  The Helgeson-Kirkham-Flowers equation of state of aqueous species.

  *Source:* Helgeson et al. (1981), Tanger and Helgeson (1988). *See:* [HKF88](reference/methods/HKF88.md)

Hydrogen ion
  With `ions: hydrogen_ion` (the default), H+(aq) has G, H, S, Cp, V = 0 at every T and P.

  *Term of the standard:* convention for the hydrogen ion. *Source:* NEA TDB-5 1.6; CODATA 1989. *See:* [`energy_reference`](reference/format-v2-schema.md#energy_reference) · [Conventions](reference/conventions.md)

Implementation
  One code of a method. `reaktoro` and `gems` are the implementations of `WaterHGK84`.

  *Source:* ThermoFun. *See:* [`method_application`](reference/format-v2-schema.md#method_application)

Increment
  A method that adds to what the base method gives. A phase transition, a volume, a term of the pressure.

  *Source:* ThermoFun. *See:* [How methods combine](reference/how-methods-combine.md)

JSON Schema
  The description of every key that a file of the v2 format can have, with its type. Editors use it to complete and check a file as you type.

  *Source:* JSON Schema 2020-12. *See:* [The JSON Schema of the v2 format](reference/format-v2-schema.md)

Legacy format
  The JSON format before version 1.0, with keys such as `sm_gibbs_energy` and `TPMethods`.

  *Source:* ThermoFun. *See:* [The legacy format](reference/legacy-format.md)

Method
  A calculation of properties at T and P, with its parameters. A record lists its methods.

  *Source:* ThermoFun. *See:* [`method_application`](reference/format-v2-schema.md#method_application) · [List of methods](reference/methods/index.md)

Model parameter
  A value of a model, the same for every record, for example HKF eta or the coefficients of IAPWS-95. It is in a file of `ThermoFun/Methods/ParameterSets`.

  *Source:* NEA TDB-4. *See:* [`parameter_set`](reference/format-v2-schema.md#parameter_set) · [Parameters of all methods](reference/method-parameters.md)

Parameter
  A value that a method reads from a record, such as `a1` of `HKF88`. It can be fitted.

  *Source:* NEA TDB-4. *See:* [`parameters`](reference/format-v2-schema.md#parameters) · [Parameters of all methods](reference/method-parameters.md)

Parameter set
  A named group of values for a method. A record names it with `parameter_set`.

  *Source:* ThermoFun. *See:* [`parameter_set`](reference/format-v2-schema.md#parameter_set)

Path
  The name of one value of a record or of a batch setup, a JSON pointer such as `/substances/Calcite/standard_state_properties/G`. `database.get(path)` reads the value, and `database.set(path, value)` changes it.

  *Term of the standard:* JSON pointer. *Source:* RFC 6901. *See:* [Paths and rules](reference/paths-and-rules.md)

Property source
  Where the properties of a record come from. Its methods, its defining reaction, or its reactants.

  *Source:* ThermoFun. *See:* [`substance`](reference/format-v2-schema.md#substance) · [Options of the engine](reference/engine-preferences.md)

Provenance
  How a result of a batch calculation was made. The database and the SHA-256 of its records, the templates, and the summary of each engine.

  *Source:* ThermoFun. *See:* [Batch setups](reference/batch.md)

Reactant
  A substance in a reaction, with its coefficient. The coefficient is negative on the left side of the equation.

  *Term of the standard:* stoichiometric number. *Source:* IUPAC GB4 2.11. *See:* [`reaction`](reference/format-v2-schema.md#reaction)

Record
  One element, substance, reaction, method definition, parameter set or data source.

  *Source:* ThermoFun. *See:* [`element`](reference/format-v2-schema.md#element) · [`substance`](reference/format-v2-schema.md#substance) · [`reaction`](reference/format-v2-schema.md#reaction) · [The data model](reference/data-model.md)

Record template
  A file of the v2 format, a whole database or one record, with a placeholder `<...>` for each value to give. `tf.records.template(name)` gives it; a placeholder left is an error that names its path (V2-TPL-001).

  *Source:* ThermoFun. *See:* [Add data](how-to/add-data.md#2-choose-how-to-add-data) · [The JSON Schema of the v2 format](reference/format-v2-schema.md)

Reference state
  The state of an element in which its energies of formation are 0, such as `O2(g)` or `C(cr, graphite)` (`element.reference_state`).

  *Term of the standard:* reference state of an element. *Source:* NEA TDB-5 3.1; GB4 4.11.1. *See:* [`substance`](reference/format-v2-schema.md#substance) · [`reference_conditions`](reference/format-v2-schema.md#reference_conditions)

Reference temperature
  The temperature of the values of a record (Tr, `reference_conditions.T`), 298.15 K by default.

  *Term of the standard:* reference temperature. *Source:* NEA TDB-5 3.3. *See:* [`reference_conditions`](reference/format-v2-schema.md#reference_conditions)

Reference values
  The values of a record at its reference temperature and its standard pressure. The key is `standard_state_properties`.

  *Source:* ThermoFun. *See:* [`substance`](reference/format-v2-schema.md#substance) · [`quantity`](reference/format-v2-schema.md#quantity)

Result table
  One result of a batch calculation (`ResultTable`). A row for each record and point, a column for each property and each variant of `compare`.

  *Source:* ThermoFun. *See:* [Batch setups](reference/batch.md)

Route
  How a result was calculated (`result.route`). Where its values came from (`by`), the methods with their contributions, the records it needed (`needs`), the conversions. `engine.route(symbol)` gives it without numbers.

  *Source:* ThermoFun. *See:* [Routes](reference/routes.md)

Rule
  A choice of records by what they are, instead of a list of symbols: `{class: aqueous_solute, elements: [Ca]}`. `substances` and `reactions` of a batch setup take rules.

  *Source:* ThermoFun. *See:* [Rules that choose records](reference/paths-and-rules.md#rules-that-choose-records) · [The keys of a rule](reference/batch-schema.md#substance-rule)

Segment
  A T interval of a method, with its own parameters.

  *Source:* ThermoFun. *See:* [`method_application`](reference/format-v2-schema.md#method_application)

Solute
  A substance dissolved in water. Its class is `aqueous_solute`.

  *Term of the standard:* solute. *Source:* IUPAC GB4 2.10. *See:* [Allowed words](reference/vocabulary.md)

Solvent
  The water record that solutes read. `engine.solventSymbol()` gives its symbol.

  *Term of the standard:* solvent. *Source:* IUPAC GB4 2.10. *See:* [Allowed words](reference/vocabulary.md) · [Choose water models](how-to/choose-water-models.md)

Standard pressure
  p°, the pressure of the standard state, `standard_state.pressure`. 1 bar by default, also 1 atm or any pressure.

  *Term of the standard:* standard pressure. *Source:* GB4 4.11.1 (v); NEA TDB-5 3.2. *See:* [`standard_state`](reference/format-v2-schema.md#standard_state)

Standard state
  The state that a value refers to. The class of the record, its aggregate state, and `standard_state` (pressure, concentration scale).

  *Term of the standard:* standard state. *Source:* NEA TDB-5 Table 1; GB4 4.11.1. *See:* [`standard_state`](reference/format-v2-schema.md#standard_state) · [Conventions](reference/conventions.md)

Standard uncertainty
  u, the uncertainty of a value as one standard deviation. The form in which ThermoFun keeps uncertainties.

  *Term of the standard:* standard uncertainty. *Source:* GUM; GB4 5.1. *See:* [`uncertainty`](reference/format-v2-schema.md#uncertainty) · [Uncertainties](reference/uncertainty.md)

Status
  How a value was made. `calculated`, `read`, `assigned` or `notdefined`.

  *Source:* ThermoFun. *See:* [Results](reference/results.md)

Symbol
  The name of a record in a database, such as `Ca+2`.

  *Source:* ThermoFun. *See:* [`substance`](reference/format-v2-schema.md#substance) · [Paths and rules](reference/paths-and-rules.md)

Symbolic method
  A method that is an expression in a Method record, with no C++ code.

  *Source:* ThermoFun. *See:* [`method_definition`](reference/format-v2-schema.md#method_definition)

Terms
  The named parts of the contribution of one method to one property, such as the Born term of G of HKF88. The catalog names them.

  *Source:* ThermoFun. *See:* [Routes](reference/routes.md)

v2 format
  The format since version 1.0, in YAML or JSON, with the key `thermohub`.

  *Source:* ThermoFun. *See:* [`document`](reference/format-v2-schema.md#document) · [The v2 format](reference/format-v2.md)

Variables
  The quantities of a model that its terms come from, not summed, such as the g function of HKF88. The catalog names them.

  *Source:* ThermoFun. *See:* [Routes](reference/routes.md)

Variant
  A parameter set with `default: false`. A record uses it only if it names it.

  *Source:* ThermoFun. *See:* [Batch setups](reference/batch.md)

Water anchor
  The data of liquid water that tie an equation of state of water to the values of formation. `helgeson_kirkham_1974` or `codata_1989`. Data of the dataset, not a convention, so never converted.

  *Source:* ThermoFun; CODATA 1989; Helgeson and Kirkham (1974). *See:* [`energy_reference`](reference/format-v2-schema.md#energy_reference) · [Conventions](reference/conventions.md)
```
