// Crash reports for an uncaught C++ exception (#81). The handler writes a report with the exception type and its
// what() text, then calls the previous handler (usually libc++abi's, which prints the same and calls abort).
#include "crash_report.h"

#include <cstdlib>
#include <cxxabi.h>
#include <exception>
#include <string>
#include <typeinfo>

namespace
{
	std::terminate_handler g_previous_terminate = nullptr;

	std::string current_exception_text()
	{
		std::string text;
		const std::type_info* type = abi::__cxa_current_exception_type();
		if (!type)
		{
			return "std::terminate was called with no active exception";
		}
		int status = 0;
		char* name = abi::__cxa_demangle(type->name(), nullptr, nullptr, &status);
		text = std::string("uncaught exception of type ") + (status == 0 && name ? name : type->name());
		std::free(name);
		try
		{
			throw;
		}
		catch (const std::exception& e)
		{
			text += std::string(": ") + e.what();
		}
		catch (...)
		{
		}
		return text;
	}

	[[noreturn]] void on_terminate()
	{
		std::string text;
		try
		{
			text = current_exception_text();
		}
		catch (...)
		{
			text = "uncaught exception (cannot read its type)";
		}
		h2_crash_report_event("C++ exception", text.c_str(), nullptr);
		if (g_previous_terminate && g_previous_terminate != on_terminate)
		{
			g_previous_terminate();
		}
		std::abort();
	}
} // namespace

extern "C" void h2_crash_install_terminate(void)
{
	std::terminate_handler old = std::set_terminate(on_terminate);
	if (old != on_terminate)
	{
		g_previous_terminate = old;
	}
}

extern "C" void h2_crash_check_terminate(void)
{
	if (std::get_terminate() != on_terminate)
	{
		h2_crash_install_terminate();
	}
}
