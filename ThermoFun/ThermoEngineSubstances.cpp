// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

// The properties of substances and of the solvent, in the canonical convention.

#include <mutex>
#include <set>
#include "ThermoEngineImpl.h"
#include <ThermoFun/Common/OutsideRange.h>
#include <ThermoFun/Methods/Water/Reaktoro/WaterUtils.hpp>
#include <ThermoFun/Methods/Water/Reaktoro/WaterHelmholtzModelParameters.hpp>

namespace ThermoFun
{

/// Where the properties of a record come from: the source of the symbol, else the preference of the engine, else the
/// record. Empty: the rule of the record.
auto ThermoEngine::Impl::sourceOf(const std::map<std::string, model::PropertySource>& own, const std::string& symbol, const std::optional<model::PropertySource>& preferred) const -> std::optional<model::PropertySource>
{
    const auto it = own.find(symbol);
    if (it != own.end())
        return it->second;
    if (preferences.property_source != model::PropertySource::Record)
        return preferences.property_source;
    return preferred;
}

/// A record with the implementations of the preferences
auto ThermoEngine::Impl::withImplementations(std::shared_ptr<const model::SubstanceRecord> record) const -> std::shared_ptr<const model::SubstanceRecord>
{
    record = model::withParameterSets(std::move(record), database.parameterSets());
    if (preferences.method_implementation.empty() && preferences.method_parameters.empty())
        return record;
    auto copy = std::make_shared<model::SubstanceRecord>(*record);
    for (const auto& [id, implementation] : preferences.method_implementation)
        if (const auto* spec = model::MethodCatalog::instance().find(id))   // checkPreferences rejects an unknown id
            for (auto& a : copy->methods)
                if (a.method == spec->id)
                    a.implementation = implementation;
    // the model parameters of the preferences replace those the parameter sets gave
    for (const auto& [id, values] : preferences.method_parameters)
        if (const auto* spec = model::MethodCatalog::instance().find(id))
            for (auto& a : copy->methods)
                if (a.method == spec->id)
                    for (const auto& [name, value] : values)
                        a.parameters[name].value = value;
    return copy;
}

/// A record of a reaction with the implementations of the preferences (the log K methods: gems)
auto ThermoEngine::Impl::withImplementations(std::shared_ptr<const model::ReactionRecord> record) const -> std::shared_ptr<const model::ReactionRecord>
{
    record = model::withParameterSets(std::move(record), database.parameterSets());
    if (preferences.method_implementation.empty() && preferences.method_parameters.empty())
        return record;
    auto copy = std::make_shared<model::ReactionRecord>(*record);
    for (const auto& [id, implementation] : preferences.method_implementation)
        if (const auto* spec = model::MethodCatalog::instance().find(id))   // checkPreferences rejects an unknown id
            for (auto& a : copy->methods)
                if (a.method == spec->id)
                    a.implementation = implementation;
    // the model parameters of the preferences replace those the parameter sets gave
    for (const auto& [id, values] : preferences.method_parameters)
        if (const auto* spec = model::MethodCatalog::instance().find(id))
            for (auto& a : copy->methods)
                if (a.method == spec->id)
                    for (const auto& [name, value] : values)
                        a.parameters[name].value = value;
    return copy;
}

/// The methods of a substance. Null if they give no one base method: then no method runs.
auto ThermoEngine::Impl::boundMethods(const Substance& substance) const -> std::shared_ptr<const model::BoundSubstance>
{
    const auto record = substance.record();
    std::lock_guard<std::mutex> lock(bound_cache->mutex);
    const auto it = bound_cache->substances.find(record.get());
    if (it != bound_cache->substances.end())
        return it->second;
    const auto formula = record->formula;
    const model::BindConventions bind{database.thermoDataSet().convention, &database.methods(), [this, formula] { return elementEntropy(formula); }, physics().R};
    auto bound = model::canBind(*record, &database.methods()) ? model::bindSubstance(withImplementations(record), bind) : nullptr;
    bound_cache->substances[record.get()] = bound;
    bound_cache->records.push_back(record);
    return bound;
}

/// The state of the solvent that the methods of a record need, calculated with the methods of the solvent record.
/// A pressure of 0 is the saturation pressure: it is written to P.
auto ThermoEngine::Impl::solventInputs(const model::BoundSubstance& bound, double T, double& P) const -> std::optional<model::SolventInputs>
{
    if (!bound.needs.solvent)
        return std::nullopt;
    model::SolventInputs in;
    const auto symbol = solvent_in_use;
    if (!database.containsSubstance(symbol) && std::any_of(bound.to_canonical.begin(), bound.to_canonical.end(), [](const auto& s) { return s.needsSolvent(); }))
        throw std::runtime_error("CNV-002: " + bound.record->symbol + " is in molarity, and the database has no solvent " + symbol + ".");
    in.properties = cachedSolvent(T, P, symbol, -1);
    if (bound.needs.dielectric)
        in.electro = cachedElectro(T, P, symbol, -1);
    if (bound.needs.solvent_at_reference)
    {
        const auto& solvent = database.getSubstance(symbol);
        double Pr = solvent.referenceP();
        const double Tr = solvent.referenceT();
        in.properties_at_reference = cachedSolvent(Tr, Pr, symbol, -1);
        if (bound.needs.ideal_gas_water)
        {
            in.water = cachedSubstance(T, P, symbol);
            in.ideal_gas_water = waterIdealGasProperties(T, P);
            in.water_at_reference = cachedSubstance(Tr, Pr, symbol);
            in.ideal_gas_water_at_reference = waterIdealGasProperties(Tr, Pr);
        }
    }
    return in;
}

/// The methods of a water record.
auto ThermoEngine::Impl::boundSolvent(const Substance& substance) const -> std::shared_ptr<const model::BoundSolvent>
{
    const auto record = substance.record();
    std::lock_guard<std::mutex> lock(bound_cache->mutex);
    const auto it = bound_cache->solvents.find(record.get());
    if (it != bound_cache->solvents.end())
        return it->second;
    auto bound = model::bindSolvent(withImplementations(record));
    bound_cache->solvents[record.get()] = bound;
    bound_cache->records.push_back(record);
    return bound;
}

auto ThermoEngine::Impl::substanceOptions() const -> model::SubstanceOptions
{
    if (gasStandardState())
        return {false, true, physics().R};
    return {preferences.apply_pressure_correction_to_gas_props, preferences.cancel_fugacity_coefficient_in_gas_props, physics().R};
}

auto ThermoEngine::Impl::gasStandardState() -> bool&
{
    thread_local bool on = false;
    return on;
}

auto ThermoEngine::Impl::standardStateOfGas(double T, const std::string& symbol) const -> ThermoPropertiesSubstance
{
    const GasStandardStateScope scope;
    double p0 = database.getSubstance(symbol).referenceP();
    auto tps = cachedSubstance(T, p0, symbol);
    for (auto* field : {&tps.gibbs_energy, &tps.enthalpy, &tps.entropy, &tps.heat_capacity_cp, &tps.heat_capacity_cv,
                        &tps.internal_energy, &tps.helmholtz_energy})
        field->ddp = 0.0;
    tps.volume.val = tps.volume.ddt = tps.volume.ddp = 0.0;  // dG/dP of the standard state
    return tps;
}

/// The result of the executor in the form of the old engine: V in J/bar, and the status of each property
auto ThermoEngine::Impl::toThermoProperties(const model::SubstanceResult& r) -> ThermoPropertiesSubstance
{
    auto one = [](const model::PropertyValue& v, const model::ValueInfo& i, double factor = 1.0) {
        Reaktoro_::ThermoProperty p;
        p.val = v.val * factor;
        p.ddt = v.ddt * factor;
        p.ddp = v.ddp * factor;
        p.err = i.err * factor;
        p.sta = {i.status == model::ValueInfo::Status::NotDefined ? Reaktoro_::Status::notdefined
                 : i.status == model::ValueInfo::Status::Assigned ? Reaktoro_::Status::assigned
                 : i.status == model::ValueInfo::Status::Read ? Reaktoro_::Status::read : Reaktoro_::Status::calculated, render(i.notes)};
        p.info.notes = i.notes;
        return p;
    };
    ThermoPropertiesSubstance tps;
    tps.gibbs_energy = one(r.values.G, r.info.G);
    tps.enthalpy = one(r.values.H, r.info.H);
    tps.entropy = one(r.values.S, r.info.S);
    tps.heat_capacity_cp = one(r.values.Cp, r.info.Cp);
    tps.volume = one(r.values.V, r.info.V, 1e5);  // 1 J/bar = 1e-5 m3
    for (const auto* i : {&r.info.G, &r.info.H, &r.info.S, &r.info.Cp, &r.info.V})
        for (const auto& note : i->notes)
            addNote(tps.info.notes, note);
    return tps;
}

/// The properties that follow from the others (exact derivatives and propagated errors), for the pressure P (Pa) and the temperature T (K):
///   U = H - P V,  A = U - T S,  Cv = Cp - T V alpha^2/beta = Cp - T V_T^2/(-V_P)
/// with V in J/bar (V_T, V_P: the derivatives of V). The derivatives of Cv are those of Cp (the second derivatives of the volume
/// are not available): they are exact when the volume does not depend on T (Cv = Cp). Cv of the solvent is the one of its model.
auto ThermoEngine::Impl::completeThermoProperties(ThermoPropertiesSubstance &tps, double T, double P, bool calculateCv) const -> void
{
    using Reaktoro_::Status;
    const double Pbar = P / bar_to_Pa;
    auto defined = [](const Reaktoro_::ThermoProperty& x) { return x.sta.first != Status::notdefined; };

    auto &H = tps.enthalpy, &V = tps.volume, &S = tps.entropy, &U = tps.internal_energy, &A = tps.helmholtz_energy;
    if (defined(H) && defined(V))
    {
        const double uv = H.val() - Pbar*V.val(), ut = H.ddt() - Pbar*V.ddt(), up = H.ddp() - V.val()/bar_to_Pa - Pbar*V.ddp();
        const auto sta = U.sta;
        U.propagateFrom(H, V);
        U.setError({{1.0, H.err}, {Pbar, V.err}});
        U.val = uv; U.ddt = ut; U.ddp = up;
        if (sta.first == Status::notdefined) U.sta = {Status::calculated, std::string("")};
    }
    if (defined(U) && defined(S))
    {
        const double av = U.val() - T*S.val(), at = U.ddt() - S.val() - T*S.ddt(), ap = U.ddp() - T*S.ddp();
        A.propagateFrom(U, S);
        A.setError({{1.0, U.err}, {T, S.err}});
        A.val = av; A.ddt = at; A.ddp = ap;
    }
    auto &Cp = tps.heat_capacity_cp, &Cv = tps.heat_capacity_cv;
    if (calculateCv && defined(Cp) && defined(V))
    {
        double diff = 0.0;                                 // Cp - Cv
        if (V.ddp() < 0.0 && V.ddt() != 0.0)
            diff = 1e-5 * T * V.ddt()*V.ddt() / (-V.ddp());
        Cv.propagateFrom(Cp, V);
        Cv.setError({{1.0, Cp.err}});
        Cv.val = Cp.val() - diff; Cv.ddt = Cp.ddt(); Cv.ddp = Cp.ddp();
    }
}

auto ThermoEngine::Impl::comesFromReaction(const Substance &substance) const -> bool
{
    const auto record = substance.record();
    bool fromReaction = substance.thermoCalculationType() == SubstanceThermoCalculationType::type::REACDC ||
                        record->preferred_property_source == model::PropertySource::Reaction || record->methods.empty();
    // no base method: only corrections, which work on what the reaction gives
    if (!record->defining_reaction.empty() && !record->methods.empty() && !hasBaseMethod(*record))
        fromReaction = true;

    // the source can replace the rule, if the record has what that source needs
    const auto source = sourceOf(substance_sources, record->symbol, record->preferred_property_source);
    if (source == model::PropertySource::Reaction && !record->defining_reaction.empty())
        fromReaction = true;
    else if (source == model::PropertySource::Direct && hasBaseMethod(*record))
        fromReaction = false;
    return fromReaction;
}

auto ThermoEngine::Impl::kindOf(const Substance &substance) const -> SubstanceKind
{
    const auto record = substance.record();
    SubstanceKind kind;
    kind.isHydrogen = model::isZeroHydrogenIon(*record, database.thermoDataSet().convention);
    kind.isElectron = model::isHydrogenElectrode(*record, database.thermoDataSet().convention);
    kind.isH2Ovapor = compat::isWaterVapour(*record);
    kind.isH2OSolvent = record->class_ == model::SubstanceClass::WaterSolvent;
    kind.isReacDC = comesFromReaction(substance);
    kind.state = model::solventStateOf(*record);
    return kind;
}

auto ThermoEngine::Impl::hydrogenGas() const -> std::string
{
    std::lock_guard<std::mutex> lock(bound_cache->mutex);
    if (!bound_cache->hydrogen_gas)
    {
        std::string found;
        for (const auto& [symbol, substance] : database.mapSubstances())
            if (model::isHydrogenGas(*substance.record()) && (found.empty() || symbol == "H2(g)"))
                found = symbol;
        bound_cache->hydrogen_gas = found;
    }
    return *bound_cache->hydrogen_gas;
}

auto ThermoEngine::Impl::hydrogenElectrode(double T, double P, const std::string& gas, std::shared_ptr<const Route>* gasRoute) const -> ThermoPropertiesSubstance
{
    double p0 = database.getSubstance(gas).record()->reference_conditions.P;   // p° of the gas
    const auto h2 = cachedSubstance(T, p0, gas);
    if (gasRoute)
        *gasRoute = h2.info.route;
    const auto half = [](Reaktoro_::ThermoProperty x) {
        x.val *= 0.5;
        x.ddt *= 0.5;
        x.ddp = 0.0;
        x.err *= 0.5;
        return x;
    };
    ThermoPropertiesSubstance tps;
    tps.gibbs_energy = half(h2.gibbs_energy);
    tps.enthalpy = half(h2.enthalpy);
    tps.entropy = half(h2.entropy);
    tps.heat_capacity_cp = half(h2.heat_capacity_cp);
    tps.heat_capacity_cv = half(h2.heat_capacity_cp);   // V = 0: Cv = Cp
    tps.volume = 0.0;
    tps.internal_energy = tps.enthalpy;                  // U = H - P V
    tps.helmholtz_energy = tps.gibbs_energy;             // A = U - T S = G
    (void)P;
    return tps;
}

auto ThermoEngine::Impl::thermoPropertiesSubstance(double T, double &P, std::string substance) const -> ThermoPropertiesSubstance
{
    return thermoPropertiesSubstance(T, P, database.getSubstance(substance));
}

/// The properties in the canonical convention, with their route (decision 0030). toOutput gives them in the convention that the user
/// asks for; reactions use these.
auto ThermoEngine::Impl::thermoPropertiesSubstance(double T, double &P, const Substance &substance) const -> ThermoPropertiesSubstance
{
    auto route = std::make_shared<Route>();
    route->symbol = substance.symbol();
    route->kind = "substance";
    route->T = T;
    const auto finish = [&](ThermoPropertiesSubstance& result) {
        route->P = P;
        stampRoute(result, route);
    };
    const SubstanceKind kind = kindOf(substance);
    ThermoPropertiesSubstance tps;

    if (kind.isHydrogen)
    {
        tps.volume = 0.0;
        tps.entropy = 0.0;
        tps.enthalpy = 0.0;
        tps.gibbs_energy = 0.0;
        tps.internal_energy = 0.0;
        tps.heat_capacity_cp = 0.0;
        tps.heat_capacity_cv = 0.0;
        tps.helmholtz_energy = 0.0;
        route->by = "hydrogen_ion";
        finish(tps);
        return tps;
    }

    // the electron of the hydrogen electrode; without H2(g), the values of its record (CNV-011)
    const std::string gas = kind.isElectron ? hydrogenGas() : std::string();
    if (kind.isElectron && gas.empty() && substance.record()->standard_state_properties.empty() && substance.record()->methods.empty())
        throw std::runtime_error("CNV-011: the electron " + substance.symbol() + " is from the standard hydrogen electrode, 1/2 G(H2, g) - G(H+), and the database has "
                                 "no H2(g); its record has no values either. Add H2(g) to the database, or values to the record with energy_reference: {ions: none}.");
    if (!gas.empty())
    {
        std::shared_ptr<const Route> gasRoute;
        tps = hydrogenElectrode(T, P, gas, &gasRoute);
        route->by = "hydrogen_electrode";
        route->contribution = routeValues(tps);
        route->needs.push_back({"reactant", 0.5, gasRoute});
        finish(tps);
        return tps;
    }

    const bool isWater = kind.isH2OSolvent || kind.isH2Ovapor;

    // without a reaction, a substance that should have one has its reference properties
    if (kind.isReacDC && !substance.reactionSymbol().empty())
    {
        route->by = "reaction";
        tps = reacDCthermoProperties(T, P, substance, *route);
        completeThermoProperties(tps, T, P, !isWater);
    }
    else
    {
        bool water_g_contains_rt_ln_p = false; // true if G of the water model has the term RT ln(P/1 bar)

        if (kind.isReacDC)
        {
            tps = canonicalReference(substance);
            route->by = "reference";
            route->contribution = routeValues(tps);
        }
        else if (isWater)
        {
            const auto solvent = boundSolvent(substance);
            if (solvent->equation_of_state)
            {
                tps = solvent->equation_of_state->substanceProperties(T, P, kind.state, model::toString(waterAnchorOf(*substance.record())));
                water_g_contains_rt_ln_p = solvent->equation_of_state->gibbsEnergyContainsRTlnP();
                route->by = "methods";
                route->methods = waterMethods(*substance.record(), T, P);
                for (auto& m : route->methods)
                    if (const auto* spec = model::MethodCatalog::instance().find(m.method, model::OperatesOn::Substance); spec && spec->contributes_to.base)
                    {
                        m.contribution = routeValues(tps);  // the equation of state gives all
                        break;
                    }
            }
            else if (solvent->reference_values)
            {
                tps = toThermoProperties(model::executeSubstance(*solvent->reference_values, T, P, substanceOptions()));
                route->by = "reference";
                route->contribution = routeValues(tps);
                if (kind.isH2OSolvent && declaredConvention(*substance.record()).energy_reference.water == model::WaterReference::SteamTables)
                {
                    const auto before = routeValues(tps);
                    steamTablesShift(tps, T, 1.0, waterTripleOf(substance));
                    route->conversions.push_back({"convention", "steam_tables to " + model::toString(waterAnchorOf(*substance.record())), routeValues(tps) - before});
                }
            }
        }
        else if (const auto bound = boundMethods(substance))
        {
            // P = 0 is the saturation pressure of water for every record: a record that does not use water takes it here
            // (one that does gets it from the water, in solventInputs), and writes it to P like the water does
            if (P == 0.0 && !bound->needs.solvent)
                P = saturationPressure(T);
            const auto solvent = solventInputs(*bound, T, P);
            std::vector<model::MethodStep> steps;
            tps = toThermoProperties(model::executeSubstance(*bound, T, P, substanceOptions(), &steps, solvent ? &*solvent : nullptr));
            route->by = "methods";
            addMethodSteps(*route, *bound, steps);
            if (bound->needs.solvent)
                route->needs.push_back(solventNeed(solvent ? &*solvent : nullptr, T, P));
        }

        // With the fugacity coefficient kept (switch false), G of steam is G(T, 1 bar) + RT ln(phi) like the other fluids: RT ln(P) that the
        // HGK equation of state contains in G is removed (H and S are not changed)
        if (water_g_contains_rt_ln_p && kind.isH2Ovapor && !kind.isH2OSolvent && !preferences.apply_pressure_correction_to_gas_props && !preferences.cancel_fugacity_coefficient_in_gas_props &&
            substance.aggregateState() == AggregateState::type::GAS && P > 0.0)
        {
            const double Pb = P / bar_to_Pa;
            const double R = physics().R;
            tps.gibbs_energy.val -= R * T * std::log(Pb);
            tps.gibbs_energy.ddt -= R * std::log(Pb);
            tps.gibbs_energy.ddp -= R * T / P;
            route->conversions.push_back({"gas_options", "apply_pressure_correction_to_gas_props", RouteValues{-R * T * std::log(Pb), 0.0, 0.0, 0.0, 0.0}});
        }

        // the properties that follow from the others (U, A, Cv), in the convention of the models
        completeThermoProperties(tps, T, P, !isWater);
    }

    // check properties
    const auto beforeFallback = routeValues(tps);
    tps = fallbackThermoPropertiesSubstance(tps, substance);
    if (const auto change = routeValues(tps) - beforeFallback; !change.isZero())
        route->conversions.push_back({"fallback", "fallback_to_reference_properties", change});
    if (kind.isElectron)
        markOutsideRange(tps, Note{Note::Kind::Source, Note::Severity::Soft, "", "The electron from its record: the database has no H2(g) for the hydrogen electrode (ions: hydrogen_ion)", {}, {}});

    finish(tps);
    return tps;
}

/// The methods of a route from the steps of the executor: the contribution of each, and the conversion of its convention to the
/// canonical one (a row of conversions)
auto ThermoEngine::Impl::addMethodSteps(Route& route, const model::BoundSubstance& bound, const std::vector<model::MethodStep>& steps) const -> void
{
    route.methods.reserve(route.methods.size() + steps.size());
    for (std::size_t i = 0; i < steps.size() && i < bound.order.size(); ++i)
    {
        const auto& spec = bound.order[i]->spec();
        RouteMethod m;
        m.method = spec.id;
        for (const auto& a : bound.record->methods)
            if (a.method == spec.id)
            {
                m.implementation = a.implementation;
                break;
            }
        if (const auto chosen = preferences.method_implementation.find(spec.id); chosen != preferences.method_implementation.end())
            m.implementation = chosen->second;
        m.contribution = steps[i].contribution;
        m.terms = steps[i].outputs.terms;
        m.variables = steps[i].outputs.variables;
        route.methods.push_back(std::move(m));
        if (steps[i].converted)
            route.conversions.push_back({"convention", spec.id + " to canonical", steps[i].conversion});
    }
}

auto ThermoEngine::Impl::fallbackThermoPropertiesSubstance(ThermoPropertiesSubstance tps, Substance subst) const -> ThermoPropertiesSubstance
{
    auto tpref = canonicalReference(subst);
    // leave volume as is in substance record if no function to calculate it exists
    if (preferences.fallback_to_reference_properties)
    {
        if (tps.volume.sta.first == Reaktoro_::Status::notdefined)
            tps.volume = tpref.volume;
        if (tps.gibbs_energy.sta.first == Reaktoro_::Status::notdefined)
            tps.gibbs_energy = tpref.gibbs_energy;
        if (tps.enthalpy.sta.first == Reaktoro_::Status::notdefined)
            tps.enthalpy = tpref.enthalpy;
        if (tps.entropy.sta.first == Reaktoro_::Status::notdefined)
            tps.entropy = tpref.entropy;
        if (tps.heat_capacity_cp.sta.first == Reaktoro_::Status::notdefined)
            tps.heat_capacity_cp = tpref.heat_capacity_cp;
        if (tps.heat_capacity_cv.sta.first == Reaktoro_::Status::notdefined)
            tps.heat_capacity_cv = tpref.heat_capacity_cv;
        if (tps.internal_energy.sta.first == Reaktoro_::Status::notdefined)
            tps.internal_energy = tpref.internal_energy;
        if (tps.helmholtz_energy.sta.first == Reaktoro_::Status::notdefined)
            tps.helmholtz_energy = tpref.helmholtz_energy;
    }
    return tps;
}

auto ThermoEngine::Impl::electroPropertiesSolvent(double T, double &P, std::string solvent, int state) const -> ElectroPropertiesSolvent
{
    return electroPropertiesSolvent(T, P, database.getSubstance(solvent), state);
}

auto ThermoEngine::Impl::electroPropertiesSolvent(double T, double &P, const Substance &solvent, int state) const -> ElectroPropertiesSolvent
{
    const SubstanceKind kind = kindOf(solvent);
    if (state < 0 || state > 1)
        state = kind.state;  // the state of the record
    PropertiesSolvent ps = propertiesSolvent(T, P, solvent, state);
    ElectroPropertiesSolvent eps;

    if (kind.isH2OSolvent)
        if (const auto bound = boundSolvent(solvent); bound->dielectric)
            eps = bound->dielectric->properties(T, P, ps, state);
    return eps;
}

auto ThermoEngine::Impl::propertiesSolvent(double T, double &P, std::string solvent, int state) const -> PropertiesSolvent
{
    return propertiesSolvent(T, P, database.getSubstance(solvent), state);
}

auto ThermoEngine::Impl::propertiesSolvent(double T, double &P, const Substance &solvent, int state) const -> PropertiesSolvent
{
    const SubstanceKind kind = kindOf(solvent);
    if (state < 0 || state > 1)
        state = kind.state;  // the state of the record
    PropertiesSolvent ps;

    if (kind.isH2OSolvent)
        if (const auto bound = boundSolvent(solvent); bound->equation_of_state)
            ps = bound->equation_of_state->properties(T, P, state);
    return ps;
}

auto ThermoEngine::Impl::reactionCarriesPressure(const Reaction& reaction) const -> bool
{
    const auto record = reaction.record();
    if (reactionFromReactants(reaction))
        return true;  // its species do
    return model::methodsCarryPressure(*record);
}

auto ThermoEngine::Impl::dataPressure(double T, const Substance& substance) const -> double
{
    double Psat = 0.0;
    if (!database.containsSubstance(solvent_in_use))
        return substance.referenceP();
    if (T < waterCriticalT())
        cachedSolvent(T, Psat, solvent_in_use, -1);
    else
        Psat = waterCriticalP();  // where the saturation curve ends
    const double P = std::max(substance.referenceP(), Psat);
    static const double rho_min = model::builtinModelParameters("DataPressure")->parameters.at("rho_min").value;  // kg/m3
    return rho_min > 0.0 ? pressureAtDensity(T, rho_min, P) : P;
}

auto ThermoEngine::Impl::saturationPressure(double T) const -> double
{
    if (database.containsSubstance(solvent_in_use))
    {
        double P = 0.0;
        cachedSolvent(T, P, solvent_in_use, -1);  // the water model writes its saturation pressure to P
        return P;
    }
    return waterSaturatedPressureBuiltin(T);
}

auto ThermoEngine::Impl::pressureAtDensity(double T, double rho, double P) const -> double
{
    const auto bound = boundSolvent(database.getSubstance(solvent_in_use));
    if (!bound->equation_of_state)
        return P;
    auto density = [&](double p) { return static_cast<double>(bound->equation_of_state->properties(T, p, 0).density.val); };  // p is a copy: a model writes P
    // Below Tcr P is the saturation pressure: dense enough as long as the saturated liquid is. Above Tcr P is the critical
    // pressure, where the density is the critical one: an iteration for the density may not converge there, so it is not asked.
    static const double Dcr = model::builtinModelParameters("WaterSaturation")->parameters.at("Dcr").value;
    if ((T < waterCriticalT() || rho <= Dcr) && density(P) >= rho)
        return P;
    // a Helmholtz model gives P at (T, rho) directly; here rho is in the one-phase region
    if (const auto direct = bound->equation_of_state->pressureAtDensity(T, rho))
        return std::max(P, *direct);
    // else bisection: the density grows with P in one phase, also where a model switches equations (critical region)
    double low = P, high = 2.0 * P;
    while (density(high) < rho)
    {
        low = high;
        high *= 2.0;
        if (high > 1e11)
            return P;  // the water model does not reach this density
    }
    while (high - low > 1e-10 * high)
    {
        const double middle = 0.5 * (low + high);
        (density(middle) < rho ? low : high) = middle;
    }
    return high;
}

auto ThermoEngine::Impl::hasBaseMethod(const model::SubstanceRecord& record) -> bool
{
    return std::any_of(record.methods.begin(), record.methods.end(), [](const auto& a) {
        const auto* spec = model::MethodCatalog::instance().find(a.method, model::OperatesOn::Substance);
        return spec && spec->contributes_to.base;
    });
}

auto ThermoEngine::Impl::reactionPressureModel(const Reaction& reaction) const -> bool
{
    return reactionFromReactants(reaction) || model::methodsHavePressureModel(*reaction.record());
}

auto ThermoEngine::Impl::chainVolume(const Substance& other, double Tr, double Pr, bool& fromRecord) const -> Reaktoro_::ThermoProperty
{
    const auto own = cachedSubstance(Tr, Pr, other.symbol()).volume;
    const auto recorded = other.thermoReferenceProperties().volume;
    fromRecord = own.sta.first == Reaktoro_::Status::calculated && !kindOf(other).isReacDC && recorded.sta.first != Reaktoro_::Status::notdefined;
    return fromRecord ? recorded : own;
}

auto ThermoEngine::Impl::noVolume(const Substance& substance, double& V0) const -> ChainPressure
{
    // with the fallback to the record, the volume of the record is used as a constant volume, so V, G, U and A stay consistent
    if (preferences.fallback_to_reference_properties)
        if (const auto v = substance.thermoReferenceProperties().volume; v.sta.first != Reaktoro_::Status::notdefined)
        {
            V0 = static_cast<double>(v.val);
            return ChainPressure::RecordVolume;
        }
    return ChainPressure::None;
}

auto ThermoEngine::Impl::chainPressure(const Substance& substance, const Reaction& reaction, double& V0, std::string& missing) const -> ChainPressure
{
    // The own pressure method of the record wins over a constant dV of the reaction (a 25 C number, usually made from the own volume), as its
    // own Cp wins over the reaction for T; a model of the reaction in P (log K in P, a volume model) wins over the own method (V2-MTH-031).
    const bool own = model::hasOwnPressureMethod(*substance.record());
    const bool pressureModel = reactionPressureModel(reaction);
    if (own && pressureModel)
    {
        static std::mutex mutex;
        static std::set<std::string> warned;
        std::lock_guard<std::mutex> lock(mutex);
        if (warned.insert(substance.symbol()).second)
            thfun_logger->warn("Substance {}: its record has a pressure method, but its defining reaction {} has a model of P; V is dG/dP of the "
                               "reaction and the own pressure method is not used (give the pressure in one place only, V2-MTH-031)",
                               substance.symbol(), reaction.symbol());
    }
    // every other species needs a volume at the reference state of the reaction (a gas in its standard state, H+ and e- have 0): the value of
    // its record where the record gives one (the volumes dV was made from; a model such as HKF can give another value at Tr, with other Born
    // functions than those its parameters were fitted with), else the calculated one; a species defined by a reaction takes that of its chain
    const double Tr = reaction.referenceT();
    double sum = 0.0, scale = 0.0;
    const auto reactants = reaction.reactants();
    for (const auto& [symbol, nu] : reactants)
    {
        if (symbol == substance.symbol())
            continue;
        const auto other = database.getSubstance(symbol);
        const auto kind = kindOf(other);
        if (other.aggregateState() == AggregateState::type::GAS || kind.isHydrogen || kind.isElectron)
            continue;
        bool fromRecord = false;
        const auto v = chainVolume(other, Tr, reaction.referenceP(), fromRecord);
        if (v.sta.first == Reaktoro_::Status::notdefined)
        {
            missing = "V of " + symbol;
            if (own && !pressureModel)
                return ChainPressure::Own;
            return noVolume(substance, V0);
        }
        sum += nu * v.val;
        scale += std::abs(nu * static_cast<double>(v.val));
    }
    const auto dV = reaction.thermoReferenceProperties().reaction_volume;  // J/bar
    const double nu = reactants.at(substance.symbol());
    if (own && !pressureModel)
    {
        // the own volume is used; a dV that gives another volume at the reference state is reported (V2-MTH-032)
        const auto ownV = substance.thermoReferenceProperties().volume;
        if (dV.sta.first != Reaktoro_::Status::notdefined && ownV.sta.first != Reaktoro_::Status::notdefined)
        {
            const double fromChain = (static_cast<double>(dV.val) - sum) / nu, ownValue = static_cast<double>(ownV.val);
            if (std::abs(fromChain - ownValue) > 1e-3 * std::max(std::abs(ownValue), 1e-3))
            {
                static std::mutex mutex;
                static std::set<std::string> warned;
                std::lock_guard<std::mutex> lock(mutex);
                if (warned.insert(substance.symbol()).second)
                    thfun_logger->warn("Substance {}: its own volume {} J/bar is used; dV of its reaction {} gives {} J/bar at the reference state (V2-MTH-032)",
                                       substance.symbol(), ownValue, reaction.symbol(), fromChain);
            }
        }
        return ChainPressure::Own;
    }
    if (pressureModel)
        return ChainPressure::Model;
    if (dV.sta.first == Reaktoro_::Status::notdefined)
    {
        missing = "dV of the reaction " + reaction.symbol();
        return noVolume(substance, V0);
    }
    V0 = (static_cast<double>(dV.val) - sum) / nu;
    // dV and the volumes of the records are often float32: a V0 that only remains of rounding (dV made for V = 0) is 0
    scale = std::max(scale, std::abs(static_cast<double>(dV.val)));
    if (std::abs(V0 * nu) <= 1e-6 * scale || std::abs(V0) < 1e-12)
        V0 = 0.0;
    return ChainPressure::ConstantVolume;
}


auto ThermoEngine::Impl::pressureCorrections(const Substance& substance) const -> std::shared_ptr<const model::BoundSubstance>
{
    const auto record = substance.record();
    std::lock_guard<std::mutex> lock(bound_cache->mutex);
    const auto it = bound_cache->corrections.find(record.get());
    if (it != bound_cache->corrections.end())
        return it->second;
    // ConstantVolume starts from the pressure of the data: see reacDCthermoProperties
    auto only = std::make_shared<model::SubstanceRecord>(*withImplementations(record));
    only->methods.erase(std::remove_if(only->methods.begin(), only->methods.end(), [](const auto& a) {
        const auto* spec = model::MethodCatalog::instance().find(a.method, model::OperatesOn::Substance);
        return !spec || spec->contributes_to.base || a.method == "ConstantVolume" || !model::MethodRegistry::instance().hasSubstanceMethod(a.method) ||
               (spec->depends_on != model::Dependence::P && spec->depends_on != model::Dependence::TP);
    }), only->methods.end());
    auto bound = model::bindSubstance(only);
    bound_cache->corrections[record.get()] = bound;
    bound_cache->records.push_back(record);
    return bound;
}

auto ThermoEngine::Impl::valuesOf(const ThermoPropertiesSubstance& tps) -> model::MethodResult
{
    auto one = [](const Reaktoro_::ThermoProperty& p, double factor = 1.0) { return model::PropertyValue{p.val * factor, p.ddt * factor, p.ddp * factor}; };
    model::MethodResult out;
    out.G = one(tps.gibbs_energy);
    out.H = one(tps.enthalpy);
    out.S = one(tps.entropy);
    out.Cp = one(tps.heat_capacity_cp);
    out.V = one(tps.volume, 1e-5);  // J/bar to m3/mol
    return out;
}

auto ThermoEngine::Impl::reacDCthermoProperties(double T, double &P, Substance subst, Route& route) const -> ThermoPropertiesSubstance
{
    ThermoPropertiesSubstance tps;
    ThermoPropertiesReaction tpr;
    const std::string reactionSymbol = subst.reactionSymbol();
    const Reaction reaction = database.getReaction(reactionSymbol);
    std::map<std::string, double> reactants;

    const model::DefiningReactionGuard no_cycle(subst.symbol());

    // A record that gives its own pressure term, and a reaction that does not: all at the pressure of the data of the reaction, then that term. Else all at P.
    // Not the other species at P and then the term: their pressure effect would come into the substance twice.
    // The chain of the volume (owner, 2026-12-01): a complete chain at the reference state with a constant dV gives a constant V0; a model in P
    // with volumes of all other species gives V at T and P; a missing link (no dV, or a species without a volume) gives no effect of P, V = 0.
    // A dV given as 0 is a value. All but Model are at the pressure of the data, then the constant term (if any).
    double V0 = 0.0;
    std::string missing;
    const auto chain = chainPressure(subst, reaction, V0, missing);
    const bool ownTerm = chain == ChainPressure::Own;
    const bool noPressure = chain == ChainPressure::None;
    const bool constantVolume = chain == ChainPressure::ConstantVolume || chain == ChainPressure::RecordVolume;
    const bool fromData = chain != ChainPressure::Model;
    if (fromData && P == 0.0 && T < waterCriticalT())
    {
        if (database.containsSubstance(solvent_in_use))
            cachedSolvent(T, P, solvent_in_use, -1);  // the saturation pressure of the solvent model
        else
            P = saturationPressure(T);
    }
    double Pdata = dataPressure(T, subst);
    double& Pcalc = fromData ? Pdata : P;  // the calculation writes the saturation pressure to P

    tpr = cachedReaction(T, Pcalc, reactionSymbol);

    reactants = reaction.reactants();

    // the properties of the other reactants
    std::vector<std::pair<ThermoPropertiesSubstance, double>> others;
    std::vector<std::string> otherSymbols;
    for (const auto& reactant : reactants)
    {
        if (reactant.first != subst.symbol())
        {
            // a gas in its standard state, as log K has it: not at P (RT ln(P/p0) and RT ln(phi) would come into the substance)
            const bool gas = database.getSubstance(reactant.first).aggregateState() == AggregateState::type::GAS;
            others.push_back({gas ? standardStateOfGas(T, reactant.first) : cachedSubstance(T, Pcalc, reactant.first), reactant.second});
            otherSymbols.push_back(reactant.first);
        }
    }

    const double coeff = reactants[subst.symbol()];

    // the properties of the substance from the properties of the reaction and of the other reactants
    tps = model::substanceFromReaction(T, Pcalc, tpr, others, coeff);
    route.contribution = routeValues(tps);
    route.needs.push_back({"defining_reaction", 1.0, tpr.info.route});
    for (std::size_t i = 0; i < others.size(); ++i)
        route.needs.push_back({"reactant", others[i].second, others[i].first.info.route});
    // the notes of the reaction and of the other reactants, with the path (decision 0029), on the result that is returned
    Notes notes;
    inheritNotes(notes, tpr.info.notes, "the reaction " + reactionSymbol);
    for (std::size_t i = 0; i < others.size(); ++i)
        inheritNotes(notes, others[i].first.info.notes, otherSymbols[i]);
    auto withNotes = [&](ThermoPropertiesSubstance result) {
        for (const auto& note : notes)
            addNote(result.info.notes, note);
        if (!notes.empty())
            for (auto* field : fields(result))
                if (field->sta.first == Reaktoro_::Status::calculated)
                {
                    field->sta.second += render(notes);
                    for (const auto& note : notes)
                        addNote(field->info.notes, note);
                }
        return result;
    };
    if (noPressure)
    {
        const auto before = routeValues(tps);
        for (auto* field : fields(tps))
            field->ddp = 0.0;  // the values of the data do not change with P
        tps.volume = Reaktoro_::ThermoProperty();
        const Note note{Note::Kind::Undefined, Note::Severity::Hard, "",
                        "no volume: " + missing + " is not given, so V = 0 and G does not change with P", {}, {"V"}};
        addNote(tps.info.notes, note);
        tps.volume.info.notes = {note};
        tps.volume.sta.second = render(tps.volume.info.notes, "V");
        // U = H - P V and A = U - T S = G with V = 0
        tps.internal_energy = tps.enthalpy;
        tps.helmholtz_energy = tps.gibbs_energy;
        if (const auto change = routeValues(tps) - before; !change.isZero())
            route.conversions.push_back({"no_volume", "", change});
        return withNotes(tps);
    }
    if (constantVolume)
    {
        // V0 from the chain at the reference state: (dV - sum of the volumes of the other species) / nu, constant
        const auto before = routeValues(tps);
        for (auto* field : fields(tps))
            field->ddp = 0.0;  // the values of the data do not change with P
        ThermoPropertiesSubstance reference;
        reference.volume.val = V0;
        reference.volume.sta = {Reaktoro_::Status::calculated, ""};
        tps = model::constantVolumeCorrection(T, P, tps, reference, Pdata);
        tps.volume.sta = {Reaktoro_::Status::calculated, ""};
        if (const auto change = routeValues(tps) - before; !change.isZero())
            route.conversions.push_back({"constant_volume_from_reaction", "", change});
        return withNotes(tps);
    }
    if (!ownTerm)
        return withNotes(tps);

    if (fromData)
        for (auto* field : fields(tps))
            field->ddp = 0.0;  // the values of the data do not change with P
    const auto beforeFallback = routeValues(tps);
    tps = fallbackThermoPropertiesSubstance(tps, subst);
    if (const auto change = routeValues(tps) - beforeFallback; !change.isZero())
        route.conversions.push_back({"fallback", "fallback_to_reference_properties", change});
    if (hasMethod(subst.record()->methods, "ConstantVolume"))
    {
        const auto before = routeValues(tps);
        tps = model::constantVolumeCorrection(T, P, tps, subst.thermoReferenceProperties(), fromData ? Pdata : subst.referenceP());
        RouteMethod m;
        m.method = "ConstantVolume";
        m.contribution = routeValues(tps) - before;
        route.methods.push_back(std::move(m));
    }
    if (const auto corrections = pressureCorrections(subst); corrections && !corrections->order.empty())
    {
        const auto solvent = solventInputs(*corrections, T, P);
        std::vector<model::MethodStep> steps;
        const auto out = model::executeOn(valuesOf(tps), *corrections, T, P, substanceOptions(), solvent ? &*solvent : nullptr, &steps);
        addMethodSteps(route, *corrections, steps);
        if (corrections->needs.solvent)
            route.needs.push_back(solventNeed(solvent ? &*solvent : nullptr, T, P));
        auto keep = [](Reaktoro_::ThermoProperty& to, const model::PropertyValue& value, double factor = 1.0) {
            to.val = value.val * factor;
            to.ddt = value.ddt * factor;
            to.ddp = value.ddp * factor;
        };
        keep(tps.gibbs_energy, out.G);
        keep(tps.enthalpy, out.H);
        keep(tps.entropy, out.S);
        keep(tps.heat_capacity_cp, out.Cp);
        keep(tps.volume, out.V, 1e5);  // 1 J/bar = 1e-5 m3
        tps.volume.sta = {Reaktoro_::Status::calculated, ""};
    }
    return withNotes(tps);
}

} // namespace ThermoFun
