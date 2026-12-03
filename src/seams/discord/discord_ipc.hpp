// Hell2Pomegranate platform seam for Hell2Modding src/discord/discord_ipc.hpp @ a800697 (MIT, see src/borrowed/h2m/LICENSE):
// the Discord IPC connection over the Unix-domain socket Discord opens on macOS (discord-ipc-0..9 in $TMPDIR, as
// discord-rpc's connection_unix.cpp looks for it), instead of the Windows named pipe. Same class and framing
// (opcode, length, JSON, little-endian); Windows' cancel event (HANDLE) becomes a cancel_signal and DWORD timeouts
// become milliseconds.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace big::discord
{
	// A manual-reset event that poll() can wait on (a pipe): once set, it stays set.
	class cancel_signal
	{
	public:
		cancel_signal();
		~cancel_signal();
		cancel_signal(const cancel_signal&)            = delete;
		cancel_signal& operator=(const cancel_signal&) = delete;

		bool valid() const;
		void set();
		bool is_set() const;
		// Waits up to timeout_ms for the signal; true if it was set.
		bool wait(std::uint32_t timeout_ms) const;
		int fd() const;

	private:
		int m_read  = -1;
		int m_write = -1;
	};

	struct ipc_frame
	{
		std::uint32_t opcode = 0;
		std::string payload;
	};

	enum class read_result
	{
		frame,
		timeout,
		cancelled,
		error
	};

	// All operations, including close, belong to a single worker thread
	class ipc_connection
	{
	public:
		ipc_connection() = default;
		~ipc_connection();
		ipc_connection(const ipc_connection&)            = delete;
		ipc_connection& operator=(const ipc_connection&) = delete;

		bool connect(std::string& error);
		bool write(std::uint32_t opcode, std::string_view payload, const cancel_signal* cancel, std::uint32_t timeout_ms, std::string& error);
		read_result read(ipc_frame& frame, const cancel_signal* cancel, std::uint32_t timeout_ms, std::string& error);
		void close();
		bool is_open() const;

	private:
		int connect_path(const std::string& path);
		int m_socket = -1;
		std::array<unsigned char, 8> m_header{};
		std::size_t m_header_size = 0;
		bool m_header_decoded     = false;
		std::uint32_t m_opcode    = 0;
		std::string m_payload;
		std::size_t m_payload_size = 0;
	};
} // namespace big::discord
