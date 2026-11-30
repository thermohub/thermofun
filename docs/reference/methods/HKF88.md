# HKF88

Revised HKF equation of state.

Calculates the properties of an aqueous species from the revised Helgeson-Kirkham-Flowers equation of state.

Source: Tanger and Helgeson (1988); Shock et al. (1992).

| | |
|---|---|
| Works on | substance |
| Kind | base method |
| Contributes to | G sets, H sets, S sets, Cp sets, V sets |
| Classes | aqueous_solute |
| Needs | the solvent |
| Temperature segments | no |
| Has code | yes |
| Legacy names | `solute_hkf88_gems`, `solute_hkf88_reaktoro` |
| Other names | `HKFReaktoro`, `HKFGems` |

## Implementations

`reaktoro`, `gems`. The default is `reaktoro`. Use another only to reproduce the results of that code.

## Parameters

| Name | Unit of the source | SI unit | Required | Default | Description |
|---|---|---|---|---|---|
| a1 | cal/(mol.bar) | J/(mol.Pa) | yes |  | parameter a1 (pressure term) |
| a2 | cal/mol | J/mol | yes |  | parameter a2 (pressure term) |
| a3 | cal.K/(mol.bar) | J.K/(mol.Pa) | yes |  | parameter a3 (pressure term) |
| a4 | cal.K/mol | J.K/mol | yes |  | parameter a4 (pressure term) |
| c1 | cal/(mol.K) | J/(mol.K) | yes |  | parameter c1 (temperature term) |
| c2 | cal.K/mol | J.K/mol | yes |  | parameter c2 (temperature term) |
| omega | cal/mol | J/mol | yes |  | conventional Born coefficient |

## Model parameters

Parameters of the model, the same for every record. A record does not give these: ThermoFun reads them from `ThermoFun/Methods/ParameterSets`. A record can replace one like a parameter, inline or with a parameter set of the same method, unless the text below says it cannot.

Implementation `reaktoro`.

Units of the values: T: K, P: bar, rho: g/cm3, energy: cal/mol. They are not converted.

Universal constants of the HKF equation of state of aqueous species and of its g function, Reaktoro digits. eta in A cal/mol; theta in K; psi and Pr in bar; Tr in K; zeta in A; Zr, Yr: Born functions at Tr, Pr; ag, bg: g function in the units of the paper; af: the difference function f of the g function, used at 155-355 C below 1000 bar (region II). Tfmax in K: above 355 C below 1000 bar, f fades out to 0 at Tfmax (a cosine weight, so g and its T derivative stay continuous); 628.15 K (355 C) is the rule of SUPCRT92, with the jump of g at 355 C. Dmax in g/cm3: above this density of water the model warns that it is out of its range. The two implementations have different digits of these numbers, both kept to reproduce each code.

Source: Tanger and Helgeson (1988); Shock et al. (1992).

Implementation `gems`.

Units of the values: T: K, P: bar, rho: g/cm3, energy: cal/mol. They are not converted.

Universal constants of the HKF equation of state of aqueous species and of its g function, GEMS digits. eta in A cal/mol; theta in K; psi and Pr in bar; Tr in K; zeta in A; Zr, Yr: Born functions at Tr, Pr; ag, bg: g function in the units of the paper; af: the difference function f of the g function, used at 155-355 C below 1000 bar (region II). Tfmax in K: above 355 C below 1000 bar, f fades out to 0 at Tfmax (a cosine weight, so g and its T derivative stay continuous); 628.15 K (355 C) is the rule of SUPCRT92, with the jump of g at 355 C. Dmax in g/cm3: above this density of water the model warns that it is out of its range. The two implementations have different digits of these numbers, both kept to reproduce each code.

Source: Tanger and Helgeson (1988); Shock et al. (1992).

Names: `eta`, `theta`, `psi`, `Tr`, `Pr`, `Zr`, `Yr`, `zeta`, `gr`, `ag1` to `ag3`, `bg1` to `bg3`, `af1` to `af3`, `Dmax`, `Tfmax`.

## Terms

Named parts of the contribution of the method to one property, in SI units. The route of every result has them (`result.info.route`, decision 0030), `engine.routeTable(T, P, symbol, "terms")` gives them as rows (the column is `HKF88:<name>`), and a batch calculation takes them as properties `terms:HKF88:<name>`.

| Name | Part of | SI unit | What it is |
|---|---|---|---|
| `born_G` | G | J/mol | the Born (solvation) term of G: -w (Z + 1) + wr (Zr + 1) + wr Yr (T - Tr) |
| `born_H` | H | J/mol | the Born term of H |
| `born_S` | S | J/(mol.K) | the Born term of S |
| `born_Cp` | Cp | J/(mol.K) | the Born term of Cp |
| `born_V` | V | m3/mol | the Born term of V: -w Q - (Z + 1) dw/dP |

## Variables

Quantities of the model that the terms come from, not summed, in SI units: on the route of every result, `engine.routeTable(T, P, symbol, "variables")` (the column is `HKF88:<name>`), and the properties `variables:HKF88:<name>` of a batch calculation.

| Name | SI unit | What it is |
|---|---|---|
| `g` | Ao | the g function of Shock et al. (1992): the shift of the effective electrostatic radius with T and P (0 for a neutral species); its term f at 155-355 C below 1000 bar, as SUPCRT92, with the default Tfmax; a higher Tfmax lets f fade out up to Tfmax; below 350 kg/m3 of water held at its value at 350 kg/m3 |
| `re` | Ao | the effective electrostatic radius of the species at T and P (0 for a neutral species) |
| `omega` | J/mol | the conventional Born coefficient at T and P |
| `omega_reference` | J/mol | the Born coefficient at the reference T and P (the parameter omega) |

## Example

From Al(OH)2+ in `aq17-thermofun.json`.

```yaml
- method: HKF88
  units: {energy: cal, pressure: bar}
  parameters:
    a1: 0.2494
    a2: -169.09
    a3: 6.4146
    a4: -27091
    c1: 16.7439
    c2: -10465
    omega: 53240
```

Calculation, with the record as above:

```python
import thermofun as tf

engine = tf.ThermoEngine("aq17-thermofun.json")
for T, P in [(298.15, 100000), (373.15, 1e+07)]:  # K, Pa
    p = engine.thermoPropertiesSubstance(T, P, "Al(OH)2+")
    print(T, P, p.gibbs_energy.val, p.enthalpy.val, p.entropy.val, p.heat_capacity_cp.val, p.volume.val)
```

Output, as `T  P  G  H  S  Cp  V` (J/mol, J/mol, J/(mol K), J/(mol K), m3/mol):

```text
298.15  100000  -8.9829e+05  -9.9558e+05  -27.53  40.832  3.8498e-06
373.15  1e+07  -8.9655e+05  -9.9241e+05  -18.172  38.014  4.3457e-06
```
