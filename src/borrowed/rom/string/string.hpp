// Hell2Pomegranate string helpers. Lives under borrowed/rom so existing includes keep working.
#pragma once

#include <cctype>
#include <cstring>
#include <locale>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

namespace big::string
{
	inline bool starts_with(const char* prefix, const char* text)
	{
		return std::strncmp(prefix, text, std::strlen(prefix)) == 0;
	}

	template<typename T>
	inline std::enable_if_t<std::is_same_v<T, std::string>, T> get_text_value(std::string text)
	{
		return text;
	}

	template<typename T>
	inline std::enable_if_t<!std::is_same_v<T, std::string>, T> get_text_value(std::string text)
	{
		T value{};
		std::stringstream(text) >> value;
		return value;
	}

	template<typename T = std::string>
	inline std::vector<T> split(const std::string& text, const char delim, size_t max_splits = std::string::npos)
	{
		std::vector<T> result;
		std::string part;
		std::stringstream input(text);
		size_t splits = 0;
		const size_t limit = max_splits == std::string::npos ? max_splits : max_splits - 1;

		while (std::getline(input, part, delim))
		{
			if (splits < limit)
			{
				result.push_back(get_text_value<T>(part));
				++splits;
				continue;
			}

			std::string rest;
			if (std::getline(input, rest, '\0'))
			{
				part += delim + rest;
			}
			result.push_back(get_text_value<T>(part));
			break;
		}

		return result;
	}

	template<typename T = std::string>
	inline std::vector<T> split(const std::string& text, const std::string& delim, size_t max_splits = std::string::npos)
	{
		std::vector<T> result;
		size_t start  = 0;
		size_t splits = 0;
		const size_t limit = max_splits == std::string::npos ? max_splits : max_splits - 1;

		for (size_t end; (end = text.find(delim, start)) != std::string::npos && splits < limit; ++splits)
		{
			result.push_back(get_text_value<T>(text.substr(start, end - start)));
			start = end + delim.size();
		}
		result.push_back(get_text_value<T>(text.substr(start)));
		return result;
	}

	inline std::string replace(const std::string& original, const std::string& old_value, const std::string& new_value)
	{
		std::string result = original;
		for (size_t pos = 0; (pos = result.find(old_value, pos)) != std::string::npos;)
		{
			result.replace(pos, old_value.size(), new_value);
			pos += new_value.size();
		}
		return result;
	}

	inline std::string to_lower(const std::string& input)
	{
		std::string result = input;
		const std::locale loc;
		for (char& ch : result)
		{
			ch = std::tolower(ch, loc);
		}
		return result;
	}

	inline std::string to_upper(const std::string& input)
	{
		std::string result = input;
		const std::locale loc;
		for (char& ch : result)
		{
			ch = std::toupper(ch, loc);
		}
		return result;
	}

	inline void ltrim(std::string& s)
	{
		s.erase(s.begin(),
		        std::find_if(s.begin(),
		                     s.end(),
		                     [](unsigned char ch)
		                     {
			                     return !std::isspace(ch);
		                     }));
	}

	inline void rtrim(std::string& s)
	{
		s.erase(std::find_if(s.rbegin(),
		                     s.rend(),
		                     [](unsigned char ch)
		                     {
			                     return !std::isspace(ch);
		                     })
		            .base(),
		        s.end());
	}

	inline void trim(std::string& s)
	{
		rtrim(s);
		ltrim(s);
	}
} // namespace big::string
