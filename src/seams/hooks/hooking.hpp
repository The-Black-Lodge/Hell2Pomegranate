// hell2pomegranate-owned hooking seam. Public shape matches the loader API mods and seams expect:
// detour_hook_helper::add / add_now / add_queue / execute_queue, and hooking::get_original<detour>().
// Every detour is a frida-gum replacement (ADR for #3), which patches safely without suspending threads.
// add and add_queue install when hooking is enabled (or at execute_queue), add_now installs immediately.
#pragma once

#include <string>
#include <vector>

namespace big
{
	// Implemented in hooking.cpp on frida-gum. Installs detour on target and stores the function it must call next in
	// *original. A second detour on the same target is chained in front of the first (as PolyHook stacks detours
	// upstream): calls go new detour -> previous detour -> the game's function.
	// Returns true when the detour is installed. If a chained replace fails, the previous detour is put back.
	bool h2_install_replacement(const std::string& name, void* target, void* detour, void** original);

	class hooking
	{
	public:
		explicit hooking();
		~hooking();

		void enable();
		void disable();

		class detour_hook_helper
		{
			friend hooking;

			struct pending
			{
				std::string name;
				void* target;
				void* detour;
				void** original;
			};

			static inline std::vector<pending> m_queue;
			static inline bool m_hooking_enabled = false;

			template<auto detour_function>
			struct hook_storage
			{
				static inline void* m_original = nullptr;
			};

			static void install(const pending& p)
			{
				h2_install_replacement(p.name, p.target, p.detour, p.original);
			}

		public:
			template<auto detour_function>
			static void* add_now(const std::string& name, void* target)
			{
				install({name, target, (void*)detour_function, &hook_storage<detour_function>::m_original});
				return nullptr;
			}

			template<auto detour_function>
			static void* add(const std::string& name, void* target)
			{
				pending p{name, target, (void*)detour_function, &hook_storage<detour_function>::m_original};
				if (m_hooking_enabled)
				{
					install(p);
				}
				else
				{
					m_queue.push_back(p);
				}
				return nullptr;
			}

			template<auto detour_function>
			static void* add_queue(const std::string& name, void* target)
			{
				m_queue.push_back({name, target, (void*)detour_function, &hook_storage<detour_function>::m_original});
				return nullptr;
			}

			static void* execute_queue()
			{
				for (const auto& p : m_queue)
				{
					install(p);
				}
				m_queue.clear();
				return nullptr;
			}

			template<auto detour_function>
			static void* original()
			{
				return hook_storage<detour_function>::m_original;
			}
		};

		template<auto detour_function>
		static auto get_original()
		{
			return reinterpret_cast<decltype(detour_function)>(detour_hook_helper::original<detour_function>());
		}

	private:
		bool m_enabled{};
	};

	inline hooking* g_hooking{};
} // namespace big
