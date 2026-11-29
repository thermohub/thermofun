<!--
 SPDX-License-Identifier: LGPL-3.0-or-later
 Copyright (C) 2026 ThermoFun contributors
-->

# C++ API

**Related:** [API](../index.md) · [Python API](../python/index.md) · [Install from source](../../how-to/install-from-source.md)

The public headers of ThermoFun, generated from the comments in the code at each build of this site. Include
`<ThermoFun/ThermoFun.h>` for all of them, and link the target `ThermoFun::ThermoFun` in CMake.

- [Engine](engine.md): The engine calculates the properties of substances, reactions and water from the records of a database.
- [Data](data.md): A database holds the records; a record can be built in code or started from a template.
- [Results](results.md): What a calculation gives: values with their derivatives, uncertainty, status and route.
- [Batch calculations](batch.md): Many records at many conditions at once, from a batch setup; and ThermoBatch, the 0.x batch API.
- [Methods](methods.md): The catalog of methods, and a method used alone.
- [Records](records.md): The records as the engine keeps them: the data model of the v2 format.
- [Constants and enumerations](constants.md): Physical constants, conversion factors and the enumerations of the old API.

```{toctree}
:hidden:
:maxdepth: 1

engine
data
results
batch
methods
records
constants
```
