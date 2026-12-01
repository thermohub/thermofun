// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

// The derivatives of the properties by the parameters of the records, along the same paths as the properties.

#include <algorithm>

#include "ThermoEngineImpl.h"
#include <ThermoFun/Methods/Reactions/LogK_function_of_T.h>

namespace ThermoFun
{

namespace
{

const char* const substanceValues[] = {"G", "H", "S", "Cp", "V"};
const char* const reactionValues[] = {"logK", "dG", "dH", "dS", "dCp", "dV"};

template <std::size_t N>
auto isIn(const char* const (&names)[N], const std::string& name) -> bool
{
    return std::find(std::begin(names), std::end(names), name) != std::end(names);
}

auto toSI(ThermoPropertiesReaction d) -> ThermoPropertiesReaction
{
    d.reaction_volume.val *= 1e-5;
    return d;
}

auto joined(const std::vector<std::string>& names) -> std::string
{
    std::string out;
    for (const auto& n : names)
        if (!n.empty())
            out += (out.empty() ? "" : ", ") + n;
    return out.empty() ? "none" : out;
}

auto indexOf(const std::vector<std::string>& names, const std::string& name) -> int
{
    const auto it = std::find(names.begin(), names.end(), name);
    return it == names.end() ? -1 : static_cast<int>(it - names.begin());
}

} // namespace

/// Why a reference value of a reaction is not read by its method of log K, which derives it from the others (logKReading):
/// a derivative by it would be 0. dS when log K (or dG) and dH are given, dG when log K is given. Empty: it is read, or the
/// method is not one of these.
auto ThermoEngine::Impl::logKValueNotRead(const ParameterRef& ref) const -> std::string
{
    if (!ref.method.empty() || !database.containsReaction(ref.symbol) || !(ref.parameter == "logK" || ref.parameter == "dG" || ref.parameter == "dH" || ref.parameter == "dS"))
        return {};
    const auto bound = boundReaction(database.getReaction(ref.symbol));
    if (!bound || !bound->base)
        return {};
    const auto application = std::find_if(bound->record->methods.begin(), bound->record->methods.end(), [&](const auto& a) { return a.method == bound->base->spec().id; });
    if (application == bound->record->methods.end() || !model::readsReferenceValues(*application))
        return {};
    const bool gems = application->implementation == "gems";
    const auto& properties = bound->record->reaction_properties;
    using N = model::ReactionPropertyName;
    const auto has = [&](N name) { return properties.count(name) > 0; };
    const auto read = logKReading(LogKReading{has(N::logK), has(N::dG), has(N::dH), has(N::dS)}, gems);
    const bool given = has(ref.parameter == "logK" ? N::logK : ref.parameter == "dG" ? N::dG : ref.parameter == "dH" ? N::dH : N::dS);
    const bool isRead = ref.parameter == "logK" ? read.logK : ref.parameter == "dG" ? read.dG : ref.parameter == "dH" ? read.dH : read.dS;
    if (!given || isRead)
        return {};
    return "The method " + bound->base->spec().id + (gems ? " (implementation gems) reads the given dG, dH and dS" : " reads log K (or dG without log K) and dH, and derives dS")
           + ": the " + ref.parameter + " of the record is derived from the others, not read. Derive by the values it reads.";
}

/// The parameter must be in the record: else a derivative of 0 would look like a result.
auto ThermoEngine::Impl::checkParameter(const ParameterRef& ref) const -> void
{
    const auto fail = [&](const std::string& reason) { funError("Cannot derive by the parameter " + ref.name(), reason, __LINE__, __FILE__); };
    if (ref.method.empty())
    {
        if (isIn(substanceValues, ref.parameter))
        {
            if (!database.containsSubstance(ref.symbol))
                fail("The database has no substance with this symbol.");
            const auto s = database.getSubstance(ref.symbol).thermoReferenceProperties();
            const std::map<std::string, const Reaktoro_::ThermoProperty*> values = {{"G", &s.gibbs_energy}, {"H", &s.enthalpy}, {"S", &s.entropy}, {"Cp", &s.heat_capacity_cp}, {"V", &s.volume}};
            if (values.at(ref.parameter)->sta.first == Reaktoro_::Status::notdefined)
                fail("The record does not give this value.");
        }
        else if (isIn(reactionValues, ref.parameter))
        {
            if (!database.containsReaction(ref.symbol))
                fail("The database has no reaction with this symbol.");
            if (const auto why = logKValueNotRead(ref); !why.empty())
                fail(why);
        }
        else
            fail("A reference value is one of G, H, S, Cp, V of a substance, or logK, dG, dH, dS, dCp, dV of a reaction.");
        return;
    }
    const auto* spec = model::MethodCatalog::instance().find(ref.method);
    if (!spec)
    {
        if (!database.methods().count(ref.method))
            fail("The catalog and the database have no such method.");
        if (isOfReaction(ref))
        {
            if (!database.containsReaction(ref.symbol))
                fail("The database has no reaction with this symbol.");
            const auto bound = boundReaction(database.getReaction(ref.symbol));
            if (!bound || !bound->base || bound->base->spec().id != ref.method)
                fail("The record does not use this method.");
            if (indexOf(bound->base->parameterNames(), ref.parameter) < 0)
                fail("This method of the record has the parameters: " + joined(bound->base->parameterNames()) + ".");
            return;
        }
        if (!database.containsSubstance(ref.symbol))
            fail("The database has no substance with this symbol.");
        if (const auto bound = boundMethods(database.getSubstance(ref.symbol)))
            for (const auto& method : bound->order)
                if (method->spec().id == ref.method)
                {
                    if (indexOf(method->parameterNames(), ref.parameter) < 0)
                        fail("This method of the record has the parameters: " + joined(method->parameterNames()) + ".");
                    return;
                }
        fail("The record does not use this method.");
    }
    if (isConstant(ref))
    {
        const bool ofReaction = spec->operates_on == model::OperatesOn::Reaction;
        if (ofReaction ? !database.containsReaction(ref.symbol) : !database.containsSubstance(ref.symbol))
            fail("The database has no such record.");
        const auto& methods = ofReaction ? database.getReaction(ref.symbol).record()->methods : database.getSubstance(ref.symbol).record()->methods;
        if (std::none_of(methods.begin(), methods.end(), [&](const auto& a) { return a.method == ref.method; }))
            fail("The record does not use this method.");
        for (const char* integer : {"ki_", "li_", "mi_", "ni_", "nc_ii_", "nc_jj_", "nc_nc"})
            if (ref.parameter.rfind(integer, 0) == 0)
                fail("This constant is an integer of a table: it has no derivative.");
        return;
    }
    if (spec->operates_on == model::OperatesOn::Reaction)
    {
        if (!database.containsReaction(ref.symbol))
            fail("The database has no reaction with this symbol.");
        const auto bound = boundReaction(database.getReaction(ref.symbol));
        for (const auto& method : {bound ? bound->base : nullptr, bound ? bound->volume : nullptr})
            if (method && method->spec().id == spec->id)
            {
                const auto names = method->parameterNames();
                if (indexOf(names, ref.parameter) < 0)
                    fail("This method of the record has the parameters: " + joined(names) + ".");
                return;
            }
        fail("The record does not use this method.");
    }
    if (!database.containsSubstance(ref.symbol))
        fail("The database has no substance with this symbol.");
    if (spec->role != model::MethodRole::SubstanceProperties)
        fail("A method of water has no derivatives by its parameters.");
    auto bound = boundMethods(database.getSubstance(ref.symbol));
    if (!bound)  // only corrections, on what a reaction gives
        bound = pressureCorrections(database.getSubstance(ref.symbol));
    if (bound)
        for (const auto& method : bound->order)
            if (method->spec().id == spec->id)
            {
                const auto names = method->parameterNames();
                if (indexOf(names, ref.parameter) < 0)
                    fail("This method of the record has the parameters: " + joined(names) + ".");
                return;
            }
    fail("The record does not use this method.");
}

/// What a pass by the parameter sets in the bound methods of a record: nothing if the parameter is of another record.
auto ThermoEngine::Impl::seedOf(const model::BoundSubstance& bound, const ParameterRef& ref) const -> model::ParameterSeed
{
    model::ParameterSeed seed;
    if (ref.symbol != bound.record->symbol)
        return seed;
    if (ref.method.empty())
    {
        seed.G = ref.parameter == "G";
        seed.H = ref.parameter == "H";
        seed.S = ref.parameter == "S";
        seed.Cp = ref.parameter == "Cp";
        seed.V = ref.parameter == "V";
        return seed;
    }
    const auto* spec = model::MethodCatalog::instance().find(ref.method);
    const std::string id = spec ? spec->id : ref.method;  // a Method record of the database is not in the catalog
    for (std::size_t i = 0; i < bound.order.size(); ++i)
        if (bound.order[i]->spec().id == id)
        {
            seed.method = static_cast<int>(i);
            seed.parameter = indexOf(bound.order[i]->parameterNames(), ref.parameter);
        }
    return seed;
}

/// In the canonical convention: the changes of convention do not depend on a parameter. P is known here: a pressure of 0 was changed by the calculation of the properties.
auto ThermoEngine::Impl::substanceDerivative(double T, double& P, const Substance& substance, const ParameterRef& ref) const -> model::PropertyDerivatives
{
    const auto symbol = substance.symbol();
    const SubstanceKind kind = kindOf(substance);
    model::PropertyDerivatives d;
    if (kind.isHydrogen)
        return d;

    const bool own = ref.symbol == symbol && ref.method.empty();
    ThermoPropertiesSubstance raw;  // what the calculation gives before the fallback to the reference values
    const bool isWater = kind.isH2OSolvent || kind.isH2Ovapor;
    const bool fromReaction = kind.isReacDC && !substance.reactionSymbol().empty();

    if (fromReaction)
    {
        Route unused;
        raw = reacDCthermoProperties(T, P, substance, unused);
        const Reaction reaction = database.getReaction(substance.reactionSymbol());
        const model::DefiningReactionGuard no_cycle(symbol);
        double V0 = 0.0;
        std::string missing;
        const auto chain = chainPressure(substance, reaction, V0, missing);
        const bool ownTerm = chain == ChainPressure::Own;
        const bool noPressure = chain == ChainPressure::None;
        double Pdata = dataPressure(T, substance);
        const bool fromData = chain != ChainPressure::Model;
        double& Pcalc = fromData ? Pdata : P;
        const auto r = reactionDerivative(T, Pcalc, reaction, ref);
        d = {r.reaction_gibbs_energy.val, r.reaction_enthalpy.val, r.reaction_entropy.val, r.reaction_heat_capacity_cp.val, r.reaction_volume.val};
        auto reactants = reaction.reactants();
        for (const auto& [other, coefficient] : reactants)
            if (other != symbol)
            {
                // a gas in its standard state, as in reacDCthermoProperties: at p0, and no V
                const auto otherSubstance = database.getSubstance(other);
                const bool gas = otherSubstance.aggregateState() == AggregateState::type::GAS;
                auto o = [&] {
                    if (!gas)
                        return substanceDerivative(T, Pcalc, otherSubstance, ref);
                    const GasStandardStateScope scope;
                    double p0 = otherSubstance.referenceP();
                    return substanceDerivative(T, p0, otherSubstance, ref);
                }();
                if (gas)
                    o.V = 0.0;
                d.G -= coefficient * o.G;
                d.H -= coefficient * o.H;
                d.S -= coefficient * o.S;
                d.Cp -= coefficient * o.Cp;
                d.V -= coefficient * o.V;
            }
        const double nu = reactants[symbol];
        d.G /= nu;
        d.H /= nu;
        d.S /= nu;
        d.Cp /= nu;
        d.V /= nu;
        if (noPressure)
            d.V = 0.0;  // see reacDCthermoProperties: no volume, no effect of P
        if (chain == ChainPressure::RecordVolume)
        {
            const double seedV = own && ref.parameter == "V" ? 1.0 : 0.0;  // the volume of the record
            d.V = seedV;
            d.G += seedV * (P - Pdata);
            d.H += seedV * (P - Pdata);
        }
        if (chain == ChainPressure::ConstantVolume)
        {
            // V0 = (dV - sum nu_i V_i(Tr, Pr)) / nu, and G, H get V0 (P - Pdata)
            double dV0 = ref.symbol == reaction.symbol() && ref.method.empty() && ref.parameter == "dV" ? 1.0 : 0.0;
            const double Tr = reaction.referenceT();
            for (const auto& [other, coefficient] : reactants)
            {
                if (other == symbol)
                    continue;
                const auto otherSubstance = database.getSubstance(other);
                const auto otherKind = kindOf(otherSubstance);
                if (otherSubstance.aggregateState() == AggregateState::type::GAS || otherKind.isHydrogen || otherKind.isElectron)
                    continue;
                double Pr = reaction.referenceP();
                // as chainPressure: the volume of the record where it gives one
                const bool fromRecord = !otherKind.isReacDC && otherSubstance.thermoReferenceProperties().volume.sta.first != Reaktoro_::Status::notdefined;
                const double dVi = fromRecord ? (ref.symbol == other && ref.method.empty() && ref.parameter == "V" ? 1.0 : 0.0)
                                              : substanceDerivative(Tr, Pr, otherSubstance, ref).V;
                dV0 -= coefficient * dVi;
            }
            dV0 /= nu;
            d.V = dV0;
            d.G += dV0 * (P - Pdata);
            d.H += dV0 * (P - Pdata);
        }
        if (ownTerm)
        {
            // see reacDCthermoProperties
            if (hasMethod(substance.record()->methods, "ConstantVolume") && substance.thermoReferenceProperties().volume.sta.first != Reaktoro_::Status::notdefined)
            {
                const double seedV = own && ref.parameter == "V" ? 1.0 : 0.0;
                const double from = fromData ? Pdata : substance.referenceP();
                d.V = seedV;
                d.G += seedV * (P - from);
                d.H += seedV * (P - from);
            }
            if (const auto corrections = pressureCorrections(substance); corrections && !corrections->order.empty())
            {
                const auto solvent = solventInputs(*corrections, T, P);
                const std::pair<model::MethodResult, model::PropertyDerivatives> initial{valuesOf(raw), d};
                d = model::substanceParameterDerivative(*corrections, seedOf(*corrections, ref), T, P, substanceOptions(), solvent ? &*solvent : nullptr, &initial);
            }
        }
    }
    else if (kind.isReacDC)
    {
        d = {own && ref.parameter == "G" ? 1.0 : 0.0, own && ref.parameter == "H" ? 1.0 : 0.0, own && ref.parameter == "S" ? 1.0 : 0.0, own && ref.parameter == "Cp" ? 1.0 : 0.0, own && ref.parameter == "V" ? 1.0 : 0.0};
        return d;
    }
    else if (isWater)
    {
        const auto solvent = boundSolvent(substance);
        if (solvent->equation_of_state)
            return d;  // the equation of state does not read the reference values
        if (solvent->reference_values)
        {
            raw = toThermoProperties(model::executeSubstance(*solvent->reference_values, T, P, substanceOptions()));
            d = model::substanceParameterDerivative(*solvent->reference_values, seedOf(*solvent->reference_values, ref), T, P, substanceOptions());
        }
    }
    else if (const auto bound = boundMethods(substance))
    {
        const auto solvent = solventInputs(*bound, T, P);
        const auto* inputs = solvent ? &*solvent : nullptr;
        raw = toThermoProperties(model::executeSubstance(*bound, T, P, substanceOptions(), nullptr, inputs));
        d = model::substanceParameterDerivative(*bound, seedOf(*bound, ref), T, P, substanceOptions(), inputs);
    }

    if (preferences.fallback_to_reference_properties)
    {
        const auto fallback = [&](const Reaktoro_::ThermoProperty& x, double& to, const char* name) {
            if (x.sta.first == Reaktoro_::Status::notdefined)
                to = own && ref.parameter == name ? 1.0 : 0.0;
        };
        fallback(raw.gibbs_energy, d.G, "G");
        fallback(raw.enthalpy, d.H, "H");
        fallback(raw.entropy, d.S, "S");
        fallback(raw.heat_capacity_cp, d.Cp, "Cp");
        fallback(raw.volume, d.V, "V");
    }
    return d;
}

auto ThermoEngine::Impl::reactionDerivative(double T, double& P, const Reaction& reaction, const ParameterRef& ref, bool alwaysFromReactants) const -> ThermoPropertiesReaction
{
    const auto record = reaction.record();
    const bool fromReactants = alwaysFromReactants || reactionFromReactants(reaction);

    ThermoPropertiesReaction d;
    if (fromReactants)
    {
        d.reaction_gibbs_energy = d.reaction_enthalpy = d.reaction_entropy = d.reaction_heat_capacity_cp = d.reaction_volume = 0.0;
        for (const auto& [symbol, coefficient] : reaction.reactants())
        {
            const auto o = substanceDerivative(T, P, database.getSubstance(symbol), ref);
            d.reaction_gibbs_energy.val += coefficient * o.G;
            d.reaction_enthalpy.val += coefficient * o.H;
            d.reaction_entropy.val += coefficient * o.S;
            d.reaction_heat_capacity_cp.val += coefficient * o.Cp;
            d.reaction_volume.val += coefficient * o.V;
        }
        d.ln_equilibrium_constant = d.reaction_gibbs_energy.val / -(physics().R * T);
        d.log_equilibrium_constant = d.ln_equilibrium_constant.val * ln_to_lg;
        return d;
    }
    // the parameter of another reaction, or of a substance
    if (ref.symbol != record->symbol || (ref.method.empty() && !isIn(reactionValues, ref.parameter)))
        return d;
    const auto* spec = ref.method.empty() ? nullptr : model::MethodCatalog::instance().find(ref.method);
    if (spec && spec->operates_on != model::OperatesOn::Reaction)
        return d;
    if (const auto bound = boundReaction(reaction))
    {
        std::optional<PropertiesSolvent> solvent;
        if (bound->needs_solvent)
            solvent = cachedSolvent(T, P, solvent_in_use, -1);
        return toSI(model::reactionParameterDerivative(*bound, spec ? spec->id : ref.method, ref.parameter, T, P, solvent ? &*solvent : nullptr));
    }
    return d;
}

namespace {

/// Two copies of an engine with a constant of a method a little higher and lower. Through them a constant reaches all that depends on the record, also through
/// the water into a solute. The constants have no autodiff pass: they are not parameters to fit by default, and many.
auto enginesAroundConstant(const ThermoEngine& engine, const ParameterRef& ref, double& step) -> std::pair<ThermoEngine, ThermoEngine>
{
    std::pair<ThermoEngine, ThermoEngine> out(engine, engine);
    auto high = out.first.parameter(ref.symbol, ref.method, ref.parameter);
    auto low = out.second.parameter(ref.symbol, ref.method, ref.parameter);
    const double value = high.value();
    step = value != 0.0 ? std::fabs(value) * 1e-6 : 1e-6;
    high.setValue(value + step);
    low.setValue(value - step);
    return out;
}

} // namespace

auto ThermoEngine::parameterSensitivities(double T, double& P, const std::string& symbol, const std::vector<ParameterRef>& parameters, const std::string& kind) const -> SensitivityResult
{
    // a substance, else a reaction (also an equation), as engine.route decides
    if (isReaction(symbol, kind))
        return reactionSensitivities(T, P, symbol, parameters);
    return substanceSensitivities(T, P, symbol, parameters);
}

auto ThermoEngine::substanceSensitivities(double T, double& P, const std::string& symbol, const std::vector<ParameterRef>& parameters) const -> SensitivityResult
{
    pimpl->dropStaleResults();
    Impl::checkStatePoint(T, P);
    pimpl->cachedSubstance(T, P, symbol);
    SensitivityResult out;
    for (const auto& ref : parameters)
    {
        pimpl->checkParameter(ref);
        const auto name = ref.name();
        if (pimpl->isConstant(ref))
        {
            double step = 0.0;
            auto [high, low] = enginesAroundConstant(*this, ref, step);
            double Phigh = P, Plow = P;
            const auto up = high.thermoPropertiesSubstance(T, Phigh, symbol);
            const auto down = low.thermoPropertiesSubstance(T, Plow, symbol);
            const auto slope = [&](const Reaktoro_::ThermoProperty& x, const Reaktoro_::ThermoProperty& y) { return (x.val - y.val) / (2.0 * step); };
            out["G"][name] = slope(up.gibbs_energy, down.gibbs_energy);
            out["H"][name] = slope(up.enthalpy, down.enthalpy);
            out["S"][name] = slope(up.entropy, down.entropy);
            out["Cp"][name] = slope(up.heat_capacity_cp, down.heat_capacity_cp);
            out["V"][name] = slope(up.volume, down.volume);  // the public results are in m3/mol
            out["U"][name] = out["H"][name] - P * out["V"][name];
            out["A"][name] = out["U"][name] - T * out["S"][name];
            continue;
        }
        const auto d = pimpl->substanceDerivative(T, P, pimpl->database.getSubstance(symbol), ref);
        out["G"][name] = d.G;
        out["H"][name] = d.H;
        out["S"][name] = d.S;
        out["Cp"][name] = d.Cp;
        out["V"][name] = d.V;
        out["U"][name] = d.H - P * d.V;
        out["A"][name] = d.H - P * d.V - T * d.S;
    }
    return out;
}

auto ThermoEngine::reactionSensitivities(double T, double& P, const std::string& symbol, const std::vector<ParameterRef>& parameters) const -> SensitivityResult
{
    pimpl->dropStaleResults();
    Impl::checkStatePoint(T, P);
    pimpl->cachedReaction(T, P, symbol);
    const Reaction reaction = pimpl->reactionOfSymbol(symbol);
    SensitivityResult out;
    for (const auto& ref : parameters)
    {
        pimpl->checkParameter(ref);
        const auto name = ref.name();
        if (pimpl->isConstant(ref))
        {
            double step = 0.0;
            auto [high, low] = enginesAroundConstant(*this, ref, step);
            double Phigh = P, Plow = P;
            const auto up = high.thermoPropertiesReaction(T, Phigh, symbol);
            const auto down = low.thermoPropertiesReaction(T, Plow, symbol);
            const auto slope = [&](const Reaktoro_::ThermoProperty& x, const Reaktoro_::ThermoProperty& y) { return (x.val - y.val) / (2.0 * step); };
            out["logK"][name] = slope(up.log_equilibrium_constant, down.log_equilibrium_constant);
            out["lnK"][name] = slope(up.ln_equilibrium_constant, down.ln_equilibrium_constant);
            out["dG"][name] = slope(up.reaction_gibbs_energy, down.reaction_gibbs_energy);
            out["dH"][name] = slope(up.reaction_enthalpy, down.reaction_enthalpy);
            out["dS"][name] = slope(up.reaction_entropy, down.reaction_entropy);
            out["dCp"][name] = slope(up.reaction_heat_capacity_cp, down.reaction_heat_capacity_cp);
            out["dV"][name] = slope(up.reaction_volume, down.reaction_volume);  // the public results are in m3/mol
            continue;
        }
        const auto d = pimpl->reactionDerivative(T, P, reaction, ref);
        out["logK"][name] = d.log_equilibrium_constant.val;
        out["lnK"][name] = d.ln_equilibrium_constant.val;
        out["dG"][name] = d.reaction_gibbs_energy.val;
        out["dH"][name] = d.reaction_enthalpy.val;
        out["dS"][name] = d.reaction_entropy.val;
        out["dCp"][name] = d.reaction_heat_capacity_cp.val;
        out["dV"][name] = d.reaction_volume.val;
    }
    return out;
}

} // namespace ThermoFun
