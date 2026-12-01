// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#ifndef THERMOFUN_METHODS_METHODCATALOG_H
#define THERMOFUN_METHODS_METHODCATALOG_H

#include <optional>
#include <string>
#include <vector>

#include <ThermoFun/Methods/MethodSpec.h>
#include <ThermoFun/Model/MethodApplication.h>

namespace ThermoFun::model {

/// The specifications of all built-in methods. Data only: it has no code of the methods.
class MethodCatalog
{
public:
    /// The one catalog of the library.
    static auto instance() -> const MethodCatalog&;

    /// All specifications, the substance methods first.
    auto specs() const -> const std::vector<MethodSpec>&;

    /// The method with this id or alias, or nullptr. Give operatesOn if the name may mean a substance or a reaction method.
    auto find(const std::string& idOrAlias, std::optional<OperatesOn> operatesOn = std::nullopt) const -> const MethodSpec*;

    /// The id nearest to a name that is not known, for "did you mean", or "" if no id is near.
    auto suggest(const std::string& unknown) const -> std::string;

private:
    MethodCatalog();
    std::vector<MethodSpec> specs_;
};

/// Whether a method of a reaction reads the reference values of the record (log K, dG, dH, dS) by the rule of logKReading:
/// LogKConstant, LogKZeroEntropy, LogKVantHoff and LogKConstantCp always; LogKPolynomial (LogKNordstromMunoz88) only without
/// a0 to a6, when it makes its terms from dCp and the reference values.
auto readsReferenceValues(const MethodApplication& application) -> bool;

struct ReactionRecord;
struct SubstanceRecord;

/// True if the methods of the record carry the effect of P: a log K table in T and P, a model of log K in P, or a volume
/// method with a volume of reaction. Then a substance defined by the reaction takes its V from the reaction (dG/dP), not from its own record.
auto methodsCarryPressure(const ReactionRecord& record) -> bool;

/// True if the methods of a reaction record have a model of P: a log K table in T and P, a base method in P, or a volume method other than
/// ReactionConstantVolume. A constant dV (with ReactionConstantVolume) is not a model: the own volume of a substance defined by it wins over it.
auto methodsHavePressureModel(const ReactionRecord& record) -> bool;

/// True if the record of a substance has its own pressure term: a method in P that is not a base method (ConstantVolume, ...)
auto hasOwnPressureMethod(const SubstanceRecord& record) -> bool;

} // namespace ThermoFun::model

#endif
