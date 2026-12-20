// Hell2Pomegranate: see mod_patches.hpp. Each entry names the mod version it was written against and why it exists.
#include "hell2pomegranate/mod_patches.hpp"

#include "logger/logger.hpp"

#include <fstream>
#include <sstream>

namespace hell2pomegranate::mod_patches
{
	namespace
	{
		struct known_mod_patch
		{
			const char* mod_folder; // plugins/<mod_folder>/...
			const char* file;       // relative to the mod folder, with '/'
			const char* anchor;     // text that must occur exactly once
			const char* insert_before_anchor;
			const char* source;
		};

		// NikkelM-Zagreus_Journey 1.3.0, Scripts/Meta/FileHandling.lua (mod.ConfirmHadesInstallation): it accepts a
		// Hades 1 folder only if it holds x64\Hades.exe or Hades.exe, and its automatic search never reaches
		// steamapps/common from inside Hades II.app (#15). Steam's Mac Hades 1 is common/Hades/Game.macOS.app, with
		// the content folder the mod reads under Contents/Resources and the executable at Contents/MacOS/Game.macOS.
		// This inserts a Mac search before the Windows one: common/Hades/Game.macOS.app/Contents/Resources, and the
		// Mac app inside any folder the mod already tries (so a hadesGameFolder setting works too).
		constexpr const char* kZagreusJourneyMacHades = R"LUA(	-- Hell2Pomegranate (known mod patch, #15): find Steam's Mac Hades 1 (Hades/Game.macOS.app/Contents/Resources).
	do
		local hell2pomegranateCommon = rom.paths.Content()
		for _ = 1, 5 do
			hell2pomegranateCommon = rom.path.get_parent(hell2pomegranateCommon)
		end
		local hell2pomegranateCandidates = { rom.path.combine(hell2pomegranateCommon, "Hades\\Game.macOS.app\\Contents\\Resources") }
		for _, candidateFolder in ipairs(candidateFolders) do
			table.insert(hell2pomegranateCandidates, rom.path.combine(candidateFolder, "Game.macOS.app\\Contents\\Resources"))
			table.insert(hell2pomegranateCandidates, rom.path.combine(candidateFolder, "Contents\\Resources"))
			table.insert(hell2pomegranateCandidates, candidateFolder)
		end
		for _, candidateFolder in ipairs(hell2pomegranateCandidates) do
			if rom.path.exists(rom.path.combine(rom.path.get_parent(candidateFolder), "MacOS\\Game.macOS"))
				and rom.path.exists(rom.path.combine(candidateFolder, "Content")) then
				mod.hadesGameFolder = candidateFolder
				mod.DebugPrint("Hades installation found at " .. mod.hadesGameFolder .. " (macOS)", 3)
				return true
			end
		end
	end

)LUA";

		// zerp-MelSkin 1.25.0, memory_patches.lua: mod.UpdateCustomLaurelHue sets the hue of the laurel cinders. It
		// reads and writes game memory at fixed addresses in the Windows Hades2.exe (base + 0x550cf0, base + 0xA6C50),
		// and uses its fallback only on the Microsoft Store build. On macOS, rom.memory.get_module_base_address raises,
		// and the error stops MelSkin's on_ready (#152). This uses the fallback of the file on macOS: the cinders keep
		// their usual color.
		constexpr const char* kMelSkinNoLaurelHue = R"LUA(-- Hell2Pomegranate (known mod patch, #152): the code below uses addresses in the Windows game. Use the fallback.
function mod.UpdateCustomLaurelHue(hue) end
do return end

)LUA";

		const known_mod_patch g_patches[] = {
		    {"NikkelM-Zagreus_Journey",
		     "Scripts/Meta/FileHandling.lua",
		     "\tfor _, candidateFolder in ipairs(candidateFolders) do\n\t\t-- Steam and Epic ship the executable in an x64 subfolder",
		     kZagreusJourneyMacHades,
		     "NikkelM-Zagreus_Journey 1.3.0: accept Steam's Mac Hades 1 install (#15)"},
		    {"zerp-MelSkin",
		     "memory_patches.lua",
		     "local isMicrosoftStore = rom.paths.GameInstall() ~= rom.paths.Ship()",
		     kMelSkinNoLaurelHue,
		     "zerp-MelSkin 1.25.0: skip the Windows memory addresses for the laurel cinder hue (#152)"},
		};

		bool ends_with(const std::string& s, const std::string& suffix)
		{
			return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
		}
	} // namespace

	bool apply(const std::string& path, std::string& out)
	{
		bool loaded  = false;
		bool patched = false;
		for (const auto& p : g_patches)
		{
			if (!ends_with(path, std::string("/") + p.mod_folder + "/" + p.file))
			{
				continue;
			}
			if (!loaded)
			{
				std::ifstream file(path, std::ios::binary);
				if (!file)
				{
					return false;
				}
				std::stringstream buffer;
				buffer << file.rdbuf();
				out    = buffer.str();
				loaded = true;
			}
			const auto at = out.find(p.anchor);
			if (at == std::string::npos || out.find(p.anchor, at + 1) != std::string::npos)
			{
				LOG(ERROR) << "Known mod patch not applied (" << p.source << "): " << p.file
				           << " does not contain the expected text exactly once. The mod may have been updated.";
				return false;
			}
			out.insert(at, p.insert_before_anchor);
			patched = true;
			LOG(INFO) << "Known mod patch applied: " << p.source;
		}
		return patched;
	}
} // namespace hell2pomegranate::mod_patches
