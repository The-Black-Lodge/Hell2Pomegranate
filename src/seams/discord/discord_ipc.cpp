// Hell2Pomegranate platform seam for Hell2Modding src/discord/discord_ipc.cpp @ a800697: see the header. The frame handling
// (header/payload reassembly, limits, partial writes) follows upstream; only the I/O primitives differ.
#include "discord/discord_ipc.hpp"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace big::discord
{
	namespace
	{
		constexpr std::size_t maximum_payload = 64 * 1024;

		enum class io_result
		{
			complete,
			timeout,
			cancelled,
			error
		};

		std::string posix_error(const char* operation, int code)
		{
			return std::string(operation) + " failed (errno " + std::to_string(code) + "): " + std::strerror(code);
		}

		class deadline
		{
		public:
			explicit deadline(std::uint32_t timeout) :
			    m_start(std::chrono::steady_clock::now()),
			    m_timeout(timeout)
			{
			}

			std::uint32_t remaining() const
			{
				const auto elapsed = (std::uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - m_start).count();
				return elapsed >= m_timeout ? 0 : m_timeout - (std::uint32_t)elapsed;
			}

		private:
			std::chrono::steady_clock::time_point m_start;
			std::uint32_t m_timeout;
		};

		// One read or write of up to `size` bytes on the non-blocking socket, waiting (poll) until it can progress,
		// the deadline passes or `cancel` is set.
		io_result transfer(int sock, bool writing, void* buffer, std::size_t size, const cancel_signal* cancel, const deadline& limit, std::size_t& transferred, std::string& error)
		{
			transferred = 0;
			for (;;)
			{
				if (cancel && cancel->is_set())
				{
					return io_result::cancelled;
				}
				const ssize_t n = writing ? ::send(sock, buffer, size, 0) : ::recv(sock, buffer, size, 0);
				if (n > 0)
				{
					transferred = (std::size_t)n;
					return io_result::complete;
				}
				if (n == 0)
				{
					error = "Discord IPC peer closed the connection or made no I/O progress";
					return io_result::error;
				}
				if (errno == EINTR)
				{
					continue;
				}
				if (errno != EAGAIN && errno != EWOULDBLOCK)
				{
					error = posix_error(writing ? "Writing Discord IPC" : "Reading Discord IPC", errno);
					return io_result::error;
				}

				const std::uint32_t wait = limit.remaining();
				if (wait == 0)
				{
					return io_result::timeout;
				}
				pollfd fds[2] = {{sock, (short)(writing ? POLLOUT : POLLIN), 0}, {cancel ? cancel->fd() : -1, POLLIN, 0}};
				const int ready = ::poll(fds, cancel ? 2 : 1, (int)wait);
				if (ready < 0 && errno != EINTR)
				{
					error = posix_error("Waiting for Discord IPC", errno);
					return io_result::error;
				}
				if (ready == 0)
				{
					return io_result::timeout;
				}
			}
		}

		std::uint32_t decode_integer(const unsigned char* bytes)
		{
			return static_cast<std::uint32_t>(bytes[0]) | (static_cast<std::uint32_t>(bytes[1]) << 8) | (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
		}

		void encode_integer(unsigned char* bytes, std::uint32_t value)
		{
			for (unsigned int i = 0; i < 4; ++i)
			{
				bytes[i] = static_cast<unsigned char>(value >> (i * 8));
			}
		}

		// discord-rpc connection_unix.cpp: the first of XDG_RUNTIME_DIR, TMPDIR, TMP, TEMP that is set, else /tmp.
		std::string ipc_directory()
		{
			for (const char* name : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
			{
				if (const char* value = std::getenv(name); value && *value)
				{
					std::string dir = value;
					while (dir.size() > 1 && dir.back() == '/')
					{
						dir.pop_back();
					}
					return dir;
				}
			}
			return "/tmp";
		}
	} // namespace

	cancel_signal::cancel_signal()
	{
		int fds[2];
		if (::pipe(fds) == 0)
		{
			m_read  = fds[0];
			m_write = fds[1];
			::fcntl(m_read, F_SETFL, O_NONBLOCK);
			::fcntl(m_write, F_SETFL, O_NONBLOCK);
			::fcntl(m_read, F_SETFD, FD_CLOEXEC);
			::fcntl(m_write, F_SETFD, FD_CLOEXEC);
		}
	}

	cancel_signal::~cancel_signal()
	{
		if (m_read >= 0)
		{
			::close(m_read);
		}
		if (m_write >= 0)
		{
			::close(m_write);
		}
	}

	bool cancel_signal::valid() const
	{
		return m_read >= 0 && m_write >= 0;
	}

	void cancel_signal::set()
	{
		// The byte is never read back, so the pipe stays readable: a manual-reset event.
		const char byte = 1;
		(void)!::write(m_write, &byte, 1);
	}

	bool cancel_signal::is_set() const
	{
		return wait(0);
	}

	bool cancel_signal::wait(std::uint32_t timeout_ms) const
	{
		pollfd fd{m_read, POLLIN, 0};
		for (;;)
		{
			const int ready = ::poll(&fd, 1, (int)timeout_ms);
			if (ready < 0 && errno == EINTR)
			{
				continue;
			}
			return ready > 0;
		}
	}

	int cancel_signal::fd() const
	{
		return m_read;
	}

	ipc_connection::~ipc_connection()
	{
		close();
	}

	bool ipc_connection::connect(std::string& error)
	{
		error.clear();
		const std::string dir = ipc_directory();
		for (int index = 0; index < 10; ++index)
		{
			const int code = connect_path(dir + "/discord-ipc-" + std::to_string(index));
			if (code == 0)
			{
				error.clear();
				return true;
			}
			// No Discord at this index (upstream: ERROR_FILE_NOT_FOUND / ERROR_PATH_NOT_FOUND).
			if (code != ENOENT && code != ECONNREFUSED && error.empty())
			{
				error = posix_error("Opening Discord IPC socket", code);
			}
		}
		return false;
	}

	int ipc_connection::connect_path(const std::string& path)
	{
		close();
		sockaddr_un address{};
		address.sun_family = AF_UNIX;
		if (path.size() >= sizeof(address.sun_path))
		{
			return ENAMETOOLONG;
		}
		std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

		m_socket = ::socket(AF_UNIX, SOCK_STREAM, 0);
		if (m_socket < 0)
		{
			const int code = errno;
			m_socket       = -1;
			return code;
		}
		::fcntl(m_socket, F_SETFD, FD_CLOEXEC);
		// A write to a socket Discord has closed must fail with EPIPE, not raise SIGPIPE and end the game.
		const int on = 1;
		::setsockopt(m_socket, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof(on));

		if (::connect(m_socket, (const sockaddr*)&address, sizeof(address)) != 0)
		{
			const int code = errno;
			close();
			return code;
		}
		::fcntl(m_socket, F_SETFL, ::fcntl(m_socket, F_GETFL) | O_NONBLOCK);
		return 0;
	}

	bool ipc_connection::write(std::uint32_t opcode, std::string_view payload, const cancel_signal* cancel, std::uint32_t timeout_ms, std::string& error)
	{
		error.clear();
		if (!is_open())
		{
			error = "Cannot write Discord IPC: connection is closed";
			return false;
		}
		if (payload.size() > maximum_payload)
		{
			error = "Discord IPC payload exceeds the 65536-byte limit";
			return false;
		}
		const deadline limit(timeout_ms);
		std::vector<unsigned char> bytes(8 + payload.size());
		encode_integer(bytes.data(), opcode);
		encode_integer(bytes.data() + 4, static_cast<std::uint32_t>(payload.size()));
		std::copy(payload.begin(), payload.end(), bytes.begin() + 8);

		std::size_t position = 0;
		while (position < bytes.size())
		{
			std::size_t count      = 0;
			const io_result result = transfer(m_socket, true, bytes.data() + position, bytes.size() - position, cancel, limit, count, error);
			if (result != io_result::complete)
			{
				if (result == io_result::timeout)
				{
					error = "Discord IPC write timed out";
				}
				else if (result == io_result::cancelled)
				{
					error = "Discord IPC write cancelled";
				}
				// A partially sent frame cannot be retried on the same byte stream
				close();
				return false;
			}
			position += count;
			if (position < bytes.size() && limit.remaining() == 0)
			{
				error = "Discord IPC write timed out";
				close();
				return false;
			}
		}
		return true;
	}

	read_result ipc_connection::read(ipc_frame& frame, const cancel_signal* cancel, std::uint32_t timeout_ms, std::string& error)
	{
		error.clear();
		if (!is_open())
		{
			error = "Cannot read Discord IPC: connection is closed";
			return read_result::error;
		}
		const deadline limit(timeout_ms);
		for (;;)
		{
			if (m_header_size == m_header.size() && !m_header_decoded)
			{
				m_opcode                   = decode_integer(m_header.data());
				const std::uint32_t length = decode_integer(m_header.data() + 4);
				if (length > maximum_payload)
				{
					error = "Discord IPC peer sent a payload exceeding the 65536-byte limit";
					close();
					return read_result::error;
				}
				m_payload.resize(length);
				m_header_decoded = true;
			}
			if (m_header_decoded && m_payload_size == m_payload.size())
			{
				frame.opcode     = m_opcode;
				frame.payload    = std::move(m_payload);
				m_payload        = {};
				m_header_size    = 0;
				m_header_decoded = false;
				m_payload_size   = 0;
				return read_result::frame;
			}

			const bool reading_header = !m_header_decoded;
			void* buffer = reading_header ? static_cast<void*>(m_header.data() + m_header_size) : static_cast<void*>(m_payload.data() + m_payload_size);
			const std::size_t remaining = reading_header ? m_header.size() - m_header_size : m_payload.size() - m_payload_size;
			std::size_t count           = 0;
			const io_result result      = transfer(m_socket, false, buffer, remaining, cancel, limit, count, error);
			if (reading_header)
			{
				m_header_size += count;
			}
			else
			{
				m_payload_size += count;
			}
			if (result == io_result::timeout)
			{
				return read_result::timeout;
			}
			if (result == io_result::cancelled)
			{
				return read_result::cancelled;
			}
			if (result == io_result::error)
			{
				close();
				return read_result::error;
			}
			// Preserve every completed byte, even when the frame exceeds this call's deadline
			if (limit.remaining() == 0)
			{
				return read_result::timeout;
			}
		}
	}

	void ipc_connection::close()
	{
		if (is_open())
		{
			::close(m_socket);
		}
		m_socket         = -1;
		m_header_size    = 0;
		m_header_decoded = false;
		m_payload.clear();
		m_payload_size = 0;
		m_opcode       = 0;
	}

	bool ipc_connection::is_open() const
	{
		return m_socket >= 0;
	}
} // namespace big::discord
