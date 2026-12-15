# Changelog

All notable changes to ThermoFun are in this file.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased]

## [2.1.2] - 2026-12-15

### Fixed

- ThermoFun compiles on Windows with MSVC. A variable named `near` clashed with the macro of the Windows headers; it is now named `similar`.
- ThermoFun compiles on aarch64 Linux with GCC 14. The absolute value in the symbolic evaluator no longer crashes the compiler.

## [2.1.1] - 2026-12-03

### Fixed

- ThermoFun compiles where Eigen 5 is installed. A project that finds ThermoFun does not get the Eigen part of autodiff, which
  does not compile with Eigen 5 (autodiff 1.1.2). A project that finds autodiff before ThermoFun keeps it.

## [2.1.0] - 2026-12-01

### Added

- **HKF88: the model parameter `Tfmax`** (K, default 628.15 = 355 C). Above 355 C below 1000 bar the difference function f of
  the g function fades out to 0 at `Tfmax` with a cosine weight, so g and dg/dT stay continuous. The default stops f at 355 C,
  the rule of SUPCRT92, with the jump of g there. A higher value (for example 673.15) removes the jump; the values between
  355 C and `Tfmax` are then not those of a published model. A value below 628.15, or NaN, is rejected, in the preferences and in a record. Both implementations.
- **`EnginePreferences.method_parameters`**: method id -> {model parameter -> value}, for example `{"HKF88": {"Tfmax": 673.15}}`.
  It replaces that value of the parameter set for every record, also in files of the old format, which cannot name a set.
  `summary()` lists each value under `options`, as `method_parameters.<method>.<parameter>`.

- **Log K tables in T and P** (`LogKTable`, legacy `logk_lagrange_interp`). A table with several pressures holds one row of
  log K in T for each pressure (`logK[ip * nT + iT]`, P in Pa); the rows are combined with Lagrange polynomials in P of the
  order of the table, so order 1 is bilinear, as GEMS does. A first row at P = 0 is on the saturation curve of water
  (at least 1 bar), as in GEMS; below it the first row is used, with the volume of the saturation pressure. The pressures
  must increase. Outside the pressures of the table it is an error.
  The volume of the reaction is dG/dP of the table; H, S and Cp follow from dlog K/dT, also where the first row moves with T. A substance
  defined by such a reaction takes its change with P from the table only. Legacy files: `tp_table` now gives its `logK`
  column, and an entry gives `interpolation` and `interpolation_order`; the legacy writer writes them.
- **Warnings V2-MTH-031 and V2-MTH-032** for a substance defined by a reaction that has its own pressure method
  (`ConstantVolume`, HKF88). If the reaction has a model of P (a model or table of log K in P, a volume method other than
  `ReactionConstantVolume`), V comes from the reaction and the own method is not used (031). A constant dV is not a model:
  the own volume wins over it, as an own Cp wins over the reaction for T (before 2.1.0 the reaction won); if dV gives another
  volume at the reference state, 032 gives both. `validate()` reports them and the engine warns once per substance.

### Changed

- **Legacy files: the value 7777777 is used as given** (LEG-QRK-013, now Info). GEMS databases give it where no value was
  measured, so that the substance does not form (slop98: G and H of 40 minerals). 2.0.0 read it as no value, and the G of
  such a record became 0; GEMS and ThermoFun 0.x use the number. Golden data: 14A-Am, 7A-Csd and Pd-Oxn of slop98 are as in 0.x.
- **Legacy files: a record that is not a gas does not get the ideal gas volume** (LEG-QRK-014). GEMS exports write `mv_pvnrt`
  into records of surface species and other non-gases. 2.0.0 gave them V = RT/P (0.0248 m3/mol at 25 C, 1 bar), and a
  substance defined by a reaction with them took it over. GEMS and ThermoFun 0.x use the method only for a gas.
- **The volume of a substance defined by a reaction comes from its chain** (owner). For a substance without a pressure
  method of its own:
  - the reaction gives dV (also 0, a decision of the data) and every other species has a volume at the reference state
    (the value of its record where its own methods calculate a volume, as dV was made from it; HKF can give another value at
    Tr, with other Born functions than those its parameters were fitted with; a species whose methods give no volume is a
    missing link, whatever its record says): a constant V0 = (dV - sum of nu_i V_i) / nu, the same at every T and P. A V0
    that only remains of float32 rounding (dV made for V = 0) is 0. All at the pressure of the data, then
    V0 (P - Pdata). Before, V was taken at T and P with the volumes of the other species, which moved V of the substance
    with them (TACh of cemd26: 7.7 to 22.4 cm3/mol, against 16.2 of its own). H4SiO4@ of the test database (dV 0):
    52.2 cm3/mol; H3PO4(aq) of PsiTDB2020: 48.0 cm3/mol at every T and P; Al(OH)4- of PCCEM26 (dV of the PSI/Nagra
    2020 release): 0;
  - a link is missing (no dV on the reaction, or another species without a volume): no effect of P. V = 0 (status not
    defined, the note names the missing link) and G does not change with P: an unknown volume counts as 0, as in GEMS,
    and does not add to the volume of its phase (Ag(aq) of PsiTDB2020);
  - a model in P (log K in P, a volume method other than `ReactionConstantVolume`): V and G at T and P, as before.
  A dV on a reaction without a pressure method is not used for V of the reaction itself (status not defined, U and A
  without P dV, warning V2-MTH-030; before, Al(OH)4- of PCCEM26 got -0.9 cm3/mol while its G did not change with P). At 1 bar
  (Psat above 100 C) G, H, S and Cp do not change. Golden data: the Meionite-Ca reaction, aqueous Sn and Zr species of
  mines16, species of psinagra-12-07, cemdata18 and the PsiTDB2020 subset; reaction_volume of 11 reactions of aq17.
- **A gas among the reactants of a defining reaction is in its standard state**, the pure ideal gas at p0, as log K has it:
  no RT ln(P/p0), no RT ln(phi), and no volume. With the default gas options of 2.0, the gas came in at P (at the data
  pressure, Psat above 100 C, for a substance with its own volume): HgCO3(aq) of PsiTDB2020 (from CO2(g)) had
  dG/dP = RT/P, 2480 J/bar at 1 bar, and G +11.4 kJ/mol at 100 bar; Fe4(OH)8Clwn(s) (from H2(g)) -5.4 kJ/mol at 200 C.
  With `useStandardStateOfGases()` (GEMS3K) G does not change; V of such a substance does (the gas gave -RT/P to it).
  A substance that is itself a gas gets its own pressure term from its own method, as before.

### Fixed

- **A Cp record with one segment whose lower bound equals its upper bound** (databases write Tr as both) is calculated with
  its coefficients, as GEMS does; 2.0.0 raised "parameters not correctly defined". Every T other than that one is marked
  outside the range. Golden data: mononitrate and mononitrite of cemdata18, Fe(OH)3(mic) of PsiTDB2020.
- **Cp segments without phase transition data** are integrated with no transition term, as a record with fewer transitions
  than boundaries already was; 2.0.0 raised "No phase transition properties present". Segments with a gap
  between them and no transition data stay an error, as does a reference temperature above the first segment (the
  integration starts at Tr with the first segment). A record that lacks a real
  transition now gives values without it. Golden data: PuO1.5 and UO2.25 of heracles.
- **Legacy files: the empty marker of GEMS in a reaction is a missing value** (LEG-QRK-015). GEMS writes an empty dH, dS
  or dCp as the smallest float or double (1.18e-38, 2.2e-308). They were read as 0, so with the implementation `gems` (given
  dH and dS win) a record with only log K got log K = 0 at every T (CaSiO2(OH)2(aq) of cemd26, Am(OH)3(cr) of
  TestTHERE). They are now missing, and the method completes them at Tr: log K only gives a constant log K. An exact 0 is a value.
- **A reaction without dH, dS or dCp takes them from the records of its substances**: the substance it defines and its other
  substances, at the reference state, where all of them give the value (GEMS stores these and recalculates the reaction from them).
  The reference conditions are those of the reaction: the substance it defines takes them, and another substance with other
  reference conditions is calculated with its own methods at Tr, Pr of the reaction. The standard uncertainties of the records pass into the filled values.
  Only otherwise does the method complete them (log K only: constant log K). Am(OH)3(cr) of TestTHERE: dH 121.0 kJ/mol,
  so log K changes with T; CaSiO2(OH)2(aq) of a project whose reaction was not recalculated gives the same as the recalculated
  record (dS 288.3, dCp 423.0).
- **A log K table with a negative interpolation order** is an error (an empty window of rows gave log K = 0, or undefined
  behaviour with a first row at P = 0).
- **`ThermoBatch` copied its results several times.** A list of results given to `thermoPropertiesSubstance` or
  `thermoPropertiesReaction`, and the values kept for the output, are now passed by reference. For 200 000 reaction results
  written to one property grid, the peak memory goes from about 2.5 GB to 1.8 GB. The output does not change.

## [2.0.0] - 2026-11-29

"Review Xn" names a finding of the external review of the v2 branch (November 2026); the entry says what it was.

### Changed, read before you update

- **The format is 2.0** (`thermohub: 2.0`, was `2.0.0-draft.1`), frozen with its JSON Schema. Files with `2.0.0-draft.1` or any
  2.x still read; in YAML the version may be written as a number (`thermohub: 2.0`).
- **Python keyword arguments of the engine: `T`, `P`, `symbol`** (were `temperature`, `pressure`, `symbol`; decision 0030, step 6).
  The calls by object keep `substance`, `reaction`, `solvent`. `appendData(filename)` (was `record_json_string`).
  `consistencyReport(T, P, options)` takes T and P as lists or single numbers (was a list of (T, P) pairs). C++ string arguments
  are `const std::string&`.
- **The GEMS water is two methods: `WaterLVS83` before `WaterHGK84` (implementation `gems`).** The equation of Levelt Sengers
  et al. (1983), which the code used near the critical point, is now the method `WaterLVS83`, used only in its region
  (decision 0028). `WaterHGK84` `gems` alone is the HGK equation everywhere. A GEMS record in the old format
  (`water_eos_hgk84_lvs83_gems`) gets both methods when it is read, and is written back as before. A v2 record that lists
  only `WaterHGK84` `gems` and calculates within about 4 K of the critical point should add `WaterLVS83` before it: HGK alone
  has no usable saturation in the last kelvin below its critical point (an error says so).
- **Units of the transport properties of the GEMS water: SI.** `speed_of_sound` in m/s (was cm/s), `dynamic_viscosity` in Pa s
  (was g/(cm s)), `thermal_conductivity` in W/(m K) (was cal/(s cm K)), `surface_tension` in N/m (was dyn/cm),
  `Tdiff` and `Visck` in m2/s, and `Albe` (alpha/beta) in Pa/K (was bar/K). The other water methods give 0 for the transport
  properties (they were not initialised).

- **HKF88: the g function as SUPCRT92, and held in steam.** The difference function f of Shock et al. (1992) is used only in
  its region, 155-355 °C and P below 1000 bar, as SUPCRT92 does. From 2017 ThermoFun used it also above 355 °C below 1000 bar,
  where it grows as ((T - 155)/300)^16: g was +0.35 Å at 450 °C and 500 bar, +800 Å at 600 °C and 300 bar, where it is
  about -0.1 Å. g now jumps at 355 °C below 1000 bar (by -0.008 Å at 300 bar), as in SUPCRT92. Below 350 kg/m3 of water
  (steam; HKF is not valid there and SUPCRT92 refuses it) g is held at its value at 350 kg/m3: without this, g goes to
  about -2 Å, the effective radius of an ion to 0 or below, and G to as much as 1e8 kJ/mol. Results of aqueous species
  change above 355 °C below 1000 bar and wherever water is below 350 kg/m3; for example CoCl4-2 (defined by a reaction)
  at 400 °C and 800 bar: G -658.40 instead of -654.89 kJ/mol. G and V of Na+ now agree with the program OptimB
  (Shvarov 2015) to 0.01 cm3/mol. Test: `pytests/test_hkf_g_region.py`.
- **V is in m3/mol** in all results (`volume`, `reaction_volume`, and `substanceProperties` of the water methods), SI as P
  in Pa, so dG/dP = V (review Q4, decision 10). Before: J/bar (1 J/bar = 1e-5 m3/mol). A consumer that converts V must
  change its factor: J/bar to cm3/mol was 10, m3/mol to cm3/mol is 1e6. C++: `THERMOFUN_VOLUME_SI` is defined in
  `ThermoEngine.h`; Python: `thermofun.volume_unit == "m3/mol"`. `ThermoBatch` and the tables give m3/mol unless another
  unit is asked for (J/bar and cm3/mol still work).
- **Gases:** G of a gas is at the pressure P by default, on every path: `RT ln(P/p°)` with `IdealGas` or a fluid equation of state, and with a fluid equation of state also `RT ln(phi)` (phi = 1 for an ideal gas). Before, it was G(T, p°), the G of its standard state: the pure ideal gas at the standard pressure p° (1 bar, or 1 atm if the data say so), whatever P (defaults `apply_pressure_correction_to_gas_props = true`, `cancel_fugacity_coefficient_in_gas_props = false`; before: `false` and `true`). A consumer that adds these terms itself counts them twice with the defaults: for example +26 to +30 kJ/mol for CH4, CO, CO2 and H2 at 473.15 K and 1 kbar. Call `EnginePreferences::useStandardStateOfGases()` to keep the old values. GEMS3K releases before this change must not be used with ThermoFun 2.0.
- **A substance defined by a reaction that does not change with P, with its own pressure method** (for example
  `ConstantVolume`): the other species of the reaction are taken at max(Pr, Psat, P at which water has 420 kg/m3).
  Above the critical temperature of water they were at P, and the pressure came in twice (dG/dP was V of the record plus
  that of the other species) with a jump of G at Tcr. Results change near and above 374 °C.
- **`AndersonEtAl91`: H** is now G + T S plus the constant of the reference values. It lacked -T K (alpha(Tr) - alpha(T)),
  so dH/dT was not Cp (checked against Dolejš 2013, Eq. 106). G, S, Cp do not change; H, U, A do.
- **Legacy files: the value 7777777 is read as no value** (LEG-QRK-013), the mark of GEMS exports. In slop98, G and H of
  40 minerals (for example almandine, pyrope, chloritoid) had it, and the engine used it as G = 7.78 MJ/mol. G and H of
  these records are now not defined; the migration report lists them.
- **P = 0 is the saturation pressure for every record.** A record that does not use water (a mineral, a gas, a reaction
  with a volume term) was calculated at 0 Pa, and in a reaction from its reactants the order of the reactants decided
  which species got Psat. For example NpO2SiO3@ of PSI/Nagra moves by 293 J/mol at 573 K.
  The saturation pressure comes from the water record of the engine, else from the Wagner-Pruss curve.
- **A state point without a meaning is refused** (`ValueError` in Python, `std::invalid_argument` in C++), at every
  calculation: T or P not finite, T <= 0, P < 0, and P = 0 (the saturation pressure of water) at or above the critical
  temperature of water, 647.096 K. Before, P = 0 above Tcr gave a value at 0 Pa for minerals and gases and an unclear
  error for water and solutes; a NaN temperature could be served from the cache.
- **Copy assignment of `ThermoEngine` copies.** `b = a` made two names for one engine: settings and results were
  shared. It now makes a copy, as the copy constructor does. **Threads:** one engine for each thread; copy it (cheap,
  the records are shared). `docs/explanation/data-model.md` gives the rule.
- **autodiff is always used.** The CMake option `TFUN_USE_AUTODIFF` is gone (review Q2): a build with plain numbers had
  other public types and derivatives silently 0. `-DTFUN_USE_AUTODIFF=OFF` stops the configuration. `thermofun.with_autodiff`
  stays, always True.
- **The installed CMake package finds its targets from its own folder**, also when spdlog is in another prefix (review B3).
- **The namespace of the model is `ThermoFun::model`** (was `ThermoFun::v2`, a name tied to a version of the file
  format). `ThermoFun.h` keeps `ThermoFun::v2` as an alias until 3.0 (review Q5).
- **Only the public headers are installed** (45 of 144): ThermoEngine, Database, Substance, Reaction, Element,
  ThermoBatch, Tables, the records (`Model/`), Diagnostics, the method catalog and Evaluate, and what they include
  (`ThermoFun/PublicHeaders.cmake`, checked in CI by `tests/layers/public_headers.py`). Include `ThermoFun/ThermoFun.h`
  (review Q6).
- **`python -m thermofun.convert` writes exact numbers by default**, so a conversion does not change a result (review Q10).
  `--readable` writes short decimals, and the report says how many numbers changed and by how much. `save()` and the
  writers stay readable by default: a short decimal reads back to about 6e-8 relative.
- **Uncertainties of format 2.0** (review Q8): `{half_width: a, distribution: uniform}` gives u = a/√3, `triangular`
  a/√6 (GUM); other words are an error (V2-UNC-005). `degrees_of_freedom` and `standard_state_convention` are not part of
  the format: a warning (V2-UNC-006, V2-KEY-003), and a label with 1atm sets `standard_pressure: 1atm`. The docs say that
  every `err` is a standard uncertainty (k = 1), also for data given at 95 %.
- **Records with the same data are equal**, whatever their files wrote (review Q7): the text of the file, the unit and
  number as written and the method as written are in members that equality ignores (`file`, `written`). In C++ the
  fields have new places (`record.file.text`, `quantity.written.unit`, `application.written.method`); the Python names
  stay.
- **`max_cache_size` is for all the caches together, 100000 by default** (review Q11). It was 1e6 for each of four
  caches: up to about 2.8 GB; now about 70 MB at most.
- **log K from the reference values** (review B2): dG is derived from log K (and log K from dG), and a missing dH or dS
  is filled at Tr, not at the T of the call. Records with log K and dH gave log K -1.75 instead of 2 at 25 degC;
  `LogKConstantCp` with log K, dH and dCp stayed constant; the polynomial from dCp(T) of a legacy record lost its dCp
  terms. PSI/Nagra `PuO2(coll,hyd)` (log K -5.97, dH 0) gave log K 0. `LogKVantHoff` without dH and dS keeps log K
  constant (it gave 0); validate warns (V2-MTH-024) when a method of log K lacks its values. Tests against the closed
  forms at three T: `pytests/test_logk_forms.py`.
- **CpPolynomial with fewer phase transitions than segment boundaries** read past the end of the list (review S5); a
  boundary without a transition has none. V2-MTH-025 warns of a transition that is not at a boundary, and of more
  transitions than boundaries.
- **`Substance::setThermoCalculationType`** writes only the record (review S7): REACDC then DCOMP kept the reaction in
  the record, so the engine and a JSON round trip went on using it. `thermoCalculationType()` answers from the record:
  a legacy record with a reaction and only `mv_constant` now says REACDC (it said DCOMP, but was calculated from the
  reaction). The legacy reader marks a record "from a reaction" only if it has one (H+ was marked); results do not change.
- **Fluids and HP98 minerals are thermodynamically consistent** (review S10: `pytests/test_closed_forms.py` found the
  inconsistencies; all came from GEMS). The implementation `consistent` is the default of `PRSV86`, `CorkHP91`,
  `SoaveRedlichKwong72`, `PengRobinson78`, `SternerPitzer94`, `ChurakovGottschalk03`, `LandauHP98` and `MurnaghanHP98`;
  `gems` keeps the formulas of GEMS (the golden references are reproduced exactly with it). What changes:
  - every fluid adds its residual Cp, which it calculated but did not add: Cp of CH4, CO2 and others changes by up to
    38 J/(mol K) (CO2, 373 K, 500 bar);
  - `PRSV86` below Tc: H took the Peng-Robinson form for a constant k (H2O: 675 J/mol at 298 K, 209 J/mol at 573 K and
    500 bar), and d2a/dT2 had a sign wrong (Cp: 11 J/(mol K)); S and H follow;
  - `CorkHP91` of H2O: da/dT of the supercritical branch had the signs of a4 and a6 wrong; the virial term above p0 was
    not in H and S (also for CO2); in the liquid branch H and S were those of the last part only, without the parts at
    Psat (S off by up to 53 J/(mol K)); the MRK part of H and Cp took the volume with the virial term; the cubic used
    pi with 8 digits; between 673 and 695 K, a(T) was a polynomial in (673 - T), where Holland and Powell (1991, Eq. 6)
    and Perple_X have (T - 673): G of H2O was off there by up to about 140 J/mol and jumped at 695 K (112 J/mol at
    1 kbar). Checked against the paper and Perple_X (`crkh2o`, `crkco2`): the other constants agree; the a(T) of CO2 is
    that of Perple_X ("from Roger" Powell), not the one of Table 1 of 1991, and its virial terms are those of Holland and
    Powell (1998);
  - `ChurakovGottschalk03`: S lacked R ln Z and H had Z RT instead of (Z - 1) RT (S and H at the density, not at P). It
    still has no residual Cp: that needs second derivatives that are not made;
  - `MurnaghanHP98` and `LandauHP98`: V is integrated from the reference pressure, not from P = 0, at every point. G
    was higher by about V x 1 bar except at exactly 298.15 K and 1 bar, where it jumped (Albite 10.0 J/mol, Calcite
    3.7, Quartz 2.3) and V lost the Landau term. The Landau volume term has its Cp, and Tc0 is at Pr.
  G of a fluid does not change (the exact pi of CORK moves it by less than 1e-9), except CORK H2O between 673 and 695 K. G of the
  HP98 minerals and of their reactions changes by 2-10 J/mol. A code that must keep the numbers of GEMS sets
  `method_implementation` to `gems` for these methods.
- **The methods of log K read log K (or dG without log K) and dH, and derive dS** (and dG from log K), also when the record
  gives them. Before, a given dS was read and log K only completed a missing dH or dS: most legacy reactions give log K, dH
  and dS (psinagra 439 of 440, PSI 2020 70 of 131), so a change of log K did nothing and the derivative by log K was 0, although
  log K and dH are the selected values (NEA TDB) and dS is derived. Values change by the rounding of the given dS (PSI 2020 3e-5
  in log K, cemdata18 3e-7, psinagra `(UO2)3(CO3)6-6` 0.0014), more where log K, dH and dS do not agree; `validate` reports a
  given dS or dG that differs from the derived one (V2-MTH-029). The implementation `gems` of `LogKConstant`, `LogKZeroEntropy`,
  `LogKVantHoff`, `LogKConstantCp` and `LogKPolynomial` keeps the rule of GEMS (the golden references
  are reproduced exactly with it, apart from the uncertainties); `selected` is the default. `method_implementation` of the
  engine now reaches the methods of reactions too. `parameterSensitivities` refuses a value that is derived, with the reason,
  and `engine.parameters(symbol)` does not list it. `LogKConstant` with dG and no log K gives log K from dG.
- **The solvent is chosen once.** If the database has no `H2O@` (for example PSI-TDB, `H2O(l)`), the engine chose the
  solvent at the first aqueous species it calculated, and results before that took the log K data at 1 bar: AgCl(cr) at 573 K and 1 kbar
  was -116386 J/mol first and -117860 J/mol after Cl-. The engine now chooses it when it is made or a setting changes, and
  a calculation no longer changes `solvent_symbol` or `solvent_state` of the preferences.

### Added

- **Batch setups (owner review, 2026-11-29):** `replace` in `compare` also takes a list, all the methods of a record
  (`{H2O@: [WaterHGK84, JohnsonNorton91]}`), so a comparison does not depend on the methods the database has; the template
  `water-models` (density, dielectric constant and Born function Q of water from two equations of state and four dielectric
  models, and their difference); `setup.save(path, summary)` writes the summary as the first line, so a saved setup in a folder
  of `THERMOFUN_TEMPLATE_PATH` is a template that the catalog lists with it. `tf.batch.template(name)` is the only name of the
  template function (`tf.template` was never released).
- **Record templates:** `tf.records.catalog()`, `tf.records.template(name)` (C++ `RecordTemplates.h`): a database file and one
  record of each kind (element, mineral, aqueous species, gas, substance from a reaction, reaction from log K) with a placeholder
  `<...>` for each value; `tf.methods.template(id)` gives one method with its parameters and their units, from the method catalog.
  A placeholder left in a file is an error with its path (V2-TPL-001). Your own templates go in the folder `records` of a folder
  of `THERMOFUN_TEMPLATE_PATH`.
- **The JSON Schema of a batch setup:** `tf.batch.schema()` (C++ `BatchSetup::schema()`), `ThermoFun/Batch/batch.schema.json`, and
  the reference page; it is written from the table of keys that the checks of a setup read.
- **Glossary:** each word links to its keys in the JSON Schema and to its pages, and the first use of a word on a page of the
  site links to it, with its meaning as the tooltip.
- **Documentation:** the reference page Paths and rules (the path of a value of a record and of a batch setup, the rules that
  choose records); Python API, every class and function, generated with autodoc from the module; the C++ API generated with
  Doxygen from the public headers and shown in the site with Breathe, in the section API (hdoc is no longer used); the literature of the conventions; binder
  links on the tutorials.

- **`info` of each value** (decision 0029): `validity` (`within`, `extrapolated`, `undefined`), `status`, `error`
  (`known`, `partial`, `unknown`: whether `err` can be trusted; `unknown` is `err` 0 because the data give none), `route` (how it was calculated, below), `pressure` (the pressure
  used: the saturation pressure at P = 0), and `notes`, the list of `Note` behind them (range, source, undefined,
  uncertainty; with the method and `via`, the path of a note that comes from another record). The status message of each
  value is made from its notes. A solute calculated on water that is outside the range of its model gets the note of the
  water, a reaction those of its species. Results have `info` too, the notes of all their values. Replaces `outside_range`
  (never released); the `MethodResult` of a method alone has `extrapolated`. Python: `tf.Note`, `tf.Validity`,
  `tf.ErrorState`. See `docs/reference/results.md`, Info.
- **Published ranges of models as data** (decision 0029): `JohnsonNorton91` (0 to 1000 degC, up to 5000 bar, both
  implementations), `WaterIAPWS95` (251.165 to 1273 K, up to 1000 MPa) and `FernandezEtAl97` (238 to 873 K, up to 1200 MPa)
  carry their range in the catalog, shown on their pages. One check, for every water equation and dielectric model, adds a
  note outside of it; the solutes get it. `BradleyPitzer79` outside its range gives a note instead of a log line.
- **`WaterIAPWS95Gas`**: the gas equation of Wagner and Pruss (2002), Eq. 3.2, for the metastable vapour of a vapour record
  (above the saturation pressure, below 10 MPa, up to 55 kg/m3), where IAPWS-95 is not reliable. Listed before `WaterIAPWS95`
  and used only in its region; stable vapour, the saturation and liquid water stay with `WaterIAPWS95`.

- **`WaterLVS83`**: the equation of state of water near the critical point of Levelt Sengers et al. (1983), as in SUPCRT92, in
  its region (about 643 to 695 K between the isochores 200 and 420 kg/m3, its saturation from 643 K). The first method used
  in a region and combined with another method for the same properties (decision 0028): a record may list several equations
  of state of water; at each T, P and state the first that covers the point is used, in the order of the record. In the
  catalog a method used in a region is `regional`; such a method needs a base method after it (V2-MTH-012). It gives the
  stable phase only (the equation has no metastable states); a liquid below the saturation pressure comes from the next
  method. Tests: `pytests/test_water_lvs83.py`.
- **Observations of one property at many points** (`thermofun.fitting`): `observations(symbol, property, T, P, values,
  uncertainties, unit, T_unit)` from your numbers in their unit (for example kJ/mol and °C), and `calculated(engine, symbol,
  property, T, P, uncertainty)` from an engine, to see a fit find known values. The fit how-to and tutorial 7 use them.
- **Fit templates and tasks** (`thermofun.fitting`): a template (`thermofun/fit_templates/HKF88.yaml`) holds what a fit of one
  method needs (the parameters and their units, the searched one, the constraints of the method as switches, conventions,
  rules that warn, plausible ranges, presets); a task names the template, a record, a preset, given values and data (rows or
  CSV), as a dict, YAML or JSON. `fitting.Task(engine, task)` builds the `Problem`; `task.solve()`, `task.report(result)` in the
  units of the template, `task.warnings`. `fitting.catalog()` lists the fit templates, as `tf.batch.catalog()` the batch templates
  and `tf.methods.catalog()` the methods (rows; with a name, one row); `fitting.template(name)` gives one. Constraints are expressions linear in the parameters (`fitting.evaluate`: arithmetic
  only). The `fitting` extra now also installs PyYAML. How-to: "Fit parameters to measured data", section 7.
- **`thermofun.fitting`: exact constraints and a searched parameter.** `PropertyConstraint(symbol, property, T, P, value, terms)`
  holds a property at T, P at a given value (for example Cp and V of an HKF species at 25 °C); `Relation(terms, value)` holds a
  linear relation among parameters (for example a4 = -4.134 a2 - 27790 cal of Shock and Helgeson 1988). `Problem(...,
  search=key)` searches one parameter in one dimension and solves the others for each of its values, the method of OptimB
  (Shvarov 2015) for omega of HKF. `Result.weighted_rms` and `Result.constraint_residuals` are new; the covariance keeps to the
  directions the constraints leave free. Test: the UO2+2 example of OptimB (`pytests/test_fitting_hkf.py`). How-to:
  "Fit parameters to measured data", section 6, whose printed outputs are now tested.
- `Database::value(path)`, `setValue(path, json)` and `removeValue(path)` (Python `get(path)`, `set(path, value)` and `remove(path)`) read, change and remove a value of a record by
  its path, a JSON pointer such as `/substances/Calcite/standard_state_properties/G`. Python takes and gives Python objects, so a
  record is changed without `json.dumps`. `Database(dict)` reads a dict in the v2 format. `Database::summary()` gives the size of
  a database and its substances by class and aggregate state.
- A table at the saturation pressure writes the pressure that the calculation used, in the units of the conditions (before: the word
  `saturation`; the key `"saturation"` of `value()`, `scalar()` and `rows` is unchanged). A value that is calculated outside the range of
  its model (for example the HKF model outside 600-1400 kg/m3 of water) is listed in `problems` of the table, with the message.
- **Terms and variables of a method** (the parts of a model): `ThermoEngine::routeTable(T, P, symbol, "terms")` and
  `"variables"` give them as a table with the columns `<method>:<name>`, and the route of every result has them. The catalog lists them (`terms`, each with the property it is part of, and `variables`, with unit and
  meaning) and the method page has a section for each. First method: `HKF88` gives the Born terms of G, H, S, Cp and V (terms),
  and the g function, the effective radius and the Born coefficient (variables). The formula of the method gives them while it
  calculates the values (no other evaluation of the model); the Born terms are the parts of G, H, S, Cp and V that the totals
  are made of. The terms agree with each other (S = -dG/dT,
  Cp = T dS/dT, V = dG/dP, H = G + T S). Not yet: the fugacity coefficient of the gas methods, the order parameter of Landau and
  the thermal pressure of Tait (CHECK-LATER item 38). A batch calculation takes them as properties, `{name: terms:HKF88:born_G,
  unit: kJ/mol}`; a record without the method gets an empty cell and a problem.
- **A value outside the range of its model is marked:** `ThermoScalar.outside_range` (C++ `ThermoFun::outsideRange`). All methods
  write such messages with one function, which starts them with "Outside the range of the model:"; the status stays `calculated`.
  Tables list these values in `problems` by that mark, not by the words of the message.
- `ResultTable::pressureUsed` (Python `pressure_used(record, T, "saturation")`): the pressure that a row used.
- `class` accepts `condensed_species` for `component` and `solvent` for `water_solvent`; the record is written with the word of the
  format. The `gems` implementation of HKF88 gives the same terms and variables, from its own g function and Born coefficient.
- Test that every record of `psinagra-12-07` calculates without a crash. The released 0.6.x library crashed on it (segmentation
  fault at `Pd`: `cp_ft_equation` with T limits and no T intervals, the interval index -1 of the old Cp integration); v2 does not.
- `python -m thermofun.validate` prints one line for each problem, with the file name as given, also the warnings of the
  reading, then a summary (`minimal.yaml: no problems`, `aq17-thermofun.json: 4 errors, 0 warnings`). A file that cannot be
  read gives its diagnostics without the frame of the C++ message. Before, it printed nothing for a file in order and the raw
  exception for one that could not be read.
- `python -m thermofun.batch` prints no RuntimeWarning of Python: `thermofun.batch` is imported on first use.
- The how-to pages show what each step prints: an `Output:` block under a code block, and `console` blocks with the commands
  of `thermofun.convert`, `thermofun.validate` and `thermofun.method_tool` and what they print. The tests run them and
  compare (`pytests/docs_outputs.py`), so the shown outputs stay true.
- **A v2 document without the key `thermohub`** (a section that is a map of records) is refused with V2-VER-003. Before, it was
  read as a legacy file and gave records with no symbol. `Database(dict)` adds the key if it is missing.
- The text of V2-MTH-004 names the method, says what the parameter is (with its unit), and on which properties the method works.

- **A calculation under each method example** on the method pages: the code that calculates the record at two points
  and the values it prints (G, H, S, Cp, V, or log K and the reaction values). The generator runs it, so a page cannot
  show a value that the code does not give. Twelve methods got an example for this (log K and volume forms, solutes, a table);
  `CpFeiSaxena86` and `LambdaBerman88` have none, because they have no code yet.
- **The conversion and the record builders in C++** (`Convert.h`, `RecordBuilder.h`), so a C++ program has what Python
  has. `convertFile` (legacy or v2 to v2 JSON, YAML, a dataset folder, or legacy JSON), `conversionReport` (the
  migration report), `shortenedNumbers`, `Database::saveDataset` (a dataset folder), and `RecordBuilder` with
  `RecordValue`. `python -m thermofun.convert` and `thermofun.records` now call them; their Python API is the same.
- **A site of the documentation** built with Sphinx from `docs/` (`docs/conf.py`, `docs/requirements.txt`, workflow
  `docs.yml`, published on GitHub Pages). The tutorials are notebooks (MyST Markdown) that run at each build, and in
  `pytests/test_docs_pages.py`. They are eight now: the five before and the seven notebooks `thermofun-basics` of
  thermofun-jupyter, merged; thermofun-jupyter takes its copies from here. `pandas` and `matplotlib-base` are in
  `environment.devenv.yml` for them.
- `EngineConventions::apparentPropertiesWord()` and `waterPropertiesWord()` in C++: the old words of the conventions. The
  fields `apparent_properties` and `water_properties` are empty after a call of the engine (review Q9).
- `pytests/test_closed_forms.py`: each family of methods against its closed formula in a sweep of T, and every record
  of the bundled databases against dG/dT = -S, dH/dT = Cp, dG/dP = V, log K and dG = dH - T dS (review S10). The pytests
  run on macOS (arm64) too.

- Standard property models: Tait HP11 pressure correction, Extended UNIQUAC, NASA polynomials,
  and T-P table interpolation (from the branch `new_models`).
- Golden reference tests in `pytests/golden/`. They check that values, derivatives, errors and
  status codes do not change.
- Test of the legacy keys and method numbers (`pytests/golden/test_key_inventory.py`).
- Synthetic legacy fixtures for the methods that no bundled database uses (`pytests/data/legacy-synthetic/`).
- Comparison of two builds (`pytests/golden/compare_builds.py`) and the CI job `golden-diff`.
- Guide to the golden tests (`pytests/golden/GOLDEN-TESTS.md`).
- `ThermoEngine::setConventions` (C++ and Python). In Python, `engine.preferences` and `engine.conventions`
  can be assigned as a whole.
- `Database::revision`: a number that changes with each change of the records.
- `EnginePreferences::useStandardStateOfGases()` (C++ and Python): G(T, Pr) for a gas, the defaults before 2.0, in one call.
- `Methods/ParameterSets/DataPressure.yaml` (`rho_min`) and `SolventMethod::pressureAtDensity`.
- `Status.outofbounds` in Python.
- The JSON Schema of format 2.0, `ThermoFun/IO/V2/thermohub.schema.json` (installed), made by `python -m thermofun.schema`
  with the type of each key; `docs/reference/format-v2-schema.md` is generated from it. A test checks that its keys are
  those of the reader, and that every v2 file of the repository and the v2 form of every bundled database are valid.
- CNV-008: a warning when data use the energy reference `dft_formation_0K`, which is an estimate (the energy at 0 K taken
  as the enthalpy of formation at 298.15 K). The conventions page states it, and the approximation of
  `gibbs_helmholtz_formation`.
- `SoluteHP98` has two implementations: `consistent` (the default; S, H and Cp are the exact derivatives of G) and
  `published` (the formulas of Holland and Powell 1998, as ThermoFun had them before 2.0). G and V are the same in both.
  Choose with `implementation` on the method of a record, or `method_implementation` of the engine.
- `ThermoEngine::saturationPressure(T)` (C++ and Python): the pressure that P = 0 means, so Python can read it.

- Built-in constants of the methods in `ThermoFun/Methods/ParameterSets/`, each with a description, its units and its source. A record can replace a value for itself, and a model can have variants (`default: false`, chosen with `parameter_set`).
- `THERMOFUN_PARAMETER_PATH`: a folder with more variants, read with no rebuild.
- The constants of physics are chosen at run time: the engine option `physical_constants`, `codata1986` (the default, as 0.x:
  most stored G and log K values were derived with its R) or `codata2018` (R about 6e-6 lower). It is the R of the
  calculation (G and log K of a reaction, RT ln(P/p°) of a gas, the conversions of conventions, the log K methods, and the cubic
  equations of state of gases, Peng-Robinson, PRSV and Soave-Redlich-Kwong, where R is a physical constant); fitted equations
  (NASA9, CORK, Sterner-Pitzer, Churakov-Gottschalk, Akinfiev-Diamond, Zhang-Duan, the ideal gas of water) keep the R of their fit.
  A dataset can say which set its values were derived with (`physical_constants`); an engine with another set warns (CNV-012).
  `tf.methods.physicalConstants(name)` gives a set. `R_CONSTANT` and the other 0.x names keep the CODATA 1986 values.
- The dielectric models `HelgesonKirkham74` and `BradleyPitzer79` (issue 82). The HKF coefficients of Tanger and Helgeson (1988) now give their published volume and heat capacity.
- Symbolic methods of substances and reactions, with the CMake option `TFUN_USE_SYMENGINE`, and `python -m thermofun.method_tool` with its source forms.
- **The route of a result**: every result says how it was calculated, `result.route` in Python (also `x.info.route` of each
  value; `ThermoFun::Route`, `Common/Route.h`): where the values came from (`by`: methods (also for the water), reaction, reactants, reference,
  hydrogen_ion, hydrogen_electrode), each method with what it contributed to G, H, S, Cp and V (logK, dG, dH, dS, dCp, dV of a
  reaction), the other records it needed with their routes (defining reaction, reactants, and the solvent at the same T and P with
  the density and the dielectric constant that the methods used), and the conversions after the methods (conventions, options of gases,
  fallback, rounding). For each property the result is the sum of the contributions and the conversions. `ThermoEngine::route(symbol)`
  gives the route without numbers, before calculating; `routeTable(T, P, symbol, part)` gives it at many points; a route prints
  as YAML (`str(route)`, `toYaml`). It costs nothing measurable.
- Derivatives by a built-in constant, also through the water into a solute.
- **Batch calculations** (decision 0032; `BatchSetup`, `ThermoFun/Batch/BatchSetup.h`, and `tf.batch` in Python): many records at many
  conditions at once, from a setup in four blocks, `database` and `engine` (options, conventions, property sources), `conditions`
  (T and P, `points: grid | pairs`, `vary_first`), `results` (substances or reactions, by symbol or by a rule, and properties
  with `show: value | uncertainty | ddt | ddp | status`) and `output` (units and digits also of T and P, `layout: long | wide | grid`,
  `file`, `provenance`). A block at the top is the default of every result, which can give its own. `compare` calculates a result
  with other databases, methods or engine settings, and `compare_difference` adds the difference to the first. Batch templates
  (`tf.batch.catalog()`, `tf.batch.template(name)`), among them `blank`, whose `<...>` placeholders must be filled (an error names their
  paths), and fragments for the conditions and the output. Values by path: `setup.set("/results/0/name", ...)`. Each result writes
  as CSV, Markdown or LaTeX, with its provenance (the database, the templates and `ThermoEngine::summary()`). `python -m thermofun.batch`.
  A setup can also give a `ThermoBatch` (`setup.batch()`, `setup.apply_to(batch)`), the 0.x batch API, which stays unchanged.
- Tutorials, how-to pages, a glossary, and reference and explanation pages in `docs/`.

### Changed

- A gas with a fluid method or `IdealGas` has `RT ln(P/Pr)` in G on every path. A consumer that adds this term sets the two options of the engine.
- `WaterHGK84` with `reaktoro` has its triple point at 273.16 K, as the other water models. G of water changes by about 0.63 J/mol.
- R is 8.31451 J/(mol K) in Churakov-Gottschalk too, and ln(10) has all its digits.
- `JohnsonNorton91` with `gems` reads the water of the record. Water in the gas state now has a dielectric constant that agrees with its density.
- `docs/GUIDE.md` and `docs/python.md` are now separate pages: see `docs/index.md`.

### Fixed

- **A reference value left out of `tf.methods.Reference`** (C++ `evaluate`) counted as 0 when the method used it: ConstantCp
  without H gave H = 8501 J/mol at 400 K. It is now an error that names the value; a value the method does not use can still be
  left out.
- **A reaction whose methods have no base method** (for example `ReactionCpPolynomial` alone) gave log K 0, not defined, with no
  message. Loading refuses it, and `validate()` reports it (V2-MTH-012), with the method to add.
- **Errors propagated without the factors of the formula:** the error of the volume added to G and H without the factor P - Pr
  (ConstantVolume, Murnaghan, Tait, Berman, the constant volume of a substance from its reaction), so it counted the same at
  1 bar and at 5 kbar; a substance from its defining reaction left out the stoichiometric coefficients. They now use the
  derivatives (first order for the volume methods). The solute and water methods no longer add the errors of the water,
  which are 0, in other units.
- **CpPolynomial (and NASA9) with `parameters` and no `segments`** in a v2 record: the parameters were not read, with no warning,
  and Cp was the reference value at every T. They are now one segment over all T. A segment may also leave out `t_min` of the
  first segment or `t_max` of the last (open), as the format says; before, the calculation refused it.
- **The uncertainty of log K of the methods of log K** was the raw sum of the uncertainties of dH and dS, in J/mol: PSI 2020
  FeOH+2 gave log K -2.2 +- 600 (the record: +- 0.02), and dG +- 3.4e6 J/mol. It now comes from the reference values that the
  method reads, with the exact derivatives of its formula (a pass by each value): u(y)^2 is the sum of (dy/dx u(x))^2. A value
  it derives (dS from log K and dH) is not an input, so at Tr log K has the uncertainty of the given log K (FeOH+2: 0.02;
  0.029 at 100 degC, with that of dH).
- **`JohnsonNorton91` `gems` above 1000 degC or 5 kbar** returned 0 for the dielectric constant and the Born functions, as
  SUPCRT92 and GEMS did: the solutes changed by tens of kJ/mol there (Na+ G by 20 kJ/mol at 1274 K) without a word. They are
  now calculated, and marked outside the range of the model; the solutes get the note.
- **Pressure derivatives of the GEMS water at saturation** (P = 0 or P = Psat): they were 0. They are those of the phase at
  constant T: dG/dP = V, dS/dP = -V alpha, dH/dP = V (1 - alpha T), dV/dP = -V beta, dCp/dP = -T V (alpha^2 + dalpha/dT).
- **Water of reaktoro (HGK, IAPWS-95) beyond a spinodal**: the density failed ("Unable to calculate the density of water"),
  for example the liquid at 350 C below about 130 bar. A branch with no stable root now gives the root of the other branch, as
  the HGK of GEMS does.

- **The molar volume of the GEMS water** (`WaterHGK84` `gems`, `WaterLVS83`) used 18.015268 g/mol while its energies imply
  18.015534 g/mol (per gram times 4.305816, a rounded 18.0152/4.184, times 4.184): dG/dP was 1.5e-5 larger than V. V now
  uses the molar mass of the energies (1.5e-5 larger), and dG/dP = V.
- **`Albe` (alpha/beta, Pa/K) of the water methods `reaktoro` (HGK), `WaterIAPWS95` and `WaterZhangDuan05`** was 0; it is set.
- **Water `WaterHGK84` `gems`, liquid and vapour kept apart:** each phase has its own root, from its saturated density, and
  all its properties are calculated at that root; the state of the record picks the phase. Before, the vapour above the
  saturation pressure (for example H2O gas at 25 °C and 1 bar) mixed the residual terms of the vapour root with the density of
  the liquid: G was 112 J/mol too high and Cp 4.5 J/(mol K) too low at 25 °C and 1 bar; it now agrees with the `reaktoro`
  HGK to 0.2 J/mol. Beyond the spinodal of a phase there is no root of that phase, and the other root is used (as
  `reaktoro`); before, the iteration stopped between the roots, with a negative compressibility and heat capacity (the
  liquid at 350 °C and 40 bar had 452 kg/m3; it now gets the vapour, 15.05 kg/m3).
- **Water `gems` near the critical point (643 to 647 K):** off the saturation curve the liquid had density 0 and Na+ was
  wrong by 130 kJ/mol, the vapour had no properties, and a P whose saturation temperature was within 0.01 K of T was taken
  as saturated. The code swapped the two phases (`wl`, `wr`) after the LVS calculation; now each phase is kept apart, and
  the density of LVS is found on the stable side of the coexistence curve to 1e-13 (before 1e-6, with its inversion to the
  parametric variables to 1e-5).
- **Viscosity and thermal conductivity of the GEMS water** summed only part of their double series (the inner index was not
  reset): 0.555 instead of 0.890 mPa s at 25 °C. They now agree with IAPWS (0.890 mPa s, 0.607 W/(m K)).
- **The saturation of `WaterHGK84` `gems` above 646.6 K** (HGK alone): its iteration returned 3e-5 MPa or NaN; it now solves
  both conditions of coexistence, and stops with an error where HGK has no usable saturation.
- **Water `WaterHGK84` implementation `gems` gave vapour at P = 0 at some T** (34 temperatures between 299 and 327.5 °C in
  0.1 K steps, and 371.9 °C; an aqueous species off by 74–130 kJ/mol). It takes the saturation branch at P = 0 or P = Psat,
  and tested Psat to 1e-14 bar: the engine writes Psat in Pa and calls the water again with it (for the dielectric constant), and
  that value, back in bar, missed the test. The test is now relative (1e-12). P = `saturationPressure(T)` is liquid too.
- **The water `WaterHGK84` implementation `gems` has one saturation pressure, that of its equation of state.** It wrote
  back the correlation PsHGK (up to 7e-5 lower: 85.8315 against 85.8378 bar at 300 °C) and chose the phase by it, so a
  P between the two gave vapour; the iteration for the saturation stopped at about 1e-5 in P. Now it converges to 1e-12,
  `saturationPressure(T)` gives that value, and the branch and the phase are decided by it. Values at P = 0 change by
  about 1e-7, their T derivatives by up to 1e-2 (they follow the saturation curve of the equation of state).
  Its density is now converged to 1e-12 in P or in density whatever the starting guess (before 1e-8 to 1e-6 in P, by the
  guess): values change by about 1e-9, Cp by up to 2e-5 near Psat.
- **Golden comparison:** the entries of `MgCO3-bm` (BirchMurnaghan47) in `expected_changes.json` named the database by its
  path, so they matched nothing and `golden-diff` failed. An entry can now also name state points (`points`), and several
  entries of one record add up.
- **`thermofun.fitting` scaled observations of V and dV by 1e-5** (a factor left from J/bar), and not their derivatives: a fit to
  volumes was wrong. V is in m3/mol, as the engine gives it.
- **`BirchMurnaghan47` gave V about V0 too large** away from the reference state: the code of GEMS added `V0 + V(T, P)` to the
  volume before it. The default implementation `consistent` sets V to the volume of the equation (G, H and S were right and
  do not change). The implementation `gems` keeps the old result. Tested against an independent solution of the equation.

- A dataset folder written by `python -m thermofun.convert --split` had a `thermodataset` block in each record file,
  with only the default water convention. Read back, these blocks replaced the dataset of `thermodataset.json`: its
  symbol and name were lost, and a convention other than `HKF_HGK_1974` (for example `NEA_IAPWS`) was replaced by
  `HKF_HGK_1974`. A record file now has no `thermodataset` block (`V2WriterOptions::dataset_block`).
- `ThermoBatch` wrote every volume as 0.000 by default: its 3 decimals were those of J/bar. The default is 8 decimals
  of m3/mol, the same resolution.
- On macOS, errors of a batch setup reached Python as RuntimeError, not `BatchSetupError`: its type information is now
  in the library only. And without `from_chars` for double (libc++ before 16), a number in a text was read to its last
  point, so "1.5.2 J/mol" was 1.5 J/mol and not an error.
- The library links spdlog itself when it uses the compiled spdlog (and so fmt), not only through ChemicalFun (review N9).
- Derivatives and properties fixed with autodiff (before in `docs/explanation/autodiff.md`):
  - `AkinfievDiamond03`: the reference-state increments carried temperature derivatives.
  - `ln K = -dGr/(R T)` and `dS = (dH - dG)/T` lost the derivative of `1/T`.
  - `LandauHP98`: V is dG/dP of its own G at fixed Q (Holland and Powell 1992, Am. Min. 77:53):
    `V = v_bis (1 + 4P/(1000 kT))^(-1/4) + Vmax (Q^6/3 - Q^2)`. V, U and A change by up to 7e-4 relative (Quartz).
  - `CpPolynomial` with several intervals, `ConstantCp`, `BirchMurnaghan47`: the interval bounds and reference
    temperatures were treated as variables in the derivatives.
  - The pressure of the reaction volume correction was a plain number: dG/dP of a substance from such a reaction was 0.
  - `HKF88` (gems): the exponent of the g function lost its temperature derivative.
  - `WaterZhangDuan05`: the pressure derivatives were scaled twice, and `densityPP` was 1e5 times too large. Its
    derivatives, and those of `SverjenskyEtAl14` and `FernandezEtAl97`, are analytical (they were finite differences).
  - `WaterHGK84` (gems) did not set `densityPP` and `densityTP`.
  - `ChurakovGottschalk03`: Z, U and the residual S are analytical (they were finite differences with a step of 1e-5).
    Values change by about 1e-5: V 1e-5, H 4e-5.
  - LVS critical region of GEMS water: `dalLVS` had misplaced parentheses. At 647.5 K and 22 MPa, dalpha/dT was
    +0.086 instead of -0.172 1/K^2.
  - `DolejsManning10` called the Frantz-Marshall function and read past its 5 coefficients. The units of its first
    coefficient were not checked against the paper.
  - `SoluteHP98`: `T'` was a constant below 500 K, so dG/dT was wrong there. S, Cp and H are the exact derivatives of G
    (implementation `consistent`, the default); the published formulas are the implementation `published`.
  - `ReactionVolumePolynomial` (`Reaction_Vol_fT`) returned empty properties, and mixed Pa and bar. It is implemented:
    `V = Vst (1 + a0 dT + a1 dT^2 + a2 dT^3 + a3 dP + a4 dP^2)`, dG is the integral of V dP.
  - The compressibility and expansivity of a record without them were not initialised; they are 0.
  - U and A of `HKF88` solutes multiplied P V by 41.84 (a conversion from cal of a value in J).
  - U, A and Cv of every substance come from the other properties, with their derivatives and errors: `U = H - P V`,
    `A = U - T S`, `Cv = Cp - T V alpha^2/beta` (not for water). Before, many methods gave Cv = 0 or Cp.
  - A reaction from its reactants had Cv, U and A of its last reactant only; they are the sums over all reactants.
- On the steam tables, G and A of water now have the term `-Str (T - Ttr)`. At 283 K and 100 bar, G was -466 J/mol and is now 166 J/mol.
- U and A of the triple point data `NEA_HGK` and `NEA_IAPWS`: the volume of water was in J/bar and the volume of the gases in L.
- A misspelled `parameter_set` is an error. Before, the record used the default values with no message.
- A reaction from its reactants that needs a substance from this reaction gives an error that names the cycle.
- The method tool keeps logarithms apart: `log(T**a/Tr**a)` overflowed for a large `a`.
- Cached results are no longer returned after a change of the conventions, the preferences, the database
  conventions or the records. Before, a change in place (for example `engine.conventions.water_properties`)
  or `appendData` after a first calculation gave the old result.
- The installed CMake package config finds its dependencies before it loads the targets, and gives autodiff the
  Eigen headers when Eigen is found. Before, `find_package(ThermoFun)` failed in a project that had not found
  autodiff itself, and a ThermoFun built with a fetched autodiff could not be used where Eigen is installed.
- The parser read an uninitialised value when a substance has no `mass_per_mole` (or an element no entropy).
- `water_eos_iapws95_gems` in legacy files was ignored, so water gave no values. It is now read as IAPWS-95 (the Reaktoro
  code, as there is no GEMS code), with a warning.
- The status of Cv of a T, P table without Cp was `calculated`, with the value 0. It is now not defined.
- The Zhang and Duan (2005) water model now stops at 2000 K, the limit of the paper (it was 2273.15 K).
- The Cp polynomial used `a9` without the factor `sqrt(T)`, because of an integer division. Only `BaI2(g)` of heracles has this term.
- Cached results no longer depend on the calculation order. The reactants of a reaction-defined substance are
  calculated with the gas pressure correction on, and they shared the cache with plain calculations. For example,
  H2(g) at 273.15 K and 100 bar gave G = 5484.36 J/mol instead of 3235.96 J/mol after Fe4(OH)8Clwn(s).
- The Dolejš and Manning (2010) density model used the parameter `a` in kJ/mol in a formula in J/mol, so ΔrG and
  ΔrH were wrong by `a`. This model and the Marshall and Franck (1981) model now return log K (it was 0).
  Both are checked against the values published with them.

- Diagnostics (`Common/Diagnostics.h`): problems found while reading or checking data are collected with a code,
  the file, line and column, the record, the path in the record, a message and a fix. Every code has a fix text.

- Record model, first part (`Model/`, namespace `ThermoFun::v2`): quantities with uncertainty and typed vocabularies.
  Each list has one checked conversion, with aliases and a "did you mean" hint.

- Method catalog (`Methods/`): the specification of every built-in method, with the approved ids, the older ids as
  aliases, the parameters with SI and source units, the effects, the needs and the classes a method suits.

- Legacy reader (`IO/Legacy/`): reads legacy records into the record model, with a report of all fix-ups and of what
  is not used. `Substance`, `Reaction` and `Element` have `record()`.

- Method objects (`Methods/`, `thermofun.methods` in Python): a method is an object bound to its parameters, that runs
  alone with no database and no engine, and gives its properties with the derivatives with respect to T, P and each
  parameter. First methods: `ConstantProperties`, `ConstantCp`, `CpPolynomial`.

- `ThermoEngine` calculates a substance with method objects when all its methods have code. The results are the same as before.
- Water and its dielectric models are method objects too (`thermofun.methods.solventMethod`, `dielectricMethod`), and
  run alone. New option of `WaterZhangDuan05`: `dew_gibbs` gives the Gibbs energy of water of the DEW model.
- The aqueous solute methods are method objects (`thermofun.methods.substanceMethod`): `HKF88`, `SoluteHP98`,
  `AndersonEtAl91`, `AkinfievDiamond03`. A method alone takes the state of the solvent, and gives its derivatives with
  respect to each parameter.
- The hydrogen ion is found by its class, formula and charge, not by the symbol.
- The mineral and table methods are method objects: `LandauHP98`, `MurnaghanHP98`, `TaitHP11`, `VolumeBerman88`,
  `VolumeDorogokupets88`, `BirchMurnaghan47`, `CpExtendedUNIQUAC`, `NASA9`, `TPTable`.
- The fluid methods are method objects: `PRSV86`, `ChurakovGottschalk03`, `SoaveRedlichKwong72`, `SternerPitzer94`,
  `PengRobinson78`, `CorkHP91`. They give their derivatives with respect to each parameter.
- The reaction methods are method objects (`thermofun.methods.reactionMethod`). New: `LogKTable`, log K from a table in
  T, with a natural cubic spline or the Lagrange polynomial of GEMS.
- A cycle of defining reactions raises an error that names the cycle. Before, the stack overflowed.
- The getters of `Substance`, `Reaction` and `Element` answer from the record (`Compat/`). Arrays hold only the values
  that a method reads, and an error is positive. A value that passes through SI can differ from the file by rounding
  (for example -10465 cal gives -10464.999999999998).
- The old setters now edit the record. `setMethodGenEoS`, `setMethod_T` and `setMethod_P` raise an error for a code that has no
  method for that kind of record, for example `CTM_LGX` on a substance (`ValueError` in Python); before, the code was stored and
  did nothing. `setThermoParameters` raises an error that names the array and the position if an array with values misses a
  required parameter.
- The engine runs every record through method objects: the old `switch` evaluation is gone.
- `Substance`, `Reaction` and `Element` hold only their record. The old parser is removed, with the C++ functions
  `parseSubstance`, `parseReaction`, `parseElement` and the header `Common/ParseJsonToData.h`: use the constructors. The Python
  functions stay. `readConventions` is in `Database.h`.
- `Element::heatCapacity()` and `volume()` give 0 if the record has no such value; before, a missing value took the entropy or
  the atomic mass. `lowerP()` and `upperP()` give the limits of the file; before, they were not read.
- `ThermoFun/OptimizationUtils.h` is removed. The engine keeps its results in `Engine/ResultCache.h`.
- The settings of the engine are typed: `EnginePreferences::property_source`, `method_implementation`, and
  `EngineConventions::energy_reference`, `standard_pressure`, `concentration_scale`, `water_reference`. In Python they take the
  enum or a word. `apparent_properties` and `water_properties` still work. A wrong word now raises an error with a hint; before, it
  was ignored. A convention that is not calculated yet (for example `1atm`) raises an error.
- The water of a dataset has an anchor, `energy_reference.water` = `helgeson_kirkham_1974` (the default, the triple-point set
  `HKF_HGK_1974`) or `codata_1989` (`NEA_HGK` or `NEA_IAPWS`, now taken from the water method in use), declared on the dataset or
  the water record. The engine never converts between the two; asking for the other one in `EngineConventions` is an error,
  and only `steam_tables` converts. `Database::conventions().water_triple_point_reference` and the legacy key stay: setting
  the name sets the anchor, and `GEOCHEMICAL` in `water_properties` is the anchor of the dataset, as before.
- New: `setPropertySource` and `propertySource`: a substance from its methods or its defining reaction, a reaction from its methods
  or its reactants, for one record or for all.
- ThermoFun reads the v2 format in JSON: `Database`, `ThermoEngine`, and `Substance`, `Reaction`, `Element` for one record. Units of a
  scope, uncertainties, method implementations, interpolation, covariance blocks and diagnostics with the path of the value.
  `Database` gives `thermoDataSet`, `methods`, `parameterSets`, `dataSources` and `loadDiagnostics`; the objects give `record()` in
  Python.
- The v2 format can be YAML: a file or a text, read in C++ with the vendored rapidyaml, in C++ and Python alike. Diagnostics give the
  line and the column, for JSON too. PyYAML is not needed.
- `Database::toJson`, `toYaml` and `save` write all records in the v2 format. A legacy value is written as its short decimal (`-56.484`); use `readable=False` for
  the exact value. See `docs/how-to/add-data.md`.
- Numbers in data files and units are read the same in all locales. In a program with a decimal comma, as Qt can set, `-1234.5` in a v2 YAML file gave -1234 with no error, and an
  equation with `0.5` was read wrongly.
- `Database::validate` reports the problems between records. A v2 file can use `include`, and `Database` reads a dataset folder. `toLegacyJson` and
  `save(path, DataFormat::Legacy)` write the legacy format. `jsonString()` of an edited record gives the record as it is now; before, it gave the old text. A v2 file without the key
  `thermohub` is refused, and a v2 file with methods that conflict is refused at the load.
- Ions have their own convention, `energy_reference.ions` (NEA TDB-5 1.6, 1.7.e). With `hydrogen_ion`, the default, H+(aq) is 0 at
  every T and P in every energy reference, as in 0.x (values in its record are not used; validate warns, CNV-007), and the
  electron (an aqueous solute with the formula `-` or `e-`) is from the standard hydrogen electrode: 1/2 of H2(g) at T and its
  standard pressure, with V = 0. The PSI 2020 `e-` record (constant Cp) was up to 13 J/mol off at 300 degC. Without H2(g) the
  record of the electron is used (CNV-011). With `ions: none`, the records give H+ and e-. Results are always on `hydrogen_ion`.
- New guide: `docs/how-to/add-data.md`. A test runs its examples and checks its method tables against the code. New in Python:
  `thermofun.methods.catalog()` lists all methods and their parameters. A molar volume in a v2 file can be in J/bar.
- New method `LandauHP11`: the Landau term of Holland and Powell (2011). It is for v2 data: it has no legacy name.

### Added (tests)
- C++ unit test target `tfun-unit` (`tests/model/`): the parser is compared with a frozen copy for every record of
  the test databases.
- Layer check of the includes (`tests/layers/check_includes.py`), run in CI.

- Model databases with published parameters (`pytests/data/published/`) and tests against the published values
  (`pytests/test_published_models.py`): Dolejš and Manning (2010), 7 minerals; Marshall and Franck (1981).
- The synthetic fixtures r14 and s37 use published values instead of invented ones.
