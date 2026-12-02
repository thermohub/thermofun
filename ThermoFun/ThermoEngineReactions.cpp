// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

// The properties of reactions, in the canonical convention.

#include <mutex>
#include <set>
#include "ThermoEngineImpl.h"
#include <ThermoFun/Common/OutsideRange.h>

namespace ThermoFun
{

/// The methods of a reaction. Null if they give no one base method: then no method runs.
auto ThermoEngine::Impl::boundReaction(const Reaction& reaction) const -> std::shared_ptr<const model::BoundReaction>
{
    const auto record = reaction.record();
    {
        std::lock_guard<std::mutex> lock(bound_cache->mutex);
        const auto it = bound_cache->reactions.find(record.get());
        if (it != bound_cache->reactions.end())
            return it->second;
    }
    // outside the lock: the values from the substances may calculate a substance, which takes the lock
    const bool bindable = model::canBindReaction(*record, &database.methods());
    const auto prepared = bindable ? withImplementations(withValuesFromSubstances(record)) : nullptr;
    std::lock_guard<std::mutex> lock(bound_cache->mutex);
    const auto it = bound_cache->reactions.find(record.get());
    if (it != bound_cache->reactions.end())
        return it->second;  // bound by another thread meanwhile
    auto bound = bindable ? model::bindReaction(prepared, &database.methods(), physics().R) : nullptr;
    bound_cache->reactions[record.get()] = bound;
    bound_cache->reaction_records.push_back(record);
    return bound;
}

auto ThermoEngine::Impl::withValuesFromSubstances(std::shared_ptr<const model::ReactionRecord> record) const -> std::shared_ptr<const model::ReactionRecord>
{
    using model::PropertyName;
    using model::ReactionPropertyName;
    const auto& props = record->reaction_properties;
    const bool needH = !props.count(ReactionPropertyName::dH), needS = !props.count(ReactionPropertyName::dS), needCp = !props.count(ReactionPropertyName::dCp);
    if (!(needH || needS || needCp) || record->stoichiometry.empty())
        return record;
    // the substance the reaction defines
    std::shared_ptr<const model::SubstanceRecord> defined;
    for (const auto& [symbol, nu] : record->stoichiometry)
        if (database.containsSubstance(symbol))
            if (auto r = database.getSubstance(symbol).record(); r && r->defining_reaction == record->symbol)
                defined = r;
    if (!defined)
        return record;
    // The reference conditions are those of the reaction: the substance it defines takes them, so its record values are used as
    // they are; another substance at other reference conditions is calculated with its own methods at Tr, Pr of the reaction
    const auto& ref = record->reference_conditions;
    auto same = [](double a, double b) { return std::abs(a - b) <= 1e-9 * std::max(std::abs(a), std::abs(b)); };
    std::map<std::string, std::optional<ThermoPropertiesSubstance>> calculated;
    auto atReference = [&](const std::string& symbol) -> const std::optional<ThermoPropertiesSubstance>& {
        auto [it, inserted] = calculated.try_emplace(symbol);
        if (inserted)
        {
            const auto& substance = database.getSubstance(symbol);
            if (substance.thermoCalculationType() != SubstanceThermoCalculationType::type::REACDC)  // no chain of reactions here
            {
                try
                {
                    double P = ref.P;
                    it->second = thermoPropertiesSubstance(ref.T, P, substance);
                }
                catch (const std::exception&)
                {
                }
            }
        }
        return it->second;
    };
    for (const auto& [symbol, nu] : record->stoichiometry)
        if (!database.containsSubstance(symbol))
            return record;
    // sum of nu_i X_i over all substances of the reaction, if every one gives X (an empty marker of GEMS is no value);
    // the standard uncertainty sqrt(sum (nu_i u_i)^2) of those that give one
    auto sumOf = [&](PropertyName name) -> std::optional<model::Quantity> {
        model::Quantity q;
        double u2 = 0.0;
        bool hasUncertainty = false;
        for (const auto& [symbol, nu] : record->stoichiometry)
        {
            const auto r = database.getSubstance(symbol).record();
            double value = 0.0, u = 0.0;
            if (r == defined || (same(r->reference_conditions.T, ref.T) && same(r->reference_conditions.P, ref.P)))
            {
                const auto it = r->standard_state_properties.find(name);
                if (it == r->standard_state_properties.end() || (it->second.value != 0.0 && std::abs(it->second.value) < 1e-30))
                    return std::nullopt;
                value = it->second.value;
                if (it->second.uncertainty)
                {
                    hasUncertainty = true;
                    u = it->second.uncertainty->standard;
                }
            }
            else
            {
                const auto& tps = atReference(symbol);
                if (!tps)
                    return std::nullopt;
                const auto& x = name == PropertyName::H ? tps->enthalpy : name == PropertyName::S ? tps->entropy : tps->heat_capacity_cp;
                if (x.sta.first == Reaktoro_::Status::notdefined)
                    return std::nullopt;
                value = x.val;
                u = x.err;
                hasUncertainty = hasUncertainty || u > 0;
            }
            q.value += nu * value;
            u2 += nu * nu * u * u;
        }
        if (hasUncertainty)
        {
            model::Uncertainty unc;
            unc.standard = std::sqrt(u2);
            unc.kind = model::Uncertainty::Kind::Derived;
            for (const auto& [symbol, nu] : record->stoichiometry)
                unc.sources.push_back(symbol);
            q.uncertainty = unc;
        }
        return q;
    };
    auto out = std::make_shared<model::ReactionRecord>(*record);
    auto fill = [&](bool need, ReactionPropertyName to, PropertyName from) {
        if (!need)
            return;
        if (auto q = sumOf(from))
            out->reaction_properties[to] = *q;
    };
    fill(needH, ReactionPropertyName::dH, PropertyName::H);
    fill(needS, ReactionPropertyName::dS, PropertyName::S);
    fill(needCp, ReactionPropertyName::dCp, PropertyName::Cp);
    if (out->reaction_properties.size() == record->reaction_properties.size())
        return record;
    return out;
}

auto ThermoEngine::Impl::thermoPropertiesReaction(double T, double &P, std::string symbol) const -> ThermoPropertiesReaction
{
    // if the thermoPropertiesReaction function is called using a reaction equation
    if (!database.containsReaction(symbol) && (symbol.find("=") != std::string::npos))
    {
        Reaction reaction;
        reaction.fromEquation(symbol);
        return thermoPropertiesReaction(T, P, reaction);
        //database.addReaction(reaction);
    }
    return thermoPropertiesReaction(T, P, database.getReaction(symbol));
}

namespace {

/// A volume of reaction that no pressure method uses: the base method gives a G that does not change with P, and copies the
/// volume of the record. V = dG/dP would be 0, and a species from this reaction would get a V that its G does not have. The
/// volume is not defined; U and A lose the P V term made with it. A pressure method (ReactionConstantVolume, ...) uses it.
auto dropUnusedVolume(ThermoPropertiesReaction& tpr, const std::string& symbol, double T, double P) -> void
{
    auto& V = tpr.reaction_volume;
    const double Pbar = P / bar_to_Pa;  // V in J/bar here; ddp per Pa
    for (auto* x : {&tpr.reaction_internal_energy, &tpr.reaction_helmholtz_energy})
    {
        if (x->sta.first == Reaktoro_::Status::notdefined)
            continue;  // not calculated (a log K form without dH)
        x->val += Pbar * V.val;
        x->ddt += Pbar * V.ddt;
        x->ddp += V.val / bar_to_Pa;
    }
    // the errors without the volume: U = H, A = U - T S
    auto& U = tpr.reaction_internal_energy;
    auto& A = tpr.reaction_helmholtz_energy;
    if (U.sta.first != Reaktoro_::Status::notdefined)
        U.setError({{1.0, tpr.reaction_enthalpy.err}});
    if (A.sta.first != Reaktoro_::Status::notdefined)
        A.setError({{1.0, U.err}, {T, tpr.reaction_entropy.err}});
    const std::string text = "V of the reaction (" + std::to_string(V.val) + " J/bar in the record): no pressure method uses it, and G does not change with P";
    V = Reaktoro_::ThermoProperty();
    addNote(tpr.info.notes, Note{Note::Kind::Undefined, Note::Severity::Hard, "", text, {}, {"V"}});
    V.info.notes = {tpr.info.notes.back()};
    V.sta.second = render(V.info.notes, "V");
    static std::mutex warned_mutex;
    static std::set<std::string> warned;
    std::lock_guard<std::mutex> lock(warned_mutex);
    if (warned.insert(symbol).second)
        thfun_logger->warn("Reaction {}: the record gives a volume of reaction, but no pressure method uses it; V of the reaction is not defined, "
                           "a substance defined by it takes dV for its constant volume (add ReactionConstantVolume for V of the reaction, V2-MTH-030)", symbol);
}

} // namespace

/// A record with a logK(T) function and a method of T correction that does not use it: the function and the reference values
/// should give the same logK at the reference temperature. One warning for each reaction.
auto ThermoEngine::Impl::warnIfLogKFunctionDisagrees(const Reaction &reaction) const -> void
{
    if (reaction.thermoParameters().reaction_logK_fT_coeff.empty())
        return;
    const auto ref = reaction.thermoReferenceProperties();
    const double Tr = reaction.referenceT();
    double lgK_ref;
    if (ref.log_equilibrium_constant.sta.first != Reaktoro_::Status::notdefined)
        lgK_ref = ref.log_equilibrium_constant.val;
    else if (ref.reaction_gibbs_energy.sta.first != Reaktoro_::Status::notdefined)
        lgK_ref = -ref.reaction_gibbs_energy.val / (physics().R * Tr * lg_to_ln);
    else
        return;
    ReactionInputs inputs;
    inputs.reference = ref;
    inputs.Tr = Tr;
    inputs.Pr = reaction.referenceP();
    const auto& logK = reaction.thermoParameters().reaction_logK_fT_coeff;
    inputs.coefficients.assign(logK.begin(), logK.end());
    const auto& cp = reaction.thermoParameters().reaction_Cp_fT_coeff;
    inputs.cp_coefficients.assign(cp.begin(), cp.end());
    const auto fn = model::logKProperties(inputs, LogKForm::Polynomial, Tr, reaction.referenceP());
    const double lgK_fn = fn.log_equilibrium_constant.val;
    if (!std::isfinite(lgK_fn) || std::fabs(lgK_fn - lgK_ref) <= 0.01)
        return;
    static std::mutex warned_mutex;
    static std::set<std::string> warned;
    std::lock_guard<std::mutex> lock(warned_mutex);
    if (warned.insert(reaction.symbol()).second)
        thfun_logger->warn("Reaction {}: logK at the reference temperature is {} from the logK(T) function and {} from the reference values; "
                           "the reference values are used (the T correction method of the record does not use the function)",
                           reaction.symbol(), lgK_fn, lgK_ref);
}

auto ThermoEngine::Impl::reactionFromReactants(const Reaction& reaction) const -> bool
{
    const auto record = reaction.record();
    const auto source = sourceOf(reaction_sources, record->symbol, record->preferred_property_source);
    if (!record->methods.empty() && (source != model::PropertySource::Reactants || record->stoichiometry.empty()))
        return false;
    for (const auto& reactant : reaction.reactants())
    {
        if (!database.containsSubstance(reactant.first))
            continue;
        const auto substance = database.getSubstance(reactant.first);
        if (substance.reactionSymbol() != reaction.symbol() || !comesFromReaction(substance))
            continue;
        const std::string loop = reactant.first + " -> " + reaction.symbol() + " -> " + reactant.first;
        const bool forThisReaction = reaction_sources.count(record->symbol) || record->preferred_property_source == model::PropertySource::Reactants;
        if (record->methods.empty() || forThisReaction)
            funError("Cannot calculate the reaction " + reaction.symbol() + " from its reactants",
                     "A cycle of defining reactions: " + loop + ". Give " + reactant.first + " a base method, or give the reaction a method and use it.", __LINE__, __FILE__);
        static std::mutex mutex;
        static std::set<std::string> warned;
        const std::lock_guard<std::mutex> lock(mutex);
        if (warned.insert(reaction.symbol()).second)
            thfun_logger->warn("The reaction {} keeps its own methods: from its reactants would be a cycle of defining reactions, {}.", reaction.symbol(), loop);
        return false;
    }
    return true;
}

auto ThermoEngine::Impl::thermoPropertiesReaction(double T, double &P, const Reaction &reaction) const -> ThermoPropertiesReaction
{
    // from the reactants: a record without methods, unless the source says otherwise. "reaction" is for substances only.
    const auto record = reaction.record();
    if (reactionFromReactants(reaction))
        return thermoPropertiesReactionFromReactants(T, P, reaction);

    if (const auto bound = boundReaction(reaction))
    {
        if (bound->base->spec().id != "LogKPolynomial")
            warnIfLogKFunctionDisagrees(reaction);
        std::optional<PropertiesSolvent> solvent;
        if (bound->needs_solvent)
            solvent = cachedSolvent(T, P, solvent_in_use, -1);
        else if (P == 0.0)
            P = saturationPressure(T);  // P = 0 is the saturation pressure of water also for a reaction that does not use water
        auto route = std::make_shared<Route>();
        route->symbol = reaction.symbol();
        route->kind = "reaction";
        route->T = T;
        route->by = "methods";
        const auto methodOf = [&](const model::ReactionMethod& method, const RouteValues& contribution) {
            RouteMethod m;
            m.method = method.spec().id;
            for (const auto& a : bound->record->methods)  // with the implementations of the engine option
                if (a.method == m.method)
                    m.implementation = a.implementation;
            m.contribution = contribution;
            route->methods.push_back(std::move(m));
        };
        auto tpr = bound->base->calculate(T, P, ThermoPropertiesReaction{}, solvent ? &*solvent : nullptr);
        if (model::volumeUnused(*bound, tpr))
            dropUnusedVolume(tpr, reaction.symbol(), T, P);
        methodOf(*bound->base, routeValues(tpr));
        if (bound->volume)
        {
            const auto before = routeValues(tpr);
            tpr = bound->volume->calculate(T, P, tpr, solvent ? &*solvent : nullptr);
            if (model::volumeUnused(*bound, tpr))  // a second method without dV (ReactionCpPolynomial) gives the volume of the record again
                dropUnusedVolume(tpr, reaction.symbol(), T, P);
            methodOf(*bound->volume, routeValues(tpr) - before);
        }
        if (bound->needs_solvent)
            route->needs.push_back(solventNeed(solvent ? &*solvent : nullptr, nullptr, T, P));
        // the species of the record in another standard state: to the canonical one
        const auto shift = reactionShift(reaction, model::mergeConvention(record->convention.value_or(model::Convention{}), database.thermoDataSet().convention), true);
        if (!shift.identity())
        {
            const auto before = routeValues(tpr);
            convert(tpr, shift, T, P, reaction.symbol());
            route->conversions.push_back({"convention", "the standard state of the record to canonical", routeValues(tpr) - before});
        }
        route->P = P;
        stampRoute(tpr, std::shared_ptr<const Route>(std::move(route)));
        return tpr;
    }
    return {};
}

auto ThermoEngine::Impl::thermoPropertiesReactionFromReactants(double T, double &P, std::string symbol) const -> ThermoPropertiesReaction
{
    return thermoPropertiesReactionFromReactants(T, P, reactionOfSymbol(symbol));
}

auto ThermoEngine::Impl::thermoPropertiesReactionFromReactants(double T, double &P, const Reaction& reaction) const -> ThermoPropertiesReaction
{
    ThermoPropertiesReaction tpr;
    tpr.reaction_heat_capacity_cp = 0.0;
    tpr.reaction_gibbs_energy = 0.0;
    tpr.reaction_enthalpy = 0.0;
    tpr.reaction_entropy = 0.0;
    tpr.reaction_volume = 0.0;
    tpr.ln_equilibrium_constant = 0.0;
    tpr.log_equilibrium_constant = 0.0;
    tpr.reaction_heat_capacity_cv = 0.0;
    tpr.reaction_internal_energy = 0.0;
    tpr.reaction_helmholtz_energy = 0.0;

    // the properties of the reactants
    std::vector<std::pair<ThermoPropertiesSubstance, double>> components;
    std::vector<std::string> symbols;

    for (auto &reactant : reaction.reactants())
    {
        auto coeff      = reactant.second;
        auto substance  = reactant.first;
        auto s = database.getSubstance(substance);

        components.push_back({cachedSubstance(T, P, substance) /*thermoPropertiesSubstance(T, P, substance);*/, coeff});
        symbols.push_back(substance);
    }

    tpr = model::reactionFromReactants(T, P, reaction.symbol(), components, symbols, physics().R);

    auto route = std::make_shared<Route>();
    route->symbol = reaction.symbol();
    route->kind = "reaction";
    route->T = T;
    route->P = P;
    route->by = "reactants";
    route->contribution = routeValues(tpr);
    for (const auto& [properties, coefficient] : components)
        route->needs.push_back({"reactant", coefficient, properties.info.route});
    stampRoute(tpr, std::shared_ptr<const Route>(std::move(route)));
    return tpr;
}

} // namespace ThermoFun
