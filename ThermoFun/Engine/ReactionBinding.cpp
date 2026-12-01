// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#include "ReactionBinding.h"

#include <algorithm>

#include <ThermoFun/Methods/MethodCatalog.h>
#include <ThermoFun/Methods/MethodRegistry.h>
#include <ThermoFun/Methods/Symbolic/SymbolicMethod.h>

namespace ThermoFun::model {

auto canBindReaction(const ReactionRecord& record, const std::map<std::string, MethodDefinition>* definitions) -> bool
{
    int bases = 0;
    for (const auto& a : record.methods)
    {
        if (definitions && !MethodCatalog::instance().find(a.method, OperatesOn::Reaction))
            if (const auto it = definitions->find(a.method); it != definitions->end() && isSymbolicReactionDefinition(it->second))
            {
                ++bases;
                continue;
            }
        const auto* spec = MethodCatalog::instance().find(a.method, OperatesOn::Reaction);
        if (!spec || !MethodRegistry::instance().hasReactionMethod(a.method))
            return false;
        bases += spec->reaction_contributes_to.base;
    }
    return bases == 1;
}

auto bindReaction(std::shared_ptr<const ReactionRecord> record, const std::map<std::string, MethodDefinition>* definitions, double R) -> std::shared_ptr<const BoundReaction>
{
    auto bound = std::make_shared<BoundReaction>();
    const auto& registry = MethodRegistry::instance();
    for (const auto& a : record->methods)
    {
        const bool symbolic = definitions && !MethodCatalog::instance().find(a.method, OperatesOn::Reaction) && definitions->count(a.method);
        auto method = symbolic ? symbolicReactionMethod(definitions->at(a.method), a, *record, R) : registry.createReaction(a, *record, R);
        if (method->spec().reaction_contributes_to.base)
            bound->base = method;
        else
            bound->volume = method;
        bound->needs_solvent = bound->needs_solvent || method->spec().needs.solvent;
    }
    bound->record = std::move(record);
    return bound;
}

auto volumeUnused(const BoundReaction& bound, const ThermoPropertiesReaction& tpr) -> bool
{
    const auto& V = tpr.reaction_volume;
    // a second method that does not give dV (ReactionCpPolynomial) does not use the volume either
    const bool used = bound.volume && bound.volume->spec().reaction_contributes_to.dV != Contribution::None;
    return !used && V.sta.first != Reaktoro_::Status::notdefined && V.val != 0.0 && tpr.reaction_gibbs_energy.ddp == 0.0;
}

auto methodsCarryPressure(const ReactionRecord& record) -> bool
{
    // a table of log K in T and P has the effect of P in it
    for (const auto& a : record.methods)
        if (a.method == "LogKTable" && a.table && a.table->pressures.size() >= 2)
            if (const auto it = a.table->values.find("logK"); it != a.table->values.end() && it->second.size() == a.table->temperatures.size() * a.table->pressures.size())
                return true;
    const auto volume = record.reaction_properties.find(ReactionPropertyName::dV);
    const bool hasVolume = volume != record.reaction_properties.end() && volume->second.value != 0.0;
    for (const auto& a : record.methods)
    {
        const auto* spec = MethodCatalog::instance().find(a.method, OperatesOn::Reaction);
        if (!spec || (spec->depends_on != Dependence::P && spec->depends_on != Dependence::TP))
            continue;
        // a model of log K has P in it; a method of the volume works on the reference volume of the reaction
        if (spec->reaction_contributes_to.base || hasVolume)
            return true;
    }
    return false;
}

auto hasOwnPressureMethod(const SubstanceRecord& record) -> bool
{
    return std::any_of(record.methods.begin(), record.methods.end(), [](const auto& a) {
        const auto* spec = MethodCatalog::instance().find(a.method, OperatesOn::Substance);
        return spec && !spec->contributes_to.base && (spec->depends_on == Dependence::P || spec->depends_on == Dependence::TP);
    });
}

auto executeReaction(const BoundReaction& bound, double T, double P, const PropertiesSolvent* solvent) -> ThermoPropertiesReaction
{
    auto tpr = bound.base->calculate(T, P, ThermoPropertiesReaction{}, solvent);
    if (bound.volume)
        tpr = bound.volume->calculate(T, P, tpr, solvent);
    return tpr;
}

auto reactionParameterDerivative(const BoundReaction& bound, const std::string& method, const std::string& parameter, double T, double P, const PropertiesSolvent* solvent) -> ThermoPropertiesReaction
{
    auto seedOf = [&](const ReactionMethod& m) { return method.empty() || method == m.spec().id ? parameter : std::string(); };
    auto derivative = bound.base->parameterDerivative(seedOf(*bound.base), T, P, ThermoPropertiesReaction{}, solvent);
    const auto values = bound.base->calculate(T, P, ThermoPropertiesReaction{}, solvent);
    if (bound.volume)
    {
        // the second method works on the values of the base method, with their derivatives in ddt
        auto incoming = values;
        auto carry = [](Reaktoro_::ThermoProperty& to, const Reaktoro_::ThermoProperty& d) { to.ddt = d.val; to.ddp = 0.0; };
        carry(incoming.log_equilibrium_constant, derivative.log_equilibrium_constant);
        carry(incoming.ln_equilibrium_constant, derivative.ln_equilibrium_constant);
        carry(incoming.reaction_gibbs_energy, derivative.reaction_gibbs_energy);
        carry(incoming.reaction_enthalpy, derivative.reaction_enthalpy);
        carry(incoming.reaction_entropy, derivative.reaction_entropy);
        carry(incoming.reaction_heat_capacity_cp, derivative.reaction_heat_capacity_cp);
        carry(incoming.reaction_volume, derivative.reaction_volume);
        derivative = bound.volume->parameterDerivative(seedOf(*bound.volume), T, P, incoming, solvent);
    }
    if (volumeUnused(bound, values))
    {
        // as the values: V is not defined, and U = H - P V, A = U - T S (when calculated) lose the term of the volume
        const double Pbar = P / 1e5;
        if (values.reaction_internal_energy.sta.first != Reaktoro_::Status::notdefined)
            derivative.reaction_internal_energy.val += Pbar * derivative.reaction_volume.val;
        if (values.reaction_helmholtz_energy.sta.first != Reaktoro_::Status::notdefined)
            derivative.reaction_helmholtz_energy.val += Pbar * derivative.reaction_volume.val;
        derivative.reaction_volume.val = 0.0;
    }
    return derivative;
}

} // namespace ThermoFun::model
