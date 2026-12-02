<!--
 SPDX-License-Identifier: LGPL-3.0-or-later
 Copyright (C) 2026 ThermoFun contributors
-->

# How methods combine

A record has one base method and any number of increments. A base method gives all the properties. An increment changes what comes before it.

**The order comes from what each method contributes to.** Each method says, for G, H, S, Cp and V, whether it `sets` the whole value, `adds` an increment, `uses` the value as an input, or does not touch it (`contributes_to` on its page). The engine sorts the methods from this. So the order in a file does not count, and two files with the same methods give the same result.

**A conflict is reported.** Two methods that set the same property of one record are a conflict. `validate` reports it with what to do.

**A reaction also has methods.** Its base method gives log K. A second method can add the volume.

**Where the properties come from.** A substance can come from its methods or from its defining reaction. A reaction can come from its methods or from its reactants. By default a record uses its own methods. Without them, a substance uses its reaction, and a reaction uses its reactants. `property_source` changes this for all records, and `setPropertySource` changes it for one.

**A pressure method on a substance from a reaction.** If the reaction has no pressure dependence, the reaction and the species are at the pressure of the data, and the method of the substance adds the rest. If the reaction has a model of P (log K in P, a volume model), the substance does not get it twice: its own method is not used (V2-MTH-031). A constant `dV` is not such a model: the own method wins over it (V2-MTH-032 if they give different volumes). If neither has a model in P, the volume comes from the chain at the reference state: with `dV` on the reaction (also 0) and a volume for every other species (that of its record where its methods calculate one), the substance has the constant V0 = (dV - sum of nu_i V_i) / nu; with a link missing it has no effect of P (V = 0, G does not change with P). A gas among the other species of the reaction is in its standard state, the ideal gas at the standard pressure, as log K has it.

`engine.route(symbol)` shows the route a record takes, and the route of a result (`result.route`) has what each method contributed: see [Results](results.md).

## Methods by region

A water equation of state and a dielectric model give their values directly at each T and P. So a record can use two methods of one of these kinds, each in a region. Give the first one a `region`, and list a method of the same kind without a region after it. At each T and P the engine uses the first method whose region holds T and P, in the order of the record. Here the order counts.

```yaml
methods:
  - {method: WaterHGK84, implementation: gems}
  - method: BradleyPitzer79
    region: {t_max: 343.15, p_min: 1.0e+8}
  - method: HelgesonKirkham74
```

This is the dielectric constant of Tanger and Helgeson (1988): Bradley and Pitzer (1979) below 70 °C above 1 kbar, and Helgeson and Kirkham (1974) elsewhere. A missing bound is no limit. `WaterLVS83` has its own region and needs none.

The values jump on the boundary of a region, as in the published models. The methods of a substance or a reaction cannot have a region: their values are integrated from the reference state. `validate` reports a region on such a method, and a method in a region that has no method of its kind after it (`V2-MTH-027`).
