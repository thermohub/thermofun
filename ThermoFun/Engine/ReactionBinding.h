// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#ifndef THERMOFUN_ENGINE_REACTIONBINDING_H
#define THERMOFUN_ENGINE_REACTIONBINDING_H

#include <map>
#include <ThermoFun/Model/MethodDefinition.h>
#include <memory>
#include <string>

#include <ThermoFun/Methods/Reactions/ReactionMethods.h>
#include <ThermoFun/Model/ReactionRecord.h>
#include <ThermoFun/Model/SubstanceRecord.h>

namespace ThermoFun::model {

/// The methods of a reaction, ready to run. Immutable.
struct BoundReaction
{
    std::shared_ptr<const ReactionRecord> record;
    std::shared_ptr<const ReactionMethod> base;    ///< log K, or the constant properties
    std::shared_ptr<const ReactionMethod> volume;  ///< null: no correction for the pressure
    bool needs_solvent = false;
};

/// True if the properties of the record come from its methods, every method has code, and one of them is a base method.
auto canBindReaction(const ReactionRecord& record, const std::map<std::string, MethodDefinition>* definitions = nullptr) -> bool;

/// Make the methods of a reaction.
/// R: the gas constant of the calculation (engine option physical_constants)
auto bindReaction(std::shared_ptr<const ReactionRecord> record, const std::map<std::string, MethodDefinition>* definitions = nullptr, double R = R_CONSTANT) -> std::shared_ptr<const BoundReaction>;

/// True if the base method copies a volume of the record that no method uses: no volume method, G does not change with P,
/// and V is given and not 0. Then V is not defined, and U and A have no P V term (V2-MTH-030). tpr: the result of the base method.
auto volumeUnused(const BoundReaction& bound, const ThermoPropertiesReaction& tpr) -> bool;

/// True if the methods of the record carry the effect of P: a log K table in T and P, a model of log K in P, or a volume
/// method with a volume of reaction. Then a substance defined by the reaction takes its V from the reaction (dG/dP), not from its own record.
auto methodsCarryPressure(const ReactionRecord& record) -> bool;

/// True if the record of a substance has its own pressure term: a method in P that is not a base method (ConstantVolume, ...)
auto hasOwnPressureMethod(const SubstanceRecord& record) -> bool;

/// The properties of a bound reaction at T (K) and P (Pa). solvent: if the methods need it.
auto executeReaction(const BoundReaction& bound, double T, double P, const PropertiesSolvent* solvent) -> ThermoPropertiesReaction;

/// The derivatives of the properties of a bound reaction by one parameter: each val is a derivative, V in J/bar per unit. method: the method of the parameter,
/// empty for a reference value (logK, dG, dH, dS, dCp, dV), which every method reads.
auto reactionParameterDerivative(const BoundReaction& bound, const std::string& method, const std::string& parameter, double T, double P, const PropertiesSolvent* solvent) -> ThermoPropertiesReaction;

} // namespace ThermoFun::model

#endif
