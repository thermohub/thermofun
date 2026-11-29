<!--
 SPDX-License-Identifier: LGPL-3.0-or-later
 Copyright (C) 2026 ThermoFun contributors
-->

# Data

**Related:** [Python API](index.md) · [C++: Data](../cpp/data.md)

The database, its records, the record builders and the record templates.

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

## Record templates

The module `thermofun.records` (also its builders `substance`, `reaction`, `element`), and `tf.methods.template` ([Add data](../../how-to/add-data.md#2-choose-how-to-add-data)).

```{eval-rst}
.. autofunction:: thermofun.records.catalog
.. autofunction:: thermofun.records.template
.. autofunction:: thermofun.methods.template
```
