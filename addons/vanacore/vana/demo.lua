--[[
vana\demo.lua: Client > Developer's Demo Showcase: buttons and switches that show what VanaCore does while you play, on this
screen alone (nothing goes to the server). Each puts back what it changed when it's stopped or switched off, when another of
its kind takes over, and when the addon unloads.

The weather ones show a weather as /vana's Weather preview does ([graphics] weather.preview, which weatherpreview.lua hands the
game as its own weather packet: the sky, fog and light) and tell VanaCore to show it as it's named whatever /vana's weather,
rain and snow settings say ([graphics] weather.held, as VanaCam does). The settled snow comes and goes by [graphics]
weather.snow.now: 1 whole at once while it lies and gone at once when it stops, -1 from bare ground, building as it falls.
All three keys are this session's only (never saved): the player's own are put back as they were, weather.snow.now a moment
after the rest, so the demo's snow is gone at once.

The time ones hold the game's Vana'diel clock as /vana's Time of day does (freecam\daytime.lua, M.daytime's): a held hour of
the player's own, and its play, come back when the demo ends. A zone change or a cutscene's end lets go of the held hour and
ends the demo with it.

Camera Orbit circles the camera round your character with the free camera (vana.camera), held so the keys and mouse move
nothing; turned on for it, it goes off again after.

Loaded by vana.lua (load_module); data.lua's Developer page takes its rows from M.demo.rows().
--]]

local M = ...

local D = {}
M.demo = D

local clock = vana.time.clock

local LAPSE_S = 60 -- the timelapse: seconds for the whole Vana'diel day
local TOUR_S = 10 -- the weather tour: seconds each weather is shown
-- the weather tour, in order (0x057's ids: freecam\weather.lua W.GROUPS): those VanaCore draws something of its own in
local TOUR = { 3, 6, 15, 12, 13, 11, 5, 16, 18 }
local SNOW, RAIN, NIGHT = 12, 6, 0 -- the Snow and Settling Snow weather, Rain and Puddles', Night's minute of the day
local CLEAR_S = 1.5 -- seconds weather.snow.now stays 1 after a weather demo, so its snow is gone at once
local ORBIT = { radius = 7, height = 2.5, speed = 15 } -- yalms out, yalms above your middle, degrees a second

local function say(text)
    print('VanaCore: ' .. text)
end

local function reload()
    if vana.graphics ~= nil and vana.graphics.reload ~= nil then
        pcall(vana.graphics.reload)
    end
end

local function put(key, text)
    vana.config.set('graphics', key, text ~= false and text or nil)
end

-------------------------------------------------------------------------------
-- The weather: Snow, Settling Snow, Rain and Puddles, Weather Tour
-------------------------------------------------------------------------------

local KEYS = { 'weather.preview', 'weather.held', 'weather.snow.now' }
local own = nil -- the player's own text for KEYS (false: not set), from the first weather demo till the last is put back
local weather = nil -- the weather demo running: { kind, at (the tour's place), next (when the tour moves on) }
local clear_at = nil -- when weather.snow.now goes back to the player's own

local function weather_lib()
    return M.weather_preview -- (weatherpreview.lua's freecam\weather.lua; nil if it couldn't load)
end

local function weather_ready()
    local W = weather_lib()
    if W == nil then
        return false, "the weather couldn't load"
    end
    return W.ready()
end

-- shows weather `id`, its snow coming and going at once (now 1) or from bare ground (now -1)
local function show(id, now)
    put('weather.preview', tostring(id))
    put('weather.held', tostring(id))
    put('weather.snow.now', tostring(now))
    reload()
end

local function weather_stop()
    if weather == nil then
        return
    end
    weather = nil
    put('weather.preview', own['weather.preview'])
    put('weather.held', own['weather.held'])
    put('weather.snow.now', '1') -- (the snow gone at once; the player's own back after CLEAR_S)
    clear_at = clock() + CLEAR_S
    reload()
end

local function weather_start(kind)
    local ok, why = weather_ready()
    if not ok then
        say("The weather can't be shown: " .. tostring(why) .. '.')
        return
    end
    if own == nil then
        own = {}
        for _, key in ipairs(KEYS) do
            own[key] = vana.config.get('graphics', key) or false
        end
    end
    clear_at = nil
    weather = { kind = kind, at = 1, next = clock() + TOUR_S }
    if kind == 'tour' then
        show(TOUR[1], 1)
    else
        show(kind == 'rain' and RAIN or SNOW, kind == 'settle' and -1 or 1)
    end
end

local function weather_tick(now)
    if clear_at ~= nil and now >= clear_at then
        clear_at = nil
        put('weather.snow.now', own['weather.snow.now'])
        own = nil
        reload()
    end
    if weather ~= nil and weather.kind == 'tour' and now >= weather.next then
        weather.at, weather.next = weather.at + 1, now + TOUR_S
        if weather.at > #TOUR then
            weather_stop()
        else
            show(TOUR[weather.at], 1)
        end
    end
end

-------------------------------------------------------------------------------
-- The time: 24 Hour Timelapse, Night
-------------------------------------------------------------------------------

local time = nil -- the time demo running: { kind, was (the player's held minute, or nil), play (theirs played), from, since }

local function time_lib()
    return M.daytime ~= nil and M.daytime.lib() or nil
end

local function time_stop()
    if time == nil then
        return
    end
    local was = time
    time = nil
    local lib = time_lib()
    if lib == nil or lib.held() == nil then
        return -- (let go of already: a zone change or a cutscene's end, which ends the player's own held hour too)
    end
    if was.was ~= nil and lib.set(was.was) then
        if was.play then
            M.daytime.play_set(true)
        end
    else
        lib.off()
    end
end

local function time_start(kind)
    local lib = time_lib()
    local ok, why = false, "the Vana'diel clock couldn't load"
    if lib ~= nil then
        ok, why = lib.ready()
    end
    if not ok then
        say("The time can't be held: " .. tostring(why) .. '.')
        return
    end
    if time == nil then
        time = { was = lib.held(), play = M.daytime.play ~= nil }
        M.daytime.play_set(false)
    end
    time.kind = kind
    if kind == 'lapse' then
        time.from, time.since = lib.held() or lib.now() or lib.zone() or 720, clock()
    end
    if not lib.set(kind == 'night' and NIGHT or time.from) then
        time = nil
    end
end

local function time_tick(now)
    if time == nil then
        return
    end
    local lib = time_lib()
    if lib == nil or lib.held() == nil or lib.moved() then
        time = nil -- (let go of by the game, or something else set the clock: VanaCam's Time)
        return
    end
    if time.kind == 'lapse' then
        local done = (now - time.since) / LAPSE_S
        if done >= 1 then
            time_stop()
        elseif not lib.set((time.from + done * 1440) % 1440) then
            time = nil
        end
    end
end

-------------------------------------------------------------------------------
-- Camera Orbit
-------------------------------------------------------------------------------

local orbit = nil -- { angle (radians; nil till the camera has its pose), mine (the free camera turned on for it) }

-- your character's middle in the camera's x, height and z (an entity's z is its height; up is a smaller number)
local function centre()
    local ok, party = pcall(vana.game.party)
    local first = ok and type(party) == 'table' and type(party.members) == 'table' and party.members[1] or nil
    local index = type(first) == 'table' and first.active and tonumber(first.target_index) or nil
    if index == nil or index <= 0 then
        return nil
    end
    local got, e = pcall(vana.game.entity, index)
    if not got or type(e) ~= 'table' or e.x == nil or e.y == nil or e.z == nil then
        return nil
    end
    return e.x, e.z - 1, e.y
end

local function orbit_stop()
    if orbit == nil then
        return
    end
    local mine = orbit.mine
    orbit = nil
    pcall(vana.camera.hold, false)
    if mine then
        pcall(vana.camera.free, false)
    end
end

local function orbit_start()
    if centre() == nil then
        say("The camera can't orbit: there is no character in a zone.")
        return
    end
    local state = vana.camera.state()
    local mine = false
    if not state.on then
        local on, why = vana.camera.free(true)
        if not on then
            say("The camera can't orbit: " .. tostring(why) .. '.')
            return
        end
        mine = true
    end
    orbit = { mine = mine }
end

local function orbit_tick(dt)
    if orbit == nil then
        return
    end
    local state = vana.camera.state()
    if not state.on then
        orbit = nil -- (the free camera turned off: /freecam)
        return
    end
    local cx, cy, cz = centre()
    if not state.have or cx == nil then
        return
    end
    if orbit.angle == nil then
        local x, _, z = vana.camera.pose()
        orbit.angle = x ~= nil and math.atan2(z - cz, x - cx) or 0
    end
    if not state.hold then
        vana.camera.hold(true)
    end
    orbit.angle = (orbit.angle + math.rad(ORBIT.speed) * dt) % (2 * math.pi)
    local r, h = ORBIT.radius, ORBIT.height
    vana.camera.set_pose(cx + r * math.cos(orbit.angle), cy - h, cz + r * math.sin(orbit.angle), orbit.angle + math.pi, math.atan2(-h, r))
end

-------------------------------------------------------------------------------
-- Running, stopping, and the rows
-------------------------------------------------------------------------------

-- whether demo `kind` is running: a weather's, a time's, or 'orbit'
function D.on(kind)
    if kind == 'orbit' then
        return orbit ~= nil
    end
    return (weather ~= nil and weather.kind == kind) or (time ~= nil and time.kind == kind)
end

local WEATHER = { snow = true, settle = true, rain = true, tour = true }

-- starts demo `kind` (another of its kind stops) or stops it
function D.set(kind, on)
    if not on then
        if kind == 'orbit' then
            orbit_stop()
        elseif WEATHER[kind] then
            if D.on(kind) then
                weather_stop()
            end
        elseif D.on(kind) then
            time_stop()
        end
    elseif kind == 'orbit' then
        orbit_start()
    elseif WEATHER[kind] then
        weather_start(kind)
    else
        time_start(kind)
    end
end

function D.stop_all()
    weather_stop()
    time_stop()
    orbit_stop()
end

function D.any()
    return weather ~= nil or time ~= nil or orbit ~= nil
end

local last = nil
vana.events.on('present', function ()
    local now = clock()
    local dt = last ~= nil and math.min(now - last, 0.25) or 0
    last = now
    weather_tick(now)
    time_tick(now)
    orbit_tick(dt)
end, 'demo')

vana.events.on('unload', function ()
    D.stop_all()
    if own ~= nil then
        put('weather.snow.now', own['weather.snow.now'])
        own = nil
    end
end, 'demo')

-- a switch for demo `kind`, greyed while it can't start
local function switch(label, kind, tip, lock)
    return { kind = 'toggle', label = label, section = 'vana', key = 'demo.' .. kind, default = false, keep = true, tip = tip,
             get = function () return D.on(kind) end,
             set = function (on) D.set(kind, on) end,
             lock_if = function () return not D.on(kind) and lock() end }
end

-- a Play / Stop button for demo `kind`
local function play(label, kind, tip, lock)
    return { kind = 'action', label = label, text = 'Play', icon = 'play', tip = tip,
             live = function ()
                 if D.on(kind) then
                     return 'Stop', 'stop', 'soft'
                 end
                 return 'Play', 'play'
             end,
             run = function () D.set(kind, not D.on(kind)) end,
             lock_if = function () return not D.on(kind) and lock() end }
end

local function no_weather() return not weather_ready() end
local function no_time()
    local lib = time_lib()
    return lib == nil or not lib.ready()
end
local function no_character() return centre() == nil end

function D.rows()
    local rows = {
        { kind = 'subheader', text = 'Demo Showcase' },
        play('24 Hour Timelapse', 'lapse', "A whole Vana'diel day in a minute, from the hour it is now.", no_time),
        switch('Night', 'night', 'Midnight, held: the moon, the night light and the lamps.', no_time),
        switch('Snow', 'snow', 'Snow falling, and lying on the ground, roofs and players at once.', no_weather),
        play('Settling Snow', 'settle', 'Snow starts to fall and slowly builds up from bare ground.', no_weather),
        switch('Rain and Puddles', 'rain', 'Rain, the ground getting wet and puddles forming.', no_weather),
        play('Weather Tour', 'tour', 'Fog, rain, a thunderstorm, snow, a blizzard, gales, a heat wave, auroras and gloom, '
             .. TOUR_S .. ' seconds each.', no_weather),
        play('Camera Orbit', 'orbit', 'The camera circles your character. Keys and mouse move nothing till it stops.', no_character),
        { kind = 'action', label = 'Stop all', text = 'Stop', icon = 'stop', tip = 'Stops every demo and puts everything back.',
          run = D.stop_all, lock_if = function () return not D.any() end },
    }
    -- (the settled snow is Direct3D 12's; the rain and the weathers' particles DirectX 11's or 12's)
    rows[4].needs_dx12, rows[5].needs_dx12 = true, true
    rows[6].needs_dx, rows[7].needs_dx = true, true
    return rows
end
