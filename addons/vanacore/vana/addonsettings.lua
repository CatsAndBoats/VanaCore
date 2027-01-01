--[[
vana\addonsettings.lua: where addons' settings files are, and reading them, for the two that carry them: a character's copied to
another (copy.lua) and an exported preset's (bundle.lua). What each takes, and what it does to it, is its own; the writing, with
its backups, is copy.lua's for both.

Loaded by vana.lua with `local M = ...`; the functions are M.addonsettings.
--]]

local M = ...
local files = {}

-- an addon's name as its spellings compare: lower case, letters and digits (the folder goldilox-ui, the settings Goldilox-UI)
function files.norm(name)
    return (tostring(name or ''):lower():gsub('[^%w]', ''))
end

-- a file's text, or nil: there's none, or it can't be read
function files.read(path)
    local file = io.open(path, 'rb')
    if file == nil then
        return nil
    end
    local text = file:read('*a')
    file:close()
    return text
end

-- a file as it is now: its text, nil when there's none, or false when it's there and can't be read
function files.read_now(path)
    local text = files.read(path)
    if text == nil and vana.fs.exists(path) then
        return false
    end
    return text
end

-- this game's character: { name, id } (the server id as text: it can be past an integer's 31 bits), nil before it's in
function files.character()
    local name, id = vana.game.character()
    if name == nil or name == '' or id == nil then
        return nil
    end
    return { name = name, id = string.format('%.0f', id) }
end

-- the folders an addon keeps a character's settings in: the Ashita settings library's (in config\addons\<addon>) and
-- vana.settings' (in settings\addons\<Addon>)
function files.ashita_folder(char)
    return char.name .. '_' .. char.id
end

function files.vanacore_folder(char)
    local folder = char.name:gsub('[^%w_%-]', '')
    return folder ~= '' and folder or char.id
end

-- the folders in `path`, by their names as they compare
function files.folders(path)
    local by = {}
    for _, name in ipairs(vana.fs.list(path, '', 'folders') or {}) do
        by[files.norm(name)] = name
    end
    return by
end

M.addonsettings = files
