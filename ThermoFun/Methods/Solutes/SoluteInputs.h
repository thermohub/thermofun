// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#ifndef THERMOFUN_METHODS_SOLUTES_SOLUTEINPUTS_H
#define THERMOFUN_METHODS_SOLUTES_SOLUTEINPUTS_H

#include <cmath>
#include <string>
#include <vector>

#include <ThermoFun/Common/Real.hpp>

namespace ThermoFun {

/// What the HKF formulas need of a species. The parameters a1, a2, a3, a4, c1, c2, omega are in the units of the
/// model (cal, bar); the reference values in J/mol and J/(mol K). No parameters: the record has none.
/// The constants of the HKF model and of its g function, as in Methods/ParameterSets/HKF88.yaml. The order is that of the catalog.
struct HKFModelParameters
{
    double eta, theta, psi, Tr, Pr, Zr, Yr, zeta, gr, ag1, ag2, ag3, bg1, bg2, bg3, af1, af2, af3, Dmax, Tfmax;
};

/// The weight of the difference function f of the g function at TC (C), and its first and second T derivatives. 1 in region II
/// (up to 355 C). Above 355 C it falls to 0 at Tfmax (K) as a cosine, so g and its T derivative stay continuous at both ends;
/// 0 at and above Tfmax. With Tfmax = 628.15 K (355 C) the weight is 0 above 355 C, the rule of SUPCRT92.
inline void hkfFadeWeight(const real& TC, double Tfmax, real& w, real& wT, real& wTT)
{
    const double lo = 355.0, hi = Tfmax - 273.15;
    w = 1.0; wT = 0.0; wTT = 0.0;
    if (TC <= lo)
        return;
    if (!(hi > lo) || TC >= hi)
    {
        w = 0.0;
        return;
    }
    const double pi = 3.14159265358979323846, k = pi / (hi - lo);
    const real x = k * (TC - lo);
    w = 0.5 * (1.0 + cos(x));
    wT = -0.5 * k * sin(x);
    wTT = -0.5 * k * k * cos(x);
}

struct HKFInputs
{
    std::string symbol;
    std::vector<real> parameters;
    real G = 0.0, H = 0.0, S = 0.0;
    double charge = 0.0;
    bool hydrogen_ion = false;
    HKFModelParameters constants{};
};

/// The Born (solvation) terms of G, H, S, Cp and V of an HKF species, the parts of the totals that hold omega: J/mol, J/(mol K),
/// J/bar. Written by the HKF formulas when they are given a place for them.
struct HKFBornTerms
{
    real G = 0.0, H = 0.0, S = 0.0, Cp = 0.0, V = 0.0;
};

/// The reference values of a species for the density models. K, J/mol, J/(mol K), J/bar.
struct SoluteReference
{
    double T = 298.15;
    real G = 0.0, H = 0.0, S = 0.0, Cp = 0.0, V = 0.0;
};

} // namespace ThermoFun

#endif
