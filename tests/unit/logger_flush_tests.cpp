// Tests for the AsyncLogger patch (#128): FlushQueue and the worker never run the sinks at the same time, the flush
// never waits for a new message, and Destroy always ends.
#include "test.hpp"

#include "logger/logger.hpp"

#include <AsyncLogger/Logger.hpp>
#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using namespace h2test;
using namespace std::chrono_literals;

namespace
{
	// Runs work on its own thread. Returns false if it does not end in 5 seconds. The thread is left on its own
	// then, so the test reports the failure and does not stop.
	bool ends_in_time(std::function<void()> work)
	{
		auto done = std::make_shared<std::atomic<bool>>(false);
		std::thread([work = std::move(work), done] {
			work();
			*done = true;
		}).detach();
		for (int i = 0; i < 500 && !*done; ++i)
		{
			std::this_thread::sleep_for(10ms);
		}
		return *done;
	}

	struct test_sink
	{
		std::string prefix;
		std::atomic<int> inside{0};
		std::atomic<int> most_inside{0};
		std::mutex lines_mutex;
		std::vector<std::string> lines;

		void operator()(const LogMessagePtr& msg)
		{
			const std::string text = msg->Message();
			if (!text.starts_with(prefix))
			{
				return; // a line from another test
			}
			const int now = ++inside;
			int most      = most_inside.load();
			while (now > most && !most_inside.compare_exchange_weak(most, now))
			{
			}
			std::this_thread::yield(); // give another thread a chance to come in, if it can
			{
				std::lock_guard lock(lines_mutex);
				lines.push_back(text);
			}
			--inside;
		}
	};

	void add_test_sink(test_sink& sink)
	{
		Logger::AddSink([&sink](LogMessagePtr msg) { sink(msg); });
	}

	void finish()
	{
		Logger::FlushQueue();
		Logger::Destroy();
		Logger::ClearSinks();
	}
} // namespace

TEST("the log flush and the log worker never run the sinks at the same time (#128)")
{
	test_sink sink;
	sink.prefix = "flush-race ";
	Logger::Init();
	add_test_sink(sink);

	constexpr int k_threads = 4, k_lines = 500;
	std::atomic<bool> writing{true};
	std::thread flusher([&] {
		while (writing)
		{
			Logger::FlushQueue();
		}
	});
	std::vector<std::thread> writers;
	for (int t = 0; t < k_threads; ++t)
	{
		writers.emplace_back([t] {
			for (int i = 0; i < k_lines; ++i)
			{
				LOG(INFO) << "flush-race " << t << " " << i;
			}
		});
	}
	for (auto& writer : writers)
	{
		writer.join();
	}
	writing = false;
	flusher.join();
	finish();

	CHECK(sink.most_inside == 1);
	CHECK(sink.lines.size() == k_threads * k_lines);
	// The lines of each thread keep their order.
	std::map<int, int> next;
	bool in_order = true;
	for (const auto& line : sink.lines)
	{
		int t = -1, i = -1;
		std::sscanf(line.c_str(), "flush-race %d %d", &t, &i);
		in_order = in_order && i == next[t];
		next[t] = i + 1;
	}
	CHECK(in_order);
}

TEST("the log flush returns when the worker takes the last message (#128)")
{
	test_sink sink;
	sink.prefix = "flush-wait ";
	Logger::Init();
	add_test_sink(sink);

	bool all_returned = true;
	for (int i = 0; i < 2000 && all_returned; ++i)
	{
		LOG(INFO) << "flush-wait " << i;
		all_returned = ends_in_time([] { Logger::FlushQueue(); });
	}
	CHECK(all_returned);
	finish();
	CHECK(sink.lines.size() == 2000);
}

TEST("Destroy ends after a flush, and Init works again (#128)")
{
	test_sink sink;
	sink.prefix = "flush-destroy ";
	Logger::Init();
	add_test_sink(sink);
	LOG(INFO) << "flush-destroy 1";
	Logger::FlushQueue();
	CHECK(ends_in_time([] { Logger::Destroy(); }));
	CHECK(ends_in_time([] { Logger::Destroy(); })); // a second Destroy does nothing

	// A line after Destroy waits in the queue. The next Init writes it.
	LOG(INFO) << "flush-destroy 2";
	Logger::Init();
	finish();
	CHECK(sink.lines.size() == 2);
	CHECK(sink.lines.size() == 2 && sink.lines[1] == "flush-destroy 2\n"); // LogCapture ends each line with a newline
}
