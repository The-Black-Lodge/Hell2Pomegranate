#include "logger.hpp"

#include "bits/bits.hpp"
#include "config/config.hpp"
#include "hell2pomegranate/saved_logs.hpp"
#include "rom/rom.hpp"

#include <mach-o/dyld.h>
#include <sstream>
#include <unistd.h>
#undef ERROR

namespace big
{
	// Hell2Pomegranate (#132): HH:MM:SS.ffffff. Upstream (ReturnOfModdingBase src/logger/logger.cpp:286) takes the
	// microseconds modulo 10,000,000, so the fraction repeated the last digit of the seconds, and it wrote no leading
	// zeros: "22:24:5.5519641" was 22:24:05.519641.
	std::string log_time_text(const std::tm& local_time, long long microseconds_since_epoch)
	{
		const long long fraction = ((microseconds_since_epoch % 1'000'000) + 1'000'000) % 1'000'000;
		return std::format("{:02}:{:02}:{:02}.{:06}", local_time.tm_hour, local_time.tm_min, local_time.tm_sec, fraction);
	}

	namespace
	{
		template<typename TP>
		std::time_t to_time_t(TP tp)
		{
			using namespace std::chrono;
			auto sctp = time_point_cast<system_clock::duration>(tp - TP::clock::now() + system_clock::now());
			return system_clock::to_time_t(sctp);
		}

		LogColor color_for(eLogLevel level)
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

		const char* level_name(eLogLevel level)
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

		std::string local_timestamp(const std::chrono::system_clock::time_point& timestamp)
		{
			using namespace std::chrono;

			// Hell2Pomegranate (#132): localtime_r, so that the call is safe on any thread.
			const auto time_t_timestamp = system_clock::to_time_t(timestamp);
			std::tm local_time{};
			localtime_r(&time_t_timestamp, &local_time);

			const auto mks = duration_cast<microseconds>(timestamp.time_since_epoch()).count();
			return log_time_text(local_time, mks);
		}

		std::string source_file_name(const LogMessagePtr& msg)
		{
			return std::filesystem::path(msg->Location().file_name()).filename().string();
		}

		void apply_level_filter(toml_v2::config_file::config_entry<const char*>* cfg, int* flag)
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
		}
	}

	uintptr_t main_image_base()
	{
		return (uintptr_t)_dyld_get_image_header(0);
	}

	logger::logger(std::string_view console_title, file file) :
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

		// Colour only when stdout is a terminal and NO_COLOR is unset.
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

		// No AttachConsole/AllocConsole. When console logging is on, the sink writes to stdout; the loader may
		// mirror that into a Terminal window that follows the log.
		handle_backups();
		open_outstreams();

		m_log_level_filter_console_cfg = big::config::general->bind("Logging", "Console LogLevels", "DEBUG, INFO, WARNING, ERROR", "Only displays the specified log levels in the console.");
		m_log_level_filter_file_cfg = big::config::general->bind("Logging", "File LogLevels", "DEBUG, INFO, WARNING, ERROR", "Only displays the specified log levels in the log file.");
		refresh_log_filter_values_from_config();

		Logger::Init();

		Logger::AddSink(
		    [this](LogMessagePtr msg)
		    {
			    if (bits::has_bits_set((int*)&m_log_level_filter_file_value, (int)msg->Level()))
			    {
				    format_file(std::move(msg));
			    }
		    });

		Logger::AddSink(
		    [this](LogMessagePtr msg)
		    {
			    if (bits::has_bits_set((int*)&m_log_level_filter_console_value, (int)msg->Level()))
			    {
				    (this->*m_console_logger)(std::move(msg));
			    }
		    });
	}

	void logger::destroy()
	{
		Logger::Destroy();
		// Hell2Pomegranate (#128): the sinks use this object, so remove them before it goes. Upstream keeps them, and a
		// later log line runs a sink of a destroyed logger.
		Logger::ClearSinks();
		close_outstreams();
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
				std::string path;
				uintmax_t size;
				std::filesystem::file_time_type last_write;
			};

			std::vector<backup_file> files;
			uintmax_t total_size = 0;

			// Only logs this logger saved, directly in the backup folder. Do not follow links or touch other files.
			for (const auto& path : h2_saved_logs(backup_folder_path))
			{
				const uintmax_t file_size = std::filesystem::file_size(path);
				total_size += file_size;
				files.emplace_back(path.string(), file_size, std::filesystem::last_write_time(path));
			}

			std::sort(files.begin(),
			          files.end(),
			          [](const auto& a, const auto& b)
			          {
				          return a.last_write < b.last_write;
			          });

			const auto now           = std::filesystem::file_time_type::clock::now();
			const auto age_threshold = std::chrono::hours(14 * 24);
			constexpr auto MB_100    = 100 * 1024 * 1024;

			for (auto it = files.begin(); it != files.end();)
			{
				const auto age          = now - it->last_write;
				const bool is_expired   = age > age_threshold;
				const bool over_budget  = total_size > MB_100;

				if (!is_expired && !over_budget)
				{
					break;
				}

				if (std::filesystem::is_regular_file(std::filesystem::symlink_status(it->path)) && std::filesystem::remove(it->path))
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
			m_console_out.open("/dev/stdout", std::ios_base::out | std::ios_base::app);
		}

		// If the backup move failed, the old log is still here. Do not truncate it. If the path is a link, do not
		// follow it. Write this run to an unused name, or skip the file sink.
		const auto path = h2_new_log_path(m_file.get_path());
		if (path.empty())
		{
			LOG(ERROR) << "Hell2Pomegranate will not open the log file, so the old log is not lost: " << m_file.get_path();
			return;
		}
		m_file = file{path};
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

	void logger::format_console(const LogMessagePtr msg)
	{
		const auto color     = color_for(msg->Level());
		const auto timestamp = local_timestamp(msg->Timestamp());
		const auto level     = msg->Level();
		const auto file      = source_file_name(msg);

		m_console_out << "[" << timestamp << "]" << ADD_COLOR_TO_STREAM(color) << "[" << level_name(level) << "/" << file << ":"
		              << msg->Location().line() << "] " << RESET_STREAM_COLOR << msg->Message() << std::flush;
	}

	void logger::format_console_simple(const LogMessagePtr msg)
	{
		const auto timestamp = local_timestamp(msg->Timestamp());
		const auto level     = msg->Level();
		const auto file      = source_file_name(msg);

		m_console_out << "[" << timestamp << "]"
		              << "[" << level_name(level) << "/" << file << ":" << msg->Location().line() << "] " << msg->Message();
		m_console_out.flush();
	}

	void logger::format_file(const LogMessagePtr msg)
	{
		if (!m_file_out.is_open())
		{
			return;
		}

		const auto timestamp = local_timestamp(msg->Timestamp());
		const auto level     = msg->Level();
		const auto file      = source_file_name(msg);

		m_file_out << "[" << timestamp << "]"
		           << "[" << level_name(level) << "/" << file << ":" << msg->Location().line() << "] " << msg->Message();
		m_file_out.flush();
	}

	void logger::refresh_log_filter_values_from_config()
	{
		apply_level_filter(m_log_level_filter_console_cfg, (int*)&m_log_level_filter_console_value);
		apply_level_filter(m_log_level_filter_file_cfg, (int*)&m_log_level_filter_file_value);
	}
} // namespace big
