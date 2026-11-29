<!--
 SPDX-License-Identifier: LGPL-3.0-or-later
 Copyright (C) 2026 ThermoFun contributors
-->

# Python API: every class and function

**Related:** [Python API](python.md) (an overview) · <a href="../cpp/index.html">C++ API</a> · [Batch setups](../reference/batch.md) · [Routes](../reference/routes.md) · [Units](../reference/units.md)

Generated from the module at each build of this site: each class and function with its arguments and what it does. Units are SI
(K, Pa, J/mol) unless a function says otherwise.

## Data and records

```{eval-rst}
.. autoclass:: thermofun.Database
   :members:
   :undoc-members:

.. autoclass:: thermofun.Element
   :members:
   :undoc-members:

.. autoclass:: thermofun.Substance
   :members:
   :undoc-members:

.. autoclass:: thermofun.Reaction
   :members:
   :undoc-members:

.. autoclass:: thermofun.RecordBuilder
   :members:
   :undoc-members:

.. autoclass:: thermofun.DatabaseSummary
   :members:
   :undoc-members:

.. autoclass:: thermofun.Diagnostics
   :members:
   :undoc-members:

.. autoclass:: thermofun.Diagnostic
   :members:
   :undoc-members:
```

## Calculation

```{eval-rst}
.. autoclass:: thermofun.ThermoEngine
   :members:
   :undoc-members:

.. autoclass:: thermofun.EnginePreferences
   :members:
   :undoc-members:

.. autoclass:: thermofun.EngineConventions
   :members:
   :undoc-members:

.. autoclass:: thermofun.EngineSummary
   :members:
   :undoc-members:

.. autoclass:: thermofun.ParameterHandle
   :members:
   :undoc-members:
```

## Results

```{eval-rst}
.. autoclass:: thermofun.ThermoPropertiesSubstance
   :members:
   :undoc-members:

.. autoclass:: thermofun.ThermoPropertiesReaction
   :members:
   :undoc-members:

.. autoclass:: thermofun.PropertiesSolvent
   :members:
   :undoc-members:

.. autoclass:: thermofun.ElectroPropertiesSolvent
   :members:
   :undoc-members:

.. autoclass:: thermofun.ThermoScalar
   :members:
   :undoc-members:

.. autoclass:: thermofun.Info
   :members:
   :undoc-members:

.. autoclass:: thermofun.Note
   :members:
   :undoc-members:

.. autoclass:: thermofun.Status
   :members:
   :undoc-members:

.. autoclass:: thermofun.Route
   :members:
   :undoc-members:

.. autoclass:: thermofun.RouteMethod
   :members:
   :undoc-members:

.. autoclass:: thermofun.RouteNeed
   :members:
   :undoc-members:

.. autoclass:: thermofun.RouteConversion
   :members:
   :undoc-members:
```

## The 0.x batch API

```{eval-rst}
.. autoclass:: thermofun.ThermoBatch
   :members:
   :undoc-members:

.. autoclass:: thermofun.Output
   :members:
   :undoc-members:

.. autoclass:: thermofun.BatchPreferences
   :members:
   :undoc-members:
```

## Batch calculations

`tf.batch(setup)` runs a batch calculation; the functions below are in `tf.batch` (the module `thermofun.batch`).

```{eval-rst}
.. autofunction:: thermofun.batch.batch
.. autofunction:: thermofun.batch.template
.. autofunction:: thermofun.batch.catalog
.. autofunction:: thermofun.batch.load
.. autofunction:: thermofun.batch.select_substances
.. autofunction:: thermofun.batch.select_reactions
.. autofunction:: thermofun.batch.template_folders

.. autoclass:: thermofun.batch.BatchSetup
   :members:

.. autoclass:: thermofun.batch.Results
   :members:

.. autoclass:: thermofun.ResultTable
   :members:
   :undoc-members:

.. autoclass:: thermofun.Provenance
   :members:
   :undoc-members:
```

## Record templates

The module `thermofun.records` (also its builders `substance`, `reaction`, `element`), and `tf.methods.template` ([Add data](../how-to/add-data.md#2-choose-how-to-add-data)).

```{eval-rst}
.. autofunction:: thermofun.records.catalog
.. autofunction:: thermofun.records.template
.. autofunction:: thermofun.methods.template
```

## Methods alone

The module `thermofun.methods` ([Use a method alone](../how-to/use-a-method-alone.md)).

```{eval-rst}
.. autofunction:: thermofun.methods.substanceMethod
.. autofunction:: thermofun.methods.solventMethod
.. autofunction:: thermofun.methods.dielectricMethod
.. autofunction:: thermofun.methods.reactionMethod
.. autofunction:: thermofun.methods.catalog
.. autofunction:: thermofun.methods.physicalConstants

.. autoclass:: thermofun.methods.Reference
   :members:
   :undoc-members:

.. autoclass:: thermofun.methods.SubstanceMethod
   :members:
   :undoc-members:

.. autoclass:: thermofun.methods.SolventMethod
   :members:
   :undoc-members:

.. autoclass:: thermofun.methods.DielectricMethod
   :members:
   :undoc-members:

.. autoclass:: thermofun.methods.ReactionMethod
   :members:
   :undoc-members:
```

## Utilities

```{eval-rst}
.. autofunction:: thermofun.convertFile
.. autofunction:: thermofun.conversionReport
.. autofunction:: thermofun.convert_units
.. autofunction:: thermofun.units_convertible
.. autofunction:: thermofun.round_to_uncertainty
.. autofunction:: thermofun.checkRecord
.. autofunction:: thermofun.diagnosticCatalog
.. autofunction:: thermofun.optionWords
```
