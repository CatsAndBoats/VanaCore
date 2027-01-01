--[[
vana\zonelight.lua: a zone's own lighting (Graphics > Lighting's Zone Lighting row), and /ambient.

Save for Zone keeps every Lighting setting as it is now for the zone you're in, in [lighting.zone.<zone id>] of the settings
file (the Mog House is one place for them all: [lighting.zone.mog]), each as <section>/<key>=<value> ('' where it was the
default), with saved=1 and the zone's name. Use Zone Lighting under it (enabled=0) turns them off there, kept. Pressed again (Update Zone), it saves them again. Each time you come to a zone that
has them they're held in the game's copy of the settings (vana.config.hold_all, one write): what the game reads, while the settings file keeps
your main ones, so a Lighting setting changed there changes this zone's alone (till you leave, or for good with Update Zone).
Leaving, they're released (vana.config.release) and the main ones are back; when that can't be done (another program has the
settings file) it's tried again, and the next zone's wait for it. Reset Zone takes the zone's out: it follows the main
settings again.

A setting added to Lighting goes in KEYS too. A key a zone hasn't saved (added since) is the main setting's there.

/ambient (a key bind's too): Ambient Light Strength off, or back on at the level it had (as Graphics > Toggles' Ambient light
chip: [vana] layers.value.graphics.effects.ambient_force, 0.5 when it had none); /ambient on, off, or a level (0 to 1, or a
percent: /ambient 50). Switched off in Client > Commands ([commands] ambient=0) for an addon of yours with an /ambient.

Loaded by vana.lua with `local M = ...`.
]]

local M = ...
local FX = 'graphics.effects'

-- every Lighting row's key, from Ambient Light Strength down to the Sun disc (data.lua's header('Lighting')), and their
-- switches' (<key>.enabled)
local KEYS = {
    { FX, 'ambient_force' }, { FX, 'ambient_force.enabled' }, { FX, 'day_bright' }, { FX, 'day_bright.enabled' },
    { 'graphics', 'characters.brightness' }, { 'graphics', 'characters.ambient' },
    { FX, 'indoor_lighting' }, { FX, 'indoor_lighting.enabled' }, { FX, 'indoor_light' },
    { FX, 'elight_lamp' }, { FX, 'elight_fire' }, { FX, 'elight_lamp_radius' }, { FX, 'elight_lamp_count' },
    { FX, 'elight_lamp_weather' },
    { FX, 'night' }, { FX, 'night.enabled' }, { FX, 'night_moon' }, { FX, 'night_bright' }, { FX, 'night_bright.enabled' },
    { FX, 'night_bright_ambient' },
    { FX, 'player_light' }, { FX, 'player_light.enabled' }, { FX, 'player_light_at_night' }, { FX, 'player_light_by_day' },
    { FX, 'player_light_daytime' }, { FX, 'player_light_radius' }, { FX, 'player_light_warm' },
    { FX, 'player_light_day' },
    { FX, 'moon_size' }, { FX, 'moon_brightness' },
    { FX, 'sun_disc' }, { FX, 'sun_disc.enabled' }, { FX, 'sun_disc_size' }, { FX, 'sun_disc_fade' }, { FX, 'sun_glow' },
    { FX, 'sun_haze' }, { FX, 'sun_haze_size' }, { FX, 'sun_haze_line' }, { FX, 'sun_haze_speed' }, { FX, 'sun_shimmer' },
}

local MOG_GARDEN = 280 -- the zone-in packet flags it as a Mog House too, but it's an outdoor zone with its own lighting

-- here, name: the place you're in ('245', 'mog'; nil before login) and its name. settled: the settings are as they should be
-- there; else tries: how many more times that's tried, and waiting: whether the next is on its way
local zl = { here = nil, name = nil, settled = true, tries = 0, waiting = false }
local TRIES, TRY_EVERY = 5, 2 -- (seconds; past them, at the next zone)

local function section(where) return 'lighting.zone.' .. where end
local function supported() return vana.config.hold ~= nil and vana.config.release ~= nil end
local function saved(where) return where ~= nil and vana.config.get(section(where), 'saved') == '1' end
-- a zone's own lighting switched off (Use Zone Lighting: enabled=0) is kept, and the main settings are used there meanwhile
local function enabled(where) return vana.config.get(section(where), 'enabled') ~= '0' end

-- whether the last zone-in put the player in their Mog House (its packet's byte 0x80: 1 in it, 2 elsewhere)
local function in_mog_house()
    local data = vana.packets ~= nil and vana.packets.last ~= nil and vana.packets.last(true, 0x00A) or nil
    return type(data) == 'string' and data:byte(0x81) == 1
end

local function zone_name(zone)
    local ok, row = pcall(function () return vana.gamedata.zones[zone] end)
    return ok and type(row) == 'table' and row.name or ('Zone ' .. tostring(zone))
end

-- a place's own lighting, as { section, key, value } (no value: the default); none where it has none, or it's switched off
local function own_lighting(where)
    local list = {}
    if not saved(where) or not enabled(where) then
        return list
    end
    for _, k in ipairs(KEYS) do
        local value = vana.config.get(section(where), k[1] .. '/' .. k[2])
        if value ~= nil then
            list[#list + 1] = { k[1], k[2], value ~= '' and value or nil }
        end
    end
    -- one saved with Bright night before Dark night was the default has no say on Dark night: it was off
    local function own(key) return vana.config.get(section(where), FX .. '/' .. key) or '' end
    if own('night') == '' and (tonumber(own('night_bright')) or 0) > 0 and tonumber(own('night_bright.enabled')) ~= 0 then
        list[#list + 1] = { FX, 'night.enabled', '0' }
    end
    return list
end

local function hold_all(list)
    if vana.config.hold_all ~= nil then
        return vana.config.hold_all(list)
    end
    for _, e in ipairs(list) do -- (a VanaCore without it)
        if not vana.config.hold(e[1], e[2], e[3]) then
            return false
        end
    end
    return true
end

-- the main settings back, then this place's own lighting held, if it has some. False when either couldn't be done
local function settle()
    local released = vana.config.release()
    if released < 0 then
        return false -- (the last place's are held still: nothing goes over them)
    end
    local list = own_lighting(zl.here)
    local held = #list == 0 or hold_all(list)
    if released > 0 or (held and #list > 0) then
        vana.graphics.reload()
    end
    return held
end

local function try()
    zl.settled = settle()
    if not zl.settled and zl.tries > 0 and not zl.waiting then
        zl.tries, zl.waiting = zl.tries - 1, true
        vana.tasks.once(TRY_EVERY, function ()
            zl.waiting = false
            if not zl.settled then
                try()
            end
        end)
    end
    return zl.settled
end

local function apply(where, name)
    if not supported() then
        return false
    end
    zl.here, zl.name, zl.tries = where, name, TRIES
    return try()
end

local function arrive(zone)
    if zone == nil or zone == 0 then
        apply(nil, nil)
    elseif in_mog_house() and zone ~= MOG_GARDEN then
        apply('mog', 'Mog House')
    else
        apply(tostring(zone), zone_name(zone))
    end
end

vana.events.on('zone_change', function (e) arrive(e.zone) end, 'zonelight')
vana.events.on('login', function (e) arrive(e.zone) end, 'zonelight')
vana.events.on('logout', function () apply(nil, nil) end, 'zonelight')
vana.events.on('load', function ()
    local me, zone = vana.game.self()
    if me ~= nil then
        arrive(zone)
    end
end, 'zonelight')
vana.events.on('unload', function () if supported() then vana.config.release() end end, 'zonelight')

-- Save for Zone / Update Zone: every Lighting setting as it is now, kept for this place
function M.zonelight_save()
    local where = zl.here
    if where == nil or not supported() then
        return
    end
    if not zl.settled and not apply(where, zl.name) then
        return -- (the lighting now is the last place's)
    end
    local list = {}
    for _, k in ipairs(KEYS) do
        list[#list + 1] = { section(where), k[1] .. '/' .. k[2], vana.config.get(k[1], k[2]) or '' }
    end
    list[#list + 1] = { section(where), 'name', zl.name or where }
    list[#list + 1] = { section(where), 'saved', '1' }
    if M.set_all(list) then
        apply(where, zl.name) -- held from now on: a change made here is this zone's
    end
end

-- Reset Zone: this place's own lighting taken out; it follows the main settings again
function M.zonelight_reset()
    local where = zl.here
    if where == nil or not saved(where) then
        return
    end
    local list = { { section(where), 'name' }, { section(where), 'saved' }, { section(where), 'enabled' } }
    for _, k in ipairs(KEYS) do
        list[#list + 1] = { section(where), k[1] .. '/' .. k[2] }
    end
    if M.set_all(list) then
        apply(where, zl.name)
    end
end

-- The Lighting page's Zone Lighting row (data.lua): the zone's name, Save for Zone (Update Zone once it has its own), and
-- Reset Zone beside it while it has
function M.zonelight_row()
    local reset = { text = 'Reset Zone', icon = 'reset', action = 'zonelight_reset' }
    return setmetatable({
        kind = 'action', label = 'Zone Lighting', icon = 'save', action = 'zonelight_save',
        lock_if = function () return zl.here == nil or not supported() end,
        value = function ()
            if zl.here == nil then
                return ''
            end
            return (zl.name or zl.here) .. (saved(zl.here) and ' (saved)' or '')
        end,
        tip = 'Save for Zone keeps all of your Lighting settings for the zone you are in, and uses them each time you come back.\n'
              .. 'While a zone has its own, what you change here is for that zone: press Update Zone to keep it.\n'
              .. 'Reset Zone goes back to your main settings there.',
    }, { __index = function (_, key)
        if key == 'text' then
            return saved(zl.here) and 'Update Zone' or 'Save for Zone'
        elseif key == 'also' then
            return saved(zl.here) and reset or nil
        end
        return nil
    end })
end

-- Use Zone Lighting, under it while the zone has its own: off keeps them saved, and uses the main settings here
function M.zonelight_switch_row()
    return {
        kind = 'toggle', label = 'Use Zone Lighting', section = 'lighting.zone', key = 'enabled', default = true, keep = true,
        show_if = function () return saved(zl.here) end,
        lock_if = function () return not supported() end,
        get = function () return enabled(zl.here) end,
        set = function (on)
            if zl.here ~= nil then
                vana.config.set(section(zl.here), 'enabled', not on and '0' or nil)
                apply(zl.here, zl.name)
            end
        end,
        tip = "Off uses your main Lighting settings in this zone and keeps its saved ones for when you turn it back on.",
    }
end

-- /ambient: Ambient Light Strength off, on, or a level
local KEPT = 'layers.value.' .. FX .. '.ambient_force'

local function level() return tonumber(vana.config.get(FX, 'ambient_force') or '') or 0 end

local function set_level(value)
    if value <= 0 then
        if level() > 0 then
            vana.config.set('vana', KEPT, tostring(level()))
        end
        vana.config.set(FX, 'ambient_force', nil)
    else
        vana.config.set(FX, 'ambient_force', tostring(value))
        vana.config.set(FX, 'ambient_force.enabled', nil)
        vana.config.set('vana', KEPT, nil)
    end
    vana.graphics.reload()
    print(value > 0 and string.format('Ambient light %d%%.', math.floor(value * 100 + 0.5)) or 'Ambient light off.')
end

local function turned_on()
    return level() > 0 and tonumber(vana.config.get(FX, 'ambient_force.enabled') or '') ~= 0
end

vana.events.on('command', function (e)
    local command, arg = e.command:match('^/+(%S+)%s*(%S*)')
    if command == nil or command:lower() ~= 'ambient' then
        return false
    end
    local value = (vana.config.get('commands', 'ambient') or ''):gsub('%s', ''):lower()
    if value == '0' or value == 'off' or value == 'false' then -- (as vana.lua's OWN_COMMANDS)
        return false
    end
    arg = arg:lower():gsub('%%$', '')
    local number = tonumber(arg)
    if number ~= nil then
        set_level(math.max(0, math.min(1, number > 1 and number / 100 or number)))
    elseif arg == 'off' or (arg == '' and turned_on()) then
        set_level(0)
    elseif arg == 'on' or arg == '' then
        local kept = tonumber(vana.config.get('vana', KEPT) or '')
        set_level(level() > 0 and level() or (kept ~= nil and kept > 0 and kept or 0.5))
    else
        -- /ambient help (or a word it doesn't take): its commands, as /vana help lists /vana's
        local c = '\30\6/ambient'
        print(table.concat({ '\30\81[\30\6VanaCore\30\81]\30\1 /ambient commands:',
                             '  ' .. c .. '\30\1 - turn the ambient light off, or back on at its last level',
                             '  ' .. c .. ' on\30\1 / ' .. c .. ' off\30\1 - turn it on or off',
                             '  ' .. c .. ' <0-100>\30\1 - set its strength in percent (/ambient 50)',
                             '  ' .. c .. ' help\30\1 - this list' }, '\n'))
    end
    return true
end, 'zonelight_ambient')
