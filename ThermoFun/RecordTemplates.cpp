// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#include <ThermoFun/RecordTemplates.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <ThermoFun/Methods/MethodCatalog.h>

namespace ThermoFun::model::detail {
struct BuiltinFile { const char* name; const unsigned char* text; unsigned long size; };
extern const BuiltinFile builtin_record_templates[];
extern const unsigned long builtin_record_template_count;
} // namespace ThermoFun::model::detail

namespace ThermoFun {

namespace {

auto readFile(const std::filesystem::path& path) -> std::string
{
    std::ifstream file(path);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}

/// The folders `records` of the folders of THERMOFUN_TEMPLATE_PATH, as the batch templates find theirs
auto userFiles() -> std::map<std::string, std::filesystem::path>
{
    std::map<std::string, std::filesystem::path> out;
    const char* value = std::getenv("THERMOFUN_TEMPLATE_PATH");
    std::stringstream folders(value ? value : "");
#ifdef _WIN32
    const char separator = ';';
#else
    const char separator = ':';
#endif
    for (std::string folder; std::getline(folders, folder, separator);)
    {
        if (folder.empty())
            continue;
        std::error_code ignored;
        for (const auto& entry : std::filesystem::directory_iterator(std::filesystem::path(folder) / "records", ignored))
            if (const auto extension = entry.path().extension(); extension == ".yaml" || extension == ".yml")
                out.emplace(entry.path().stem().string(), entry.path());
    }
    return out;
}

auto firstComment(const std::string& text) -> std::string
{
    const std::string line = text.substr(0, text.find('\n'));
    if (line.size() < 2 || line[0] != '#')
        return "";
    return line.substr(line.find_first_not_of("# "));
}

auto kindOf(const std::string& text) -> std::string
{
    std::stringstream lines(text);
    for (std::string line; std::getline(lines, line);)
    {
        if (line.rfind("record_type:", 0) == 0)
        {
            std::string kind = line.substr(12);
            kind.erase(0, kind.find_first_not_of(' '));
            return kind.substr(0, kind.find_first_of(" #\r"));
        }
        if (line.rfind("thermohub:", 0) == 0)
            return "database";
    }
    return "database";
}

auto all() -> std::map<std::string, std::pair<std::string, std::string>>   // name -> (text, source)
{
    std::map<std::string, std::pair<std::string, std::string>> out;
    for (unsigned long i = 0; i < model::detail::builtin_record_template_count; ++i)
    {
        const auto& file = model::detail::builtin_record_templates[i];
        out[std::filesystem::path(file.name).stem().string()] = {std::string(reinterpret_cast<const char*>(file.text), file.size), "library"};
    }
    for (const auto& [name, path] : userFiles())
        out[name] = {readFile(path), path.string()};
    return out;
}

} // namespace

auto recordTemplateCatalog() -> std::vector<RecordTemplateInfo>
{
    std::vector<RecordTemplateInfo> out;
    for (const auto& [name, file] : all())
        out.push_back({name, firstComment(file.first), kindOf(file.first), file.second});
    return out;
}

auto recordTemplateCatalog(const std::string& name) -> RecordTemplateInfo
{
    std::string names;
    for (auto& row : recordTemplateCatalog())
    {
        if (row.name == name)
            return row;
        names += (names.empty() ? "" : ", ") + row.name;
    }
    throw std::invalid_argument("There is no record template " + name + ". There are: " + names + ".");
}

auto recordTemplate(const std::string& name) -> std::string
{
    const auto files = all();
    if (const auto it = files.find(name); it != files.end())
        return it->second.first;
    recordTemplateCatalog(name);   // fails, with the names there are
    return "";
}

auto methodTemplate(const std::string& id, const std::string& operatesOn) -> std::string
{
    std::optional<model::OperatesOn> on;
    if (operatesOn == "substance")
        on = model::OperatesOn::Substance;
    else if (operatesOn == "reaction")
        on = model::OperatesOn::Reaction;
    else if (!operatesOn.empty())
        throw std::invalid_argument("operatesOn is substance, reaction or empty, not " + operatesOn + ".");
    const auto* spec = model::MethodCatalog::instance().find(id, on);
    if (!spec)
        throw std::invalid_argument("There is no method " + id + ". tf.methods.catalog() lists them.");
    const auto unit = [](const std::string& u) { return u == "1" ? std::string("number") : u; };
    std::string required, optional;
    for (const auto& p : spec->parameters)
    {
        if (p.model_parameter || !p.used)
            continue;
        if (p.required)
            required += "    " + p.name + ": <" + unit(p.si_unit) + ">\n";
        else
            optional += (optional.empty() ? "" : ", ") + p.name + " (" + unit(p.si_unit) + ")";
    }
    std::string out = "# " + spec->title + ". Parameters in SI; give units: {...} next to parameters for other units.\n";
    out += "method: " + spec->id + "\n";
    if (spec->piecewise && !required.empty())   // the parameters of each T interval
    {
        std::string indented;
        std::stringstream lines(required);
        for (std::string line; std::getline(lines, line);)
            indented += "      " + line.substr(line.find_first_not_of(' ')) + "\n";
        out += "segments:   # one for each T interval\n  - t_min: <K>\n    t_max: <K>\n    parameters:\n" + indented;
    }
    else if (!required.empty())
        out += "parameters:\n" + required;
    if (!optional.empty())
        out += "# parameters that can be given too: " + optional + "\n";
    return out;
}

} // namespace ThermoFun
