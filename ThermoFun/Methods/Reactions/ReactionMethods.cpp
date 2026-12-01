// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#include "ReactionMethods.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <utility>

#include <ThermoFun/Common/Constants.h>
#include <ThermoFun/Common/Exception.h>
#include <ThermoFun/Methods/MethodCatalog.h>
#include <ThermoFun/Methods/Reactions/DolejsManning2010.h>
#include <ThermoFun/Methods/Reactions/FrantzMarshall.h>
#include <ThermoFun/Methods/Reactions/LogK_function_of_T.h>
#include <ThermoFun/Methods/Reactions/RyzhenkoBryzgalyn.h>
#include <ThermoFun/Methods/Reactions/Volume_function_of_T.h>
#include <ThermoFun/Methods/Water/Reaktoro/WaterUtils.hpp>

namespace ThermoFun::model {

namespace {

auto specOf(const char* id) -> const MethodSpec&
{
    return *MethodCatalog::instance().find(id, OperatesOn::Reaction);
}

/// The inputs of a pass by one parameter: empty for none.
auto withSeed(ReactionInputs in, const std::string& parameter) -> ReactionInputs
{
    if (parameter.empty())
        return in;
    auto& s = in.seed;
    if (parameter == "logK") { s.logK = 1.0; return in; }
    if (parameter == "dG") { s.dG = 1.0; return in; }
    if (parameter == "dH") { s.dH = 1.0; return in; }
    if (parameter == "dS") { s.dS = 1.0; return in; }
    if (parameter == "dCp") { s.dCp = 1.0; return in; }
    if (parameter == "dV") { s.dV = 1e5; return in; }
    auto seedIn = [&](std::vector<real>& values, const std::vector<CoefficientUnit>& units) {
        for (std::size_t i = 0; i < units.size() && i < values.size(); ++i)
            if (units[i].name == parameter)
            {
                values[i][1] = units[i].factor;
                return true;
            }
        return false;
    };
    // a value that this method does not read has no derivative
    if (!seedIn(in.coefficients, in.coefficient_units))
        seedIn(in.cp_coefficients, in.cp_coefficient_units);
    return in;
}

/// The derivatives of a pass by a parameter, as values.
auto derivativesOf(const ThermoPropertiesReactionAD& a) -> ThermoPropertiesReaction
{
    ThermoPropertiesReaction out;
    out.log_equilibrium_constant = a.log_equilibrium_constant[1];
    out.ln_equilibrium_constant = a.ln_equilibrium_constant[1];
    out.reaction_gibbs_energy = a.reaction_gibbs_energy[1];
    out.reaction_enthalpy = a.reaction_enthalpy[1];
    out.reaction_entropy = a.reaction_entropy[1];
    out.reaction_heat_capacity_cp = a.reaction_heat_capacity_cp[1];
    out.reaction_volume = a.reaction_volume[1];
    return out;
}

/// A pass by a parameter in which lift() gives each incoming value with the derivative that its ddt holds. T does not carry it.
auto passOfIncoming(double T, double P) -> Reaktoro_::Pass
{
    Reaktoro_::Pass pass(T, P, Reaktoro_::Wrt::T);
    pass.T = real(T);
    return pass;
}

/// A reaction method: a function of T, P, the incoming properties and the solvent, and the same function in a pass by a parameter.
template <typename Calculate, typename Seeded>
class FunctionReactionMethod final : public ReactionMethod
{
public:
    FunctionReactionMethod(const char* id, ReactionInputs inputs, Calculate calculate, Seeded seeded)
    : spec_(specOf(id)), inputs_(std::move(inputs)), calculate_(std::move(calculate)), seeded_(std::move(seeded)) {}
    auto spec() const -> const MethodSpec& override { return spec_; }
    auto calculate(double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent* solvent) const -> ThermoPropertiesReaction override
    {
        return calculate_(inputs_, T, P, incoming, solvent);
    }

    auto parameterNames() const -> std::vector<std::string> override
    {
        // a parameter the formulas do not read has no derivative: it is not one to fit
        const auto read = [&](const std::string& name) {
            for (const auto& p : spec_.parameters)
                if (p.name == name)
                    return p.used;
            return true;
        };
        std::vector<std::string> names;
        if (!inputs_.coefficients.empty())
            for (const auto& u : inputs_.coefficient_units)
                if (read(u.name))
                    names.push_back(u.name);
        if (!inputs_.cp_coefficients.empty())
            for (const auto& u : inputs_.cp_coefficient_units)
                if (read(u.name))
                    names.push_back(u.name);
        return names;
    }

    auto parameterDerivative(const std::string& parameter, double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent* solvent) const -> ThermoPropertiesReaction override
    {
        return derivativesOf(seeded_(withSeed(inputs_, parameter), T, P, incoming, solvent));
    }

private:
    const MethodSpec& spec_;
    ReactionInputs inputs_;
    Calculate calculate_;
    Seeded seeded_;
};

template <typename Calculate, typename Seeded>
auto makeReactionMethod(const char* id, ReactionInputs inputs, Calculate calculate, Seeded seeded) -> std::shared_ptr<const ReactionMethod>
{
    return std::make_shared<const FunctionReactionMethod<Calculate, Seeded>>(id, std::move(inputs), std::move(calculate), std::move(seeded));
}

/// The pressure term of a constant volume on the incoming properties. Vref: the reference volume in this pass, J/bar. Pref in bar.
auto constantVolumeTerms(const Reaktoro_::Pass& pass, ThermoPropertiesReactionAD a, const real& Vref, double Pref, double R) -> ThermoPropertiesReactionAD
{
    const real Pbar = pass.P / 1e5; // the pressure of the pass (with its derivative)
    const real VP = a.reaction_volume * (Pbar - Pref);
    a.reaction_gibbs_energy += VP;
    a.reaction_enthalpy += VP;
    a.log_equilibrium_constant -= Vref * (Pbar - Pref) / (R * pass.T) / lg_to_ln;
    a.reaction_entropy = (a.reaction_enthalpy - a.reaction_gibbs_energy) / pass.T;
    a.reaction_internal_energy = a.reaction_enthalpy - Pbar * a.reaction_volume;
    a.reaction_helmholtz_energy = a.reaction_internal_energy - pass.T * a.reaction_entropy;
    return a;
}

auto logKTable(const std::vector<double>& x, const std::vector<double>& p, const std::vector<double>& y, int order, const ReactionInputs& inputs, double T, double P, const ThermoPropertiesReaction& incoming) -> ThermoPropertiesReaction
{
    if (x.empty() && y.empty())
        return incoming;  // a method without a table does nothing, as in the legacy code
    // a table in T and P: one row of log K in T for each pressure
    const bool inP = p.size() >= 2;
    if (x.size() < 2 || y.size() != x.size() * (inP ? p.size() : 1))
        funError("The table of log K is not usable", "It needs at least two temperatures and one log K for each, for each of its pressures.", __LINE__, __FILE__);
    if (order < 0)
        funError("The table of log K is not usable", "Its interpolation order is " + std::to_string(order) + "; it must be 0 or more.", __LINE__, __FILE__);
    for (size_t j = 1; inP && j < p.size(); ++j)
        if (!(p[j] > p[j - 1]))
            funError("The table of log K is not usable", "Its pressures must increase from row to row.", __LINE__, __FILE__);
    if (T < x.front() || T > x.back())
        funError("Temperature outside the table of log K", "T = " + std::to_string(T) + " K, the table covers " + std::to_string(x.front()) + " to " + std::to_string(x.back()) + " K.", __LINE__, __FILE__);
    auto rowAt = [&](size_t j, const real& TK) {
        const std::vector<double> row(y.begin() + j * x.size(), y.begin() + (j + 1) * x.size());
        return order == 0 ? naturalSpline(x, row, TK) : lagrangePolynomial(x, row, TK, order);
    };

    // a first row at P = 0 is on the saturation curve of water, as in GEMS: at its pressure, and at least 1 bar
    const bool onSaturation = inP && p.front() == 0.0;
    std::array<double, 4> sat = {inP ? p.front() : 0.0, 0.0, 0.0, 0.0};   // the first row pressure and its T derivatives
    if (onSaturation)
    {
        sat = waterSaturatedPressureBuiltinDerivatives(std::min(T, 647.096));
        if (T >= 647.096 || sat[0] < 1e5)
            sat = {std::max(1e5, sat[0]), 0.0, 0.0, 0.0};
        if (sat[0] >= p[1])
            funError("The table of log K is not usable", "Its first row is on the saturation curve, and at T = " + std::to_string(T) + " K that is above the next pressure.", __LINE__, __FILE__);
    }
    const bool belowFirst = onSaturation && P <= sat[0];   // at or below the saturation pressure: the first row
    const double at = belowFirst ? sat[0] : P;
    if (inP && (at < sat[0] || at > p.back()))
        funError("Pressure outside the table of log K", "P = " + std::to_string(P) + " Pa, the table covers " + std::to_string(sat[0]) + " to " + std::to_string(p.back()) + " Pa.", __LINE__, __FILE__);

    // the rows of the Lagrange polynomial in P (as in lagrangePolynomial and LagranInterp of GEMS); linear for a spline in T
    std::vector<size_t> window = {0};
    if (inP)
    {
        std::vector<double> rows = p;
        rows.front() = sat[0];
        const int n = static_cast<int>(rows.size()), degree = std::min(n - 1, order == 0 ? 1 : order);
        int first = 0;
        while (first < n - 1 && !(at >= rows[first] && at <= rows[first + 1]))
            ++first;
        if (first >= n - degree)
            first = n - degree - 1;
        window.clear();
        for (int k = first; k <= first + degree; ++k)
            window.push_back(static_cast<size_t>(k));
    }

    const double Rln10 = inputs.R * lg_to_ln;
    const real dVr = Reaktoro_::constant(inputs.reference.reaction_volume);
    auto tpr = twoPass(T, P, [&](const Reaktoro_::Pass& pass) {
        const real TK = pass.T;
        // log K and its derivatives: L, dL/dT, d2L/dT2, dL/dP
        real L = 0.0, LT = 0.0, LTT = 0.0, LP = 0.0;
        if (!inP)
        {
            const auto s = rowAt(0, TK);
            L = s.value; LT = s.first; LTT = s.second;
        }
        else
        {
            // the pressure of the first row moves with T on the saturation curve
            const real dT = TK - T;
            const real x0 = sat[0] + sat[1] * dT, x0T = sat[1] + sat[2] * dT, x0TT = sat[2] + sat[3] * dT;
            const real a = belowFirst ? x0 : pass.P;
            const size_t m = window.size();
            std::vector<real> X(m);
            for (size_t i = 0; i < m; ++i)
                X[i] = window[i] == 0 ? x0 : real(p[window[i]]);
            const bool moving = onSaturation && window.front() == 0 && !belowFirst;
            for (size_t i = 0; i < m; ++i)
            {
                // the Lagrange weight of row i, its derivative in P, and its first two derivatives in the first pressure
                real w = 1.0, wa = 0.0, w0 = 0.0, w00 = 0.0;
                for (size_t k = 0; k < m; ++k)
                    if (k != i)
                        w *= (a - X[k]) / (X[i] - X[k]);
                for (size_t k = 0; k < m; ++k)
                    if (k != i)
                    {
                        real term = 1.0 / (X[i] - X[k]);
                        for (size_t l = 0; l < m; ++l)
                            if (l != i && l != k)
                                term *= (a - X[l]) / (X[i] - X[l]);
                        wa += term;
                    }
                if (moving && i != 0)
                {
                    real rest = 1.0;
                    for (size_t k = 1; k < m; ++k)
                        if (k != i)
                            rest *= (a - X[k]) / (X[i] - X[k]);
                    w0 = rest * (a - X[i]) / ((X[i] - X[0]) * (X[i] - X[0]));
                    w00 = rest * 2.0 * (a - X[i]) / ((X[i] - X[0]) * (X[i] - X[0]) * (X[i] - X[0]));
                }
                else if (moving)
                {
                    // w = prod g_k, g_k = (a - X_k) / (X_0 - X_k)
                    for (size_t k = 1; k < m; ++k)
                    {
                        const real d = X[0] - X[k];
                        real others = 1.0;
                        for (size_t l = 1; l < m; ++l)
                            if (l != k)
                                others *= (a - X[l]) / (X[0] - X[l]);
                        w0 += -(a - X[k]) / (d * d) * others;
                        w00 += 2.0 * (a - X[k]) / (d * d * d) * others;
                        for (size_t l = 1; l < m; ++l)
                            if (l != k)
                            {
                                real rest = 1.0;
                                for (size_t q = 1; q < m; ++q)
                                    if (q != k && q != l)
                                        rest *= (a - X[q]) / (X[0] - X[q]);
                                const real dl = X[0] - X[l];
                                w00 += (a - X[k]) / (d * d) * (a - X[l]) / (dl * dl) * rest;
                            }
                    }
                }
                if (belowFirst)
                    w = i == 0 ? 1.0 : 0.0;   // the first row; the volume is the slope above it, that of the state at the saturation pressure
                const real wT = w0 * x0T, wTT = w00 * x0T * x0T + w0 * x0TT;
                const auto s = rowAt(window[i], TK);
                L += w * s.value;
                LT += w * s.first + wT * s.value;
                LTT += w * s.second + 2.0 * wT * s.first + wTT * s.value;
                LP += wa * s.value;
            }
        }
        ThermoPropertiesReactionAD r;
        r.log_equilibrium_constant = L;
        r.ln_equilibrium_constant = L * lg_to_ln;
        r.reaction_gibbs_energy = -Rln10 * TK * L;
        r.reaction_enthalpy = Rln10 * TK * TK * LT;
        r.reaction_entropy = Rln10 * (TK * LT + L);
        r.reaction_heat_capacity_cp = Rln10 * (2.0 * TK * LT + TK * TK * LTT);
        // a table in P gives the volume of the reaction, dG/dP (J/bar, as the other methods); a table in T only keeps that of the record
        r.reaction_volume = inP ? real(-Rln10 * TK * LP * bar_to_Pa) : dVr;
        return r;
    });
    tpr.log_equilibrium_constant.asCalculated();
    tpr.ln_equilibrium_constant.asCalculated();
    tpr.reaction_gibbs_energy.asCalculated();
    tpr.reaction_enthalpy.asCalculated();
    tpr.reaction_entropy.asCalculated();
    tpr.reaction_heat_capacity_cp.asCalculated();
    if (inP)
        tpr.reaction_volume.asCalculated();
    else
        tpr.reaction_volume = inputs.reference.reaction_volume;
    return tpr;
}

// A model of the density of water: the isochoric heat capacity is not calculated.
template <typename Formula>
auto densityMethod(const char* id, Formula formula, ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    const std::string name = id;
    return makeReactionMethod(id, std::move(inputs),
        [name, formula](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction&, const PropertiesSolvent* solvent) {
            if (!solvent)
                funError("Cannot run the method " + name, "It needs the state of the solvent, and none is given.", __LINE__, __FILE__);
            auto tpr = twoPass(T, P, [&](const Reaktoro_::Pass& pass) {
                return formula(pass.T, pass.P / bar_to_Pa, in, lift(pass, *solvent));
            });
            tpr.reaction_heat_capacity_cv = Reaktoro_::ThermoProperty();
            return tpr;
        },
        [name, formula](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction&, const PropertiesSolvent* solvent) {
            if (!solvent)
                funError("Cannot run the method " + name, "It needs the state of the solvent, and none is given.", __LINE__, __FILE__);
            const Reaktoro_::Pass pass(T, P, Reaktoro_::Wrt::None);
            return formula(pass.T, pass.P / bar_to_Pa, in, lift(pass, *solvent));
        });
}

} // namespace

auto makeLogK(const char* id, LogKForm form, ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    return makeReactionMethod(id, std::move(inputs),
        [form](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction&, const PropertiesSolvent*) { return logKProperties(in, form, T, P); },
        [form](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction&, const PropertiesSolvent*) {
            const Reaktoro_::Pass pass(T, P, Reaktoro_::Wrt::None);
            return thermoPropertiesReaction_LogK_fT(pass.T, pass.P / bar_to_Pa, in, prepareLogK_fT(in, T, form).method);
        });
}

auto makeConstantReactionProperties(ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    return makeReactionMethod("ConstantReactionProperties", std::move(inputs),
        [](const ReactionInputs& in, double, double, const ThermoPropertiesReaction&, const PropertiesSolvent*) { return in.reference; },
        [](const ReactionInputs& in, double, double, const ThermoPropertiesReaction&, const PropertiesSolvent*) {
            ThermoPropertiesReactionAD a;
            a.log_equilibrium_constant = seeded(in.reference.log_equilibrium_constant, in.seed.logK);
            a.reaction_gibbs_energy = seeded(in.reference.reaction_gibbs_energy, in.seed.dG);
            a.reaction_enthalpy = seeded(in.reference.reaction_enthalpy, in.seed.dH);
            a.reaction_entropy = seeded(in.reference.reaction_entropy, in.seed.dS);
            a.reaction_heat_capacity_cp = seeded(in.reference.reaction_heat_capacity_cp, in.seed.dCp);
            a.reaction_volume = seeded(in.reference.reaction_volume, in.seed.dV);
            return a;
        });
}

auto makeLogKTable(std::vector<double> temperatures, std::vector<double> pressures, std::vector<double> logK, int order, ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    const bool empty = temperatures.empty() && logK.empty();
    const bool inP = pressures.size() >= 2;
    return makeReactionMethod("LogKTable", std::move(inputs),
        [x = std::move(temperatures), p = std::move(pressures), y = std::move(logK), order](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent*) {
            return logKTable(x, p, y, order, in, T, P, incoming);
        },
        [empty, inP](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent*) {
            // the values of the table are not parameters: only the reference volume has a derivative, and not with a table in P
            if (empty)
                return lift(passOfIncoming(T, P), incoming);
            ThermoPropertiesReactionAD a;
            if (!inP)
                a.reaction_volume = seeded(in.reference.reaction_volume, in.seed.dV);
            return a;
        });
}

auto makeDolejsManning10(ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    auto f = [](const real& t, const real& p, const ReactionInputs& i, const PropertiesSolventAD& w) { return thermoPropertiesDolejsManning2010(t, p, i, w); };
    return densityMethod("DolejsManning10", f, std::move(inputs));
}

auto makeMarshallFranck81(ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    auto f = [](const real& t, const real& p, const ReactionInputs& i, const PropertiesSolventAD& w) { return thermoPropertiesFrantzMarshall(t, p, i, w); };
    return densityMethod("MarshallFranck81", f, std::move(inputs));
}

auto makeRyzhenkoBryzgalin(ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    auto f = [](const real& t, const real& p, const ReactionInputs& i, const PropertiesSolventAD& w) { return thermoPropertiesRyzhenkoBryzgalin(t, p, i, w); };
    return densityMethod("RyzhenkoBryzgalin", f, std::move(inputs));
}

auto makeReactionVolumePolynomial(ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    return makeReactionMethod("ReactionVolumePolynomial", std::move(inputs),
        [](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent*) { return volumePolynomialProperties(in, T, P, incoming); },
        [](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent*) {
            const auto pass = passOfIncoming(T, P);
            return thermoPropertiesReaction_Vol_fT(pass.T, pass.P / 1e5, in, lift(pass, incoming));
        });
}

auto makeReactionConstantVolume(ReactionInputs inputs) -> std::shared_ptr<const ReactionMethod>
{
    return makeReactionMethod("ReactionConstantVolume", std::move(inputs),
        [](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent*) { return constantVolumeProperties(in, T, P, incoming); },
        [](const ReactionInputs& in, double T, double P, const ThermoPropertiesReaction& incoming, const PropertiesSolvent*) {
            const auto pass = passOfIncoming(T, P);
            return constantVolumeTerms(pass, lift(pass, incoming), seeded(in.reference.reaction_volume, in.seed.dV), in.Pr / 1e5, in.R);
        });
}

auto naturalSpline(const std::vector<double>& x, const std::vector<double>& y, const real& at) -> InterpolatedValue
{
    const size_t n = x.size();
    // second derivatives M of the natural spline (M0 = Mn-1 = 0), tridiagonal system by the Thomas algorithm
    std::vector<double> M(n, 0.0), c(n, 0.0), d(n, 0.0);
    for (size_t i = 1; i + 1 < n; ++i)
    {
        const double h0 = x[i] - x[i - 1], h1 = x[i + 1] - x[i];
        const double a = h0, b = 2.0 * (h0 + h1), cc = h1;
        const double rhs = 6.0 * ((y[i + 1] - y[i]) / h1 - (y[i] - y[i - 1]) / h0);
        const double w = b - a * c[i - 1];
        c[i] = cc / w;
        d[i] = (rhs - a * d[i - 1]) / w;
    }
    for (size_t i = n - 2; i >= 1 && n > 2; --i)
    {
        M[i] = d[i] - c[i] * M[i + 1];
        if (i == 1)
            break;
    }

    // the interval of the point
    const double t = at.val();
    size_t i = std::upper_bound(x.begin(), x.end(), t) - x.begin();
    i = i == 0 ? 0 : std::min(i - 1, n - 2);
    const double h = x[i + 1] - x[i];
    const real left = x[i + 1] - at, right = at - x[i];
    InterpolatedValue s;
    s.value = M[i] * left * left * left / (6.0 * h) + M[i + 1] * right * right * right / (6.0 * h) +
              (y[i] / h - M[i] * h / 6.0) * left + (y[i + 1] / h - M[i + 1] * h / 6.0) * right;
    s.first = -M[i] * left * left / (2.0 * h) + M[i + 1] * right * right / (2.0 * h) - (y[i] / h - M[i] * h / 6.0) +
              (y[i + 1] / h - M[i + 1] * h / 6.0);
    s.second = M[i] * left / h + M[i + 1] * right / h;
    return s;
}

auto lagrangePolynomial(const std::vector<double>& x, const std::vector<double>& y, const real& at, int order) -> InterpolatedValue
{
    // the points, as in LagranInterp1D of GEMS: from the interval of the point, moved back to fit the order at the end of the table
    const int n = static_cast<int>(x.size());
    const int degree = std::min(n - 1, order);
    int start = 0;
    while (start < n - 1 && !(at.val() >= x[start] && at.val() <= x[start + 1]))
        ++start;
    if (start >= n - degree)
        start = n - degree - 1;

    // L_i = prod_{j != i} (T - x_j) / (x_i - x_j), and its first two derivatives from the products without one or two factors
    InterpolatedValue out;
    out.value = out.first = out.second = 0.0;
    for (int i = start; i <= start + degree; ++i)
    {
        double denominator = 1.0;
        real value = 1.0, first = 0.0, second = 0.0;
        for (int j = start; j <= start + degree; ++j)
        {
            if (j == i)
                continue;
            denominator *= x[i] - x[j];
            const real factor = at - x[j];
            second = second * factor + 2.0 * first;
            first = first * factor + value;
            value = value * factor;
        }
        out.value += y[i] * value / denominator;
        out.first += y[i] * first / denominator;
        out.second += y[i] * second / denominator;
    }
    return out;
}

/// The errors of the properties from those of the reference values of the record: u^2 = sum of (dy/dx u(x))^2, with the
/// exact derivatives of the formula that runs (a pass by each value). The path decides: a value that the formula does not
/// read has the derivative 0, and a value that it derives (dS from log K and dH) is no input, so its correlation with the
/// values it comes from is kept (at Tr, log K has the error of the given log K). The values of a record are independent;
/// with propagate_parameter_errors the engine does the same with the parameters and the covariances too.
auto setLogKErrors(ThermoPropertiesReaction& tpr, const ReactionInputs& reaction, LogKForm method, double T, double P) -> void
{
    const auto& ref = reaction.reference;
    const std::pair<const Reaktoro_::ThermoProperty*, double ReferenceSeed::*> values[] = {
        {&ref.log_equilibrium_constant, &ReferenceSeed::logK}, {&ref.reaction_gibbs_energy, &ReferenceSeed::dG},
        {&ref.reaction_enthalpy, &ReferenceSeed::dH}, {&ref.reaction_entropy, &ReferenceSeed::dS},
        {&ref.reaction_heat_capacity_cp, &ReferenceSeed::dCp}, {&ref.reaction_volume, &ReferenceSeed::dV}};
    Reaktoro_::ThermoProperty* out[] = {&tpr.log_equilibrium_constant, &tpr.ln_equilibrium_constant, &tpr.reaction_gibbs_energy,
                                        &tpr.reaction_enthalpy, &tpr.reaction_entropy, &tpr.reaction_heat_capacity_cp,
                                        &tpr.reaction_volume, &tpr.reaction_internal_energy, &tpr.reaction_helmholtz_energy};
    double variance[std::size(out)] = {};
    for (const auto& [x, member] : values)
    {
        if (x->sta.first == Reaktoro_::Status::notdefined || x->err == 0.0)
            continue;
        ReactionInputs by = reaction;
        by.seed = {};
        by.seed.*member = 1.0;  // V: the error is in J/bar, as the value
        const Reaktoro_::Pass pass(T, P, Reaktoro_::Wrt::None);
        const auto a = thermoPropertiesReaction_LogK_fT(pass.T, pass.P / bar_to_Pa, by, method);
        const double d[] = {a.log_equilibrium_constant[1], a.ln_equilibrium_constant[1], a.reaction_gibbs_energy[1],
                            a.reaction_enthalpy[1], a.reaction_entropy[1], a.reaction_heat_capacity_cp[1],
                            a.reaction_volume[1], a.reaction_internal_energy[1], a.reaction_helmholtz_energy[1]};
        for (std::size_t k = 0; k < std::size(out); ++k)
            if (d[k] != 0.0)  // a value that the result does not depend on adds nothing, also with an error not known (NaN)
                variance[k] += d[k] * d[k] * x->err * x->err;  // else an error NaN makes it NaN
    }
    for (std::size_t k = 0; k < std::size(out); ++k)
        if (out[k]->sta.first != Reaktoro_::Status::notdefined)
            out[k]->err = std::sqrt(variance[k]);
}

auto logKProperties(const ReactionInputs& reaction, LogKForm form, double T, double P) -> ThermoPropertiesReaction
{
    const auto inputs = prepareLogK_fT(reaction, T, form);
    auto tpr = twoPass(T, P, [&](const Reaktoro_::Pass& pass) {
        return thermoPropertiesReaction_LogK_fT(pass.T, pass.P / bar_to_Pa, reaction, inputs.method);
    });
    setStatusLogK_fT(tpr, inputs, T, P);
    setLogKErrors(tpr, reaction, inputs.method, T, P);
    return tpr;
}

auto volumePolynomialProperties(const ReactionInputs& reaction, double T, double P, const ThermoPropertiesReaction& tprIn) -> ThermoPropertiesReaction
{
    // P in Pa, the model works with the pressure in bar
    auto tpr = twoPass(T, P, [&](const Reaktoro_::Pass& pass) {
        return thermoPropertiesReaction_Vol_fT(pass.T, pass.P / 1e5, reaction, lift(pass, tprIn));
    });

    auto keep = [](Reaktoro_::ThermoProperty& o, const Reaktoro_::ThermoProperty& i) { o.sta = i.sta; o.err = i.err; };
    keep(tpr.reaction_heat_capacity_cv, tprIn.reaction_heat_capacity_cv);
    tpr.reaction_volume.asCalculated();
    tpr.reaction_gibbs_energy.propagateFrom(tprIn.reaction_gibbs_energy, tpr.reaction_volume);
    tpr.reaction_enthalpy.propagateFrom(tprIn.reaction_enthalpy, tpr.reaction_volume);
    tpr.reaction_entropy.propagateFrom(tprIn.reaction_entropy, tpr.reaction_volume);
    tpr.reaction_heat_capacity_cp.propagateFrom(tprIn.reaction_heat_capacity_cp, tpr.reaction_volume);
    tpr.ln_equilibrium_constant.propagateFrom(tprIn.ln_equilibrium_constant, tpr.reaction_volume);
    tpr.log_equilibrium_constant.propagateFrom(tpr.ln_equilibrium_constant);
    tpr.reaction_internal_energy.propagateFrom(tpr.reaction_enthalpy, tpr.reaction_volume);
    tpr.reaction_helmholtz_energy.propagateFrom(tpr.reaction_internal_energy, tpr.reaction_entropy);

    // first-order propagation: the volume model has no uncertainty; the errors of the input are kept, U and A weighted
    const double Pbar = P / 1e5;
    auto keepErr = [](Reaktoro_::ThermoProperty& o, const Reaktoro_::ThermoProperty& i) { o.err = i.err; };
    keepErr(tpr.reaction_gibbs_energy, tprIn.reaction_gibbs_energy);
    keepErr(tpr.reaction_enthalpy, tprIn.reaction_enthalpy);
    keepErr(tpr.reaction_entropy, tprIn.reaction_entropy);
    keepErr(tpr.reaction_heat_capacity_cp, tprIn.reaction_heat_capacity_cp);
    keepErr(tpr.ln_equilibrium_constant, tprIn.ln_equilibrium_constant);
    keepErr(tpr.log_equilibrium_constant, tprIn.log_equilibrium_constant);
    tpr.reaction_internal_energy.setError({{1.0, tpr.reaction_enthalpy.err}, {Pbar, tpr.reaction_volume.err}});
    tpr.reaction_helmholtz_energy.setError({{1.0, tpr.reaction_internal_energy.err}, {T, tpr.reaction_entropy.err}});
    return tpr;
}

auto constantVolumeProperties(const ReactionInputs& reaction, double T, double P, const ThermoPropertiesReaction& tprIn) -> ThermoPropertiesReaction
{
    const auto Pref = reaction.Pr / 1e5;
    const auto Vref = reaction.reference.reaction_volume;

    auto tpr = twoPass(T, P, [&](const Reaktoro_::Pass& pass) {
        return constantVolumeTerms(pass, lift(pass, tprIn), pass(Vref), Pref, reaction.R);
    });

    // the properties that were not changed keep their error and status
    auto keep = [](Reaktoro_::ThermoProperty& o, const Reaktoro_::ThermoProperty& i) { o.sta = i.sta; o.err = i.err; };
    keep(tpr.ln_equilibrium_constant, tprIn.ln_equilibrium_constant);
    keep(tpr.reaction_volume, tprIn.reaction_volume);
    keep(tpr.reaction_heat_capacity_cp, tprIn.reaction_heat_capacity_cp);
    keep(tpr.reaction_heat_capacity_cv, tprIn.reaction_heat_capacity_cv);
    tpr.reaction_gibbs_energy.propagateFrom(tprIn.reaction_gibbs_energy, tprIn.reaction_volume);
    tpr.reaction_enthalpy.propagateFrom(tprIn.reaction_enthalpy, tprIn.reaction_volume);
    tpr.log_equilibrium_constant.propagateFrom(tprIn.log_equilibrium_constant, Vref);
    tpr.reaction_entropy.propagateFrom(tpr.reaction_enthalpy, tpr.reaction_gibbs_energy);
    tpr.reaction_internal_energy.propagateFrom(tpr.reaction_enthalpy, tpr.reaction_volume);
    tpr.reaction_helmholtz_energy.propagateFrom(tpr.reaction_internal_energy, tpr.reaction_entropy);

    // first-order propagation of the errors (independent inputs)
    const double dP = P / 1e5 - Pref;
    const double RT = reaction.R * T;
    tpr.reaction_gibbs_energy.setError({{1.0, tprIn.reaction_gibbs_energy.err}, {dP, tprIn.reaction_volume.err}});
    tpr.reaction_enthalpy.setError({{1.0, tprIn.reaction_enthalpy.err}, {dP, tprIn.reaction_volume.err}});
    tpr.log_equilibrium_constant.setError({{1.0, tprIn.log_equilibrium_constant.err}, {dP/(RT*lg_to_ln), Vref.err}});
    tpr.reaction_entropy.setError({{1.0/T, tpr.reaction_enthalpy.err}, {1.0/T, tpr.reaction_gibbs_energy.err}});
    tpr.reaction_internal_energy.setError({{1.0, tpr.reaction_enthalpy.err}, {P/1e5, tpr.reaction_volume.err}});
    tpr.reaction_helmholtz_energy.setError({{1.0, tpr.reaction_internal_energy.err}, {T, tpr.reaction_entropy.err}});
    return tpr;
}

} // namespace ThermoFun::model
