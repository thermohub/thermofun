// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#include "MethodRegistry.h"

#include <algorithm>

#include <cmath>
#include <initializer_list>
#include <type_traits>
#include <vector>

#include <ThermoFun/Common/Exception.h>
#include <ThermoFun/Methods/Fluids/FluidMethods.h>
#include <ThermoFun/Methods/Water/WaterHGK-JNgems.h>
#include <ThermoFun/Model/BuiltinParameterSets.h>
#include <ThermoFun/Methods/Minerals/CpPolynomial.h>
#include <ThermoFun/Methods/MethodCatalog.h>
#include <ThermoFun/Methods/Minerals/MineralMethods.h>
#include <ThermoFun/Methods/Minerals/ReferenceMethods.h>
#include <ThermoFun/Conventions/HydrogenIon.h>
#include <ThermoFun/Methods/Solutes/SoluteMethods.h>
#include <ThermoFun/Methods/Water/WaterMethods.h>

namespace ThermoFun::model {

namespace {

/// The names of the parameters of a method, in the order of the catalog. alpha0 and kappa0 of a mineral are apart: its formulas get them on their own.
/// The application with the built-in constants of its method, for each value that it does not give itself. An implementation can have its own.
auto withModelParameters(MethodApplication application) -> MethodApplication
{
    std::string implementation = application.implementation;
    if (implementation.empty())
        if (const auto* spec = MethodCatalog::instance().find(application.method); spec && !spec->implementations.empty())
            implementation = spec->implementations.front();
    if (const auto* set = builtinModelParameters(application.method, implementation))
    {
        // a constant the record gives must belong to this implementation, or nothing would read it
        auto values = set->parameters;
        if (implementation == "reaktoro" && (application.method == "WaterHGK84" || application.method == "WaterIAPWS95"))
        {
            const auto& saturation = builtinModelParameters("WaterSaturation")->parameters;
            values.insert(saturation.begin(), saturation.end());
        }
        if (const auto* spec = MethodCatalog::instance().find(application.method))
            for (const auto& p : spec->parameters)
                if (p.model_parameter && application.parameters.count(p.name) && !values.count(p.name))
                    funError("Cannot make the method " + application.method, "The constant " + p.name + " does not belong to the implementation " + implementation + ".", __LINE__, __FILE__);
        application.parameters.insert(values.begin(), values.end());
    }
    return application;
}

} // namespace

auto withBuiltinModelParameters(const MethodApplication& application) -> MethodApplication
{
    return withModelParameters(application);
}

namespace {

auto catalogNames(const char* id, bool withModuli = true) -> std::vector<std::string>
{
    std::vector<std::string> names;
    for (const auto& p : MethodCatalog::instance().find(id, OperatesOn::Substance)->parameters)
        if (!p.model_parameter && (withModuli || (p.name != "alpha0" && p.name != "kappa0")))
            names.push_back(p.name);
    return names;
}

/// The values of the constants of a method, in the order of the catalog.
auto modelParametersOf(const MethodApplication& application, OperatesOn on = OperatesOn::Substance) -> std::vector<double>
{
    std::vector<double> values;
    for (const auto& p : MethodCatalog::instance().find(application.method, on)->parameters)
        if (p.model_parameter)
        {
            const auto it = application.parameters.find(p.name);
            if (it == application.parameters.end())
                funError("Cannot make the method " + application.method, "It has no value of " + p.name + ".", __LINE__, __FILE__);
            values.push_back(it->second.value);
        }
    return values;
}

} // namespace

MethodRegistry::MethodRegistry()
{
    using A = const MethodApplication&;
    using R = const SubstanceRecord&;
    add("ConstantProperties", "", [](A, R) { return constantPropertiesMethod(); });
    add("ConstantCp", "", [](A, R) { return constantCpMethod(); });
    add("CpPolynomial", "", [](A a, R r) { return cpPolynomialMethod(a, r.symbol); });
    add("ConstantVolume", "", [](A, R) { return constantVolumeMethod(); });
    add("IdealGas", "", [](A, R) { return idealGasMethod(); });

    // a correction of a mineral: the coefficients of the names; none if the record gives none of them. "": an unused place
    // LandauHP98, MurnaghanHP98 and BirchMurnaghan47 also have the implementations consistent (the default) and gems
    auto mineral = [this](const char* id, std::vector<std::string> names) {
      const bool two = std::string(id) == "LandauHP98" || std::string(id) == "MurnaghanHP98" || std::string(id) == "BirchMurnaghan47";
      for (const char* implementation : two ? std::vector<const char*>{"", "consistent", "gems"} : std::vector<const char*>{""})
        add(id, implementation, [id, names, gems = std::string(implementation) == "gems"](A a, R r) -> std::shared_ptr<const SubstanceMethod> {
            std::vector<double> values;
            bool any = false;
            for (const auto& n : names)
            {
                const auto it = a.parameters.find(n);
                any = any || it != a.parameters.end();
                values.push_back(it == a.parameters.end() ? 0.0 : it->second.value);
            }
            auto value = [&](const char* n) { const auto it = a.parameters.find(n); return it == a.parameters.end() ? 0.0 : it->second.value; };
            return mineralMethod(id, any ? values : std::vector<double>{}, value("alpha0"), value("kappa0"), r.applicability, any ? names : std::vector<std::string>{}, gems);
        });
    };
    mineral("LandauHP98", catalogNames("LandauHP98", false));
    mineral("LandauHP11", catalogNames("LandauHP11", false));
    mineral("MurnaghanHP98", catalogNames("MurnaghanHP98", false));
    mineral("TaitHP11", catalogNames("TaitHP11", false));
    mineral("VolumeBerman88", catalogNames("VolumeBerman88", false));
    mineral("VolumeDorogokupets88", catalogNames("VolumeDorogokupets88", false));
    mineral("BirchMurnaghan47", {"a1", "a2", "a3", "", "", "kt00", "dkdt", "kp", "kpp"});  // the formula has two unused places
    mineral("CpExtendedUNIQUAC", catalogNames("CpExtendedUNIQUAC", false));
    add("NASA9", "", [](A a, R) { return nasa9Method(a); });
    add("TPTable", "", [](A a, R) { return tpTableMethod(a); });

    // the reactions: the coefficients of the names in the units of the formulas; none if the record gives none of them
    using Names = std::initializer_list<std::pair<const char*, double>>;
    auto coefficients = [](A a, Names names) {
        std::vector<real> values;
        bool any = false;
        for (const auto& [n, factor] : names)
        {
            const auto it = a.parameters.find(n);
            any = any || it != a.parameters.end();
            values.push_back(it == a.parameters.end() ? 0.0 : it->second.value * factor);
        }
        return any ? values : std::vector<real>{};
    };
    using RR = const ReactionRecord&;
    auto reactionInputs = [coefficients](A a, RR r, double R, Names names) {
        ReactionInputs in;
        in.R = R;
        in.Tr = r.reference_conditions.T;
        in.Pr = r.reference_conditions.P;
        auto load = [&](ReactionPropertyName name, Reaktoro_::ThermoProperty& to, double factor = 1.0) {
            const auto it = r.reaction_properties.find(name);
            if (it == r.reaction_properties.end())
                return;
            to.val = it->second.value * factor;
            to.sta = {Reaktoro_::Status::read, ""};
            if (it->second.uncertainty)
                to.err = it->second.uncertainty->standard * factor;
        };
        auto& ref = in.reference;
        load(ReactionPropertyName::logK, ref.log_equilibrium_constant);
        load(ReactionPropertyName::dG, ref.reaction_gibbs_energy);
        load(ReactionPropertyName::dH, ref.reaction_enthalpy);
        load(ReactionPropertyName::dS, ref.reaction_entropy);
        load(ReactionPropertyName::dCp, ref.reaction_heat_capacity_cp);
        load(ReactionPropertyName::dV, ref.reaction_volume, 1e5);  // J/bar
        in.coefficients = coefficients(a, names);
        for (const auto& [n, factor] : names)
            in.coefficient_units.push_back({n, factor});
        return in;
    };
    auto logKMethod = [this, reactionInputs, coefficients](const char* id, LogKForm form) {
        reaction_[id] = [=](A a, RR r, double R) {
            auto in = reactionInputs(a, r, R, {{"a0", 1}, {"a1", 1}, {"a2", 1}, {"a3", 1}, {"a4", 1}, {"a5", 1}, {"a6", 1}});
            in.cp_coefficients = coefficients(a, {{"a", 1}, {"b", 1}, {"c", 1}, {"d", 1}, {"e", 1}});
            in.cp_coefficient_units = {{"a", 1}, {"b", 1}, {"c", 1}, {"d", 1}, {"e", 1}};
            in.gems = a.implementation == "gems";
            return makeLogK(id, form, std::move(in));
        };
    };
    logKMethod("LogKPolynomial", LogKForm::Polynomial);
    logKMethod("ReactionCpPolynomial", LogKForm::Polynomial);
    logKMethod("LogKNordstromMunoz88", LogKForm::Polynomial);
    logKMethod("LogKConstant", LogKForm::Constant);
    logKMethod("LogKZeroEntropy", LogKForm::ZeroEntropy);
    logKMethod("LogKVantHoff", LogKForm::VantHoff);
    logKMethod("LogKConstantCp", LogKForm::ConstantCp);
    reaction_["ConstantReactionProperties"] = [reactionInputs](A a, RR r, double R) { return makeConstantReactionProperties(reactionInputs(a, r, R, {})); };
    reaction_["LogKTable"] = [reactionInputs](A a, RR r, double R) {
        std::vector<double> x, p, y;
        if (a.table)
        {
            x = a.table->temperatures;
            p = a.table->pressures;
            if (const auto it = a.table->values.find("logK"); it != a.table->values.end())
                y = it->second;
        }
        const int order = a.interpolation == Interpolation::Lagrange ? a.interpolation_order : 0;
        return makeLogKTable(std::move(x), std::move(p), std::move(y), order, reactionInputs(a, r, R, {}));
    };
    reaction_["DolejsManning10"] = [reactionInputs](A a, RR r, double R) { return makeDolejsManning10(reactionInputs(a, r, R, {{"a", 1e-3}, {"b", 1}, {"c", 1}, {"d", 1}, {"e", 1}})); };
    reaction_["MarshallFranck81"] = [reactionInputs](A a, RR r, double R) { return makeMarshallFranck81(reactionInputs(a, r, R, {{"a", 1}, {"b", 1}, {"c", 1}, {"d", 1}, {"e", 1}, {"f", 1}, {"g", 1}})); };
    reaction_["RyzhenkoBryzgalin"] = [reactionInputs](A a, RR r, double R) { auto inputs = reactionInputs(a, r, R, {{"pK298", 1}, {"A", 1}, {"B", 1}}); inputs.constants = modelParametersOf(a, OperatesOn::Reaction); return makeRyzhenkoBryzgalin(std::move(inputs)); };
    reaction_["ReactionVolumePolynomial"] = [reactionInputs](A a, RR r, double R) { return makeReactionVolumePolynomial(reactionInputs(a, r, R, {{"a1", 1}, {"a2", 1}, {"a3", 1}, {"b1", 1e5}, {"b2", 1e10}})); };
    reaction_["ReactionConstantVolume"] = [reactionInputs](A a, RR r, double R) { return makeReactionConstantVolume(reactionInputs(a, r, R, {})); };

    // a fluid: the parameters in the order of the names; the lower T of the record is that of its heat capacity
    // consistent (the default): S = -dG/dT, H = G + T S and Cp = dH/dT; gems: the formulas of GEMS (review of v2, S10)
    auto gas = [this](const char* id) {
      for (const char* implementation : {"", "consistent", "gems"})
        add(id, implementation, [names = catalogNames(id), id = std::string(id), gems = std::string(implementation) == "gems"](A a, R r) -> std::shared_ptr<const SubstanceMethod> {
            std::vector<double> values;
            for (const auto& n : names)
            {
                const auto it = a.parameters.find(n);
                values.push_back(it == a.parameters.end() ? 0.0 : it->second.value);
            }
            FluidRecord record{r.reference_conditions.T, r.formula, r.applicability, modelParametersOf(a), gems};
            bool found = false;
            for (const auto& other : r.methods)
                if (other.method == "CpPolynomial" && !found)
                    for (const auto& segment : other.segments)
                        if (std::isfinite(segment.t_min) && !found)
                        {
                            record.lower_T = segment.t_min;
                            found = true;
                        }
            if (!found && r.applicability.t_min)
            {
                record.lower_T = *r.applicability.t_min;
                found = true;
            }
            if (!found)
                thfun_logger->warn("{}: substance \"{}\" has no temperature intervals (they come only from a CpPolynomial method); using its reference temperature {} K as the lower temperature bound.", id, r.symbol, record.lower_T);
            return fluidMethod(id, values, record);
        });
    };
    gas("PRSV86");
    gas("CorkHP91");
    gas("SoaveRedlichKwong72");
    gas("PengRobinson78");
    gas("SternerPitzer94");
    gas("ChurakovGottschalk03");

    // the parameters in the order of the catalog; none if the record gives none
    auto parametersOf = [](A a) {
        std::vector<double> values;
        bool any = false;  // the built-in constants do not count
        for (const auto& n : catalogNames(a.method.c_str()))
        {
            const auto it = a.parameters.find(n);
            any = any || it != a.parameters.end();
            values.push_back(it == a.parameters.end() ? 0.0 : it->second.value);
        }
        return any ? values : std::vector<double>{};
    };
    auto hkfSpecies = [](R r) { return HKFSpecies{r.symbol, static_cast<double>(r.charge.value_or(0)), isHydrogenIon(r), r.applicability}; };
    auto hkfModelParameters = [](A a) {
        const auto c = modelParametersOf(a);
        if (!(c[19] >= 628.15))   // also NaN; the fade of f starts at 355 C
            funError("HKF88 Tfmax is " + std::to_string(c[19]) + " K", "It must be 628.15 (355 C) or more.", __LINE__, __FILE__);
        return HKFModelParameters{c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[10], c[11], c[12], c[13], c[14], c[15], c[16], c[17], c[18], c[19]};
    };
    auto hkfReaktoro = [parametersOf, hkfSpecies, hkfModelParameters](A a, R r) -> std::shared_ptr<const SubstanceMethod> {
        return hkf88ReaktoroMethod(parametersOf(a), hkfSpecies(r), hkfModelParameters(a));
    };
    add("HKF88", "", hkfReaktoro);
    add("HKF88", "reaktoro", hkfReaktoro);
    add("HKF88", "gems", [parametersOf, hkfSpecies, hkfModelParameters](A a, R r) -> std::shared_ptr<const SubstanceMethod> {
        return hkf88GemsMethod(parametersOf(a), hkfSpecies(r), hkfModelParameters(a));
    });
    add("SoluteHP98", "", [parametersOf](A a, R r) { return soluteHP98Method(parametersOf(a), r.symbol); });
    add("SoluteHP98", "consistent", [parametersOf](A a, R r) { return soluteHP98Method(parametersOf(a), r.symbol); });
    add("SoluteHP98", "published", [parametersOf](A a, R r) { return soluteHP98PublishedMethod(parametersOf(a), r.symbol); });
    add("AndersonEtAl91", "", [](A, R) { return andersonEtAl91Method(); });
    add("AkinfievDiamond03", "", [parametersOf](A a, R r) { return akinfievDiamond03Method(parametersOf(a), r.symbol, modelParametersOf(a).front()); });

    // "" is the default implementation, the first one of the catalog
    auto solvent = [this](const char* id, const char* implementation, SolventFactory f) {
        solvent_[{id, implementation}] = std::move(f);
    };
    auto dielectric = [this](const char* id, const char* implementation, DielectricFactory f) {
        dielectric_[{id, implementation}] = std::move(f);
    };
    SolventFactory hgkReaktoro = [](A a) { return waterHGK84ReaktoroMethod(a); };
    SolventFactory iapws = [](A a) { return waterIAPWS95ReaktoroMethod(a); };
    solvent("WaterHGK84", "", hgkReaktoro);
    solvent("WaterHGK84", "reaktoro", hgkReaktoro);
    solvent("WaterHGK84", "gems", [](A a) {
        return waterHGK84GemsMethod(makeWaterHGKgemsModelParameters(a.parameters, builtinModelParameters("JohnsonNorton91")->parameters));
    });
    // the transport properties of the GEMS water code are in its HGK parameter set
    solvent("WaterLVS83", "", [](A a) { return waterLVS83Method(a.parameters, builtinModelParameters("WaterHGK84", "gems")->parameters); });
    solvent("WaterIAPWS95Gas", "", [](A a) { return waterIAPWS95GasMethod(a); });
    solvent("WaterIAPWS95", "", iapws);
    solvent("WaterIAPWS95", "reaktoro", iapws);
    solvent("WaterZhangDuan05", "", [](A a) {
        const auto dew = a.parameters.find("dew_gibbs");
        return waterZhangDuan05Method(dew != a.parameters.end() && dew->second.value != 0.0, ZhangDuanModelParameters(modelParametersOf(a)));
    });
    DielectricFactory jnReaktoro = [](A a) { return johnsonNorton91ReaktoroMethod(modelParametersOf(a)); };
    dielectric("JohnsonNorton91", "", jnReaktoro);
    dielectric("JohnsonNorton91", "reaktoro", jnReaktoro);
    dielectric("JohnsonNorton91", "gems", [](A a) {
        return johnsonNorton91GemsMethod(makeWaterHGKgemsModelParameters(builtinModelParameters("WaterHGK84", "gems")->parameters, a.parameters));
    });
    dielectric("BradleyPitzer79", "", [](A a) { return bradleyPitzer79Method(modelParametersOf(a)); });
    dielectric("HelgesonKirkham74", "", [](A a) { return helgesonKirkham74Method(modelParametersOf(a)); });
    dielectric("SverjenskyEtAl14", "", [](A a) { return sverjenskyEtAl14Method(modelParametersOf(a)); });
    dielectric("FernandezEtAl97", "", [](A a) { return fernandezEtAl97Method(modelParametersOf(a)); });
}

auto MethodRegistry::instance() -> MethodRegistry&
{
    static MethodRegistry registry;
    return registry;
}

auto MethodRegistry::add(const std::string& id, const std::string& implementation, SubstanceFactory factory) -> void
{
    substance_[{id, implementation}] = std::move(factory);
}

auto MethodRegistry::remove(const std::string& id, const std::string& implementation) -> void
{
    substance_.erase({id, implementation});
}

auto MethodRegistry::hasSubstanceMethod(const std::string& id) const -> bool
{
    const auto it = substance_.lower_bound({id, ""});
    return it != substance_.end() && it->first.first == id;
}

auto MethodRegistry::implementations(const std::string& id) const -> std::vector<std::string>
{
    std::vector<std::string> out;
    auto addFrom = [&](const auto& factories) {
        for (const auto& [key, factory] : factories)
            if (key.first == id && std::find(out.begin(), out.end(), key.second) == out.end())
                out.push_back(key.second);
    };
    addFrom(substance_);
    addFrom(solvent_);
    addFrom(dielectric_);
    // a method of a reaction has one factory, which reads the implementation of the application (the log K methods: gems)
    if (reaction_.count(id))
        if (const auto* spec = MethodCatalog::instance().find(id, OperatesOn::Reaction))
        {
            std::vector<std::string> names = {""};
            names.insert(names.end(), spec->implementations.begin(), spec->implementations.end());
            for (const auto& i : names)
                if (std::find(out.begin(), out.end(), i) == out.end())
                    out.push_back(i);
        }
    return out;
}

auto MethodRegistry::create(const MethodApplication& application, const SubstanceRecord& record) const -> std::shared_ptr<const SubstanceMethod>
{
    auto it = substance_.find({application.method, application.implementation});
    if (it == substance_.end())
        it = substance_.find({application.method, ""});
    if (it == substance_.end())
        funError("Cannot make the method " + application.method, "There is no code for this method and implementation \"" + application.implementation + "\".", __LINE__, __FILE__);
    return it->second(withModelParameters(application), record);
}

auto MethodRegistry::hasSolventMethod(const std::string& id) const -> bool
{
    return solvent_.count({id, ""}) > 0 || dielectric_.count({id, ""}) > 0;
}

namespace {

template <class Factories, class... Inputs>
auto makeFrom(const Factories& factories, const MethodApplication& application, const Inputs&... inputs)
{
    auto it = factories.find({application.method, application.implementation});
    if (it == factories.end())
        it = factories.find({application.method, ""});
    if (it == factories.end())
        funError("Cannot make the method " + application.method, "There is no code for this method and implementation \"" + application.implementation + "\".", __LINE__, __FILE__);
    return it->second(inputs...);
}

} // namespace

auto MethodRegistry::hasReactionMethod(const std::string& id) const -> bool
{
    return reaction_.count(id) > 0;
}

auto MethodRegistry::createReaction(const MethodApplication& application, const ReactionRecord& record, double R) const -> std::shared_ptr<const ReactionMethod>
{
    const auto it = reaction_.find(application.method);
    if (it == reaction_.end())
        funError("Cannot make the method " + application.method, "There is no code for this method of a reaction.", __LINE__, __FILE__);
    return it->second(withModelParameters(application), record, R);
}

auto MethodRegistry::createSolvent(const MethodApplication& application) const -> std::shared_ptr<const SolventMethod>
{
    return makeFrom(solvent_, application, withModelParameters(application));
}

auto MethodRegistry::createDielectric(const MethodApplication& application) const -> std::shared_ptr<const DielectricMethod>
{
    return makeFrom(dielectric_, application, withModelParameters(application));
}

} // namespace ThermoFun::model
