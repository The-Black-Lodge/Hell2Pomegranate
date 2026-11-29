-- h2macos test mod (#21): rom.data.draw_set_mesh_visible. Open the overlay (F10) with a save loaded; the "DrawTest"
-- window hides and shows one mesh of a model entry. The defaults are Melinoe's staff (names from zerp-WeaponFusion
-- screen.lua). With the Witch's Staff equipped, Hide must make the staff disappear in the Crossroads, its shadow
-- included, and Show must bring it back. Results go to LogOutput.log.
local entry = "WeaponStaff_Mesh"
local mesh = "WeaponStaff_Rig:WeaponStaff_MeshShapeDeformed"
local last = "(nothing yet)"

local function set(visible)
	local ok, res = pcall(rom.data.draw_set_mesh_visible, entry, mesh, visible)
	last = string.format("%s %s/%s -> ok=%s result=%s", visible and "show" or "hide", entry, mesh, tostring(ok), tostring(res))
	rom.log.info("DrawTest " .. last)
end

rom.gui.add_imgui(function()
	if rom.ImGui.Begin("DrawTest") then
		entry = rom.ImGui.InputText("Entry", entry, 256)
		mesh = rom.ImGui.InputText("Mesh", mesh, 256)
		if rom.ImGui.Button("Hide") then set(false) end
		rom.ImGui.SameLine()
		if rom.ImGui.Button("Show") then set(true) end
		rom.ImGui.Text(last)
	end
	rom.ImGui.End()
end)
