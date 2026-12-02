// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

// The engine inside: what ThermoEngine.cpp and the ThermoEngine*.cpp files share. Not installed.

#ifndef THERMOFUN_THERMOENGINEIMPL_H
#define THERMOFUN_THERMOENGINEIMPL_H

#include <ThermoFun/Model/BuiltinParameterSets.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include "Common/Exception.h"
#include "Common/OutsideRange.h"
#include "Compat/SubstanceCompat.h"
#include "Engine/Executor.h"
#include "Engine/Solvent.h"
#include "Engine/ReactionBinding.h"
#include "Engine/ReactionDefined.h"
#include "Engine/Uncertainty.h"
#include "Model/ReactionRecord.h"
#include "Common/Sha256.h"
#include "Conventions/ConventionConverter.h"
#include "Conventions/HydrogenIon.h"
#include "Model/SubstanceRecord.h"
#include "Model/WaterAnchor.h"
#include "ThermoEngine.h"
#include "Database.h"
#include "Reaction.h"
#include "Substance.h"
#include "Element.h"
#include "ThermoProperties.h"
#include "ThermoParameters.h"
#include "Common/Rounding.hpp"
#include "Engine/ResultCache.h"
#include "Methods/MethodCatalog.h"
#include "Methods/MethodRegistry.h"
#include "Methods/Reactions/ReactionMethods.h"
#include "Methods/Water/WaterIdealGasWolley.h"
#include <stdexcept>
#include <functional>
#include <cmath>
#include <set>
#include <mutex>
#include <array>

namespace ThermoFun
{

struct ThermoEngine::Impl
{
    /// The database instance
    Database database;

    mutable EnginePreferences preferences;

    /// The solvent that the calculations use: preferences.solvent_symbol if the database has it, else the one chooseSolvent
    /// finds. Chosen when the engine is made and when the database or a setting changes, never during a calculation, so a
    /// result does not depend on what was calculated before.
    mutable std::string solvent_in_use;

    mutable EngineConventions conventions;

    /// The source of the properties of single records (see setPropertySource). A substance and its defining reaction often have the same symbol: each has its own choice.
    std::map<std::string, model::PropertySource> substance_sources, reaction_sources;

    /// The results of the calculations (see enable_memoize)
    mutable model::ResultCache<ThermoPropertiesSubstance> substance_results;
    mutable model::ResultCache<ElectroPropertiesSolvent> electro_results;
    mutable model::ResultCache<PropertiesSolvent> solvent_results;
    mutable model::ResultCache<ThermoPropertiesReaction> reaction_results;

    /// The database revision and the settings with which the results were calculated
    struct CacheState
    {
        std::uint64_t database_revision = 0;
        EnginePreferences preferences;
        EngineConventions conventions;
        DatabaseConventions database_conventions;
    };

    CacheState cached_for;

    /// The bound methods of each record that this engine has seen; the records are kept so that their addresses stay unique
    struct BoundCache
    {
        std::mutex mutex;
        std::map<const model::SubstanceRecord*, std::shared_ptr<const model::BoundSubstance>> substances;
        std::map<const model::SubstanceRecord*, std::shared_ptr<const model::BoundSolvent>> solvents;
        std::map<const model::SubstanceRecord*, std::shared_ptr<const model::BoundSubstance>> corrections;
        std::vector<std::shared_ptr<const model::SubstanceRecord>> records;
        std::map<const model::ReactionRecord*, std::shared_ptr<const model::BoundReaction>> reactions;
        std::vector<std::shared_ptr<const model::ReactionRecord>> reaction_records;
        std::mutex entropy_mutex;
        std::map<std::string, double> element_entropies;   ///< by formula
        std::optional<std::string> hydrogen_gas;           ///< the symbol of H2(g), empty if none; found once (under mutex)
        std::map<std::pair<std::string, bool>, std::shared_ptr<const Route>> routes;   ///< staticRoute, by (symbol, reaction)
    };
    std::shared_ptr<BoundCache> bound_cache = std::make_shared<BoundCache>();

    Impl()
    {
        resultsAreCurrent();
    }

    Impl(const Database &database)
        : database(database)
    {
        // the solvent of the dataset
        if (const auto& dataset_solvent = this->database.thermoDataSet().solvent; !dataset_solvent.empty())
            preferences.solvent_symbol = dataset_solvent;
        warnOtherPhysicalConstants();
        resultsAreCurrent();
    }

    /// The solvent for preferences.solvent_symbol in this database
    auto chosenSolvent() const -> std::string
    {
        if (database.containsSubstance(preferences.solvent_symbol))
            return preferences.solvent_symbol;
        std::map<std::string, model::SubstanceClass> classes;
        for (const auto& pair : database.mapSubstances())
            classes[pair.first] = pair.second.substanceClass() == SubstanceClass::type::AQSOLVENT ? model::SubstanceClass::WaterSolvent : model::SubstanceClass::Other;
        const auto chosen = model::chooseSolvent(preferences.solvent_symbol, "", classes);
        return chosen.empty() ? preferences.solvent_symbol : chosen;
    }

    void resultsAreCurrent()
    {
        const Database& db = database;
        cached_for = {db.revision(), preferences, conventions, db.conventions()};
        solvent_in_use = chosenSolvent();
    }

    void clearResults()
    {
        substance_results.clear();
        electro_results.clear();
        solvent_results.clear();
        reaction_results.clear();
        users_are_current = false;
        // the methods are bound with the implementations of the preferences
        bound_cache = std::make_shared<BoundCache>();
        resultsAreCurrent();
    }

    /// The result of a calculation from the cache, else calculated and kept. A substance has one result at T and P, also as a reactant.
    template <class Value, class Calculate>
    auto cached(model::ResultCache<Value>& cache, double T, double& P, const std::string& symbol, int state, Calculate calculate) const -> Value
    {
        if (!preferences.enable_memoize)
            return calculate();
        const model::ResultKey key{symbol, T, P, state};
        if (auto hit = cache.find(key, P))
            return *hit;
        const Value value = calculate();
        // max_cache_size is for all four caches together: this one may hold what the others leave
        std::size_t limit = preferences.max_cache_size;
        if (limit > 0)
        {
            const std::size_t all = substance_results.size() + electro_results.size() + solvent_results.size() + reaction_results.size();
            const std::size_t others = all - cache.size();
            limit = others < limit ? limit - others : 1;
        }
        cache.store(key, value, P, limit);
        return value;
    }

    auto cachedSubstance(double T, double& P, const std::string& symbol) const -> ThermoPropertiesSubstance
    {
        return cached(substance_results, T, P, symbol, gasStandardState() ? 1 : -1, [&] { return thermoPropertiesSubstance(T, P, symbol); });
    }

    auto cachedElectro(double T, double& P, const std::string& symbol, int state) const -> ElectroPropertiesSolvent
    {
        return cached(electro_results, T, P, symbol, state, [&] { return electroPropertiesSolvent(T, P, symbol, state); });
    }

    auto cachedSolvent(double T, double& P, const std::string& symbol, int state) const -> PropertiesSolvent
    {
        return cached(solvent_results, T, P, symbol, state, [&] { return propertiesSolvent(T, P, symbol, state); });
    }

    auto cachedReaction(double T, double& P, const std::string& symbol) const -> ThermoPropertiesReaction
    {
        return cached(reaction_results, T, P, symbol, -1, [&] { return thermoPropertiesReaction(T, P, symbol); });
    }

    /// Clear the cached results if the records, the preferences or the conventions changed after they were cached.
    /// Called at the start of each calculation, so a change in place (preferences(), conventions(),
    /// Database::substance(), ...) can never give a stale result.
    void dropStaleResults();

    /// Where the properties of a record come from: the source of the symbol, else the preference of the engine, else the
    /// record. Empty: the rule of the record.
    auto sourceOf(const std::map<std::string, model::PropertySource>& own, const std::string& symbol, const std::optional<model::PropertySource>& preferred) const -> std::optional<model::PropertySource>;

    /// A record with the implementations of the preferences
    auto withImplementations(std::shared_ptr<const model::SubstanceRecord> record) const -> std::shared_ptr<const model::SubstanceRecord>;
    auto withImplementations(std::shared_ptr<const model::ReactionRecord> record) const -> std::shared_ptr<const model::ReactionRecord>;
    /// A missing dH, dS or dCp of a reaction from the values of the records of the substance it defines and of its other substances at the
    /// reference state, where all of them give it (GEMS stores them, and recalculates the reaction from them). Else the method completes it.
    auto withValuesFromSubstances(std::shared_ptr<const model::ReactionRecord> record) const -> std::shared_ptr<const model::ReactionRecord>;

    /// The sum of the entropies of the elements of a formula, for a change of the energy reference. A value that a record of the
    /// database does not give comes from the element table of ChemicalFun, with a warning.
    auto elementEntropy(const std::string& formula) const -> double;

    /// What a conversion needs to know about a record
    auto subjectOf(const model::SubstanceRecord& record) const -> model::ConversionSubject;

    /// The convention that the engine returns
    auto outputConvention() const -> model::Convention;

    /// The convention of the values of a record: its own, else that of the dataset
    auto declaredConvention(const model::SubstanceRecord& record) const -> model::Convention;

    /// The methods of a substance. Null if they give no one base method: then no method runs.
    auto boundMethods(const Substance& substance) const -> std::shared_ptr<const model::BoundSubstance>;

    /// The state of the solvent that the methods of a record need, calculated with the methods of the solvent record.
    /// A pressure of 0 is the saturation pressure: it is written to P.
    auto solventInputs(const model::BoundSubstance& bound, double T, double& P) const -> std::optional<model::SolventInputs>;

    /// The methods of a reaction. Null if they give no one base method: then no method runs.
    auto boundReaction(const Reaction& reaction) const -> std::shared_ptr<const model::BoundReaction>;

    /// The methods of a water record.
    auto boundSolvent(const Substance& substance) const -> std::shared_ptr<const model::BoundSolvent>;

    auto substanceOptions() const -> model::SubstanceOptions;

    /// A gas among the reactants of a defining reaction: the properties of its standard state, the pure ideal gas at p0, at T
    /// (log K refers to it). G does not change with P, so the gas adds nothing to dG/dP and to V of the substance it defines.
    auto standardStateOfGas(double T, const std::string& symbol) const -> ThermoPropertiesSubstance;

    /// True while standardStateOfGas runs in this thread: the gases have no pressure term and no fugacity coefficient
    /// (as preferences.useStandardStateOfGases), and their results are cached apart (state 1)
    static auto gasStandardState() -> bool&;

    /// Gases in their standard state while it lives (see gasStandardState)
    struct GasStandardStateScope
    {
        bool before = gasStandardState();
        GasStandardStateScope() { gasStandardState() = true; }
        ~GasStandardStateScope() { gasStandardState() = before; }
        GasStandardStateScope(const GasStandardStateScope&) = delete;
        auto operator=(const GasStandardStateScope&) -> GasStandardStateScope& = delete;
    };

    /// The constants of physics of the calculation (option physical_constants)
    auto physics() const -> const PhysicalConstants& { return physicalConstants(preferences.physical_constants); }

    /// A warning (CNV-012) if the dataset says its values were derived with another set of constants of physics
    auto warnOtherPhysicalConstants() const -> void
    {
        const auto& declared = database.thermoDataSet().physical_constants;
        if (!declared.empty() && declared != preferences.physical_constants)
            thfun_logger->warn("CNV-012: the engine calculates with the constants of physics {}, and the dataset {} says its values were derived with {}: "
                               "log K and G differ by about 6e-6 relative. Set the option physical_constants to {}.",
                               preferences.physical_constants, database.thermoDataSet().symbol, declared, declared);
    }

    /// The result of the executor in the form of the old engine: V in J/bar, and the status of each property
    static auto toThermoProperties(const model::SubstanceResult& r) -> ThermoPropertiesSubstance;

    /// The water anchor of a water record (decision 0031): its own, else that of the dataset, else helgeson_kirkham_1974
    auto waterAnchorOf(const model::SubstanceRecord& record) const -> model::WaterReference;

    /// The triple-point data of a water record: its anchor, for its equation of state of water
    auto waterTripleOf(const Substance& substance) const -> WaterTripleProperties;

    /// An anchor asked for in the conventions of the results that is not the anchor of the solvent: an error (the engine
    /// never converts between anchors; the anchor is declared on the dataset). Also ions: the results are always hydrogen_ion.
    auto checkRequestedWater() const -> void;

    /// Water from its anchor to the steam tables (sign -1), and back (sign 1)
    auto steamTablesShift(ThermoPropertiesSubstance &tps, double T, double sign, const WaterTripleProperties& wat) const -> void;

    static auto add(Reaktoro_::ThermoProperty& to, double factor, const Reaktoro_::ThermoScalar& term) -> void
    {
        to.val += factor * term.val;
        to.ddt += factor * term.ddt;
        to.ddp += factor * term.ddp;
    }

    static auto defined(const Reaktoro_::ThermoProperty& x) -> bool { return x.sta.first != Reaktoro_::Status::notdefined; }

    /// The density terms of a change between molarity and molality at T, P. V in J/bar.
    auto molarityTermsAt(double T, double& P, const std::string& what) const -> model::MolarityTerms<Reaktoro_::ThermoScalar>;

    /// A change of convention of the properties of a substance
    auto convert(ThermoPropertiesSubstance &tps, const model::ConventionShift& shift, double T, double& P, const std::string& symbol) const -> void;

    /// The properties in the convention that the engine returns. Inside the engine all values are canonical.
    auto toOutput(ThermoPropertiesSubstance tps, double T, double& P, const Substance& substance) const -> ThermoPropertiesSubstance;

    /// The reference properties of a substance in the canonical convention. They are the values at the reference temperature.
    auto canonicalReference(const Substance& substance) const -> ThermoPropertiesSubstance;

    /// The change of a reaction for a change of convention of its species: the sum over the species. A balanced reaction has no change for the energy
    /// reference: the standard pressure and the concentration scale are what count.
    auto reactionShift(const Reaction& reaction, const model::Convention& convention, bool toCanonical) const -> model::ConventionShift;

    /// A change of convention of the properties of a reaction
    auto convert(ThermoPropertiesReaction &tpr, const model::ConventionShift& shift, double T, double& P, const std::string& symbol) const -> void;

    auto toOutput(ThermoPropertiesReaction tpr, double T, double& P, const Reaction& reaction) const -> ThermoPropertiesReaction;

    auto reactionOfSymbol(const std::string& symbol) const -> Reaction;

    /// The properties that follow from the others (exact derivatives and propagated errors), for the pressure P (Pa) and the temperature T (K):
    ///   U = H - P V,  A = U - T S,  Cv = Cp - T V alpha^2/beta = Cp - T V_T^2/(-V_P)
    /// with V in J/bar (V_T, V_P: the derivatives of V). The derivatives of Cv are those of Cp (the second derivatives of the volume
    /// are not available): they are exact when the volume does not depend on T (Cv = Cp). Cv of the solvent is the one of its model.
    auto completeThermoProperties(ThermoPropertiesSubstance &tps, double T, double P, bool calculateCv) const -> void;

    /// What the record says about the way to calculate a substance
    struct SubstanceKind
    {
        bool isHydrogen = false;
        bool isElectron = false;  ///< from the standard hydrogen electrode (ions: hydrogen_ion)
        bool isH2Ovapor = false;
        bool isH2OSolvent = false;
        bool isReacDC = false;
        int state = 0;  ///< the state of water of the record: 0 liquid, 1 vapour
    };

    auto kindOf(const Substance &substance) const -> SubstanceKind;

    /// The symbol of H2(g) in the database (the gas of the hydrogen electrode), the record "H2(g)" first; empty if none
    auto hydrogenGas() const -> std::string;

    /// The electron from the standard hydrogen electrode, H+ + e- = 1/2 H2(g) with drG = 0 at every T (NEA TDB-5 1.7.e):
    /// 1/2 of H2(g) at T and its standard pressure, H+ being 0; not a function of P (V = 0). Canonical convention.
    /// gasRoute: gets the route of H2(g)
    auto hydrogenElectrode(double T, double P, const std::string& gas, std::shared_ptr<const Route>* gasRoute = nullptr) const -> ThermoPropertiesSubstance;

    static auto hasMethod(const std::vector<model::MethodApplication>& methods, const char* id) -> bool
    {
        return std::any_of(methods.begin(), methods.end(), [&](const auto& a) { return a.method == id; });
    }

    auto thermoPropertiesSubstance(double T, double &P, std::string substance) const -> ThermoPropertiesSubstance;

    /// The properties in the canonical convention, with their route. toOutput gives them in the convention that the user asks for; reactions use these.
    auto thermoPropertiesSubstance(double T, double &P, const Substance &substance) const -> ThermoPropertiesSubstance;

    //=================================================================================================
    // Routes (decision 0030): ThermoEngineRoute.cpp
    //=================================================================================================

    /// G, H, S, Cp, V of a result in SI; volume: the factor of V to m3/mol (1e-5 inside the engine, J/bar; 1 for a public result)
    static auto routeValues(const ThermoPropertiesSubstance& tps, double volume = 1e-5) -> RouteValues;
    static auto routeValues(const ThermoPropertiesReaction& tpr, double volume = 1e-5) -> RouteValues;

    /// The methods of a route from the steps of the executor
    auto addMethodSteps(Route& route, const model::BoundSubstance& bound, const std::vector<model::MethodStep>& steps) const -> void;

    /// The methods of a water record on its route at T, P (decision 0028: of each kind, the first whose region holds T, P, else
    /// the last); all of them with their regions if T is NaN
    auto waterMethods(const model::SubstanceRecord& record, double T, double P) const -> std::vector<RouteMethod>;

    /// The solvent on the route of a result at T, P: the water methods used there, with the density (variable of the equation of state)
    /// and the dielectric constant (variable of the dielectric model) that the methods of the record were given; the route without
    /// numbers if there are no solvent inputs
    auto solventNeed(const PropertiesSolvent* properties, const ElectroPropertiesSolvent* electro, double T, double P) const -> RouteNeed;
    auto solventNeed(const model::SolventInputs* solvent, double T, double P) const -> RouteNeed
    {
        return solvent ? solventNeed(&solvent->properties, &solvent->electro, T, P) : solventNeed(nullptr, nullptr, T, P);
    }

    /// The route of a substance or a reaction without numbers (engine.route), built once for each symbol and kept with the bound methods
    auto staticRoute(const std::string& symbol, bool reaction = false) const -> std::shared_ptr<const Route>;

    /// A copy of a result's route with one more conversion, if the change is not zero; the result gets the copy
    template <class Result>
    static auto addConversion(Result& result, const RouteValues& before, const std::string& what, const std::string& detail, double volume = 1e-5) -> void
    {
        const auto change = routeValues(result, volume) - before;
        if (change.isZero() || !result.info.route)
            return;
        auto copy = std::make_shared<Route>(*result.info.route);
        copy->conversions.push_back({what, detail, change});
        stampRoute(result, std::shared_ptr<const Route>(std::move(copy)));
    }

    auto fallbackThermoPropertiesSubstance(ThermoPropertiesSubstance tps, Substance subst) const -> ThermoPropertiesSubstance;

    auto electroPropertiesSolvent(double T, double &P, std::string solvent, int state) const -> ElectroPropertiesSolvent;

    auto electroPropertiesSolvent(double T, double &P, const Substance &solvent, int state) const -> ElectroPropertiesSolvent;

    auto propertiesSolvent(double T, double &P, std::string solvent, int state) const -> PropertiesSolvent;

    auto propertiesSolvent(double T, double &P, const Substance &solvent, int state) const -> PropertiesSolvent;

    /// route: gets the contribution of the reaction, the needs, the methods for the pressure and the conversions
    auto reacDCthermoProperties(double T, double &P, Substance subst, Route& route) const -> ThermoPropertiesSubstance;

    /// True if the properties of a reaction change with P: from a model of log K, from a method of its volume with a volume that is not 0, or from its species
    auto reactionCarriesPressure(const Reaction& reaction) const -> bool;
    /// Where the effect of P on a substance defined by a reaction comes from (the chain of its volume)
    enum class ChainPressure
    {
        Own,             ///< its own pressure method; the reaction has no model in P (a constant dV of the reaction is not used)
        Model,           ///< the reaction has a model in P (log K in P, a volume model), and every other species has a volume
        ConstantVolume,  ///< the reaction gives dV (also 0) and every other species has a volume at the reference state: constant V0
        None,            ///< a link is missing (no dV, or a species without a volume): no effect of P, V = 0
        RecordVolume     ///< a link is missing, fallback_to_reference_properties and the record gives V: that V as a constant volume (V0)
    };
    /// The chain of the volume of a substance defined by a reaction. V0: the constant volume (J/bar) for ConstantVolume;
    /// missing: the missing link for None
    auto chainPressure(const Substance& substance, const Reaction& reaction, double& V0, std::string& missing) const -> ChainPressure;
    /// The volume (J/bar) of another species of a defining reaction at the reference state, for the chain: that of its record where its own
    /// methods calculate a volume (the values dV was made from), else its own (assigned, or that of its chain). fromRecord: the record was used
    auto chainVolume(const Substance& other, double Tr, double Pr, bool& fromRecord) const -> Reaktoro_::ThermoProperty;
    /// None, or RecordVolume with the fallback to the record (V0: the volume of the record)
    auto noVolume(const Substance& substance, double& V0) const -> ChainPressure;
    /// True if the reaction changes with P through a model (log K in P, a volume method other than ReactionConstantVolume, its species)
    auto reactionPressureModel(const Reaction& reaction) const -> bool;

    /// True if a substance is calculated from its defining reaction, by its record and the sources.
    auto comesFromReaction(const Substance& substance) const -> bool;

    /// True if the parameter is a built-in constant of its method. A derivative by a constant is a central difference of the whole calculation.
    auto isConstant(const ParameterRef& ref) const -> bool;

    /// True if a reaction is the sum of its reactants, by its record and the sources. If a reactant comes from this reaction there is a loop: a choice
    /// for this reaction is an error that names the loop, and a choice for all records leaves this one to its own methods, with a warning.
    auto reactionFromReactants(const Reaction& reaction) const -> bool;

    auto routeOfSubstance(const std::string& symbol, std::vector<std::string>& above) const -> std::shared_ptr<Route>;
    auto routeOfReaction(const std::string& symbol, std::vector<std::string>& above) const -> std::shared_ptr<Route>;

    /// The pressure of the log K data of a reaction at T: the largest of the reference pressure, the saturation pressure of water
    /// (the critical pressure above Tcr), and the pressure at which water has the density rho_min of DataPressure.yaml.
    /// So the species stay in dense water, and G is continuous at Tcr.
    auto dataPressure(double T, const Substance& substance) const -> double;
    /// The saturation pressure of water at T (Pa), below the critical temperature: from the water record of the engine,
    /// else from the Wagner-Pruss curve of WaterSaturation.yaml. What P = 0 means, for every record of one call.
    auto saturationPressure(double T) const -> double;
    /// The pressure at which the solvent has density rho (kg/m3) at T, at least P
    auto pressureAtDensity(double T, double rho, double P) const -> double;
    static auto waterCriticalT() -> double
    {
        static const double T = model::builtinModelParameters("WaterSaturation")->parameters.at("Tcr").value;
        return T;
    }
    /// Refuses a state point that has no meaning: T or P not finite, T <= 0, P < 0, and P = 0 (the saturation pressure of
    /// water) at or above the critical temperature of water, where the saturation curve has ended.
    static auto checkStatePoint(double T, double P) -> void
    {
        if (!std::isfinite(T) || !std::isfinite(P))
            throw std::invalid_argument("T = " + std::to_string(T) + " K, P = " + std::to_string(P) + " Pa: a temperature and a pressure must be finite numbers.");
        if (T <= 0.0)
            throw std::invalid_argument("T = " + std::to_string(T) + " K: the temperature must be above 0 K.");
        if (P < 0.0)
            throw std::invalid_argument("P = " + std::to_string(P) + " Pa: the pressure must not be negative.");
        if (P == 0.0 && T >= waterCriticalT())
            throw std::invalid_argument("T = " + std::to_string(T) + " K, P = 0: P = 0 means the saturation pressure of water, which does not exist at or above "
                                        "the critical temperature of water (" + std::to_string(waterCriticalT()) + " K). Give a pressure.");
    }
    static auto waterCriticalP() -> double
    {
        static const double P = model::builtinModelParameters("WaterSaturation")->parameters.at("Pcr").value;
        return P;
    }

    static auto hasBaseMethod(const model::SubstanceRecord& record) -> bool;

    /// The methods of a substance for the pressure, apart from ConstantVolume, to run on what its defining reaction gives
    auto pressureCorrections(const Substance& substance) const -> std::shared_ptr<const model::BoundSubstance>;

    /// The properties in the form of the methods: V in m3/mol
    static auto valuesOf(const ThermoPropertiesSubstance& tps) -> model::MethodResult;


    auto thermoPropertiesReaction(double T, double &P, std::string symbol) const -> ThermoPropertiesReaction;

    /// A record with a logK(T) function and a method of T correction that does not use it: the function and the reference values
    /// should give the same logK at the reference temperature. One warning for each reaction.
    auto warnIfLogKFunctionDisagrees(const Reaction &reaction) const -> void;

    auto thermoPropertiesReaction(double T, double &P, const Reaction &reaction) const -> ThermoPropertiesReaction;

    auto thermoPropertiesReactionFromReactants(double T, double &P, std::string symbol) const -> ThermoPropertiesReaction;

    auto thermoPropertiesReactionFromReactants(double T, double &P, const Reaction& reaction) const -> ThermoPropertiesReaction;

    //=================================================================================================
    // The derivatives by the parameters of the records
    //=================================================================================================

    auto checkParameter(const ParameterRef& ref) const -> void;
    auto logKValueNotRead(const ParameterRef& ref) const -> std::string;

    auto seedOf(const model::BoundSubstance& bound, const ParameterRef& ref) const -> model::ParameterSeed;

    auto substanceDerivative(double T, double& P, const Substance& substance, const ParameterRef& ref) const -> model::PropertyDerivatives;

    /// Each val holds a derivative, V in m3/mol per unit.
    auto reactionDerivative(double T, double& P, const Reaction& reaction, const ParameterRef& ref, bool alwaysFromReactants = false) const -> ThermoPropertiesReaction;

    //=================================================================================================
    // The handles on the parameters
    //=================================================================================================

    /// A change of a value of a record, in the database of this engine. Only the results that depend on it are cleared.
    template <class Edit>
    auto editValue(const ParameterRef& ref, Edit edit) -> void;

    auto isOfReaction(const ParameterRef& ref) const -> bool;
    auto valueOf(const ParameterRef& ref) const -> model::Quantity;

    /// The substances and reactions whose results use this record, and itself
    auto dependentsOf(const std::string& symbol) const -> std::set<std::string>;

    /// Who uses each symbol, directly. Filled when needed; a change of a value does not change it.
    mutable std::map<std::string, std::set<std::string>> users;
    mutable bool users_are_current = false;

    //=================================================================================================
    // Propagation of the errors of the reference properties and of the coefficients of the models
    //=================================================================================================

    static auto fields(ThermoPropertiesSubstance& p) -> std::vector<Reaktoro_::ThermoProperty*>;
    static auto fields(ThermoPropertiesReaction& p) -> std::vector<Reaktoro_::ThermoProperty*>;

    /// The records (substances and reactions of the database) a calculation depends on
    struct Records
    {
        std::set<std::string> substances, reactions;
    };

    auto collectSubstance(Records& r, const std::string& symbol) const -> void;

    auto collectReaction(Records& r, const std::string& symbol) const -> void;

    /// The uncertain values of these records, and of a record that is not in the database
    auto inputsOf(const Records& records, const Substance* given = nullptr, const Reaction* given_reaction = nullptr) const -> model::UncertainInputs;

    /// The derivatives of all the properties of a substance by one value, in the order of fields: V in J/bar. tps: the properties at T, P.
    auto substanceJacobian(double T, double& P, const Substance& substance, const ThermoPropertiesSubstance& tps, const ParameterRef& ref) const -> std::vector<double>;

    /// The same for a reaction
    auto reactionJacobian(double T, double& P, const Reaction& reaction, const ParameterRef& ref, bool fromReactants) const -> std::vector<double>;

    /// The errors of the results from all the uncertain values: u^2 = J S J^T (first order; S is diagonal, apart from the covariance blocks of the records).
    auto addSubstanceErrors(ThermoPropertiesSubstance& tps, double T, double& P, const Substance& substance, const model::UncertainInputs& inputs) const -> void;
    auto addReactionErrors(ThermoPropertiesReaction& tpr, double T, double& P, const Reaction& reaction, bool fromReactants, const model::UncertainInputs& inputs) const -> void;

    /// Round the values of the properties to the decimals of their uncertainties (NEA TDB rules) if requested
    template<class Props>
    auto roundResults(Props& result) const -> void
    {
        if (!preferences.round_to_uncertainty) return;
        const auto before = routeValues(result, 1.0);   // a public result: V in m3/mol
        for (auto* f : fields(result))
            if (f->sta.first != Reaktoro_::Status::notdefined)
            {
                double value = f->val, error = f->err;
                rounding::toUncertainty(value, error, preferences.uncertainty_significant_digits);
                f->val = value;
                f->err = error;
            }
        addConversion(result, before, "rounding", "round_to_uncertainty", 1.0);
    }

    auto recordsOfSubstance(const std::string& symbol) const -> Records;
    auto recordsOfReaction(const std::string& symbol) const -> Records;
    auto recordsOfReactants(const Reaction& reaction) const -> Records;
};

} // namespace ThermoFun

#endif
