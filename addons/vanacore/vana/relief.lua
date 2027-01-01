--[[
vana\relief.lua: Stone Relief's textures (Mods > Stone Relief). They don't ship with VanaCore: VanaStore's Downloads
page fetches them (/store downloads) into VanaCore's textures\stone-relief, and VanaCore unpacks and reads them as the game
starts with Stone Relief on, or as it's turned on (src\core\relief_pack.hpp). Turning it off puts the game's own textures
back at once. Turning it on without them opens VanaStore there. Loaded by vana.lua with the shared table M: M.relief_on()
is the switch turned on, M.relief_status() the panel's Textures state and its tone (draw.lua M.state_chip), M.relief_tip()
what to do about it (nil with nothing to do), M.relief_why() what keeps Graphics > Toggles' chip off (nil once they're here).
--]]

local M = ...

-- the textures now: 'none' (not downloaded), 'unread' (here, not read yet), 'reading' (being unpacked), 'changed' (other
-- files than the ones read) or 'ready'. The panel asks every frame, so the folder is looked at twice a second at most
local kept, kept_at = 'none', -1
local function textures()
    local now = vana.time.clock()
    if now - kept_at >= 0.5 then
        kept, kept_at = vana.graphics.relief_textures(), now
    end
    return kept
end

local function store_loaded()
    local ok, list = pcall(vana.addons.loaded)
    if ok and type(list) == 'table' then
        for _, a in ipairs(list) do
            if tostring(a.name):lower() == 'vanastore' then return true end
        end
    end
    return false
end

-- the switch turned on: without the textures, VanaStore's Downloads page (if VanaStore is here)
function M.relief_on()
    if vana.graphics.relief_textures() == 'none' and store_loaded() then
        vana.chat.run('/store downloads')
    end
end

-- the panel's Textures state
function M.relief_status()
    local now = textures()
    if now == 'none' then
        return 'Not downloaded', 'danger'
    elseif now == 'reading' then
        return 'Loading', 'warning'
    elseif now == 'changed' then
        return 'Restart needed', 'warning'
    elseif now == 'unread' and tonumber(vana.config.get('graphics', 'relief') or '') == 1 then
        return 'Not loaded yet', 'warning'
    end
    return 'Ready', 'success'
end

-- why Graphics > Toggles' Stone Relief chip can't be turned on (data.lua layers.list): its textures not downloaded, nil
-- once they are
function M.relief_why()
    if textures() ~= 'none' then return nil end
    return store_loaded() and 'Its textures are a download: VanaStore > Downloads (/store downloads).'
           or "Its textures are a download from VanaStore's Downloads page."
end

-- its tooltip
function M.relief_tip()
    local state = M.relief_status()
    if state == 'Not downloaded' then
        return store_loaded() and 'Get them from VanaStore > Downloads (/store downloads)' or "Get them from VanaStore's Downloads page"
    elseif state == 'Restart needed' then
        return 'Newer textures were downloaded: restart the game to see them'
    elseif state == 'Not loaded yet' then
        return 'Downloaded: turn Stone Relief off and on again to see them'
    end
    return nil
end
