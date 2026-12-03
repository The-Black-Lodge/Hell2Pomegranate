-- Hell2Pomegranate test mod (#21, #30, #32): rom.data draw functions and rom.gpk. Open the overlay (F10) with a save loaded.
-- The "DrawTest" window:
-- - Hide / Show mesh: rom.data.draw_set_mesh_visible on one mesh of a model entry. The defaults are Melinoe's staff
--   (names from zerp-WeaponFusion screen.lua). With the Witch's Staff equipped, Hide must make the staff disappear in
--   the Crossroads and Show must bring it back.
-- - Hash: rom.data.get_hash_guid_from_string on the entry (nonzero once models are loaded).
-- - Hide / Show entry: rom.data.draw_set_visible on the whole entry (the staff again by default).
-- - Pool stats: rom.data.draw_dump_pool_stats (writes the vertex and index pool usage to the log).
-- - Populate textures: rom.data.draw_populate_entry_textures on the entry.
-- - Decompress gpk: rom.gpk.decompress_file on the game's DiscoBall.gpk, into plugins_data/Hell2Pomegranate-DrawTest/gpk.
-- Results go to LogOutput.log.
local entry = "WeaponStaff_Mesh"
local mesh = "WeaponStaff_Rig:WeaponStaff_MeshShapeDeformed"
local last = "(nothing yet)"

local function run(label, fn, ...)
	local ok, res = pcall(fn, ...)
	last = string.format("%s -> ok=%s result=%s", label, tostring(ok), tostring(res))
	rom.log.info("DrawTest " .. last)
end

local function gpk_test()
	local input = rom.path.combine(rom.paths.Content(), "GR2\\_Optimized\\DiscoBall.gpk")
	local output = rom.path.combine(_PLUGIN.plugins_data_mod_folder_path, "gpk")
	rom.gpk.decompress_file(input, output)
	return output
end

rom.gui.add_imgui(function()
	if rom.ImGui.Begin("DrawTest") then
		entry = rom.ImGui.InputText("Entry", entry, 256)
		mesh = rom.ImGui.InputText("Mesh", mesh, 256)
		if rom.ImGui.Button("Hide mesh") then run("hide mesh " .. entry .. "/" .. mesh, rom.data.draw_set_mesh_visible, entry, mesh, false) end
		rom.ImGui.SameLine()
		if rom.ImGui.Button("Show mesh") then run("show mesh " .. entry .. "/" .. mesh, rom.data.draw_set_mesh_visible, entry, mesh, true) end
		if rom.ImGui.Button("Hash") then run("get_hash_guid_from_string " .. entry .. " (#" .. #entry .. ")", rom.data.get_hash_guid_from_string, entry) end
		rom.ImGui.SameLine()
		if rom.ImGui.Button("Hide entry") then run("hide entry " .. entry, rom.data.draw_set_visible, entry, false) end
		rom.ImGui.SameLine()
		if rom.ImGui.Button("Show entry") then run("show entry " .. entry, rom.data.draw_set_visible, entry, true) end
		if rom.ImGui.Button("Pool stats") then run("draw_dump_pool_stats", rom.data.draw_dump_pool_stats) end
		rom.ImGui.SameLine()
		if rom.ImGui.Button("Populate textures") then run("populate " .. entry, rom.data.draw_populate_entry_textures, entry) end
		rom.ImGui.SameLine()
		if rom.ImGui.Button("Decompress gpk") then run("gpk DiscoBall.gpk", gpk_test) end
		rom.ImGui.Text(last)
	end
	rom.ImGui.End()
end)
