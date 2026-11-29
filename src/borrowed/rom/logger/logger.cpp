// h2macos: borrowed from ReturnOfModdingBase src/logger/logger.cpp @ 693360501a (MIT, see src/borrowed/rom/LICENSE). Divergences are marked "h2macos:".
// h2macos: no #pragma once in a .cpp (-Wpragma-once-outside-header).
#include "logger.hpp"

#include "bits/bits.hpp"
#include "config/config.hpp"
// h2macos: no memory/module.hpp (PE parsing); see main_image_base below.
#include <mach-o/dyld.h>
#include <unistd.h>
#include "rom/rom.hpp"

#include <sstream>
#undef ERROR

namespace big
{
	uintptr_t main_image_base()
	{
		return (uintptr_t)_dyld_get_image_header(0);
	}

	template<typename TP>
	std::time_t to_time_t(TP tp)
	{
		using namespace std::chrono;
		auto sctp = time_point_cast<system_clock::duration>(tp - TP::clock::now() + system_clock::now());
		return system_clock::to_time_t(sctp);
	}

	logger::logger(std::string_view console_title, file file) :
	    m_did_console_exist(false),
	    m_console_logger(&logger::format_console),
	    m_console_title(console_title),
	    m_file(file)
	{
		if (rom::get_instance_id())
		{
			auto unique_file_name  = m_file.get_path();
			unique_file_name      += rom::get_instance_id_string();
			m_file                 = unique_file_name;
		}

		// h2macos: no Wine check; NO_COLOR, or stdout not being a terminal, selects the simple logger.
		if (const auto env_no_color = std::getenv("NO_COLOR"); !isatty(STDOUT_FILENO) || (env_no_color && strlen(env_no_color)))
		{
			LOG(DEBUG) << "Using simple logger.";
			m_console_logger = &logger::format_console_simple;
		}

		initialize();

		g_log = this;
	}

	logger::~logger()
	{
		g_log = nullptr;
	}

	void logger::initialize()
	{
		m_attach_console_cfg = big::config::general->bind("Logging", "Console Enabled", true, "Enables showing a console for log output.");

		// h2macos: no AttachConsole/AllocConsole. The loader mirrors stdout into its console window
		// (a Terminal following the log) when "Console Enabled" is set, so the console sink writes to stdout.
		handle_backups();
		open_outstreams();

		m_log_level_filter_console_cfg = big::config::general->bind("Logging", "Console LogLevels", "DEBUG, INFO, WARNING, ERROR", "Only displays the specified log levels in the console.");
		m_log_level_filter_file_cfg = big::config::general->bind("Logging", "File LogLevels", "DEBUG, INFO, WARNING, ERROR", "Only displays the specified log levels in the log file.");
		refresh_log_filter_values_from_config();

		Logger::Init();

		Logger::AddSink(
		    [this](LogMessagePtr msg)
		    {
			    const auto msg_lvl = msg->Level();
			    if (bits::has_bits_set((int*)&m_log_level_filter_file_value, (int)msg_lvl))
			    {
				    format_file(std::move(msg));
			    }
		    });

		Logger::AddSink(
		    [this](LogMessagePtr msg)
		    {
			    const auto msg_lvl = msg->Level();
			    if (bits::has_bits_set((int*)&m_log_level_filter_console_value, (int)msg_lvl))
			    {
				    (this->*m_console_logger)(std::move(msg));
			    }
		    });
	}

	void logger::destroy()
	{
		Logger::Destroy();
		close_outstreams();

		// h2macos: no Win32 console to restore or free.
	}

	void logger::handle_backups()
	{
		try
		{
			const auto backup_folder_path = m_file.get_path().parent_path() / "backup";

			if (!std::filesystem::exists(backup_folder_path))
			{
				std::filesystem::create_directories(backup_folder_path);
			}

			struct backup_file
			{
				std::string path; // h2macos: std::string (UTF-8) instead of std::wstring
				uintmax_t size;
				std::filesystem::file_time_type last_write;
			};

			std::vector<backup_file> files;
			uintmax_t total_size = 0;

			for (const auto& entry : std::filesystem::recursive_directory_iterator(backup_folder_path, std::filesystem::directory_options::skip_permission_denied | std::filesystem::directory_options::follow_directory_symlink))
			{
				if (entry.is_regular_file() && entry.path().extension() == ".log")
				{
					uintmax_t file_size  = entry.file_size();
					total_size          += file_size;
					files.emplace_back(entry.path().string(), file_size, entry.last_write_time());
				}
			}

			// Sort files by last write time, oldest first
			std::sort(files.begin(),
			          files.end(),
			          [](const auto& a, const auto& b)
			          {
				          return a.last_write < b.last_write;
			          });

			const auto now           = std::filesystem::file_time_type::clock::now();
			const auto age_threshold = std::chrono::hours(14 * 24);
			constexpr auto MB_100    = 100 * 1024 * 1024;

			// Delete logs older than 14 days, then keep deleting oldest until under 100MB
			for (auto it = files.begin(); it != files.end();)
			{
				const auto age          = now - it->last_write;
				bool is_expired         = age > age_threshold;
				bool is_over_size_limit = total_size > MB_100;

				if (!is_expired && !is_over_size_limit)
				{
					break;
				}

				if (std::filesystem::remove(it->path))
				{
					LOG(WARNING) << "Deleting backup file " << it->path;
					total_size -= it->size;
				}
				it = files.erase(it);
			}
		}
		catch (const std::exception& e)
		{
			LOG(WARNING) << "Exception while handling backups: " << e.what();
		}
		catch (...)
		{
			LOG(WARNING) << "Unknown exception while handling backups.";
		}

		try
		{
			if (m_file.exists())
			{
				auto file_time  = std::filesystem::last_write_time(m_file.get_path());
				auto time_t     = to_time_t(file_time);
				auto local_time = std::localtime(&time_t);

				m_file.move(std::format("./backup/{:0>2}-{:0>2}-{}-{:0>2}-{:0>2}-{:0>2}_{}",
				                        local_time->tm_mon + 1,
				                        local_time->tm_mday,
				                        local_time->tm_year + 1900,
				                        local_time->tm_hour,
				                        local_time->tm_min,
				                        local_time->tm_sec,
				                        m_file.get_path().filename().string().c_str()));
			}
		}
		catch (const std::exception& e)
		{
			LOG(WARNING) << "Exception while creating backup " << e.what();
		}
		catch (...)
		{
			LOG(WARNING) << "Unknown exception while creating backup.";
		}
	}

	void logger::open_outstreams()
	{
		if (m_attach_console_cfg->get_value())
		{
			m_console_out.open("/dev/stdout", std::ios_base::out | std::ios_base::app); // h2macos: stdout, not CONOUT$
		}

		m_file_out.open(m_file.get_path(), std::ios_base::out | std::ios_base::trunc);
	}

	void logger::close_outstreams()
	{
		if (m_attach_console_cfg->get_value())
		{
			m_console_out.close();
		}

		m_file_out.close();
	}

	const LogColor get_color(const eLogLevel level)
	{
		switch (level)
		{
		case DEBUG:   return LogColor::BLUE;
		case INFO:    return LogColor::GREEN;
		case WARNING: return LogColor::YELLOW;
		case ERROR:   return LogColor::RED;
		}
		return LogColor::WHITE;
	}

	const char* get_level_string(const eLogLevel level)
	{
		switch (level)
		{
		case DEBUG:   return "DEBUG";
		case INFO:    return "INFO";
		case WARNING: return "WARNING";
		case ERROR:   return "ERROR";
		}

		return "INFO";
	}

	static std::string get_local_timestamp(const std::chrono::system_clock::time_point& timestamp)
	{
		// TODO: This function is a bit sus, might get away with using to_time_t(TP tp) and what handle_backups is doing?

		using namespace std::chrono;

		auto time_t_timestamp = system_clock::to_time_t(timestamp);
		auto local_time       = *std::localtime(&time_t_timestamp);

		auto mks         = duration_cast<microseconds>(timestamp.time_since_epoch());
		std::string smks = std::to_string(mks.count() % 10'000'000);
		while (smks.size() < 7)
		{
			smks.insert(smks.begin(), '0');
		}

		return std::format("{}:{}:{}.{}", local_time.tm_hour, local_time.tm_min, local_time.tm_sec, smks);
	}

	void logger::format_console(const LogMessagePtr msg)
	{
		const auto color = get_color(msg->Level());

		const auto timestamp = get_local_timestamp(msg->Timestamp());
		const auto& location = msg->Location();
		const auto level     = msg->Level();

		const auto file = std::filesystem::path(location.file_name()).filename().string();

		m_console_out << "[" << timestamp << "]" << ADD_COLOR_TO_STREAM(color) << "[" << get_level_string(level) << "/" << file << ":"
		              << location.line() << "] " << RESET_STREAM_COLOR << msg->Message() << std::flush;
	}

	void logger::format_console_simple(const LogMessagePtr msg)
	{
		const auto color = get_color(msg->Level());

		const auto timestamp = get_local_timestamp(msg->Timestamp());
		const auto& location = msg->Location();
		const auto level     = msg->Level();

		const auto file = std::filesystem::path(location.file_name()).filename().string();

		m_console_out << "[" << timestamp << "]"
		              << "[" << get_level_string(level) << "/" << file << ":" << location.line() << "] " << msg->Message();

		m_console_out.flush();
	}

	void logger::format_file(const LogMessagePtr msg)
	{
		if (!m_file_out.is_open())
		{
			return;
		}

		const auto timestamp = get_local_timestamp(msg->Timestamp());
		const auto& location = msg->Location();
		const auto level     = msg->Level();

		const auto file = std::filesystem::path(location.file_name()).filename().string();

		m_file_out << "[" << timestamp << "]"
		           << "[" << get_level_string(level) << "/" << file << ":" << location.line() << "] " << msg->Message();

		m_file_out.flush();
	}

	void logger::refresh_log_filter_values_from_config()
	{
		auto init_log_filter = [](toml_v2::config_file::config_entry<const char*>* cfg, int* flag)
		{
			const auto str = cfg->get_value();
			auto res       = *flag;
			if (str.contains("DEBUG") || str.contains("VERBOSE"))
			{
				res |= DEBUG;
			}
			if (str.contains("INFO"))
			{
				res |= INFO;
			}
			if (str.contains("WARNING"))
			{
				res |= WARNING;
			}
			if (str.contains("ERROR") || str.contains("FATAL"))
			{
				res |= ERROR;
			}

			*flag = res;
		};
		init_log_filter(m_log_level_filter_console_cfg, (int*)&m_log_level_filter_console_value);
		init_log_filter(m_log_level_filter_file_cfg, (int*)&m_log_level_filter_file_value);
	}
} // namespace big
