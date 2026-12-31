--[[
vana\copy.lua: Client > Characters' three copies, from one character (Copy From: the Main unless another is picked) to others
(Copy To: everyone else, a group or one character; characters.lua's list):

  graphics  every setting of the Graphics and Experimental pages (a Graphics preset's, Mass Grass with them) and Client >
            Game's renderer, background resolution, frame rate and picture rows. Not the window: its mode, resolution, UI
            resolution and place stay the Alt's.
  options   every setting of the Game Options and HUD pages: the interface, True Font, chat, menus, the world, camera and
            damage numbers, the game's windows' places, sizes, frames and Hide switches.
  addons    the addons and plugins the Main has loaded, loaded in the Alt where they aren't (none is unloaded); each addon's
            settings for the Main's character made the Alt character's; and the addons' and plugins' windows put where
            the Main has them (Addons > Layout; in proportion on a screen of another size, share.fit).

A setting copied is the Main's exactly: one the Main leaves unset (its default) is taken out of the Alt's file too. The
loaded preset's name ([vana] preset, hud.preset) goes with its kind.

The source's game makes what's sent, whichever game the button was pressed in: pressed in another, the source is asked
first (vana.ipc: the 'ipc' event reaches this addon in every other game); the source has to be in the game. Each
game's copy is written to config\vanacore\copy-<pid>.txt in the source's install and that game is told where; it takes it
up, deletes it, and says what changed in its chat log (and in the source's). Only characters in the game take a copy.

An addon's settings are the files the Ashita settings library wrote in config\addons\<addon>\<Name>_<server id>\ (an Ashita
addon's) and the files in settings\addons\<Addon>\<Name>\ (a VanaCore addon's, vana.settings). Not the files an addon writes
itself (LuAshitacast's job files, xiui's satchel state, tCrossBar's binding folders), nor Windower addons' (one
settings.xml for every character), nor plugins' (theirs are one file for every character already). An addon whose settings
change is unloaded first (its unload handlers save what it holds, which would write over the copy), the files written, then
it's loaded again. Each file of the Alt's that's written over is kept in config\before-copy\<date-time>\, at the same path
under it, as it is once its addon has unloaded; one that can't be kept, or whose addon doesn't unload, isn't written over.

Loaded by vana.lua with `local M = ...`; the functions are M.copy.
--]]

local M = ...
local copy = {}

local FORMAT = 'VCC1'
local ASK_WAIT = 6      -- seconds an Alt waits for the Main to answer
local UNLOAD_MIN = 1    -- seconds after the unloads before the files are written (their unload handlers have run)
local UNLOAD_WAIT = 6   -- at most, for an addon that doesn't go
local PLACE_AFTER = 3   -- seconds after the last load before the windows are placed (the addons have drawn theirs)
-- never unloaded for a copy: this window, and the addon CatsEyeXI requires (data.lua's extension_rows: fixed)
local KEEP = { vana = true, customcolors = true }

local NAMES = { graphics = 'Graphics settings', options = 'Game Options', addons = 'addons and plugins' }

local asking = nil -- { kind, at, main }: this Alt asked the Main and waits for its answer
local job = nil    -- the addons copy under way in this game (start_addons)

local function clock()
    return vana.time.clock()
end

local function say(text)
    print('VanaCore: ' .. text)
end

-------------------------------------------------------------------------------
-- Text: one record a line, its fields between tabs; a %, tab, CR or LF in a field written %25, %09, %0D, %0A
-------------------------------------------------------------------------------

local function esc(text)
    return (tostring(text):gsub('[%%\t\r\n]', function (c) return string.format('%%%02X', c:byte()) end))
end

local function unesc(text)
    return (text:gsub('%%(%x%x)', function (h) return string.char(tonumber(h, 16)) end))
end

local function split(line)
    local out = {}
    for field in (line .. '\t'):gmatch('([^\t]*)\t') do
        out[#out + 1] = unesc(field)
    end
    return out
end

local function record(...)
    local fields = { ... }
    for i = 2, #fields do
        fields[i] = esc(fields[i])
    end
    return table.concat(fields, '\t')
end

local function read_file(path)
    local file = io.open(path, 'rb')
    if file == nil then
        return nil
    end
    local text = file:read('*a')
    file:close()
    return text
end

-- a settings file as it is now: its text, nil when there's none, or false when it's there and can't be read
local function read_now(path)
    local text = read_file(path)
    if text == nil and vana.fs.exists(path) then
        return false
    end
    return text
end

-- the folder `path` is in
local function folder_of(path)
    return path:match('^(.*)\\[^\\]+$') or path
end

-- an addon's name as its spellings compare: lower case, letters and digits (the folder goldilox-ui, the settings Goldilox-UI)
local function norm(name)
    return ((name or ''):lower():gsub('[^%w]', ''))
end

-------------------------------------------------------------------------------
-- The games
-------------------------------------------------------------------------------

local function self_pid()
    for _, game in ipairs(vana.clients.list()) do
        if game.self then
            return game.pid
        end
    end
    return 0
end

-- this game's character: { name, id } (the server id as text: it can be past an integer's 31 bits), nil before it's in
local function character()
    local name, id = vana.game.character()
    if name == nil or name == '' or id == nil then
        return nil
    end
    return { name = name, id = string.format('%.0f', id) }
end

-- the folders an addon keeps a character's settings in: the Ashita settings library's and vana.settings'
local function ashita_folder(char)
    return char.name .. '_' .. char.id
end

local function vanacore_folder(char)
    local folder = char.name:gsub('[^%w_%-]', '')
    return folder ~= '' and folder or char.id
end

-- a file the Ashita settings library wrote (not one an addon wrote itself: a LuAshitacast job file, a hand-made config)
local function settings_file(text)
    return text:match("^require%('common'%);%s*local settings = T{%s*};") ~= nil
end

-------------------------------------------------------------------------------
-- The Main: what's sent
-------------------------------------------------------------------------------

local function settings_records(kind, lines)
    M.flush()
    for _, k in ipairs(M.copy_keys(kind)) do
        local value = vana.config.get(k.section, k.key)
        if value ~= nil and value ~= '' then
            lines[#lines + 1] = record('s', k.section, k.key, k.restart and '1' or '0', value)
        else
            lines[#lines + 1] = record('u', k.section, k.key, k.restart and '1' or '0')
        end
    end
end

local function addons_records(lines, me)
    lines[#lines + 1] = record('install', vana.paths.install)
    lines[#lines + 1] = record('char', me.name, me.id)
    for _, a in ipairs(vana.addons.loaded()) do
        lines[#lines + 1] = record('a', a.source, a.name)
    end
    for _, p in ipairs(vana.plugins.loaded()) do
        lines[#lines + 1] = record('p', p.source, p.name)
    end
    local screen, windows = M.layout_now()
    if screen ~= nil then
        local num = M.share.num
        lines[#lines + 1] = record('screen', num(screen[1]), num(screen[2]))
        for _, w in ipairs(windows) do
            lines[#lines + 1] = record('w', w.name, num(w.x), num(w.y), num(w.w or 0), num(w.h or 0), num(w.scale or 1))
        end
    end
end

-- Who a copy from `from` (this game's character) goes to, by Copy To's `spec` (characters.lua: 'alts', 'g:<group>',
-- 'c:<name>'): { name, pid = its game's }. A game running whose character isn't listed yet is
-- taken in too, for 'alts' (and 'c:' its name).
local function targets_of(spec, from)
    local running = {}
    for _, game in ipairs(vana.clients.list()) do
        if not game.self then
            running[#running + 1] = game
        end
    end
    local out, has = {}, {}
    for _, e in ipairs(M.chars ~= nil and M.chars.targets(spec, from) or {}) do
        local game = M.chars.online(e.name)
        if game ~= nil and not game.self then
            out[#out + 1] = { name = e.name, pid = game.pid }
            has[game.pid] = true
        end
    end
    local only = spec:sub(1, 2) == 'c:' and spec:sub(3):lower() or nil
    for _, game in ipairs(running) do
        local wanted = spec == 'alts' or (only ~= nil and game.name ~= '' and game.name:lower() == only)
        if wanted and not has[game.pid] and game.name:lower() ~= from:lower() then
            out[#out + 1] = { name = game.name, pid = game.pid }
        end
    end
    return out
end

-- `kind` made here (this game is the source) and handed to Copy To's `spec`: how many games it went to, or nil
-- and why
local function produce(kind, spec)
    local me = character()
    if me == nil then
        return nil, "this character isn't in the game yet"
    end
    local targets = targets_of(spec or 'alts', me.name)
    if #targets == 0 then
        return nil, 'nobody to copy to is in the game'
    end
    local lines = { FORMAT, record('kind', kind), record('from', tostring(self_pid()), me.name) }
    local ok, why
    if kind == 'addons' then
        ok, why = pcall(addons_records, lines, me)
    else
        ok, why = pcall(settings_records, kind, lines)
    end
    if not ok then
        return nil, tostring(why)
    end
    local text = table.concat(lines, '\n') .. '\n'
    local folder = vana.paths.install .. '\\config\\vanacore'
    vana.fs.create_dir(folder)
    local sent = 0
    for _, t in ipairs(targets) do
        local path = folder .. '\\copy-' .. t.pid .. '.txt'
        if vana.fs.write(path, text) and vana.ipc.send(record('copy.take', kind, tostring(t.pid), path)) then
            sent = sent + 1
        end
    end
    if sent == 0 then
        return nil, "couldn't hand them over"
    end
    return sent
end

-- what produce did, said: 'sent to 2 games'
local function sent_text(sent)
    return 'sent to ' .. (sent == 1 and '1 game' or sent .. ' games')
end
copy.sent_text = sent_text

-------------------------------------------------------------------------------
-- The Alt: taking it up
-------------------------------------------------------------------------------

-- what happened, in this game's chat log and the Main's
local function report(data, text)
    say(text)
    local me = character()
    vana.ipc.send(record('copy.done', tostring(data.from_pid), (me and me.name or 'The Alt') .. ': ' .. text))
end

local function fail(data, why)
    report(data, "couldn't take " .. data.from_name .. "'s " .. NAMES[data.kind] .. ': ' .. why .. '.')
end

local function apply_settings(data)
    M.flush()
    local changed, restart = 0, false
    for _, s in ipairs(data.settings) do
        local now = vana.config.get(s.section, s.key)
        if now == '' then
            now = nil
        end
        if now ~= s.value then
            vana.config.set(s.section, s.key, s.value)
            changed = changed + 1
            restart = restart or s.restart
        end
    end
    if changed > 0 then
        vana.graphics.reload()
        M.presets_reread()
        M.rebuild()
    end
    local what = data.from_name .. "'s " .. NAMES[data.kind] .. ' copied: '
    if changed == 0 then
        report(data, what .. 'they were the same already.')
    else
        report(data, what .. changed .. (changed == 1 and ' setting' or ' settings') .. ' changed'
                     .. (restart and ' (the renderer and what else needs it at the next start).' or '.'))
    end
end

-- The addons copy, planned: the files to write, the addons to unload first, the plugins and addons to load
local function plan_addons(data, me)
    local install, mine = data.install, vana.paths.install
    local files, owners = {}, {}
    local function consider(rel, text, owner, addon)
        if read_now(mine .. '\\' .. rel) ~= text then
            files[#files + 1] = { rel = rel, text = text, addon = addon.name, source = addon.source }
            owners[owner] = true
        end
    end
    -- config\addons\<addon>\ and settings\addons\<Addon>\ in the Main's install, by the names as they compare
    local function folders(path)
        local by = {}
        for _, name in ipairs(vana.fs.list(path, '', 'folders') or {}) do
            by[norm(name)] = name
        end
        return by
    end
    local ashita, own = folders(install .. '\\config\\addons'), folders(install .. '\\settings\\addons')
    for _, a in ipairs(data.addons) do
        local n = norm(a.name)
        if not KEEP[a.name:lower()] then
            if a.source == 'ashita' and ashita[n] ~= nil then
                local base = 'config\\addons\\' .. ashita[n] .. '\\'
                local from = install .. '\\' .. base .. ashita_folder(data.char)
                for _, file in ipairs(vana.fs.list(from, '', 'files') or {}) do
                    local text = read_file(from .. '\\' .. file)
                    if text ~= nil and settings_file(text) then
                        consider(base .. ashita_folder(me) .. '\\' .. file, text, n, a)
                    end
                end
            elseif a.source == 'vanacore' and own[n] ~= nil then
                local base = 'settings\\addons\\' .. own[n] .. '\\'
                local from = install .. '\\' .. base .. vanacore_folder(data.char)
                for _, file in ipairs(vana.fs.list(from, '', 'files') or {}) do
                    local text = read_file(from .. '\\' .. file)
                    if text ~= nil then
                        consider(base .. vanacore_folder(me) .. '\\' .. file, text, n, a)
                    end
                end
            end
        end
    end
    -- loaded here now, by kind and name
    local here, plugins_here = {}, {}
    for _, a in ipairs(vana.addons.loaded()) do
        here[a.source .. '\0' .. a.name:lower()] = true
    end
    for _, p in ipairs(vana.plugins.loaded()) do
        plugins_here[p.source .. '\0' .. p.name:lower()] = true
    end
    local unload, reload, load = {}, {}, {}
    for _, a in ipairs(vana.addons.loaded()) do
        if owners[norm(a.name)] and not KEEP[a.name:lower()] and (a.source == 'ashita' or a.source == 'vanacore') then
            unload[#unload + 1] = a.name:lower()
            reload[a.source .. '\0' .. a.name:lower()] = true
        end
    end
    local plugins = {}
    for _, p in ipairs(data.plugins) do
        if not plugins_here[p.source .. '\0' .. p.name:lower()] then
            plugins[#plugins + 1] = '/plugin load ' .. p.name:lower() .. ' ' .. p.source
        end
    end
    local added = 0
    for _, a in ipairs(data.addons) do
        local key = a.source .. '\0' .. a.name:lower()
        if not here[key] or reload[key] then
            load[#load + 1] = '/addon load ' .. a.name:lower() .. ' ' .. a.source
            added = added + (here[key] and 0 or 1)
        end
    end
    return { files = files, unload = unload, plugins = plugins, load = load, added = added }
end

local function start_addons(data)
    if job ~= nil then
        fail(data, 'another addons copy is under way here')
        return
    end
    local me = character()
    if me == nil then
        fail(data, "this character isn't in the game yet")
        return
    end
    if data.char == nil or data.install == nil then
        fail(data, 'what was sent is missing its parts')
        return
    end
    local ok, plan = pcall(plan_addons, data, me)
    if not ok then
        fail(data, tostring(plan))
        return
    end
    job = { data = data, plan = plan, stage = 'unload', at = clock(), queue = {} }
end

-- the addons loaded now, each by its kind and its name as it compares (not one that crashed: it saves nothing more)
local function loaded_set()
    local set = {}
    for _, a in ipairs(vana.addons.loaded()) do
        if a.state ~= 0 then
            set[a.source .. '\0' .. norm(a.name)] = true
        end
    end
    return set
end

-- One of the files: the old one, as it is now (its addon has unloaded, and may have saved it as it did), kept under `root`,
-- then the new one written. True when it was, false when it's the same already; nil and why when it's left as it was: the old
-- one can't be read or kept, or the new one can't be written.
local function write_one(f, root)
    local mine = vana.paths.install
    local path = mine .. '\\' .. f.rel
    local before = read_now(path)
    if before == false then
        return nil, "it can't be read"
    end
    local text = f.text
    if f.merge ~= nil then
        text = f.merge(before)
        if text == nil then
            return nil, "its settings can't be made out"
        end
    end
    if before == text then
        return false
    end
    if before ~= nil then
        local to = mine .. '\\' .. root .. '\\' .. f.rel
        vana.fs.create_dir(folder_of(to))
        local ok, why = vana.fs.write(to, before)
        if not ok then
            return nil, "it couldn't be kept: " .. tostring(why)
        end
        f.kept = true
    end
    vana.fs.create_dir(folder_of(path))
    local ok, why = vana.fs.write(path, text)
    if not ok then
        return nil, tostring(why)
    end
    return true
end

-- The files written, each once the one it's written over is kept in config\before-copy\<date-time>\ (`keep_in`: another folder
-- than config\before-copy); one of an addon that's still loaded isn't (it would save its own over it, or lose what it holds).
-- How many were written, where the old ones are (nil if none was kept), and the files left as they were: { addon = name }.
-- `f.merge`, where a file has one, makes its text from the one there now.
local function write_files(files, keep_in)
    local root = (keep_in or 'config\\before-copy') .. '\\' .. os.date('%Y-%m-%d-%H%M%S')
    local kept, written, left = false, 0, {}
    local loaded = loaded_set()
    for _, f in ipairs(files) do
        local ok, why
        if loaded[f.source .. '\0' .. norm(f.addon)] then
            why = "the addon didn't unload"
        else
            ok, why = write_one(f, root)
        end
        kept = kept or f.kept == true
        if ok then
            written = written + 1
        elseif ok == nil then
            left[#left + 1] = { addon = f.addon }
            vana.log('copy: ' .. f.rel .. ' left as it was: ' .. why)
        end
    end
    return written, kept and root or nil, left
end

-- " 2 addon settings files were left as they were: Bars, Timers.", or '' when none was
local function left_text(left)
    if left == nil or #left == 0 then
        return ''
    end
    local names, has = {}, {}
    for _, f in ipairs(left) do
        if not has[f.addon] then
            has[f.addon] = true
            names[#names + 1] = f.addon
        end
    end
    return ' ' .. #left .. (#left == 1 and ' addon settings file was left as it was: ' or ' addon settings files were left as they were: ')
           .. table.concat(names, ', ') .. '.'
end
copy.left_text = left_text

-- The Main's windows put here: the same place on a screen of the same size, else in proportion (share.fit). An addon's
-- text and shapes not drawn here are left (they're moved by an offset from where they're drawn). How many moved.
local function place_windows(data)
    if data.screen == nil or #data.windows == 0 or vana.layout == nil then
        return 0
    end
    local sw, sh = vana.ui.screen()
    if not sw or sw <= 0 or not sh or sh <= 0 then
        return 0
    end
    local fitted = M.share.fit(data.windows, data.screen[1], data.screen[2], sw, sh)
    local here = {}
    for _, w in ipairs(vana.layout.windows()) do
        here[w.name] = w
    end
    -- all of an addon that is in parts (Bars), scaled here: its parts move with it, so each is put in its place again
    local rescaled = {}
    for _, p in ipairs(fitted) do
        local w = here[p.name]
        if w ~= nil and M.layout.is_whole(p.name, fitted) and math.abs((w.scale or 1) - p.scale) > 0.005 then
            rescaled[p.name:match('##objects/.+$')] = true
        end
    end
    local moved, places = 0, {}
    for _, p in ipairs(fitted) do
        local w = here[p.name]
        local objects = p.name:find('##objects/', 1, true) ~= nil
        if objects and (w == nil or not w.shown) then
            -- (nothing drawn here to move them from)
        elseif w == nil or math.abs(w.x - p.x) > 1 or math.abs(w.y - p.y) > 1 or math.abs((w.scale or 1) - p.scale) > 0.005
               or rescaled[p.name:match('(##objects/.+)/[^/]+$') or ''] then
            -- (all of an addon that is in parts: its corner is that of what was showing there, its parts have their own places)
            local whole = M.layout.is_whole(p.name, fitted)
            places[#places + 1] = { name = p.name, x = not whole and p.x or nil, y = not whole and p.y or nil, scale = p.scale }
            moved = moved + 1
        end
    end
    M.layout.place(places)
    return moved
end

local function loaded_now(names)
    local set = {}
    for _, a in ipairs(vana.addons.loaded()) do
        set[a.name:lower()] = true
    end
    for _, name in ipairs(names) do
        if set[name] then
            return true
        end
    end
    return false
end

-- Once a frame: the addons copy a stage on (one command a frame), and an unanswered ask given up
local function tick()
    local now = clock()
    if asking ~= nil and now - asking.at > ASK_WAIT then
        say(asking.main .. " didn't answer (its game needs this VanaCore's vana addon too: /addon reload vana there).")
        asking = nil
    end
    if job == nil then
        return
    end
    local plan = job.plan
    if job.stage == 'unload' then
        if not job.unloading then
            for _, name in ipairs(plan.unload) do
                vana.chat.run('/addon unload ' .. name)
            end
            job.unloading, job.at = true, now
            return
        end
        if #plan.unload > 0 and (now - job.at < UNLOAD_MIN or (loaded_now(plan.unload) and now - job.at < UNLOAD_WAIT)) then
            return
        end
        job.stage = 'write'
    elseif job.stage == 'write' then
        job.written, job.kept, job.left = write_files(plan.files, plan.keep_in)
        for _, line in ipairs(plan.plugins) do
            job.queue[#job.queue + 1] = line
        end
        local loaded = loaded_set()
        for _, line in ipairs(plan.load) do
            local name, source = line:match('^/addon load (.+) (%S+)$')
            if name == nil or not loaded[source .. '\0' .. norm(name)] then -- (one that didn't unload is still there)
                job.queue[#job.queue + 1] = line
            end
        end
        job.stage, job.at = 'load', now
    elseif job.stage == 'load' then
        local line = table.remove(job.queue, 1)
        if line ~= nil then
            vana.chat.run(line)
            job.at = now
            return
        end
        if now - job.at >= PLACE_AFTER then
            job.stage = 'place'
        end
    elseif job.stage == 'place' then
        local data = job.data
        local ok, moved = pcall(place_windows, data)
        moved = ok and moved or 0
        if job.done ~= nil then
            local done = job.done
            local result = { written = job.written or 0, kept = job.kept, left = job.left or {}, moved = moved }
            job = nil
            M.refresh_at = clock() + 0.2
            done(result)
            return
        end
        local parts = {}
        local loads = plan.added + #plan.plugins
        parts[#parts + 1] = loads == 0 and 'nothing to load' or (loads .. ' loaded')
        parts[#parts + 1] = (job.written or 0) .. ' settings ' .. (job.written == 1 and 'file' or 'files') .. ' written'
                            .. (#plan.unload > 0 and ' (' .. #plan.unload .. ' reloaded)' or '')
        parts[#parts + 1] = moved .. (moved == 1 and ' window' or ' windows') .. ' moved'
        report(data, data.from_name .. "'s addons and plugins copied: " .. table.concat(parts, ', ') .. '.'
                     .. (job.kept and (' The old files are in ' .. job.kept .. '.') or '') .. left_text(job.left))
        job = nil
        M.refresh_at = clock() + 0.2 -- (the Addons and Plugins pages built again)
    end
end

-- what the Main sent, read from its file (deleted then)
local function take(kind, path)
    asking = nil
    local text = read_file(path)
    vana.fs.remove(path)
    if text == nil then
        say("couldn't read what was sent (" .. path .. ').')
        return
    end
    local data = { kind = kind, from_pid = 0, from_name = 'The source', settings = {}, addons = {}, plugins = {}, windows = {} }
    local first = true
    for line in text:gmatch('([^\n]*)\n') do
        local f = split(line)
        if first then
            if f[1] ~= FORMAT then
                say("what was sent is from a VanaCore this one can't read: update both.")
                return
            end
            first = false
        elseif f[1] == 'from' then
            data.from_pid, data.from_name = tonumber(f[2]) or 0, f[3] or data.from_name
        elseif f[1] == 's' or f[1] == 'u' then
            data.settings[#data.settings + 1] = { section = f[2], key = f[3], restart = f[4] == '1', value = f[1] == 's' and f[5] or nil }
        elseif f[1] == 'install' then
            data.install = f[2]
        elseif f[1] == 'char' then
            data.char = { name = f[2], id = f[3] }
        elseif f[1] == 'a' then
            data.addons[#data.addons + 1] = { source = f[2], name = f[3] }
        elseif f[1] == 'p' then
            data.plugins[#data.plugins + 1] = { source = f[2], name = f[3] }
        elseif f[1] == 'screen' then
            data.screen = { tonumber(f[2]) or 0, tonumber(f[3]) or 0 }
        elseif f[1] == 'w' and tonumber(f[3]) and tonumber(f[4]) then
            data.windows[#data.windows + 1] = { name = f[2], x = tonumber(f[3]), y = tonumber(f[4]), w = tonumber(f[5]) or 0,
                                                h = tonumber(f[6]) or 0, scale = tonumber(f[7]) or 1 }
        end
    end
    if NAMES[kind] == nil then
        return
    end
    if kind == 'addons' then
        start_addons(data)
    else
        apply_settings(data)
    end
end

-------------------------------------------------------------------------------
-- The buttons
-------------------------------------------------------------------------------

-- `kind` ('graphics', 'options' or 'addons') from the character `from` (in the game) to Copy To's `spec`. From this game,
-- made and handed over now: how many games it went to; from another game, that one is asked: 0. Nil and why when it can't
-- be.
function copy.send(kind, from, spec)
    if NAMES[kind] == nil then
        return nil, 'no such copy'
    end
    if from == nil or from == '' then
        return nil, 'no character to copy from'
    end
    local source = nil
    for _, game in ipairs(vana.clients.list()) do
        if game.name ~= '' and game.name:lower() == from:lower() then
            source = game
        end
    end
    if source == nil then
        return nil, from .. " isn't in the game (the character copied from has to be)"
    end
    if source.self then
        return produce(kind, spec)
    end
    if not vana.ipc.send(record('copy.ask', kind, tostring(source.pid), tostring(self_pid()), spec or 'alts')) then
        return nil, "couldn't reach " .. from
    end
    asking = { kind = kind, at = clock(), main = from }
    return 0
end

-- a waiting copy (characters.lua), taken up as one sent now
function copy.take(kind, path)
    take(kind, path)
end

-- An import's addons (bundle.lua), done in the same stages: `plan` as plan_addons makes it (`keep_in`: where the files
-- written over are kept), `data`'s windows placed at the end, then `done({ written, kept, left, moved })`. True, or nil and why.
function copy.start(plan, data, done)
    if job ~= nil then
        return nil, 'another copy of addons is under way'
    end
    job = { data = data, plan = plan, stage = 'unload', at = clock(), queue = {}, done = done }
    return true
end

-- A copy under way in this game (the Alt's addons copy, or an ask the Main hasn't answered yet)
function copy.busy()
    return job ~= nil or asking ~= nil
end

copy.NAMES = NAMES
copy.record, copy.split = record, split

vana.events.on('ipc', function (e)
    local f = split(e.message or '')
    local verb = f[1]
    if verb == 'copy.take' then
        if tonumber(f[3]) == self_pid() then
            take(f[2], f[4] or '')
        end
    elseif verb == 'copy.ask' then
        if tonumber(f[3]) == self_pid() then
            local sent, why = produce(f[2], (f[5] or '') ~= '' and f[5] or 'alts')
            local what = NAMES[f[2]] or f[2]
            if sent == nil then
                vana.ipc.send(record('copy.fail', f[4] or '', "couldn't send its " .. what .. ': ' .. tostring(why) .. '.'))
            else
                local me = character()
                vana.ipc.send(record('copy.sent', f[4] or '', (me and me.name or 'The source') .. "'s " .. what .. ': ' .. sent_text(sent) .. '.'))
            end
        end
    elseif verb == 'copy.fail' then
        if tonumber(f[2]) == self_pid() then
            say((asking ~= nil and asking.main or 'The source') .. ' ' .. (f[3] or "couldn't send them."))
            asking = nil
        end
    elseif verb == 'copy.sent' then
        if tonumber(f[2]) == self_pid() then
            asking = nil
            say(f[3] or '')
        end
    elseif verb == 'copy.done' then
        if tonumber(f[2]) == self_pid() then
            say(f[3] or '')
        end
    end
end, 'vana.copy')

vana.events.on('present', function ()
    local ok, why = pcall(tick)
    if not ok then
        job, asking = nil, nil
        say('the copy stopped: ' .. tostring(why))
    end
end, 'vana.copy')

M.copy = copy
return copy
