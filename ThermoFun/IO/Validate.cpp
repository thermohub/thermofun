// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#include <ThermoFun/IO/ReferenceCode.h>
#include <ThermoFun/Model/BuiltinParameterSets.h>
#include "Validate.h"
#include "MissingParameter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

#include <ThermoFun/Common/PhysicalConstants.h>
#include <ThermoFun/Methods/MethodCatalog.h>

namespace ThermoFun::model {

namespace {

// The severity and the fix come from the catalog of diagnostics
void report(Diagnostics& diag, const char* code, const std::string& record, const std::string& path, const std::string& message)
{
    Diagnostic d;
    d.severity = diagnosticInfo(code)->severity;
    d.code = code;
    d.record = record;
    d.path = path;
    d.message = message;
    diag.add(d);
}

// The bounds of an applicability or of a region: a minimum at or above its maximum holds nowhere
template <class Bounds>
void checkRange(Diagnostics& diag, const Bounds& a, const std::string& record, const std::string& path)
{
    if (a.t_min && a.t_max && !(*a.t_min < *a.t_max))
        report(diag, "V2-APP-001", record, path, "t_min is not below t_max.");
    if (a.p_min && a.p_max && !(*a.p_min < *a.p_max))
        report(diag, "V2-APP-001", record, path, "p_min is not below p_max.");
}

// The transformation methods of a substance: at most one, and it runs before the setters and adders whatever the list says
void checkTransformations(Diagnostics& diag, const std::vector<MethodApplication>& methods, const std::string& record, const std::string& path)
{
    bool found = false, afterOther = false;
    for (size_t i = 0; i < methods.size(); ++i)
    {
        const auto* spec = MethodCatalog::instance().find(methods[i].method, OperatesOn::Substance);
        if (!spec || spec->contributes_to.base)
            continue;
        const std::string where = path + "/methods/" + std::to_string(i);
        if (spec->contributes_to.transform)
        {
            if (found)
                report(diag, "V2-MTH-017", record, where, "There is more than one transformation method.");
            if (afterOther)
                report(diag, "V2-MTH-015", record, where, "The transformation " + spec->id + " is listed after other methods. It runs before them.");
            found = true;
        }
        else
            afterOther = true;
    }
}

} // namespace

auto reactionBaseMethodProblem(const ReactionRecord& reaction) -> std::string
{
    std::vector<std::string> bases, others;
    for (const auto& a : reaction.methods)
    {
        const auto* spec = MethodCatalog::instance().find(a.method, OperatesOn::Reaction);
        if (!spec)
            return "";
        (spec->reaction_contributes_to.base ? bases : others).push_back(spec->id);
    }
    if (reaction.methods.empty() || bases.size() == 1)
        return "";
    if (bases.empty())
    {
        const bool cp = std::find(others.begin(), others.end(), "ReactionCpPolynomial") != others.end();
        return reaction.symbol + " has no base method (" +
               (cp ? std::string("ReactionCpPolynomial gives dCp to a log K method, and is none itself")
                   : others.front() + " only changes what a base method gives") +
               "). Add a log K method, for example LogKConstantCp, or remove the methods to calculate the reaction from its reactants.";
    }
    return reaction.symbol + " has " + std::to_string(bases.size()) + " base methods: " + bases[0] + " and " + bases[1] + ". Remove one of them.";
}

namespace {

void checkMethods(Diagnostics& diag, const V2Records& records, const std::vector<MethodApplication>& methods, OperatesOn operatesOn,
                  const std::string& record, const std::string& path)
{
    const auto findSet = [&](const std::string& symbol) -> const MethodParameterSet* {
        for (const auto& set : records.parameter_sets)
            if (set.symbol == symbol)
                return &set;
        return parameterSetVariant(symbol);
    };
    int index = 0;
    for (const auto& app : methods)
    {
        const std::string where = path + "/methods/" + std::to_string(index++);
        const MethodSpec* spec = MethodCatalog::instance().find(app.method, operatesOn);
        if (!spec)
        {
            const bool defined = std::any_of(records.methods.begin(), records.methods.end(), [&](const auto& m) { return m.symbol == app.method; });
            if (!defined)
                report(diag, "V2-REF-003", record, where, "The method " + app.method + " is not known.");
            continue;
        }
        if (!spec->implemented)
            report(diag, "V2-MTH-008", record, where, "The method " + spec->id + " is known but does nothing.");
        checkRange(diag, app.applicability, record, where + "/applicability");
        checkRange(diag, app.region, record, where + "/region");   // an inverted region is never used: say so
        // a substance gets the same check from the binding (checkMethods, in Database::validate); a reaction only here
        if (operatesOn == OperatesOn::Reaction && !app.region.empty())
            report(diag, "V2-MTH-027", record, where + "/region",
                   spec->id + " has a region, but methods of its kind cannot be combined by region: regions select among water equations of state or among dielectric models.");

        const MethodParameterSet* set = nullptr;
        if (!app.parameter_set.empty())
        {
            set = findSet(app.parameter_set);
            if (!set || set->method != app.method)
                report(diag, "V2-REF-004", record, where, "The parameter set " + app.parameter_set + " is not found, or it belongs to another method.");
            if (set)
                for (const auto& p : app.parameters)
                    if (set->parameters.count(p.first))
                        report(diag, "V2-MTH-016", record, where + "/parameters/" + p.first,
                               "The parameter " + p.first + " replaces the value of the set " + app.parameter_set + ".");
        }
        if (spec->id == "LogKTable" && !app.table)
            report(diag, "V2-MTH-004", record, where, "The method " + spec->id + " needs a table of log K.");
        if (spec->id == "TPTable" && !app.table)
            report(diag, "V2-MTH-004", record, where, "The method " + spec->id + " needs a table.");

        const auto has = [&](const std::map<std::string, Quantity>& values, const std::string& name) {
            return values.count(name) > 0 || (set && set->parameters.count(name) > 0);
        };
        if (spec->piecewise)
        {
            for (size_t i = 0; i < app.segments.size(); ++i)
                if (std::isfinite(app.segments[i].t_min) && std::isfinite(app.segments[i].t_max) && !(app.segments[i].t_min < app.segments[i].t_max))
                    report(diag, "V2-APP-001", record, where + "/segments/" + std::to_string(i), "t_min is not below t_max.");
            for (const auto& segment : app.segments)
                for (const auto& p : spec->parameters)
                    if (p.required && !p.default_si && !has(segment.parameters, p.name))
                        report(diag, "V2-MTH-004", record, where, missingParameterMessage(*spec, p, " in a segment"));
            for (size_t i = 1; i < app.segments.size(); ++i)
                if (std::isfinite(app.segments[i].t_min) && std::isfinite(app.segments[i - 1].t_max) &&
                    std::fabs(app.segments[i].t_min - app.segments[i - 1].t_max) > 1e-9)
                    report(diag, "V2-MTH-006", record, where, "The segments overlap or leave a gap.");
            // each transition at a boundary between two segments (review of v2, S5)
            std::vector<double> boundaries;
            for (size_t i = 1; i < app.segments.size(); ++i)
                if (std::isfinite(app.segments[i].t_min))
                    boundaries.push_back(app.segments[i].t_min);
            if (app.transitions.size() > boundaries.size() && !app.transitions.empty())
                report(diag, "V2-MTH-025", record, where + "/transitions",
                       std::to_string(app.transitions.size()) + " transitions and " + std::to_string(boundaries.size()) + " boundaries: the last ones are not used.");
            for (size_t i = 0; i < app.transitions.size(); ++i)
            {
                const auto t = app.transitions[i].find("T");
                if (t == app.transitions[i].end())
                    continue;
                const bool atBoundary = std::any_of(boundaries.begin(), boundaries.end(), [&](double b) { return std::fabs(b - t->second.value) <= 0.01; });
                if (!atBoundary)
                    report(diag, "V2-MTH-025", record, where + "/transitions/" + std::to_string(i),
                           "The transition at " + std::to_string(t->second.value) + " K is not at a boundary of the segments.");
            }
        }
        else if (!app.table)
            for (const auto& p : spec->parameters)
                if (p.required && !p.default_si && !has(app.parameters, p.name))
                    report(diag, "V2-MTH-004", record, where, missingParameterMessage(*spec, p));

        // a volume method without the parameters of a variable volume uses the reference volume at every T and P
        const auto zero = [&](const std::string& name) {
            if (const auto it = app.parameters.find(name); it != app.parameters.end())
                return it->second.value == 0.0;
            if (set)
                if (const auto it = set->parameters.find(name); it != set->parameters.end())
                    return it->second.value == 0.0;
            return true;
        };
        if (spec->id == "MurnaghanHP98" && (zero("alpha0") || zero("kappa0")))
            report(diag, "V2-MTH-028", record, where, "MurnaghanHP98 has no alpha0 and kappa0: it calculates a constant volume, the reference volume at every T and P.");
        if (spec->id == "TaitHP11" && zero("kappa0"))
            report(diag, "V2-MTH-028", record, where, "TaitHP11 has no kappa0: it calculates a constant volume, the reference volume at every T and P.");
    }
}

// True if a path of a covariance block names a value that the record has
template <class Record, class Properties>
auto valueExists(const Record& record, const Properties& properties, const char* section, const std::string& path) -> bool
{
    if (path.rfind(std::string("/") + section + "/", 0) == 0)
    {
        const std::string name = path.substr(std::string(section).size() + 2);
        return std::any_of(properties.begin(), properties.end(), [&](const auto& p) { return toString(p.first) == name; });
    }
    // /methods/<index>/parameters/<name> or /methods/<index>/segments/<index>/parameters/<name>
    if (path.rfind("/methods/", 0) != 0)
        return false;
    const auto next = [&](size_t at) { return path.find('/', at); };
    const size_t afterIndex = next(9);
    if (afterIndex == std::string::npos)
        return false;
    const std::string text = path.substr(9, afterIndex - 9);
    if (text.empty() || text.find_first_not_of("0123456789") != std::string::npos)
        return false;
    const size_t index = std::stoul(text);
    if (index >= record.methods.size())
        return false;
    const auto& app = record.methods[index];
    const std::string rest = path.substr(afterIndex);
    if (rest.rfind("/parameters/", 0) == 0)
        return app.parameters.count(rest.substr(12)) > 0;
    if (rest.rfind("/segments/", 0) == 0)
    {
        const size_t slash = rest.find('/', 10);
        if (slash == std::string::npos || rest.rfind("/parameters/", slash) != slash)
            return false;
        const std::string number = rest.substr(10, slash - 10);
        if (number.empty() || number.find_first_not_of("0123456789") != std::string::npos)
            return false;
        const size_t segment = std::stoul(number);
        return segment < app.segments.size() && app.segments[segment].parameters.count(rest.substr(slash + 12)) > 0;
    }
    return false;
}

// Positive semi-definite: a Cholesky factorization that tolerates zero pivots, within the rounding of the largest diagonal value
auto positiveSemiDefinite(const std::vector<double>& m, size_t n) -> bool
{
    double largest = 0.0;
    for (size_t i = 0; i < n; ++i)
        largest = std::max(largest, std::fabs(m[i * n + i]));
    const double tolerance = 1e-12 * std::max(largest, 1e-300);
    std::vector<double> l(n * n, 0.0);
    for (size_t j = 0; j < n; ++j)
    {
        double diagonal = m[j * n + j];
        for (size_t k = 0; k < j; ++k)
            diagonal -= l[j * n + k] * l[j * n + k];
        if (diagonal < -tolerance)
            return false;
        const double root = diagonal > tolerance ? std::sqrt(diagonal) : 0.0;
        l[j * n + j] = root;
        for (size_t i = j + 1; i < n; ++i)
        {
            double value = m[i * n + j];
            for (size_t k = 0; k < j; ++k)
                value -= l[i * n + k] * l[j * n + k];
            if (root > 0.0)
                l[i * n + j] = value / root;
            else if (std::fabs(value) > std::sqrt(tolerance * std::max(largest, 1e-300)))
                return false;
        }
    }
    return true;
}

template <class Record, class Properties>
void checkCovariances(Diagnostics& diag, const Record& record, const Properties& properties, const char* section, const std::string& path)
{
    int index = 0;
    for (const auto& block : record.covariance)
    {
        const std::string where = path + "/covariances/" + std::to_string(index++);
        const size_t n = block.paths.size();
        if (block.matrix.size() != n * n)
        {
            report(diag, "V2-COV-003", record.symbol, where, "The matrix has " + std::to_string(block.matrix.size()) + " values for " + std::to_string(n) + " paths.");
            continue;
        }
        for (const auto& value : block.paths)
            if (!valueExists(record, properties, section, value))
                report(diag, "V2-COV-004", record.symbol, where, "The record has no value at " + value + ".");
        bool symmetric = true;
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < i; ++j)
            {
                const double a = block.matrix[i * n + j], b = block.matrix[j * n + i];
                symmetric = symmetric && std::fabs(a - b) <= 1e-12 * std::max(std::fabs(a), std::fabs(b));
            }
        if (!symmetric)
            report(diag, "V2-COV-001", record.symbol, where, "The matrix is not symmetric.");
        else if (!positiveSemiDefinite(block.matrix, n))
            report(diag, "V2-COV-002", record.symbol, where, "The matrix is not positive semi-definite.");
    }
}

} // namespace

namespace {

/// A method of log K reads log K (or dG without it) and dH, and derives dS and dG from them (logKReading): a given dS or dG that
/// differs from the derived one more than by rounding is not used, and is likely out of date. R of CODATA 1986: the R of
/// another set changes dG by about 6e-6 of its value, far below the limit.
void checkDerivedValues(Diagnostics& diag, const ReactionRecord& r, const std::string& id, const std::string& where)
{
    const auto value = [&](ReactionPropertyName name) -> const Quantity* {
        const auto it = r.reaction_properties.find(name);
        return it == r.reaction_properties.end() ? nullptr : &it->second;
    };
    const auto* logK = value(ReactionPropertyName::logK);
    const auto* dG = value(ReactionPropertyName::dG);
    const auto* dH = value(ReactionPropertyName::dH);
    const auto* dS = value(ReactionPropertyName::dS);
    const double Tr = r.reference_conditions.T;
    const double fromLogK = logK ? -R_CODATA1986 * Tr * std::log(10.0) * logK->value : 0.0;
    const auto number = [](double x) { char b[32]; std::snprintf(b, sizeof b, "%.6g", x); return std::string(b); };
    if (logK && dG && std::fabs(dG->value - fromLogK) > 1.0)
        report(diag, "V2-MTH-029", r.symbol, where, "The method " + id + " derives dG from log K: dG = " + number(fromLogK) + " J/mol, the record gives "
               + number(dG->value) + " J/mol, which is not read.");
    const double anchor = logK ? fromLogK : dG ? dG->value : 0.0;
    if ((logK || dG) && dH && dS)
    {
        const double derived = (dH->value - anchor) / Tr;
        if (std::fabs(dS->value - derived) > 0.01)
            report(diag, "V2-MTH-029", r.symbol, where, "The method " + id + " derives dS from " + (logK ? "log K" : "dG") + " and dH: dS = " + number(derived)
                   + " J/(mol K), the record gives " + number(dS->value) + " J/(mol K), which is not read.");
    }
}

/// What a method of log K can calculate from the reference values of the record (review of v2, B2): log K or dG is needed,
/// and dH or dS for van 't Hoff, and also dCp for constant dCp; else the method falls back to a simpler form.
void checkLogKInputs(Diagnostics& diag, const ReactionRecord& r, const std::string& path)
{
    const auto has = [&](ReactionPropertyName name) { return r.reaction_properties.count(name) > 0; };
    const bool energy = has(ReactionPropertyName::logK) || has(ReactionPropertyName::lnK) || has(ReactionPropertyName::dG);
    const bool heat = has(ReactionPropertyName::dH) || has(ReactionPropertyName::dS);
    for (std::size_t i = 0; i < r.methods.size(); ++i)
    {
        const std::string& id = r.methods[i].method;
        const std::string where = path + "/methods/" + std::to_string(i);
        if (readsReferenceValues(r.methods[i]) && r.methods[i].implementation != "gems")
            checkDerivedValues(diag, r, id, where);
        if (id != "LogKVantHoff" && id != "LogKConstantCp" && id != "LogKZeroEntropy")
            continue;
        if (!energy)
            report(diag, "V2-MTH-024", r.symbol, where, "The method " + id + " needs log K or dG at the reference temperature; the record gives neither.");
        else if (id == "LogKVantHoff" && !heat)
            report(diag, "V2-MTH-024", r.symbol, where, "LogKVantHoff needs dH or dS at the reference temperature: log K stays constant.");
        else if (id == "LogKConstantCp" && (!heat || !has(ReactionPropertyName::dCp)))
            report(diag, "V2-MTH-024", r.symbol, where,
                   std::string("LogKConstantCp needs dH or dS, and dCp: it falls back to ") + (heat ? "van 't Hoff (no dCp term)." : "a constant log K."));
    }
}

/// A volume of reaction that no method uses: the methods give a G that does not change with P (the engine leaves V not defined)
void checkUnusedVolume(Diagnostics& diag, const ReactionRecord& r, const std::string& path)
{
    const auto dV = r.reaction_properties.find(ReactionPropertyName::dV);
    if (dV == r.reaction_properties.end() || dV->second.value == 0.0 || r.methods.empty())
        return;
    for (const auto& m : r.methods)
    {
        const auto* spec = MethodCatalog::instance().find(m.method, OperatesOn::Reaction);
        if (!spec || (spec->depends_on != Dependence::None && spec->depends_on != Dependence::T))
            return;  // a method in P, or one ThermoFun does not know
        if (m.table && m.table->pressures.size() > 1)
            return;  // a table in P gives the volume
    }
    char value[32];
    std::snprintf(value, sizeof value, "%.6g", dV->second.value);
    report(diag, "V2-MTH-030", r.symbol, path + "/reaction_properties/dV",
           std::string("dV = ") + value + " is given, but no method of the reaction depends on P: V of the reaction is not defined; a substance defined by it takes dV for its constant volume.");
}

/// A substance defined by a reaction with its own pressure method: a model of P in the reaction wins (V2-MTH-031); else the own volume is used,
/// and a dV of the reaction that gives another volume at the reference state is reported (V2-MTH-032)
void checkPressureInTwoPlaces(Diagnostics& diag, const SubstanceRecord& s, const ReactionRecord& r, const std::map<std::string, const SubstanceRecord*>& substances,
                              const std::string& path)
{
    if (!hasOwnPressureMethod(s) || r.methods.empty())
        return;
    const bool base = std::any_of(s.methods.begin(), s.methods.end(), [](const auto& a) {
        const auto* spec = MethodCatalog::instance().find(a.method, OperatesOn::Substance);
        return spec && spec->contributes_to.base;
    });
    const bool fromReaction = s.preferred_property_source == PropertySource::Reaction || (!base && s.preferred_property_source != PropertySource::Direct);
    if (!fromReaction)
        return;
    if (methodsHavePressureModel(r))
    {
        report(diag, "V2-MTH-031", s.symbol, path + "/methods",
               "The substance has a pressure method, and its defining reaction " + r.symbol + " has a model of P: V comes from the reaction, the own method is not used.");
        return;
    }
    // the volume dV gives at the reference state, from the volumes of the records (a gas, and a record without V: no check)
    const auto dV = r.reaction_properties.find(ReactionPropertyName::dV);
    const auto own = s.standard_state_properties.find(PropertyName::V);
    if (dV == r.reaction_properties.end() || own == s.standard_state_properties.end())
        return;
    double sum = 0.0, nu = 0.0;
    for (const auto& [symbol, coefficient] : r.stoichiometry)
    {
        if (symbol == s.symbol)
        {
            nu = coefficient;
            continue;
        }
        const auto it = substances.find(symbol);
        if (it == substances.end())
            return;
        if (it->second->aggregate_state == AggregateState::Gas)
            continue;
        const auto& other = *it->second;
        const bool otherBase = std::any_of(other.methods.begin(), other.methods.end(), [](const auto& a) {
            const auto* spec = MethodCatalog::instance().find(a.method, OperatesOn::Substance);
            return spec && spec->contributes_to.base;
        });
        if (!other.defining_reaction.empty() && (other.preferred_property_source == PropertySource::Reaction || (!otherBase && other.preferred_property_source != PropertySource::Direct)))
            return;  // defined by a reaction: the engine takes the volume of its chain, not of its record
        const auto v = it->second->standard_state_properties.find(PropertyName::V);
        if (v == it->second->standard_state_properties.end())
            return;
        sum += coefficient * v->second.value;
    }
    if (nu == 0.0)
        return;
    const double fromChain = (dV->second.value - sum) / nu, ownV = own->second.value;  // m3/mol
    if (std::abs(fromChain - ownV) <= 1e-3 * std::max(std::abs(ownV), 1e-8))
        return;
    char text[160];
    std::snprintf(text, sizeof text, "The own volume %.6g m3/mol is used; dV of the reaction %s gives %.6g m3/mol at the reference state.", ownV, r.symbol.c_str(), fromChain);
    report(diag, "V2-MTH-032", s.symbol, path + "/standard_state_properties/V", text);
}

} // namespace

auto validateRecords(const V2Records& records, const FormulaParser& parseFormula) -> Diagnostics
{
    Diagnostics diag;
    std::map<std::string, const SubstanceRecord*> substances;
    std::map<std::string, const ReactionRecord*> reactions;
    for (const auto& r : records.substances)
        substances[r.symbol] = &r;
    for (const auto& r : records.reactions)
        reactions[r.symbol] = &r;
    std::set<std::string> sources;
    for (const auto& d : records.data_sources)
        sources.insert(d.symbol);

    if (records.dataset.status == DatasetStatus::Published && records.dataset.version.empty())
        report(diag, "V2-DS-001", records.dataset.symbol, "/thermodataset", "A published dataset needs a version.");

    for (const auto& r : records.substances)
    {
        const std::string path = "/substances/" + r.symbol;
        checkRange(diag, r.applicability, r.symbol, path + "/applicability");
        checkMethods(diag, records, r.methods, OperatesOn::Substance, r.symbol, path);
        checkTransformations(diag, r.methods, r.symbol, path);
        checkCovariances(diag, r, r.standard_state_properties, "standard_state_properties", path);
        if (!r.defining_reaction.empty())
        {
            const auto it = reactions.find(r.defining_reaction);
            if (it == reactions.end())
                report(diag, "V2-REF-001", r.symbol, path + "/defining_reaction", "The reaction " + r.defining_reaction + " is not in the database.");
            else if (std::none_of(it->second->stoichiometry.begin(), it->second->stoichiometry.end(), [&](const auto& s) { return s.first == r.symbol; }))
                report(diag, "V2-REF-001", r.symbol, path + "/defining_reaction", "The reaction " + r.defining_reaction + " does not name the substance.");
            else
                checkPressureInTwoPlaces(diag, r, *it->second, substances, path);
        }
        for (std::size_t i = 0; i < r.data_sources.size(); ++i)
            if (isReferenceCode(r.data_sources[i]) && !sources.empty() && !sources.count(r.data_sources[i]))
                report(diag, "V2-REF-005", r.symbol, path + "/data_sources/" + std::to_string(i), "The data source " + r.data_sources[i] + " is not in the database.");
    }

    // cycles through the defining reactions
    std::map<std::string, int> state;   // 1 on the path, 2 done
    std::vector<std::string> trail;
    std::set<std::string> reported;
    const std::function<void(const std::string&)> visit = [&](const std::string& symbol) {
        const auto substance = substances.find(symbol);
        if (substance == substances.end() || state[symbol] == 2)
            return;
        if (state[symbol] == 1)
        {
            std::string cycle;
            for (auto it = std::find(trail.begin(), trail.end(), symbol); it != trail.end(); ++it)
                cycle += *it + " -> ";
            if (reported.insert(symbol).second)
                report(diag, "V2-REF-010", symbol, "/substances/" + symbol + "/defining_reaction", "Cycle of defining reactions: " + cycle + symbol);
            return;
        }
        state[symbol] = 1;
        trail.push_back(symbol);
        // only a substance without methods takes its properties from the reaction
        const auto reaction = reactions.find(substance->second->defining_reaction);
        if (reaction != reactions.end() && substance->second->methods.empty())
            for (const auto& s : reaction->second->stoichiometry)
                if (s.first != symbol)
                    visit(s.first);
        trail.pop_back();
        state[symbol] = 2;
    };
    for (const auto& r : records.substances)
        visit(r.symbol);

    for (const auto& r : records.reactions)
    {
        const std::string path = "/reactions/" + r.symbol;
        checkRange(diag, r.applicability, r.symbol, path + "/applicability");
        checkMethods(diag, records, r.methods, OperatesOn::Reaction, r.symbol, path);
        if (const auto problem = reactionBaseMethodProblem(r); !problem.empty())
            report(diag, "V2-MTH-012", r.symbol, path + "/methods", problem);
        checkLogKInputs(diag, r, path);
        checkUnusedVolume(diag, r, path);
        checkCovariances(diag, r, r.reaction_properties, "reaction_properties", path);
        std::map<std::string, double> balance;
        bool complete = !r.stoichiometry.empty();
        for (const auto& s : r.stoichiometry)
        {
            const auto substance = substances.find(s.first);
            if (substance == substances.end())
            {
                report(diag, "V2-REF-002", r.symbol, path + "/stoichiometry", "The substance " + s.first + " is not in the database.");
                complete = false;
                continue;
            }
            try
            {
                for (const auto& element : parseFormula(substance->second->formula))
                    balance[element.first] += s.second * element.second;
            }
            catch (const std::exception&)
            {
                complete = false;
            }
        }
        if (complete)
            for (const auto& b : balance)
                if (std::fabs(b.second) > 1e-6)
                {
                    report(diag, "V2-RXN-002", r.symbol, path + "/stoichiometry", "The reaction is not balanced in " + b.first + " (" + std::to_string(b.second) + ").");
                    break;
                }
        for (std::size_t i = 0; i < r.data_sources.size(); ++i)
            if (isReferenceCode(r.data_sources[i]) && !sources.empty() && !sources.count(r.data_sources[i]))
                report(diag, "V2-REF-005", r.symbol, path + "/data_sources/" + std::to_string(i), "The data source " + r.data_sources[i] + " is not in the database.");
    }
    return diag;
}

} // namespace ThermoFun::model
