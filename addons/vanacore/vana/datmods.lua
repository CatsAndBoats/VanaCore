--[[
vana\datmods.lua: Mods > DAT Mods: the DAT mods on this PC, each with its switch. VanaStore's DAT Mods page puts them in
VanaCore's datmods\<id>\ (mod.json has the name and version), and VanaCore's file overlays use the ones switched on before any
other ([datmods] <id>=1, off at first: src\core\pivot_mods.h), with Direct3D 11 or 12 alone. Loaded by vana.lua with the
shared table M: M.dat_mod_rows() is the panel, for the Mods page to put among its others.
--]]

local M = ...

local function folder() return vana.paths.install .. '\\datmods' end

-- a mod's name and version: mod.json's, or its folder's name
local function about(id)
    local ok, doc = pcall(function ()
        local file = assert(io.open(folder() .. '\\' .. id .. '\\mod.json', 'rb'))
        local text = file:read(256 * 1024)
        file:close()
        return vana.json.decode(text)
    end)
    doc = ok and type(doc) == 'table' and doc or {}
    local name = type(doc.name) == 'string' and doc.name ~= '' and doc.name or id
    return name, type(doc.version) == 'string' and doc.version or ''
end

-- the folders in datmods with a game folder in them, by the name of each
local function installed()
    local found = {}
    for _, id in ipairs(vana.fs.list(folder(), '^[A-Za-z0-9_-]+$', 'folders') or {}) do
        local inside = vana.fs.list(folder() .. '\\' .. id, '^(rom[0-9]*|sound[0-9]*)$', 'folders')
        if inside ~= nil and #inside > 0 then
            local name, version = about(id)
            found[#found + 1] = { id = id:lower(), name = name, version = version }
        end
    end
    table.sort(found, function (a, b) return a.name:lower() < b.name:lower() end)
    return found
end

local function store_loaded()
    for _, a in ipairs(vana.addons.loaded() or {}) do
        if tostring(a.name):lower() == 'vanastore' then return true end
    end
    return false
end

-- The panel. (Looked at afresh each time the page is built: Check builds it again.)
function M.dat_mod_rows()
    if vana.graphics.dat_mods == nil then return {} end -- (a VanaCore from before them)
    local rows = { { kind = 'header', text = 'DAT Mods', needs_dx = true } }
    local mods = installed()
    if #mods > 0 and vana.graphics.dat_mods() == 'restart' then
        rows[#rows + 1] = { kind = 'callout', title = 'Restart needed', text = 'Restart the game to use your DAT mods.', tone = 'warning' }
    elseif #mods == 0 then
        rows[#rows + 1] = { kind = 'hint', text = 'None installed. Get them from VanaStore.' }
    end
    for _, mod in ipairs(mods) do
        rows[#rows + 1] = { kind = 'toggle', label = mod.name, section = 'datmods', key = mod.id, default = false, needs_dx = true,
                            keep = true, tip = (mod.version ~= '' and 'Version ' .. mod.version .. '. ' or '')
                                              .. 'Changes the game\'s own files while it\'s on.\nYou see it the next time you enter the area.' }
    end
    rows[#rows + 1] = { kind = 'action', label = 'Look for new ones', text = 'Check', run = function () M.rebuild() end }
    if store_loaded() then
        rows[#rows + 1] = { kind = 'action', label = 'Get more', text = 'VanaStore', run = function () vana.chat.run('/store') end }
    end
    return rows
end
