// Hell2Pomegranate: borrowed from Hell2Modding src/discord/discord_presence.hpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE). Divergences are marked "Hell2Pomegranate:".
#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <discord/discord_ipc.hpp> // Hell2Pomegranate: cancel_signal (upstream: a Windows event HANDLE)

namespace big::discord
{
	struct activity
	{
		std::string details;
		std::string large_image;
		std::string large_text;
		std::string state;
		std::int64_t start_timestamp = 0;
		bool operator==(const activity&) const = default;
	};

	class presence_service
	{
	public:
		presence_service() = default;
		~presence_service();
		presence_service(const presence_service&)            = delete;
		presence_service& operator=(const presence_service&) = delete;

		void start(std::string application_id, activity menu_activity);
		void stop();
		void submit_activity(activity value);
		void reset_to_menu();

	private:
		void run();
		void update_connection(bool connected, std::string error = {}, bool informational = false);
		std::mutex m_mutex;
		std::mutex m_lifecycle_mutex;
		std::optional<activity> m_activity;
		std::optional<activity> m_menu_activity;
		std::string m_application_id;
		cancel_signal* m_cancel = nullptr; // Hell2Pomegranate: upstream HANDLE
		std::thread m_worker;
		bool m_started   = false;
		bool m_stopped   = false;
		bool m_connected = false;
		std::string m_reported_error;
	};

	presence_service& service();
} // namespace big::discord
