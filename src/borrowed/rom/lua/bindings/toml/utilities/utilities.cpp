// Hell2Pomegranate: borrowed from ReturnOfModdingBase src/lua/bindings/toml/utilities/utilities.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "Hell2Pomegranate:".
#include "utilities.hpp"
#include "hell2pomegranate/lua_error.hpp" // Hell2Pomegranate: Lua errors raised outside C++ catch handlers (#19)

#include "lua/bindings/toml/Options.hpp"
#include "toml.hpp"

#include <iostream>
#include <map>

using toml::format_flags;

static std::map<format_flags, bool> defaultFlags = std::map<toml::format_flags, bool>{{format_flags::quote_dates_and_times, false}, {format_flags::quote_infinities_and_nans, false}, {format_flags::allow_literal_strings, false}, {format_flags::allow_multi_line_strings, false}, {format_flags::allow_real_tabs_in_strings, false}, {format_flags::allow_unicode_strings, true}, {format_flags::allow_binary_integers, true}, {format_flags::allow_hexadecimal_integers, true}, {format_flags::allow_octal_integers, true}, {format_flags::indent_sub_tables, false}, {format_flags::indentation, true}, {format_flags::relaxed_float_precision, false}, {format_flags::terse_key_value_pairs, false}};

// Hell2Pomegranate: upstream makes the Lua names from the C++ names. This is a list of the options that mods can use, with
// their Lua names. Other options aren't here because upstream can't find their names, so they've never had any
// effect. Adding one would change the files that mods save. The name for indentation is empty for the same reason.
struct format_flag_name
{
	format_flags flag;
	const char* lua_name;
};

static constexpr format_flag_name k_format_flag_names[] = {
    {format_flags::none, "none"}, // no effect
    {format_flags::quote_dates_and_times, "quoteDatesAndTimes"},
    {format_flags::quote_infinities_and_nans, "quoteInfinitiesAndNans"},
    {format_flags::allow_literal_strings, "allowLiteralStrings"},
    {format_flags::allow_multi_line_strings, "allowMultiLineStrings"},
    {format_flags::allow_real_tabs_in_strings, "allowRealTabsInStrings"},
    {format_flags::allow_unicode_strings, "allowUnicodeStrings"},
    {format_flags::allow_binary_integers, "allowBinaryIntegers"},
    {format_flags::indentation, ""},
};

std::string sourcePositionToString(toml::source_position s)
{
	return "line " + std::to_string(s.line) + ", column " + std::to_string(s.column);
}

std::string parseErrorToString(toml::parse_error e)
{
	auto source = e.source();

	return std::string(e.what()) + " ("
	       + (source.begin == source.end ?
	              "at " + sourcePositionToString(source.begin) :
	              "from " + sourcePositionToString(source.begin) + "to " + sourcePositionToString(source.end))
	       + ")";
}

inline void sourcePositionToTable(sol::table &table, toml::source_position s)
{
	table["line"]   = s.line;
	table["column"] = s.column;
};

void parseErrorToTable(toml::parse_error e, sol::table &table)
{
	auto source = e.source();

	auto beginTable = sol::table(table.lua_state(), sol::create);
	auto endTable   = sol::table(table.lua_state(), sol::create);

	sourcePositionToTable(beginTable, source.begin);
	sourcePositionToTable(endTable, source.end);
	table["reason"] = std::string(e.what());
	table["begin"]  = beginTable;
	table["end"]    = endTable;
}

inline toml::format_flags defaultFormatFlags()
{
	auto flags = format_flags();

	for (auto [flag, isAllowed] : defaultFlags)
	{
		flags |= isAllowed ? flag : flags;
	}

	return flags;
}

void addFlag(toml::format_flags &flags, sol::table &flagsTable, toml::format_flags flagToAdd, const char* luaName) // Hell2Pomegranate: luaName
{
	auto tableFlag = flagsTable[luaName] /* Hell2Pomegranate */;

	if (tableFlag.valid())
	{
		flags |= tableFlag.get<bool>() ? flagToAdd : flags;
	}
	else
	{
		// Use default
		flags |= defaultFlags[flagToAdd] ? flagToAdd : flags;
	};
}

toml::format_flags tableToFormatFlags(sol::optional<sol::table> t)
{
	auto flags = format_flags();

	// Set default flags.
	if (!t)
	{
		flags = defaultFormatFlags();
		return flags;
	}

	auto table = t.value();

	// User passed an empty table to clear all flags.
	if (table.empty())
	{
		return flags;
	}

	// Hell2Pomegranate: the table above
	for (const auto &[flag, luaName] : k_format_flag_names)
	{
		addFlag(flags, table, flag, luaName);
	}

	return flags;
}

Options tableToOptions(sol::optional<sol::table> t)
{
	if (!t)
	{
		return Options();
	}

	auto table                      = t.value();
	auto options                    = Options();
	options.formattedIntsAsUserData = table["formattedIntsAsUserData"].get_or(Options().formattedIntsAsUserData);
	options.temporalTypesAsUserData = table["temporalTypesAsUserData"].get_or(Options().temporalTypesAsUserData);

	return options;
}

std::optional<std::string> keyToString(sol::object key)
{
	switch (key.get_type())
	{
	case sol::type::string:        return key.as<std::string>(); break;
	case sol::type::number:        return std::to_string(key.as<int64_t>()); break;
	case sol::type::boolean:       return std::string(key.as<bool>() ? "true" : "false"); break;
	case sol::type::none:
	case sol::type::lua_nil:       return "<nil>"; break;
	case sol::type::thread:        return "<thread>"; break;
	case sol::type::function:      return "<function>"; break;
	case sol::type::userdata:      return "<userdata>"; break;
	case sol::type::lightuserdata: return "<userdata>"; break;
	case sol::type::table:         return "<table>"; break;
	case sol::type::poly:          return "<poly>"; break;
	}
	return std::optional<std::string>();
}

std::string solLuaDataTypeToString(sol::type type, bool withPrefix)
{
	switch (type)
	{
	case sol::type::lightuserdata: return "lightUserData";
	case sol::type::userdata:      return "userData";
	case sol::type::boolean:       return std::string(withPrefix ? "a " : "") + "boolean";
	case sol::type::function:      return std::string(withPrefix ? "a" : "") + "function";
	case sol::type::lua_nil:       return "nil";
	case sol::type::none:          return "none";
	case sol::type::number:        return std::string(withPrefix ? "a " : "") + "number";
	case sol::type::thread:        return std::string(withPrefix ? "a " : "") + "thread";
	case sol::type::table:         return std::string(withPrefix ? "a " : "") + "table";
	case sol::type::poly:          return "poly";
	case sol::type::string:        return std::string(withPrefix ? "a " : "") + "string";
	default:                       return "none";
	}
}

std::variant<int, toml::table *> getTableFromStringInState(sol::state_view state, int index)
{
	auto L = state.lua_state();
	bool h2_raise_9 = false; // Hell2Pomegranate: see hell2pomegranate/lua_error.hpp (#19)
	try
	{
		if (auto toml = sol::stack::get<std::optional<std::string>>(L, 1))
		{
			std::string document = sol::stack::get<std::string>(L, index);

			auto res = new toml::table(toml::parse(document));
			return res;
		}
		else
		{
			return luaL_argerror(L, index, "A string containing a TOML document should be the first argument");
		}
	}
	catch (toml::parse_error &e)
	{
		auto table = state.create_table();
		parseErrorToTable(e, table);
		sol::stack::push(state.lua_state(), table);
		h2_raise_9 = true; // Hell2Pomegranate: error value pushed above; raised after the handler (#19)
	}
	catch (std::exception &e)
	{
		h2_push_lua_error(state.lua_state(), (std::string("An error occurred during conversion: ") + e.what()).c_str()); h2_raise_9 = true; // Hell2Pomegranate: raised after the handler (#19)
	}
	if (h2_raise_9)
	{
		return lua_error(state.lua_state());
	}

	return 0; // Hell2Pomegranate: not reached. Each try path returns and each catch sets h2_raise_9 (#84).
}
