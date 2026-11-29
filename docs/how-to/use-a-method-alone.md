<!--
 SPDX-License-Identifier: LGPL-3.0-or-later
 Copyright (C) 2026 ThermoFun contributors
-->

# Use a method alone to calculate

**Related:** [Methods](../reference/methods/index.md) · [How methods combine](../reference/how-methods-combine.md) · [Python API](../api/python/methods.md) · [Units](../reference/units.md)

A method, the code of one model such as WaterIAPWS95, calculates without a database and without an engine.

**You need:** ThermoFun.

1. Make the method from its id and its parameters in SI.
2. Give the reference state: the values at the reference temperature and pressure (Tr, Pr) that the method starts from.
3. Evaluate at T in K and P in Pa.

A method of a substance does not give G at 400 K from nothing: it gives how G, H, S, Cp and V change from Tr and Pr to T and P.
So it needs the values at Tr and Pr, the **reference state**. In a database these are the `standard_state_properties` of the
record (G, H, S, Cp, V at 298.15 K and 1 bar); alone, you give them in `tf.methods.Reference`. Here `ConstantCp`, a heat
capacity that does not change with T, with the values of calcite:

```python
import thermofun as tf

method = tf.methods.substanceMethod("ConstantCp")
reference = tf.methods.Reference(T=298.15, P=1e5, G=-1129195.0, H=-1207405.0, S=92.68, Cp=83.47)   # K, Pa, J/mol, J/(mol K)
result = method.evaluate(400.0, 1e5, reference)
print(round(result.G.val, 3), round(result.H.val, 3), round(result.S.val, 6))   # at 400 K
```

Output:

```text
-1139944.698 -1198903.581 117.209148
```

G at 400 K is G at 298.15 K, plus the change that the method calculates: a G of the reference state 1 kJ/mol higher gives a
G at 400 K 1 kJ/mol higher. A value that the reference state does not give counts as 0, so give all that the method uses; a
value it does not use can be left out (here V: `ConstantCp` gives no volume, a volume method such as `ConstantVolume` does).

Water and dielectric models work in the same way:

```python
water = tf.methods.solventMethod("WaterIAPWS95").properties(298.15, 1e5, 0)
dielectric = tf.methods.dielectricMethod("BradleyPitzer79").properties(298.15, 1e5, water, 0)
```

`tf.methods.catalog()` lists all methods and their parameters. The pages are in [Methods](../reference/methods/index.md).

<!-- check
```python
higher = method.evaluate(400.0, 1e5, tf.methods.Reference(T=298.15, P=1e5, G=-1128195.0, H=-1207405.0, S=92.68, Cp=83.47))
assert abs(higher.G.val - result.G.val - 1000.0) < 1e-6
assert abs(water.density.val - 997.05) < 0.01                   # kg/m3
assert abs(dielectric.epsilon.val - 78.38) < 0.01
```
-->
