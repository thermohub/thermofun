// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#ifndef THERMOFUN_RECORDTEMPLATES_H
#define THERMOFUN_RECORDTEMPLATES_H

// Templates of data in the v2 format: a whole file or one record, with a placeholder <...> for each value to give (the text in it
// says what, and the unit of a number). A text with a placeholder left is refused when it is read (V2-TPL-001), with its path.
// Python: tf.records.catalog(), tf.records.template(name), tf.methods.template(id).

#include <string>
#include <vector>

namespace ThermoFun {

/// A row of the catalog of the record templates
struct RecordTemplateInfo
{
    std::string name;      ///< for example "substance-aqueous"
    std::string summary;   ///< the first line of the file, a comment: what it makes
    std::string kind;      ///< "database" (a whole file), "element", "substance" or "reaction" (a file of one record)
    std::string source;    ///< "library", or the path of a file of THERMOFUN_TEMPLATE_PATH
};

/// The record templates: those of the library, and the YAML files in the folder `records` of each folder of
/// THERMOFUN_TEMPLATE_PATH (a file with the name of a template of the library replaces it).
auto recordTemplateCatalog() -> std::vector<RecordTemplateInfo>;

/// One row of the catalog; an error names the templates there are
auto recordTemplateCatalog(const std::string& name) -> RecordTemplateInfo;

/// The text (YAML) of a record template
auto recordTemplate(const std::string& name) -> std::string;

/// A method of a record, as YAML: `method: <id>` and its parameters, each a placeholder with its unit; the parameters that a
/// record can leave out are in a comment. Made from the method catalog, so it always fits the code.
/// @param operatesOn "substance", "reaction" or empty (the first method with this id)
auto methodTemplate(const std::string& id, const std::string& operatesOn = "") -> std::string;

} // namespace ThermoFun

#endif
