// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2026 ThermoFun contributors

#ifndef THERMOFUN_BATCH_BATCHKEYS_H
#define THERMOFUN_BATCH_BATCHKEYS_H

// The keys of a batch setup and of the rules that choose records, in one table: the checks of BatchSetup and RecordRules read
// the names and the allowed words from it, and BatchSetup::schema() writes the JSON Schema from it. Internal (not installed).

#include <string>
#include <vector>

namespace ThermoFun {
namespace detail {

/// One key of a block
struct BatchKey
{
    std::string name;
    std::string schema;               ///< the JSON Schema of its value, as JSON text (a $ref to a block of the table, or a type)
    std::vector<std::string> words;   ///< the allowed words, the default first; empty: not a word
    std::string description;
};

/// One block: "setup", "engine", "conditions", "values", "result", "property", "compare", "output", "substance_rule", "reaction_rule"
struct BatchBlock
{
    std::string name;
    std::string description;
    std::vector<BatchKey> keys;
};

/// All blocks, the setup first
auto batchBlocks() -> const std::vector<BatchBlock>&;

/// The names of the keys of a block
auto batchKeyNames(const std::string& block) -> std::vector<std::string>;

/// The allowed words of a key of a block, the default first
auto batchKeyWords(const std::string& block, const std::string& key) -> const std::vector<std::string>&;

/// The JSON Schema (2020-12) of a batch setup, as JSON text
auto batchSchema() -> std::string;

} // namespace detail
} // namespace ThermoFun

#endif
