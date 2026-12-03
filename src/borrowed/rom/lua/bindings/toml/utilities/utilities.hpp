// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/bindings/toml/utilities/utilities.hpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#ifndef UTILITIES_H
#define UTILITIES_H

#include <cstddef>
#include <lua/bindings/toml/Options.hpp>
#include <lua/sol_include.hpp>
#include <optional>
#include <string>
#include <toml.hpp>
#include <variant>

/// Converts `toml::source_position` into a formatted `std::string`.
///
/// Example: "line 194, column 17"
std::string sourcePositionToString(toml::source_position s);

/// Converts `toml:parse_error` into a formatted `std::string`.
///
/// Examples:
///
/// * If `source.begin == source.end`: "Error while parsing value: could not determine value type
/// (at line 58, column 17)"
/// * If `source.begin != source.end`: "Error while parsing value: could not determine value type
/// (from line 58, column 17 to line 59, column 4)"
std::string parseErrorToString(toml::parse_error e);

/// Inserts the values in `e` into `table`.
void parseErrorToTable(toml::parse_error e, sol::table &table);

/// Takes a Lua table, with keys representing flag names, and values
toml::format_flags tableToFormatFlags(sol::optional<sol::table> t);

Options tableToOptions(sol::optional<sol::table> t);

/// `std::string` description of `sol::type`.
std::string solLuaDataTypeToString(sol::type type, bool withPrefix = false);

std::optional<std::string> keyToString(sol::object key);

/// Gets a string containing TOML from `index` in the Lua stack, and converts it to a
/// `toml::table`, and returns that table.
///
/// If conversion fails, an error table is pushed to the stack, and an integer from `luaL_error` is
/// returned.
///
/// If a string is not on the stack, then an integer from `luaL_argerror` is returned.
std::variant<int, toml::table *> getTableFromStringInState(sol::state_view state, int index = 1);

#endif /* UTILITIES_H */
