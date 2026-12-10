// Hell2Pomegranate: the lovely patch table rebuild flag (#108 "Hot reload"). See lovely_rebuild.hpp.
#include "hell2pomegranate/lovely_rebuild.hpp"

#include <atomic>

namespace h2_lovely_rebuild
{
	namespace
	{
		std::atomic<bool> g_requested{false};
	} // namespace

	void request()
	{
		g_requested.store(true);
	}

	bool take()
	{
		return g_requested.exchange(false);
	}
} // namespace h2_lovely_rebuild
