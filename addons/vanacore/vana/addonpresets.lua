--[[
vana\addonpresets.lua: the Addons page's Presets (/vana > Addons > Presets), named sets of addons loaded together.

  a preset   its name, its switch, a condition, and its addons (comma separated). Switched on, a preset with no condition
             (Manual) loads its addons; one with a condition loads them while it holds and unloads them when it ends:
               Zone         in one of the zones named
               Battlefield  in one of the battlefields named: a named one is its zones (Omen is Reisenjima Henge,
                            Dynamis its ten zones, ...); Any Battlefield is the Battlefield or Confrontation status the
                            server gives inside a BCNM, KSNM, ENM and the like
               Job          on one of the main jobs named
             Switched off, or its condition over, it unloads what it loaded. An addon that was loaded already (boot.txt,
             a switch, /addon load) is never unloaded by a preset, and one that another preset still wants stays.
  the file   config\vanacore\addon_presets.txt in the install, shared by every character: VAP1, then a record each
             (copy.lua's: tab between fields, escaped): p, name, on (1/0), condition, its names, the addons.
  the list   a right-click on an addon in the Addons list (ap.row_menu): Create Preset makes one with that addon in it and
             opens the window here with its name to type; Add to Preset has every preset, those with the addon in them ticked.
  commands   /addons preset <number or name> [on|off] switches one (without on or off: the other way); /addons preset
             alone opens the window at the Presets (vana.lua's command event hands them here: ap.command).

Loading never touches boot.txt: the loads are run as an addon's lines. What a preset holds is looked at once a second
while a character is in the world, not while zoning, and not in the first seconds after login (boot.txt's addons load
then).

Loaded by vana.lua after addons.lua with `local M = ...`; the functions are M.apresets. vana.lua's row_height and
draw_row hand the rows of kinds apresets.KINDS to apresets.height and apresets.draw.
--]]

local M = ...
local imgui = vana.imgui
local S, P, fonts = M.S, M.P, M.fonts
local BODY, SMALL = M.BODY, M.SMALL

local ap = {}

local FORMAT = 'VAP1'
local FOLDER = vana.paths.install .. '\\config\\vanacore'
local FILE = FOLDER .. '\\addon_presets.txt'
local LOOK_EVERY = 1   -- seconds between looks at the zone, the job and the status
local AFTER_LOGIN = 5  -- seconds in the world before the first look (boot.txt's addons load first)
local CHIPS_MAX = 8    -- suggestions under a box while something is typed in it
-- a preset's card, at 100%: the room inside its edges, the column its labels have, a box of one line, the room between two
-- lines, under the card; a pill, from one line of them to the next, and the least a box leaves to type in after its pills
local PAD, LABEL_W, FIELD_H, GAP, UNDER = 12, 62, 26, 8, 10
local PILL_H, PILL_LINE, TYPE_W = 18, 22, 110
local WHEN_W = 118

local JOBS = { 'WAR', 'MNK', 'WHM', 'BLM', 'RDM', 'THF', 'PLD', 'DRK', 'BST', 'BRD', 'RNG', 'SAM', 'NIN', 'DRG', 'SMN',
               'BLU', 'COR', 'PUP', 'DNC', 'SCH', 'GEO', 'RUN' }
local WHEN = { { '', 'Manual' }, { 'zone', 'Zone' }, { 'battlefield', 'Battlefield' }, { 'job', 'Job' } }
local WHEN_HINT = { zone = 'Zones, e.g. Reisenjima Henge', battlefield = 'Battlefields, e.g. Omen, Dynamis', job = 'Jobs, e.g. WHM, SCH' }
-- the battlefields by name: their zones, or the status effects the server gives inside one (Battlefield 254,
-- Confrontation 276)
local BATTLEFIELDS = {
    { name = 'Any Battlefield', buffs = { 254, 276 } },
    { name = 'Abyssea', zones = { 15, 45, 132, 215, 216, 217, 218, 253, 254, 255 } },
    { name = 'Ambuscade', zones = { 287 } },
    { name = 'Assault', zones = { 55, 56, 63, 66, 69 } },
    { name = 'Dynamis', zones = { 39, 40, 41, 42, 134, 135, 185, 186, 187, 188 } },
    { name = 'Dynamis-Divergence', zones = { 294, 295, 296, 297 } },
    { name = 'Einherjar', zones = { 78 } },
    { name = 'Limbus', zones = { 37, 38 } },
    { name = 'Nyzul Isle', zones = { 77 } },
    { name = 'Odyssey', zones = { 279, 298 } },
    { name = 'Omen', zones = { 292 } },
    { name = 'Salvage', zones = { 73, 74, 75, 76 } },
    { name = 'Sortie', zones = { 133, 189 } },
}

local function clock()
    return vana.time.clock()
end

local function trim(text)
    return ((text or ''):gsub('^%s+', ''):gsub('%s+$', ''))
end

-- a name to compare by: no case, no apostrophes (the zone table has none: "Southern San dOria")
local function plain(name)
    return (name:lower():gsub("'", ''))
end

-- a comma separated list: its names, trimmed, empty ones left out, each once (case aside)
local function names_of(text)
    local out, seen = {}, {}
    for part in ((text or '') .. ','):gmatch('([^,]*),') do
        local name = trim(part)
        if name ~= '' and not seen[name:lower()] then
            seen[name:lower()] = true
            out[#out + 1] = name
        end
    end
    return out
end

-------------------------------------------------------------------------------
-- What can be named: zones, battlefields, jobs, addons
-------------------------------------------------------------------------------

local zones_cache = nil -- { names = { 'Bastok Mines', ... }, ids = { ['bastok mines'] = { 234 } } }
local function zones()
    if zones_cache ~= nil then
        return zones_cache
    end
    local names, ids = {}, {}
    pcall(function ()
        for id, z in pairs(vana.gamedata.zones) do
            local name = type(z) == 'table' and z.name or nil
            if type(id) == 'number' and id > 0 and name ~= nil and name ~= '' and name:lower() ~= 'unknown' then
                local key = plain(name)
                if ids[key] == nil then
                    ids[key] = {}
                    names[#names + 1] = name
                end
                table.insert(ids[key], id)
            end
        end
    end)
    table.sort(names, function (a, b) return a:lower() < b:lower() end)
    zones_cache = { names = names, ids = ids }
    return zones_cache
end

local function battlefield_named(name)
    for _, b in ipairs(BATTLEFIELDS) do
        if b.name:lower() == name:lower() then
            return b
        end
    end
    return nil
end

-- the addons in VanaCore's folders, by name (each once), looked at again every few seconds
local installed_cache = { at = -100, names = {}, set = {} }
local function installed()
    if clock() - installed_cache.at < 3 then
        return installed_cache
    end
    local names, set = {}, {}
    local root = vana.paths.install .. '\\addons\\'
    for _, source in ipairs({ 'vanacore', 'ashita', 'windower' }) do
        for _, name in ipairs(vana.fs.list(root .. source, '', 'folders') or {}) do
            if not set[name:lower()] and vana.fs.exists(root .. source .. '\\' .. name .. '\\' .. name .. '.lua') then
                set[name:lower()] = name
                names[#names + 1] = name
            end
        end
    end
    table.sort(names, function (a, b) return a:lower() < b:lower() end)
    installed_cache = { at = clock(), names = names, set = set }
    return installed_cache
end

-- what a field's box offers: 'zone', 'battlefield', 'job' or 'addons'
local function candidates(kind)
    if kind == 'zone' then
        return zones().names
    elseif kind == 'battlefield' then
        local list = {}
        for i, b in ipairs(BATTLEFIELDS) do
            list[i] = b.name
        end
        return list
    elseif kind == 'job' then
        return JOBS
    end
    return installed().names
end

-- a name as the list has it (its case), or nil
local function canonical(kind, name)
    local key = plain(name)
    for _, c in ipairs(candidates(kind)) do
        if plain(c) == key then
            return c
        end
    end
    return nil
end

-- the list's names that fit what's typed: those starting with it first, then those with it in them; none of `taken`, the
-- box's own already. Nothing typed: every battlefield or job (there are few), no zone or addon
local function suggest(kind, text, taken)
    local token = plain(trim(text))
    if token == '' and kind ~= 'battlefield' and kind ~= 'job' then
        return {}
    end
    local has = {}
    for _, name in ipairs(taken) do
        has[plain(name)] = true
    end
    local starts, holds_it = {}, {}
    for _, c in ipairs(candidates(kind)) do
        local at = not has[plain(c)] and plain(c):find(token, 1, true) or nil
        if at == 1 then
            starts[#starts + 1] = c
        elseif at ~= nil then
            holds_it[#holds_it + 1] = c
        end
    end
    for _, c in ipairs(holds_it) do
        starts[#starts + 1] = c
    end
    while token ~= '' and #starts > CHIPS_MAX do
        starts[#starts] = nil
    end
    return starts
end

-- What's typed taken apart: the names a comma or a space finished, and what's still being typed. A finished name is the one
-- it spells, else the first that starts with it, else the only zone, battlefield or job with it in its name, else as typed (an
-- addon not installed yet). Zones and battlefields have spaces in their names ("Nyzul Isle"): there a space finishes only a whole
-- name, or the only one it can be, that no longer name starts with.
local function finished(kind, text, taken)
    local done = {}
    local function meant(token)
        local fits = suggest(kind, token, taken)
        local starts = fits[1] ~= nil and plain(fits[1]):sub(1, #plain(token)) == plain(token)
        return canonical(kind, token) or ((starts or kind ~= 'addons' and #fits == 1) and fits[1]) or token
    end
    if kind == 'addons' or kind == 'job' then
        text = text:gsub('%s', ',')
    end
    local rest = text
    while true do
        local before, after = rest:match('^([^,]*),(.*)$')
        if before == nil then
            break
        end
        local token = trim(before)
        if token ~= '' then
            done[#done + 1] = meant(token)
        end
        rest = after
    end
    rest = rest:gsub('^%s+', '')
    local token = trim(rest)
    if token ~= '' and rest:match('%s$') then
        local longer = false
        for _, c in ipairs(candidates(kind)) do
            longer = longer or plain(c):sub(1, #plain(token) + 1) == plain(token) .. ' '
        end
        local fits = suggest(kind, token, taken)
        local name = canonical(kind, token) or (#fits == 1 and fits[1] or nil)
        if name ~= nil and not longer then
            done[#done + 1] = name
            rest = ''
        end
    end
    return done, rest
end
ap.finished, ap.suggest = finished, suggest -- (for a test)

-------------------------------------------------------------------------------
-- The presets and their file
-------------------------------------------------------------------------------

local uid = 0
local function new_preset(name, on, when, values, addons)
    uid = uid + 1
    return { uid = uid, name = name, on = on, when = when or '', values = values or '', addons = addons or '',
             buf = { name = { name }, values = { '' }, addons = { '' } } } -- (what's typed: the name, after the pills)
end

local function read()
    local list = {}
    local file = io.open(FILE, 'rb')
    if file ~= nil then
        local text = file:read('*a')
        file:close()
        local first = true
        for line in (text .. '\n'):gmatch('([^\n]*)\n') do
            local f = M.copy.split((line:gsub('\r$', '')))
            if first then
                if f[1] ~= FORMAT then
                    break
                end
                first = false
            elseif f[1] == 'p' and trim(f[2]) ~= '' then
                local when = f[4] or ''
                if when ~= 'zone' and when ~= 'battlefield' and when ~= 'job' then
                    when = ''
                end
                list[#list + 1] = new_preset(trim(f[2]), f[3] == '1', when, f[5] or '', f[6] or '')
            end
        end
    end
    ap.list = list
    return list
end

local function presets()
    return ap.list or read()
end

local function write()
    local lines = { FORMAT }
    for _, p in ipairs(presets()) do
        lines[#lines + 1] = M.copy.record('p', p.name, p.on and '1' or '0', p.when, p.values, p.addons)
    end
    vana.fs.create_dir(FOLDER)
    if not vana.fs.write(FILE, table.concat(lines, '\n') .. '\n') then
        print('VanaCore: couldn\'t save the addon presets (' .. FILE .. ').')
    end
end

local function find(name)
    for i, p in ipairs(presets()) do
        if p.name:lower() == name:lower() then
            return p, i
        end
    end
    return nil
end

-------------------------------------------------------------------------------
-- Loading and unloading
-------------------------------------------------------------------------------

-- per preset (by uid) while it holds: { addons = { [lower name] = true } }, the names it wanted; owned: the addons a
-- preset loaded (lower name -> true), the only ones a preset unloads
local holding, owned = {}, {}
local login_at = nil -- when a character was first seen in the world (nil: not in it)
local next_look = 0

local function loaded_set()
    local set = {}
    for _, entry in ipairs(vana.addons.loaded and vana.addons.loaded() or {}) do
        set[entry.name:lower()] = true
    end
    return set
end

local function wanted_elsewhere(name, except)
    for key, h in pairs(holding) do
        if key ~= except and h.addons[name] then
            return true
        end
    end
    return false
end

-- an addon a preset let go of: unloaded if a preset loaded it and no other holds it
local function release(name, except, loaded)
    if owned[name] and not wanted_elsewhere(name, except) then
        owned[name] = nil
        if loaded[name] then
            vana.chat.run('/addon unload ' .. name)
            loaded[name] = nil
        end
    end
end

-- whether the preset's condition holds: zone id, main job id, buffs
local function holds(p, here)
    if not p.on then
        return false
    end
    if p.when == '' then
        return true
    end
    for _, name in ipairs(names_of(p.values)) do
        if p.when == 'zone' then
            for _, id in ipairs(zones().ids[plain(name)] or {}) do
                if id == here.zone then
                    return true
                end
            end
        elseif p.when == 'job' then
            if JOBS[here.job or 0] ~= nil and JOBS[here.job]:lower() == name:lower() then
                return true
            end
        elseif p.when == 'battlefield' then
            local b = battlefield_named(name)
            for _, id in ipairs(b ~= nil and b.zones or {}) do
                if id == here.zone then
                    return true
                end
            end
            for _, id in ipairs(b ~= nil and b.buffs or {}) do
                if here.buffs[id] then
                    return true
                end
            end
        end
    end
    return false
end

local function where_now()
    local ok, id, zone, job = pcall(vana.game.self)
    if not ok or id == nil then
        return nil
    end
    local buffs = {}
    local okp, player = pcall(vana.game.player)
    if okp and type(player) == 'table' and type(player.buffs) == 'table' then
        for _, b in ipairs(player.buffs) do
            if b ~= nil and b >= 0 and b ~= 255 then
                buffs[b] = true
            end
        end
    end
    return { zone = zone, job = job, buffs = buffs }
end

-- each preset looked at: what holds loads its addons, what stopped holding lets them go. `now`: whatever the time (a
-- switch flipped)
function ap.look(now)
    local t = clock()
    if not now and t < next_look then
        return
    end
    next_look = t + LOOK_EVERY
    if #presets() == 0 and next(holding) == nil then
        return
    end
    if vana.game.zoning ~= nil and vana.game.zoning() then
        return
    end
    local here = where_now()
    if here == nil then
        login_at = nil
        return
    end
    login_at = login_at or t
    if t - login_at < AFTER_LOGIN then
        return
    end
    local loaded = loaded_set()
    local list = presets()
    local alive = {}
    for _, p in ipairs(list) do
        alive[p.uid] = p
    end
    -- a preset deleted while it held: its addons let go
    for key, h in pairs(holding) do
        if alive[key] == nil then
            holding[key] = nil
            for name in pairs(h.addons) do
                release(name, key, loaded)
            end
        end
    end
    -- those that stopped holding first, so an addon two presets name moves from one to the other without a reload
    local now_holds = {}
    for _, p in ipairs(list) do
        now_holds[p.uid] = holds(p, here)
        local h = holding[p.uid]
        if not now_holds[p.uid] and h ~= nil then
            holding[p.uid] = nil
            for name in pairs(h.addons) do
                release(name, p.uid, loaded)
            end
        end
    end
    for _, p in ipairs(list) do
        if now_holds[p.uid] then
            local h = holding[p.uid]
            if h == nil then
                h = { addons = {} }
                holding[p.uid] = h
            end
            local want = {}
            for _, name in ipairs(names_of(p.addons)) do
                want[name:lower()] = true
            end
            -- names taken out of a preset that holds: let go
            for name in pairs(h.addons) do
                if not want[name] then
                    h.addons[name] = nil
                    release(name, p.uid, loaded)
                end
            end
            for name in pairs(want) do
                if not h.addons[name] then
                    h.addons[name] = true
                    local have = installed().set -- (the folders are looked in only when an addon is to be loaded)
                    if not loaded[name] and have[name] then
                        vana.chat.run('/addon load ' .. name)
                        loaded[name] = true
                        owned[name] = true
                    elseif not have[name] then
                        print('VanaCore: addon preset ' .. p.name .. ': there is no addon called ' .. name .. '.')
                    end
                end
            end
        end
    end
end

vana.events.on('present', function () ap.look(false) end, 'addonpresets')
vana.events.on('logout', function () login_at = nil end, 'addonpresets')

-------------------------------------------------------------------------------
-- Changes, and /addons preset
-------------------------------------------------------------------------------

local function changed()
    write()
    ap.look(true)
    M.rebuild()
end

function ap.set_on(p, on)
    p.on = on
    changed()
end

function ap.add(name)
    name = trim(name)
    if name == '' then
        return false, 'it needs a name'
    elseif find(name) ~= nil then
        return false, 'there is one called ' .. name .. ' already'
    end
    local list = presets()
    list[#list + 1] = new_preset(name, false, '', '', '')
    changed()
    return true
end

-- a preset made from the Addons list, with that addon in it and its name (a number after it when there's one of that name)
function ap.create_with(addon)
    local name, n = addon, 1
    while find(name) ~= nil do
        n = n + 1
        name = addon .. ' ' .. n
    end
    local list = presets()
    local p = new_preset(name, false, '', '', addon)
    list[#list + 1] = p
    changed()
    return p
end

function ap.has(p, addon)
    for _, name in ipairs(names_of(p.addons)) do
        if name:lower() == addon:lower() then
            return true
        end
    end
    return false
end

-- an addon put in a preset; one that holds now loads it at once
function ap.put(p, addon)
    if ap.has(p, addon) then
        return
    end
    local names = names_of(p.addons)
    names[#names + 1] = addon
    p.addons = table.concat(names, ', ')
    changed()
end

function ap.remove(p)
    local list = presets()
    for i, other in ipairs(list) do
        if other == p then
            table.remove(list, i)
            break
        end
    end
    changed()
end

function ap.command(args)
    local words = {}
    for word in (args or ''):gmatch('%S+') do
        words[#words + 1] = word
    end
    local list = presets()
    if #words == 0 then
        if #list == 0 then
            print('VanaCore: no addon presets yet: make one in /vana > Addons > Presets.')
            return
        end
        local parts = {}
        for i, p in ipairs(list) do
            parts[#parts + 1] = string.format('%d %s (%s)', i, p.name, p.on and 'on' or 'off')
        end
        print('VanaCore: addon presets: ' .. table.concat(parts, ', ') .. '. /addons preset <number or name> [on|off]')
        return
    end
    local want = nil
    local last = words[#words]:lower()
    if #words > 1 and (last == 'on' or last == 'off' or last == 'toggle') then
        want = last == 'on' and true or last == 'off' and false or nil
        table.remove(words)
    end
    local which = table.concat(words, ' ')
    local p = nil
    local n = tonumber(which)
    if n ~= nil then
        p = list[n]
    else
        p = find(which)
    end
    if p == nil then
        print('VanaCore: there is no addon preset ' .. which .. ' (/addons presets shows them).')
        return
    end
    if want == nil then
        want = not p.on
    end
    ap.set_on(p, want)
    print('VanaCore: addon preset ' .. p.name .. ' is ' .. (want and 'on' or 'off') .. '.')
end

-------------------------------------------------------------------------------
-- The page
-------------------------------------------------------------------------------

ap.KINDS = { apreset = true, apreset_add = true }

-- the box being typed in: key (uid.field) and its suggestions; focus: the box to have the keyboard at the next frame
local ac = { key = nil, list = {}, focus = nil }
local to_end = false -- the page scrolled to its last preset at the next frame (one just made from the Addons list)

function ap.rows()
    local list = presets()
    local head = M.rows.header('Presets')
    head.tag = function ()
        local on = 0
        for _, p in ipairs(presets()) do
            if p.on then
                on = on + 1
            end
        end
        return string.format('%d of %d on', on, #presets())
    end
    local rows = { head, { kind = 'apreset_add' } }
    for i, p in ipairs(list) do
        rows[#rows + 1] = { kind = 'apreset', preset = p, index = i }
    end
    if #list == 0 then
        rows[#rows + 1] = M.rows.note('No presets yet: name one and add it.', 'info')
    end
    return rows
end

-- Pills (or suggestions) laid out in lines `w` across: { name, text, x, line, w } each, then the lines, and where the last
-- one ends. `extra`: what a pill has beside its text
local function flow(names, w, extra)
    local out, x, line = {}, 0, 0
    for _, name in ipairs(names) do
        local text = M.fit(name, w - extra, fonts.text, SMALL)
        local pw = math.ceil(M.measure(text, fonts.text, SMALL)) + extra
        if x > 0 and x + pw > w then
            x, line = 0, line + 1
        end
        out[#out + 1] = { name = name, text = text, x = x, line = line, w = pw }
        x = x + pw + S(5)
    end
    return out, line, x
end

-- A box of pills `w` across: its pills, where the typing goes after them (a line of its own when there's no room), its
-- height; and, while it's typed in, its suggestions under it, `sw` across
local function box_layout(p, key, w, sw)
    local inner = w - S(8)
    local box = { names = names_of(p[key]) }
    local line, x
    box.pills, line, x = flow(box.names, inner, S(26))
    if #box.pills > 0 and x + S(TYPE_W) > inner then
        line, x = line + 1, 0
    end
    box.type_x, box.type_line = x, line
    box.h = S(PILL_LINE) * line + S(FIELD_H)
    box.under = 0
    if ac.key == p.uid .. '.' .. key and #ac.list > 0 then
        local last
        box.chips, last = flow(ac.list, sw, S(26))
        box.under = S(PILL_LINE) * (last + 1) + S(6)
    end
    return box
end

-- a preset's card `w` across: its boxes, and where each line is from its top
local function card_layout(p, w)
    local c = { x = S(PAD + LABEL_W) }
    c.w = w - c.x - S(PAD)
    c.name_y = S(PAD)
    c.when_y = c.name_y + S(FIELD_H + GAP)
    local at = c.when_y + S(FIELD_H + GAP)
    if p.when ~= '' then
        c.values_x = c.x + S(WHEN_W + 8)
        c.values_w = w - S(PAD) - c.values_x
        c.values = box_layout(p, 'values', c.values_w, c.w)
        at = c.when_y + c.values.h + c.values.under + S(GAP)
    end
    c.addons_y = at
    c.addons = box_layout(p, 'addons', c.w, c.w)
    c.h = at + c.addons.h + c.addons.under + S(PAD)
    return c
end

-- a row's height; `w`: the row across, from its names to its controls' ends
function ap.height(row, w)
    if row.kind == 'apreset_add' then
        return S(FIELD_H) + S(16)
    end
    return card_layout(row.preset, w).h + S(UNDER)
end

local function asked_twice(name)
    local confirm = M.st.confirm
    return confirm ~= nil and confirm.name == name and clock() - confirm.at < 3
end

-- the typing of a box at (x, cy): no well of its own. `drop`: how much of its start to take out (names made pills). Returns
-- active, entered (Enter), left (let go of this frame)
local function typing(id, x, cy, w, buf, hint, drop)
    local text_h = S(BODY - 0.5)
    imgui.SetCursorScreenPos({ x, cy - S(FIELD_H) / 2 + 1 })
    imgui.SetNextItemWidth(w)
    imgui.PushStyleColor(M.COL.FrameBg, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgHovered, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgActive, M.rgba(P.well, 0))
    imgui.PushStyleVar(M.VAR.FramePadding, { S(6), math.max(0, (S(FIELD_H) - 2 - text_h) / 2) })
    imgui.PushStyleVar(M.VAR.FrameBorderSize, 0)
    M.push(fonts.text, BODY - 0.5)
    -- 64: EnterReturnsTrue, and Enter itself checked (as the Characters page's group name). 1048576: CallbackAlways, where
    -- the text ImGui holds while the box is typed in can be changed
    local entered
    if drop ~= nil then
        entered = imgui.InputTextWithHint(id, hint, buf, 256, 64 + 1048576, function (data)
            if drop.n > 0 then
                data:DeleteChars(0, math.min(drop.n, data.BufTextLen))
                drop.n = 0
            end
            return 0
        end)
    else
        entered = imgui.InputTextWithHint(id, hint, buf, 256, 64)
    end
    entered = entered and imgui.IsKeyPressed(525)
    local active, left = imgui.IsItemActive(), imgui.IsItemDeactivated()
    M.pop()
    imgui.PopStyleVar(2)
    imgui.PopStyleColor(3)
    return active, entered, left
end

-- a well for a box, lit while it's typed in
local function well(x, y, w, h, lit, alpha)
    local dl = imgui.GetWindowDrawList()
    M.fill(dl, x, y, w, h, P.well, S(5), 0, alpha)
    M.outline(dl, x, y, w, h, lit and P.accent or P.text2, S(5), 0, 1, (lit and 0.9 or 0.3) * alpha)
end

local NOT_THERE = { zone = 'No zone has this name', battlefield = 'No battlefield has this name', job = 'Not a job',
                    addons = 'Not installed: no addon folder has this name' }

-- A box of names (the condition's, or the addons): each a pill with a × that takes it out, amber when there's nothing of
-- that name, then the typing, with what it could be on the lines under it: a click takes one, Enter the first (lit). A
-- comma or a space makes a pill of what's typed, Backspace with nothing typed takes the last pill out.
local function pill_box(p, key, kind, x, y, w, sx, box, hint, alpha)
    local dl = imgui.GetWindowDrawList()
    local full = p.uid .. '.' .. key
    local id = '##ap.' .. full
    local buf = p.buf[key]
    local drop = p.buf[key .. '.drop']
    if drop == nil then
        drop = { n = 0 }
        p.buf[key .. '.drop'] = drop
    end
    local add, remove = {}, nil
    well(x, y, w, box.h, ac.key == full, alpha)
    local px, py = x + S(4), y + S(FIELD_H) / 2
    local over_pill = false
    for i, pill in ipairs(box.pills) do
        local bx, cy = px + pill.x, py + pill.line * S(PILL_LINE)
        local top = cy - S(PILL_H) / 2
        local known = canonical(kind, pill.name) ~= nil
        local tint = known and P.accent or P.amber
        local hovered, clicked = M.hit(id .. '.pill' .. i, bx, top, pill.w, S(PILL_H))
        M.fill(dl, bx, top, pill.w, S(PILL_H), M.mix(P.well, tint, hovered and 0.38 or 0.26), S(PILL_H) / 2, 0, alpha)
        M.outline(dl, bx, top, pill.w, S(PILL_H), tint, S(PILL_H) / 2, 0, 1, 0.6 * alpha)
        M.text_mid(dl, bx + S(8), cy, pill.text, P.white, fonts.text, SMALL, alpha)
        M.icon_centred(dl, bx + pill.w - S(10), cy, 'close', hovered and P.rose or P.text2, 7, alpha)
        if hovered then
            over_pill = true
            M.tooltip((known and '' or NOT_THERE[kind] .. '\n') .. 'Click to take it out')
        end
        if clicked then
            remove = pill.name
        end
    end
    -- the typing
    if ac.focus == full then
        ac.focus = nil
        imgui.SetKeyboardFocusHere()
    end
    local was = buf[1]
    local tx = px + box.type_x
    local active, entered, left = typing(id .. '.type', tx, py + box.type_line * S(PILL_LINE), x + w - S(4) - tx, buf,
                                         #box.pills == 0 and hint or '', drop)
    if not active and drop.n > 0 then -- (let go of before the box could take them out)
        buf[1] = buf[1]:sub(drop.n + 1)
        drop.n = 0
    end
    if active or left then
        local done, rest = finished(kind, buf[1], box.names)
        for _, name in ipairs(done) do
            add[#add + 1] = name
        end
        if #buf[1] > #rest then
            drop.n = active and #buf[1] - #rest or 0
            buf[1] = rest
        end
    end
    if active then
        ac.key, ac.list = full, suggest(kind, buf[1], box.names)
        if was == '' and buf[1] == '' and #add == 0 and #box.names > 0 and imgui.IsKeyPressed(523, false) then -- Backspace
            remove = box.names[#box.names]
        end
    end
    -- what it could be
    local picked = nil
    if ac.key == full and box.chips ~= nil then
        local cy0 = y + box.h + S(6) + S(PILL_H) / 2
        for i, chip in ipairs(box.chips) do
            local bx, cy = sx + chip.x, cy0 + chip.line * S(PILL_LINE)
            local top = cy - S(PILL_H) / 2
            local hovered, clicked = M.hit(id .. '.chip' .. i, bx, top, chip.w, S(PILL_H))
            local lit = hovered or (i == 1 and trim(buf[1]) ~= '')
            M.fill(dl, bx, top, chip.w, S(PILL_H), lit and P.hover or P.bg, S(PILL_H) / 2, 0, alpha)
            M.outline(dl, bx, top, chip.w, S(PILL_H), lit and P.accent_lo or P.border, S(PILL_H) / 2, 0, 1, alpha)
            M.icon_centred(dl, bx + S(10), cy, 'plus', lit and P.text or P.dim, 7, alpha)
            M.text_mid(dl, bx + S(18), cy, chip.text, lit and P.text or P.dim, fonts.text, SMALL, alpha)
            if clicked then
                picked = chip.name
            end
        end
    end
    local token = trim(buf[1])
    if picked == nil and token ~= '' then
        if entered then
            picked = canonical(kind, token) or suggest(kind, token, box.names)[1] or (kind == 'addons' and token or nil)
        elseif left and not imgui.IsMouseDown(0) or ac.key == full and not active and not imgui.IsMouseDown(0) then
            picked = canonical(kind, token) -- (left with a whole name typed: it's meant)
        end
    end
    if picked ~= nil then
        add[#add + 1] = picked
        buf[1], drop.n = '', 0
    end
    -- the keyboard back in the box after a pick or Enter's pill, and on a click anywhere in it
    if picked ~= nil and (entered or imgui.IsMouseClicked(0))
        or not active and not over_pill and imgui.IsMouseClicked(0) and M.over(x, y, w, box.h) then
        ac.focus = full
    end
    if ac.key == full and not active and not imgui.IsMouseDown(0) and ac.focus ~= full then
        ac.key, ac.list = nil, {}
    end
    if #add == 0 and remove == nil then
        return
    end
    local names = {}
    for _, name in ipairs(box.names) do
        if name ~= remove then
            names[#names + 1] = name
        end
    end
    for _, name in ipairs(add) do
        names[#names + 1] = name
    end
    p[key] = table.concat(names_of(table.concat(names, ',')), ', ')
    changed()
end

-- A digit or two in the middle of a circle: by its ink, not its text box (a 1's box is wider than it on the right, and a
-- line has room over its digits). Text sits on whole pixels, so the circle takes up what's left, under half a pixel.
local function number_in_circle(dl, cx, cy, str, color, circle_color, alpha)
    M.push(fonts.semi, SMALL)
    local ok, mx, my = pcall(function ()
        local baked = imgui.GetFontBaked()
        local first, last = baked:FindGlyph(str:byte(1)), baked:FindGlyph(str:byte(-1))
        local before = #str > 1 and imgui.CalcTextSize(str:sub(1, -2)) or 0
        return (first.X0 + before + last.X1) / 2, (first.Y0 + first.Y1) / 2
    end)
    M.pop()
    if not ok then
        local w, h = M.measure(str, fonts.semi, SMALL)
        mx, my = w / 2, h / 2
    end
    local x, y = math.floor(cx - mx + 0.5), math.floor(cy - my + 0.5)
    M.circle(dl, x + mx, y + my, S(9), circle_color, alpha)
    M.text(dl, x, y, str, color, fonts.semi, SMALL, alpha)
end

-- a preset: its number, its name, Delete and its switch; then When (the condition and its names); then its addons, the
-- names in one column, the boxes in another
local function draw_preset(row, lx, right, y, alpha)
    local dl = imgui.GetWindowDrawList()
    local p = row.preset
    local id = '##apreset.' .. p.uid -- (its own: the page gives every preset's row the same one, and a When list opened on them all)
    local c = card_layout(p, right - lx)
    -- the card: as wide as the New preset line over it
    M.fill(dl, lx, y, right - lx, c.h, P.well, S(6), 0, 0.45 * alpha)
    M.outline(dl, lx, y, right - lx, c.h, p.on and P.accent_lo or P.well_edge, S(6), 0, 1, alpha)
    local ix, iright, bx = lx + S(PAD), right - S(PAD), lx + c.x
    local cy = y + c.name_y + S(FIELD_H) / 2
    -- the number (what /addons preset takes), in a small circle
    number_in_circle(dl, ix + S(9), cy, tostring(row.index), p.on and P.ink or P.text2, p.on and P.accent or P.seg, alpha)
    if M.over(ix, cy - S(9), S(18), S(18)) then
        M.tooltip('/addons preset ' .. row.index .. ' switches it on or off')
    end
    -- the switch and Delete at the right
    local sx = iright - S(M.SW_W)
    local on, flipped = M.switch(id .. '.on', sx, cy, p.on, true, alpha)
    if imgui.IsItemHovered() then
        M.tooltip(p.on and 'Switch off (its addons are unloaded)' or (p.when == '' and 'Switch on (its addons are loaded)'
            or 'Switch on (its addons load while its condition holds)'))
    end
    if flipped then
        ap.set_on(p, on)
    end
    local tx = sx - S(18)
    local asking = asked_twice('apreset:' .. p.uid)
    local clicked, hovered = M.icon_button(id .. '.trash', tx, cy, 'trash', 11, P.rose, asking and P.rose or P.faint)
    if hovered then
        M.tooltip(asking and 'Click again' or 'Delete the preset (its addons are unloaded)')
    end
    if clicked then
        if asking then
            M.st.confirm = nil
            ap.remove(p)
            return
        end
        M.st.confirm = { name = 'apreset:' .. p.uid, at = clock() }
    end
    -- the name
    local nw = tx - S(18) - bx
    well(bx, cy - S(FIELD_H) / 2, nw, S(FIELD_H), false, alpha)
    if ac.focus == p.uid .. '.name' then
        ac.focus = nil
        imgui.SetKeyboardFocusHere() -- (the whole name picked: typing replaces it)
    end
    local _, entered, left = typing('##ap.' .. p.uid .. '.name', bx + S(2), cy, nw - S(4), p.buf.name, 'Preset name')
    if entered or left then
        local name = trim(p.buf.name[1])
        local other = name ~= '' and find(name) or nil
        if name == '' or (other ~= nil and other ~= p) then
            p.buf.name[1] = p.name -- (empty, or another's name: as it was)
        elseif name ~= p.name then
            p.name, p.buf.name[1] = name, name
            changed()
        end
    end
    -- When: the condition, then its names
    cy = y + c.when_y + S(FIELD_H) / 2
    M.text_mid(dl, ix, cy, 'When', P.dim, fonts.text, SMALL, alpha)
    local picked, moved = M.dropdown(id .. '.when', bx, cy, S(WHEN_W), WHEN, p.when, true, alpha, true, true, { h = FIELD_H })
    if c.values ~= nil then
        pill_box(p, 'values', p.when, lx + c.values_x, y + c.when_y, c.values_w, bx, c.values, WHEN_HINT[p.when], alpha)
    end
    if moved and picked ~= p.when then
        p.when, p.values, p.buf.values[1] = picked, '', ''
        changed()
    end
    M.text_mid(dl, ix, y + c.addons_y + S(FIELD_H) / 2, 'Addons', P.dim, fonts.text, SMALL, alpha)
    pill_box(p, 'addons', 'addons', bx, y + c.addons_y, c.w, bx, c.addons, 'Type an addon\'s name', alpha)
end

-- a name typed and Add Preset
local add_name = { '' }
local function draw_add(row, id, lx, right, cy, alpha)
    local bw = M.button_width('Add Preset', 'plus')
    local input_w = right - lx - bw - S(10)
    well(lx, cy - S(FIELD_H) / 2, input_w, S(FIELD_H), false, alpha)
    local _, entered = typing(id .. '.name', lx + S(2), cy, input_w - S(4), add_name, 'New preset, e.g. Omen')
    local named = trim(add_name[1]) ~= ''
    local clicked = M.button(id .. '.add', right - bw, cy, 'Add Preset', 'plus', 'success', named, alpha, FIELD_H, bw)
    if clicked or (entered and named) then
        local ok, why = ap.add(add_name[1])
        if ok then
            add_name[1] = ''
        else
            print('VanaCore: couldn\'t add the preset: ' .. why .. '.')
        end
    end
end

-- The menu a right-click anywhere on a row of the Addons or Plugins list opens (vana.lua's draw_extension): Favourite, for an
-- addon (addons.lua), the presets, for an addon that can be unloaded, and Keep visible during cutscene (addons.lua);
-- (x, y, w, h): the row
function ap.row_menu(row, id, x, y, w, h)
    local addon, keep = row.what == 'addon', M.cutscene_keep
    local presetable = addon and not row.fixed
    if not addon and not keep.offered(row) then
        return
    end
    local menu = id .. '.menu'
    if imgui.IsMouseReleased(1) and M.over(x, y, w, h) then
        imgui.OpenPopup(menu)
    end
    if not imgui.IsPopupOpen(menu) then
        return
    end
    M.outline(imgui.GetWindowDrawList(), x + S(4), y, w - S(8), h, P.accent_lo, S(M.ROW_ROUND), 0, 1) -- (whose menu it is)
    M.push_popup_style()
    if imgui.BeginPopup(menu) then
        M.push(fonts.text, BODY - 0.5)
        if addon then
            if imgui.MenuItem(M.favourites.has(row) and 'Remove from Favourites' or 'Favourite') then
                M.favourites.toggle(row)
            end
            if presetable or keep.offered(row) then
                imgui.Separator()
            end
        end
        if presetable and imgui.MenuItem('Create Preset') then
            ac.focus = ap.create_with(row.name).uid .. '.name'
            to_end = true
            M.show_presets()
        end
        local list = presetable and presets() or {}
        if presetable and imgui.BeginMenu('Add to Preset', #list > 0) then
            for _, p in ipairs(list) do
                local has = ap.has(p, row.name)
                if imgui.MenuItem(M.fit(p.name, S(220), fonts.text, BODY - 0.5) .. '##' .. p.uid, nil, has, not has) then
                    ap.put(p, row.name)
                end
            end
            imgui.EndMenu()
        end
        if keep.offered(row) then
            if presetable then
                imgui.Separator()
            end
            local on = keep.get(row)
            if imgui.MenuItem('Keep visible during cutscene', nil, on) then
                keep.set(row, not on)
            end
            if imgui.IsItemHovered() then
                M.tooltip(keep.TIP)
            end
        end
        M.pop()
        imgui.EndPopup()
    end
    M.pop_popup_style()
end

function ap.draw(row, id, lx, right, y, h, cy, alpha)
    if row.kind == 'apreset' then
        draw_preset(row, lx, right, y, alpha)
    elseif row.kind == 'apreset_add' then
        if to_end then
            to_end = false
            imgui.SetScrollY(1000000) -- (ImGui stops it at the end)
        end
        draw_add(row, id, lx, right, cy, alpha)
    end
end

M.apresets = ap
return ap
