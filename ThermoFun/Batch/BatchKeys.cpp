// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#include <ThermoFun/Batch/BatchKeys.h>
#include <stdexcept>
#include <nlohmann/json.hpp>

namespace ThermoFun {
namespace detail {

namespace {

using json = nlohmann::ordered_json;

const char* const text = R"({"type": "string"})";
const char* const word = R"({"type": "string"})";
const char* const words = R"({"oneOf": [{"type": "string"}, {"type": "array", "items": {"type": "string"}}]})";
const char* const symbols = R"({"type": "array", "items": {"type": "string"}})";

auto makeBlocks() -> std::vector<BatchBlock>
{
    return {
        {"setup", "A batch setup: with what to calculate (database, engine), where (conditions), what (results) and how to give the results (output).", {
            {"database", text, {}, "The database file, found next to the setup file. In Python, also a Database or an engine."},
            {"template", words, {}, "A template or a list of templates: they go under the setup, a later one over an earlier one, and the setup over them."},
            {"from_templates", words, {}, "The templates a saved setup was made from (written by save; information only)."},
            {"engine", R"({"$ref": "#/$defs/engine"})", {}, "With what to calculate: the options and conventions of the engine, the sources of single records."},
            {"conditions", R"({"$ref": "#/$defs/conditions"})", {}, "Where: T and P."},
            {"results", R"({"type": "array", "items": {"$ref": "#/$defs/result"}})", {}, "What: one entry for each result table."},
            {"output", R"({"$ref": "#/$defs/output"})", {}, "How to give the results: units, digits, layout, file."},
        }},
        {"engine", "The engine of the setup, of a result or of a comparison.", {
            {"options", R"({"type": "object"})", {}, "The options of the engine by their names (docs/reference/engine-preferences.md): solvent_symbol, property_source, round_to_uncertainty, physical_constants, method_implementation, ..."},
            {"conventions", R"({"type": "object", "properties": {"standard_state": {"type": "object", "properties": {"pressure": {"type": ["string", "number"]}, "concentration_scale": {"type": "string"}}, "additionalProperties": false}, "energy_reference": {"type": "object", "properties": {"elements": {"type": "string"}, "water": {"type": "string"}}, "additionalProperties": false}}, "additionalProperties": false})", {}, "The conventions of the results (docs/reference/conventions.md)."},
            {"property_sources", R"({"type": "object", "additionalProperties": {"type": "string"}})", {}, "Where the properties of single records come from: {Calcite: reaction, R1: reactants}."},
        }},
        {"conditions", "T and P.", {
            {"T", R"({"$ref": "#/$defs/values"})", {}, "The temperatures: a list, {values, unit} or {from, to, step, unit}. Default unit K."},
            {"P", R"({"$ref": "#/$defs/values"})", {}, "The pressures: a list, {values, unit} or {from, to, step, unit}; the word saturation is the saturation pressure of water. Default unit Pa."},
            {"points", word, {"grid", "pairs"}, "grid: every T with every P; pairs: the first T with the first P, and so on."},
            {"vary_first", word, {"P", "T"}, "The condition that changes from one row to the next."},
        }},
        {"values", "The values of T or of P.", {
            {"values", R"({"type": "array", "items": {"type": ["number", "string"]}})", {}, "The values; saturation in P."},
            {"from", R"({"type": "number"})", {}, "The first value."},
            {"to", R"({"type": "number"})", {}, "The last value."},
            {"step", R"({"type": "number"})", {}, "The step."},
            {"unit", text, {}, "The unit: K, degC, Pa, bar, MPa, ..."},
        }},
        {"result", "One result table: its records, properties and comparisons; its own engine, conditions or output replace those of the setup key by key.", {
            {"name", text, {}, "The name of the result table."},
            {"description", text, {}, "A text."},
            {"substances", R"({"$ref": "#/$defs/substances"})", {}, "Symbols, a rule, or a list of symbols and rules (docs/reference/paths-and-rules.md)."},
            {"reactions", R"({"$ref": "#/$defs/reactions"})", {}, "Symbols or equations, a rule, or a list of them."},
            {"properties", R"({"type": "array", "items": {"oneOf": [{"type": "string"}, {"$ref": "#/$defs/property"}]}})", {}, "A name, or {name, show, unit, digits, number_format, label}. Substance: G, H, S, Cp, Cv, V, U, A. Reaction: logK, lnK, dG, dH, dS, dCp, dCv, dV, dU, dA. Water: density, epsilon, bornZ, ... Route: contribution:<method>:<property>, terms:<method>:<name>, variables:<method>:<name>."},
            {"compare", R"({"type": "array", "items": {"$ref": "#/$defs/compare"}})", {}, "The result once for each entry, each with its own columns."},
            {"compare_difference", R"({"type": "boolean"})", {}, "For each property, a column with the difference of each entry to the first one."},
            {"engine", R"({"$ref": "#/$defs/engine"})", {}, "The engine of this result."},
            {"conditions", R"({"$ref": "#/$defs/conditions"})", {}, "The conditions of this result."},
            {"output", R"({"$ref": "#/$defs/output"})", {}, "The output of this result."},
        }},
        {"property", "A property of a result.", {
            {"name", text, {}, "The property."},
            {"show", word, {"value", "uncertainty", "ddt", "ddp", "status"}, "What to show of it."},
            {"unit", text, {}, "Its unit."},
            {"digits", R"({"type": "integer"})", {}, "Its decimals."},
            {"number_format", word, {"floating", "fixed", "scientific"}, "Its number format."},
            {"label", text, {}, "The head of its column."},
        }},
        {"compare", "One entry of compare: it starts from the setup and changes only what it gives.", {
            {"label", text, {}, "The name of its columns."},
            {"database", text, {}, "Another database file."},
            {"replace", R"({"type": "object", "additionalProperties": {"oneOf": [{"type": "object", "additionalProperties": {"type": ["string", "object"]}}, {"type": "array", "minItems": 1, "items": {"type": ["string", "object"]}}]}})", {}, "Other methods for some records: {record: {old method: new method}}, or {record: [methods]} for all its methods."},
            {"engine", R"({"$ref": "#/$defs/engine"})", {}, "Other options or conventions."},
        }},
        {"output", "How to give the results.", {
            {"file", text, {}, "The file; its extension says the format, unless file_format does."},
            {"file_format", word, {"csv", "md", "tex"}, "The format of the file."},
            {"number_format", word, {"floating", "fixed", "scientific"}, "The number format."},
            {"digits", R"({"oneOf": [{"type": "integer"}, {"type": "object", "additionalProperties": {"type": "integer"}}]})", {}, "The decimals: one number, or for each property, T and P."},
            {"units", R"({"type": "object", "additionalProperties": {"type": "string"}})", {}, "The unit of a property whose entry gives none, of T and of P: {G: kJ/mol, T: K}."},
            {"layout", word, {"long", "wide", "grid"}, "long: a row for each record and condition; wide: a column for each record; grid: a grid for each property."},
            {"grid_across", word, {"P", "T"}, "For grid: the condition across."},
            {"rows_by", word, {"substance", "condition"}, "For long: the rows of one record together, or of one condition."},
            {"csv_separator", text, {}, "The separator of a CSV file."},
            {"undefined", text, {}, "The text for a value that is not defined (NaN), or number: the number the calculation gave."},
            {"provenance", word, {"header", "file", "none"}, "header: lines first in the file; file: <file>.provenance.yaml with the whole setup; none."},
        }},
        {"substance_rule", "A rule that chooses substances: all its keys must hold.", {
            {"class", words, {}, "Of this class, or of one of a list: component, gas_fluid, aqueous_solute, water_solvent, surface_species, site_moiety, other."},
            {"aggregate_state", words, {}, "In this state, or in one of a list: gas, aqueous, crystal and others."},
            {"elements", symbols, {}, "With all of these elements, and maybe others."},
            {"only_elements", symbols, {}, "With no other elements; the charge does not count."},
            {"charge", R"({"oneOf": [{"type": "number"}, {"type": "array", "items": {"type": "number"}}]})", {}, "With this charge, or one of a list."},
            {"match", words, {}, "With a symbol like this, or like one of a list: * is any text, ? one character."},
            {"exclude", words, {}, "Leaves out these symbols, with * and ? too."},
        }},
        {"reaction_rule", "A rule that chooses reactions: all its keys must hold.", {
            {"elements", symbols, {}, "With all of these elements (of all its species)."},
            {"only_elements", symbols, {}, "With no other elements (of all its species)."},
            {"involving", symbols, {}, "With all of these species."},
            {"match", words, {}, "With a symbol like this, or like one of a list: * is any text, ? one character."},
            {"exclude", words, {}, "Leaves out these symbols, with * and ? too."},
        }},
    };
}

auto block(const std::string& name) -> const BatchBlock&
{
    for (const auto& b : batchBlocks())
        if (b.name == name)
            return b;
    throw std::logic_error("no block " + name + " of a batch setup");
}

auto keySchema(const BatchKey& key) -> json
{
    json s = json::parse(key.schema);
    if (!key.words.empty())
    {
        s["enum"] = key.words;
        s["default"] = key.words.front();
    }
    s["description"] = key.description;
    return s;
}

auto blockSchema(const BatchBlock& b) -> json
{
    json properties = json::object();
    for (const auto& key : b.keys)
        properties[key.name] = keySchema(key);
    return json{{"type", "object"}, {"description", b.description}, {"properties", properties}, {"additionalProperties", false}};
}

} // namespace

auto batchBlocks() -> const std::vector<BatchBlock>&
{
    static const auto blocks = makeBlocks();
    return blocks;
}

auto batchKeyNames(const std::string& name) -> std::vector<std::string>
{
    std::vector<std::string> out;
    for (const auto& key : block(name).keys)
        out.push_back(key.name);
    return out;
}

auto batchKeyWords(const std::string& name, const std::string& key) -> const std::vector<std::string>&
{
    for (const auto& k : block(name).keys)
        if (k.name == key)
            return k.words;
    throw std::logic_error("no key " + key + " in the block " + name + " of a batch setup");
}

auto batchSchema() -> std::string
{
    json defs = json::object();
    for (const auto& b : batchBlocks())
        if (b.name != "setup")
            defs[b.name] = blockSchema(b);
    // T and P: a list, or a block of values
    json values = defs["values"];
    defs["values"] = json{{"description", "A list of values, {values, unit} or {from, to, step, unit}."},
                          {"oneOf", json::array({json{{"type", "array"}, {"items", json{{"type", json::array({"number", "string"})}}}}, values})}};
    // the records of a result: a symbol, a rule, or a list of symbols and rules
    for (const char* kind : {"substances", "reactions"})
    {
        const std::string rule = std::string("#/$defs/") + (kind == std::string("substances") ? "substance_rule" : "reaction_rule");
        const json one = json{{"oneOf", json::array({json{{"type", "string"}}, json{{"$ref", rule}}})}};
        defs[kind] = json{{"description", std::string("The ") + kind + " of a result: a symbol, a rule, or a list of symbols and rules."},
                          {"oneOf", json::array({one["oneOf"][0], one["oneOf"][1], json{{"type", "array"}, {"items", one}}})}};
    }
    json schema = blockSchema(block("setup"));
    json out = json{{"$schema", "https://json-schema.org/draft/2020-12/schema"},
                    {"$id", "https://raw.githubusercontent.com/thermohub/thermofun/master/ThermoFun/Batch/batch.schema.json"},
                    {"title", "ThermoFun batch setup"}};
    for (auto& item : schema.items())
        out[item.key()] = item.value();
    out["$defs"] = defs;
    return out.dump(1);
}

} // namespace detail
} // namespace ThermoFun
