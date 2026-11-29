<!--
 SPDX-License-Identifier: LGPL-3.0-or-later
 Copyright (C) 2026 ThermoFun contributors
-->

# Batch calculations

**Related:** [Python API](index.md) · [C++: Batch calculations](../cpp/batch.md)

Batch setups, their results, and ThermoBatch, the 0.x batch API.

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
