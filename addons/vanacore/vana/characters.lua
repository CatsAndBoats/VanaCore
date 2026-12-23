--[[
vana\characters.lua: Client > Characters' list, the characters in the game on this PC now:

  the list   the Main, then Alt 1, Alt 2, ... in the order the arrows put them. config\vanacore\characters.txt in the install
             (every game on this PC reads and writes the same one) remembers each character that has logged in, so it has
             its place and group again when it's back: its server id, its account's settings file (vanacore.<hash>.ini: two
             characters of one account share their Graphics and Game Options), its job and level, when it was last seen and
             its group. One that isn't in the game isn't shown. A character is added when it logs in, and put back if it's
             in the game and not in the file (look). The file is read and written with it held (vana.clients.locked):
             games zoning together change it in the same moment.
  groups     named sets of characters (Healers, Damage Dealers, Mules): a character is in one or none. Each group has the
             character it copies from (none: the Main), which Copy To picks as Copy From when the group is picked.
  waiting    a copy kept for a character's next login (config\vanacore\pending\<name>_<id>.<kind>.txt), which VanaCore made
             for one that wasn't in the game up to 0.9.71: still taken up a few seconds after that character logs in.

The Main is kept here and in vanacore.ini ([characters] main, vana.clients.set_main), which the C++ side reads.

Loaded by vana.lua after copy.lua with `local M = ...`; the functions are M.chars. vana.lua's draw_row hands the rows of
kinds chars.KINDS to chars.draw.
--]]

local M = ...
local imgui = vana.imgui
local S, P, fonts = M.S, M.P, M.fonts
local BODY, SMALL = M.BODY, M.SMALL

local chars = {}

local FORMAT = 'VCH1'
local FOLDER = vana.paths.install .. '\\config\\vanacore'
local FILE = FOLDER .. '\\characters.txt'
local PENDING = FOLDER .. '\\pending'
local KINDS = { 'graphics', 'options', 'addons' } -- the order waiting copies are taken up in
local JOBS = { 'WAR', 'MNK', 'WHM', 'BLM', 'RDM', 'THF', 'PLD', 'DRK', 'BST', 'BRD', 'RNG', 'SAM', 'NIN', 'DRG', 'SMN',
               'BLU', 'COR', 'PUP', 'DNC', 'SCH', 'GEO', 'RUN' }
local TAKE_AFTER = 5  -- seconds in the world before a waiting copy is taken up
local LOOK_EVERY = 1  -- seconds between looks at this game's character and the waiting copies
local LIVE_EVERY = 0.5 -- seconds the games running are kept for the drawing
local ZONING = 30 -- seconds a running game with no character (it's zoning) keeps the one it had
local GROUP_W, LEADER_W = 140, 150 -- the drop-downs' widths: a character's group, a group's Copy From

local function clock()
    return vana.time.clock()
end

local function lower(text)
    return (text or ''):lower()
end

-- the text records: copy.lua's (one a line, tab between fields, escaped)
local function record(...)
    return M.copy.record(...)
end

local function split(line)
    return M.copy.split(line)
end

-------------------------------------------------------------------------------
-- The list
-------------------------------------------------------------------------------

local cache = nil -- the list as last read or written

-- fn() with the file held, so no other game reads or writes it meanwhile: false if it couldn't be
local function locked(fn)
    if vana.clients.locked == nil then -- (a VanaCore from before it)
        fn()
        return true
    end
    return vana.clients.locked(fn)
end

-- the file as it is: nil when it's there but can't be opened, so it's never taken for an empty list (and written as one)
local function parse()
    local data = { list = {}, groups = {} }
    local file = io.open(FILE, 'rb')
    if file == nil then
        return not vana.fs.exists(FILE) and data or nil
    end
    local text = file:read('*a')
    file:close()
    local first = true
    for line in (text .. '\n'):gmatch('([^\n]*)\n') do
        line = line:gsub('\r$', '')
        local f = split(line)
        if first then
            if f[1] ~= FORMAT then
                break
            end
            first = false
        elseif f[1] == 'm' then
            data.main = (f[2] or '') ~= '' and f[2] or nil
        elseif f[1] == 'c' and (f[2] or '') ~= '' then
            data.list[#data.list + 1] = { name = f[2], id = f[3] or '', file = f[4] or '', job = f[5] or '',
                                          seen = tonumber(f[6]) or 0, group = f[7] or '' }
        elseif f[1] == 'g' and (f[2] or '') ~= '' then
            data.groups[#data.groups + 1] = { name = f[2], leader = f[3] or '' }
        end
    end
    return data
end

-- the list: { main = name or nil, list = { { name, id, file, job, seen, group } }, groups = { { name, leader } } }, in the
-- game or not. As it was last read when the file can't be read now.
function chars.read()
    local data = nil
    locked(function () data = parse() end)
    cache = data or cache or { list = {}, groups = {} }
    return cache
end

-- the list as last read (read now if it never was)
function chars.data()
    return cache or chars.read()
end

local function write(data)
    local lines = { FORMAT, record('m', data.main or '') }
    for _, e in ipairs(data.list) do
        lines[#lines + 1] = record('c', e.name, e.id or '', e.file or '', e.job or '', tostring(e.seen or 0), e.group or '')
    end
    for _, g in ipairs(data.groups) do
        lines[#lines + 1] = record('g', g.name, g.leader or '')
    end
    vana.fs.create_dir(FOLDER)
    return vana.fs.write(FILE, table.concat(lines, '\n') .. '\n')
end

-- the list changed by `fn(data)`: read again first (another game may have written it), written, and the other games told.
-- True if it was written; if not, the list stays as it was.
function chars.update(fn)
    local written = false
    local ok, why = pcall(locked, function ()
        local data = parse()
        if data == nil then
            return
        end
        fn(data)
        if write(data) then
            cache, written = data, true
        end
    end)
    if not ok then
        print('VanaCore: the character list: ' .. tostring(why))
    end
    if written then
        vana.ipc.send(record('chars.changed'))
        M.rebuild()
    end
    return written
end

local function find(data, name)
    for i, e in ipairs(data.list) do
        if lower(e.name) == lower(name) then
            return e, i
        end
    end
    return nil
end
chars.find = find

local function group_of(data, name)
    for i, g in ipairs(data.groups) do
        if g.name == name then
            return g, i
        end
    end
    return nil
end

-- the characters in the game, the Main first, then the Alts in their order, then any the file hasn't yet (the games running
-- say who's shown, the file only their order and groups): { { entry, role = 'Main' or 'Alt n', alt = n or nil } }
function chars.ordered(data)
    data = data or chars.data()
    local out = {}
    local main = data.main ~= nil and chars.online(data.main) ~= nil and find(data, data.main) or nil
    if main ~= nil then
        out[1] = { entry = main, role = 'Main' }
    end
    for _, e in ipairs(data.list) do
        if e ~= main and chars.online(e.name) ~= nil then
            out[#out + 1] = { entry = e }
        end
    end
    for _, game in ipairs(chars.running()) do
        if find(data, game.name) == nil then
            out[#out + 1] = { entry = { name = game.name } }
        end
    end
    for i, item in ipairs(out) do
        if item.role == nil then
            item.alt = i - (main ~= nil and 1 or 0)
            item.role = 'Alt ' .. item.alt
        end
    end
    return out
end

-- the characters in the game in `group`
local function members(data, group)
    local names = {}
    for _, e in ipairs(data.list) do
        if e.group == group and chars.online(e.name) ~= nil then
            names[#names + 1] = e.name
        end
    end
    return names
end

-- the characters in the game a copy from `from` goes to: 'alts' (everyone but `from`), 'g:<group>', 'c:<name>'
function chars.targets(spec, from)
    local data = chars.read()
    local out = {}
    local group = spec:sub(1, 2) == 'g:' and spec:sub(3) or nil
    local only = spec:sub(1, 2) == 'c:' and lower(spec:sub(3)) or nil
    for _, e in ipairs(data.list) do
        if lower(e.name) ~= lower(from) and chars.online(e.name) ~= nil and (spec == 'alts' or (group ~= nil and e.group == group) or (only ~= nil and lower(e.name) == only)) then
            out[#out + 1] = e
        end
    end
    return out
end

-- a character's waiting copies' file for `kind`
local function pending_path(name, id, kind)
    return PENDING .. '\\' .. name .. '_' .. id .. '.' .. kind .. '.txt'
end

-------------------------------------------------------------------------------
-- What's live: the games running (kept LIVE_EVERY for the drawing), and the page made again when one comes or goes
-------------------------------------------------------------------------------

local live = { at = -1, online = {}, names = {}, key = nil }

local function refresh_live()
    local now = clock()
    if now - live.at < LIVE_EVERY then
        return live
    end
    live.at = now
    local online, names, keys = {}, {}, {}
    for _, game in ipairs(vana.clients.list()) do
        local had = live.names[game.pid]
        if game.name ~= '' then
            names[game.pid] = { name = game.name, at = now }
        elseif had ~= nil and now - had.at < ZONING then
            names[game.pid] = had
        end
        if names[game.pid] ~= nil then
            local key = lower(names[game.pid].name)
            online[key] = { pid = game.pid, self = game.self, name = names[game.pid].name }
            keys[#keys + 1] = key
        end
    end
    live.online, live.names = online, names
    table.sort(keys)
    local key = table.concat(keys, ' ')
    if key ~= live.key then
        live.key = key
        M.rebuild()
    end
    return live
end

-- `name`'s game ({ pid, self, name }), nil when it isn't in the game
function chars.online(name)
    return refresh_live().online[lower(name)]
end

-- the games running with a character in the game, by process id
function chars.running()
    local games = {}
    for _, game in pairs(refresh_live().online) do
        games[#games + 1] = game
    end
    table.sort(games, function (a, b) return a.pid < b.pid end)
    return games
end

-------------------------------------------------------------------------------
-- This game's character: added to the list, kept up to date, and its waiting copies taken up
-------------------------------------------------------------------------------

local seen = { key = nil, at = 0, job = nil, look = -1, retry = -1 }
local RETRY_AFTER = 5 -- seconds before a character that couldn't be written to the list is tried again

local function account_file()
    local ok, info = pcall(vana.config.info)
    local file = ok and type(info) == 'table' and info.file or ''
    return tostring(file):match('([^\\/]+)$') or ''
end

local function job_now()
    local ok, _, _, job, level = pcall(vana.game.self)
    if ok and JOBS[job] ~= nil then
        return JOBS[job] .. (level ~= nil and level > 0 and (' ' .. level) or '')
    end
    return ''
end

local function register(name, id, job)
    return chars.update(function (data)
        local e = find(data, name)
        if e == nil then
            e = { name = name, group = '' }
            data.list[#data.list + 1] = e
        end
        e.name, e.id, e.file, e.seen = name, id, account_file(), os.time()
        if job ~= '' then
            e.job = job
        end
        -- the Main: vanacore.ini's (a running game says it), else the first character listed
        local ini_main = nil
        for _, game in ipairs(vana.clients.list()) do
            if game.main then
                ini_main = game.name
            end
        end
        if ini_main ~= nil and ini_main ~= '' and lower(ini_main) ~= lower(data.main) then
            data.main = ini_main
        elseif data.main == nil or find(data, data.main) == nil then
            data.main = name
            vana.clients.set_main(name)
        end
    end)
end

local function next_waiting(name, id)
    for _, kind in ipairs(KINDS) do
        local path = pending_path(name, id, kind)
        if vana.fs.exists(path) then
            return path, kind
        end
    end
    return nil
end

local function look()
    local now = clock()
    if now - seen.look < LOOK_EVERY then
        return
    end
    seen.look = now
    local name, id = vana.game.character()
    if name == nil or name == '' or id == nil then
        seen.key = nil
        return
    end
    id = string.format('%.0f', id)
    local key = name .. '_' .. id
    local job = job_now()
    if key ~= seen.key then
        seen.key, seen.at, seen.job, seen.login, seen.retry = key, now, nil, true, -1
    end
    -- this login, a new job or level, or not in the list though it's in the game (another game wrote over it)
    local lost = find(chars.data(), name) == nil
    if now >= seen.retry and (seen.login or (job ~= '' and job ~= seen.job) or lost) then
        if register(name, id, job) then
            seen.job, seen.login = job, false
        else
            seen.retry = now + RETRY_AFTER
        end
    end
    if now - seen.at >= TAKE_AFTER and M.copy ~= nil and not M.copy.busy() then
        local path, kind = next_waiting(name, id)
        if path ~= nil then
            live.at = -1
            M.copy.take(kind, path)
        end
    end
end

vana.events.on('present', function ()
    local ok, why = pcall(look)
    if not ok then
        seen.look = clock() + 10 -- (not every frame)
        print('VanaCore: the character list: ' .. tostring(why))
    end
end, 'vana.chars')

vana.events.on('ipc', function (e)
    if (e.message or ''):match('^chars%.changed') then
        cache, live.at = nil, -1
        M.rebuild()
    end
end, 'vana.chars')

-------------------------------------------------------------------------------
-- Changes (from the rows)
-------------------------------------------------------------------------------

function chars.set_main(name)
    chars.update(function (data)
        data.main = name
    end)
    vana.clients.set_main(name)
end

-- an Alt one place up (-1) or down (1) among the Alts in the game
function chars.move(name, step)
    chars.update(function (data)
        local alts = {}
        for i, e in ipairs(data.list) do
            if lower(e.name) ~= lower(data.main) and chars.online(e.name) ~= nil then
                alts[#alts + 1] = i
            end
        end
        for k, i in ipairs(alts) do
            if lower(data.list[i].name) == lower(name) then
                local j = alts[k + step]
                if j ~= nil then
                    data.list[i], data.list[j] = data.list[j], data.list[i]
                end
                return
            end
        end
    end)
end

function chars.set_group(name, group)
    chars.update(function (data)
        local e = find(data, name)
        if e ~= nil then
            e.group = group or ''
        end
    end)
end

-- a new group: false and why when it can't be
function chars.add_group(name)
    name = (name or ''):gsub('^%s+', ''):gsub('%s+$', ''):gsub('[%c]', '')
    if name == '' then
        return false, 'no name'
    end
    if group_of(chars.data(), name) ~= nil then
        return false, 'there is a group of that name'
    end
    chars.update(function (data)
        if group_of(data, name) == nil then
            data.groups[#data.groups + 1] = { name = name, leader = '' }
        end
    end)
    return true
end

function chars.remove_group(name)
    chars.update(function (data)
        local _, i = group_of(data, name)
        if i ~= nil then
            table.remove(data.groups, i)
        end
        for _, e in ipairs(data.list) do
            if e.group == name then
                e.group = ''
            end
        end
    end)
    if chars.to == 'g:' .. name then
        chars.to = 'alts'
    end
end

function chars.set_leader(group, name)
    chars.update(function (data)
        local g = group_of(data, group)
        if g ~= nil then
            g.leader = name or ''
        end
    end)
end

-------------------------------------------------------------------------------
-- Copy From and Copy To (data.lua's rows): this game's picks, not kept
-------------------------------------------------------------------------------

chars.to = 'alts'
chars.from_pick = nil -- nil: the Main

function chars.from()
    local data = chars.data()
    if chars.from_pick ~= nil and find(data, chars.from_pick) ~= nil then
        return chars.from_pick
    end
    return data.main or ''
end

-- a group picked: its Copy From (none: the Main) becomes Copy From
function chars.set_to(spec)
    chars.to = spec
    local group = spec:sub(1, 2) == 'g:' and group_of(chars.data(), spec:sub(3)) or nil
    if group ~= nil then
        chars.from_pick = group.leader ~= '' and group.leader or nil
    end
end

-- `options` with the one picked in it: a character that left the game stays picked, so the pick never changes by itself
local function with_pick(options, value, label)
    for _, o in ipairs(options) do
        if o[1] == value then
            return options
        end
    end
    options[#options + 1] = { value, label .. ' (not in the game)' }
    return options
end

-- Copy To's options: everyone else, each group, each character in the game
function chars.to_options()
    local data = chars.data()
    local options = { { 'alts', 'Everyone else' } }
    for _, g in ipairs(data.groups) do
        options[#options + 1] = { 'g:' .. g.name, g.name .. ' (' .. #members(data, g.name) .. ')' }
    end
    for _, item in ipairs(chars.ordered(data)) do
        options[#options + 1] = { 'c:' .. item.entry.name, item.entry.name }
    end
    return with_pick(options, chars.to, chars.to:sub(3))
end

function chars.from_options()
    local options = {}
    for _, item in ipairs(chars.ordered()) do
        options[#options + 1] = { item.entry.name, item.entry.name .. (item.role == 'Main' and ' (Main)' or '') }
    end
    if chars.from() == '' then
        options[#options + 1] = { '', 'Nobody yet' }
    end
    return with_pick(options, chars.from(), chars.from())
end

-- who Copy To is now, for a message: 'everyone else', 'Healers', 'Name'
function chars.to_text(spec)
    spec = spec or chars.to
    if spec == 'alts' then
        return 'everyone else'
    end
    return spec:sub(3)
end

-------------------------------------------------------------------------------
-- The rows
-------------------------------------------------------------------------------

chars.KINDS = { character = true, chargroup = true, chargroup_add = true, charcopy = true }

local function asked_twice(name)
    local confirm = M.st.confirm
    return confirm ~= nil and confirm.name == name and clock() - confirm.at < 3
end

-- the trash icon, asked twice: true on the second click
local function trash(id, cx, cy, name, tip, enabled)
    local asking = asked_twice(name)
    local clicked, hovered = M.icon_button(id .. '.trash', cx, cy, 'trash', 11, P.rose, asking and P.rose or P.faint, enabled)
    if hovered then
        M.tooltip(asking and 'Click again' or tip)
    end
    if clicked then
        if asking then
            M.st.confirm = nil
            return true
        end
        M.st.confirm = { name = name, at = clock() }
    end
    return false
end

-- a character: its role, its name (yellow for this game's), job; at the right its group, Make Main and its place among the
-- Alts
local function draw_character(row, id, lx, right, cy, alpha)
    local dl = imgui.GetWindowDrawList()
    local data = chars.data()
    local e = find(data, row.name) or { name = row.name } -- (not in the file yet: look puts it there)
    local game = chars.online(e.name)
    local main = row.role == 'Main'
    -- the right, right to left: down, up, Make Main, group
    local x = right - S(4)
    if not main then
        if M.icon_button(id .. '.down', x, cy, 'down', 9, P.text, P.dim, row.alt < row.alts) then
            chars.move(e.name, 1)
        end
        if M.icon_button(id .. '.up', x - S(20), cy, 'up', 9, P.text, P.dim, row.alt > 1) then
            chars.move(e.name, -1)
        end
        local clicked, hovered = M.icon_button(id .. '.main', x - S(44), cy, 'crown', 10, P.amber, P.faint)
        if hovered then
            M.tooltip('Make ' .. e.name .. ' the Main')
        end
        if clicked then
            chars.set_main(e.name)
            return
        end
    end
    local gx = x - S(58) - S(GROUP_W)
    local options = { { '', 'No group' } }
    for _, g in ipairs(data.groups) do
        options[#options + 1] = { g.name, g.name }
    end
    local picked, moved = M.dropdown(id .. '.group', gx, cy, S(GROUP_W), options, e.group or '', #data.groups > 0, alpha, true, true)
    if moved then
        chars.set_group(e.name, picked)
    end
    if #data.groups == 0 and M.over(gx, cy - S(12), S(GROUP_W), S(24)) then
        M.tooltip('Add a group under Groups first')
    end
    -- the left: role, name, job, then the mark of a shared settings file
    local role_w = S(52)
    M.text_mid(dl, lx, cy, row.role, main and P.amber or P.dim, fonts.text, SMALL, alpha)
    local nx = lx + role_w
    local room = gx - S(12) - nx
    local name = M.fit(e.name, room, fonts.text, BODY)
    local mine = game ~= nil and game.self
    M.text_mid(dl, nx, cy, name, mine and P.mine or P.text, fonts.text, BODY, alpha)
    local ax = nx + M.measure(name, fonts.text, BODY) + S(8)
    if (e.job or '') ~= '' and ax + M.measure(e.job, fonts.text, SMALL) < gx - S(12) then
        M.text_mid(dl, ax, cy, e.job, P.dim, fonts.text, SMALL, alpha)
        ax = ax + M.measure(e.job, fonts.text, SMALL) + S(10)
    end
    if (e.file or '') ~= '' and ax + S(12) < gx - S(8) then
        local with = {}
        for _, other in ipairs(data.list) do
            if other ~= e and other.file == e.file then
                with[#with + 1] = other.name
            end
        end
        if #with > 0 then
            M.icon_centred(dl, ax + S(5), cy, 'copy', P.faint, 9, alpha)
            if M.over(ax - S(2), cy - S(9), S(16), S(18)) then
                M.tooltip('One account with ' .. table.concat(with, ', ') .. ': they share Graphics settings and Game Options')
            end
        end
    end
end

-- a group: its name and how many are in it; at the right who it copies from, and Delete
local function draw_group(row, id, lx, right, cy, alpha)
    local dl = imgui.GetWindowDrawList()
    local data = chars.data()
    local g = group_of(data, row.name)
    if g == nil then
        return
    end
    local x = right - S(5)
    if trash(id, x, cy, 'group:' .. g.name, 'Delete the group (its characters are kept, in no group)', true) then
        chars.remove_group(g.name)
        return
    end
    local options = { { '', 'The Main' } }
    for _, item in ipairs(chars.ordered(data)) do
        options[#options + 1] = { item.entry.name, item.entry.name }
    end
    with_pick(options, g.leader or '', g.leader or '')
    local lx2 = x - S(26) - S(LEADER_W)
    local picked, moved = M.dropdown(id .. '.leader', lx2, cy, S(LEADER_W), options, g.leader or '', true, alpha, true, true)
    if moved then
        chars.set_leader(g.name, picked)
    end
    local label = 'Copies from'
    local label_x = lx2 - S(10) - M.measure(label, fonts.text, SMALL)
    M.text_mid(dl, label_x, cy, label, P.dim, fonts.text, SMALL, alpha)
    if M.over(label_x, cy - S(10), lx2 + S(LEADER_W) - label_x, S(20)) then
        M.tooltip('Picking this group in Copy To picks this character in Copy From')
    end
    local names = members(data, g.name)
    local n = #names
    M.icon_centred(dl, lx + S(6), cy, 'tag', P.teal, 9, alpha)
    local name = M.fit(g.name, label_x - S(60) - lx, fonts.text, BODY)
    M.text_mid(dl, lx + S(20), cy, name, P.text, fonts.text, BODY, alpha)
    local count = n == 1 and '1 character' or n .. ' characters'
    local cx = lx + S(20) + M.measure(name, fonts.text, BODY) + S(8)
    M.text_mid(dl, cx, cy, count, P.dim, fonts.text, SMALL, alpha)
    if n > 0 and M.over(cx, cy - S(10), M.measure(count, fonts.text, SMALL), S(20)) then
        M.tooltip(table.concat(names, ', '))
    end
end

-- a name typed and Add Group
local add_name = { '' }
local function draw_group_add(row, id, lx, right, cy, alpha)
    local dl = imgui.GetWindowDrawList()
    local bw = M.button_width('Add Group', 'plus')
    local fh = S(24)
    local input_w = right - lx - bw - S(10)
    local fy = cy - fh / 2
    M.fill(dl, lx, fy, input_w, fh, P.well, S(5))
    M.outline(dl, lx, fy, input_w, fh, P.text2, S(5), 0, 1, 0.45)
    local text_h = S(BODY - 0.5)
    imgui.SetCursorScreenPos({ lx + S(4), fy + 1 })
    imgui.SetNextItemWidth(input_w - S(8))
    imgui.PushStyleColor(M.COL.FrameBg, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgHovered, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgActive, M.rgba(P.well, 0))
    imgui.PushStyleVar(M.VAR.FramePadding, { S(8), math.max(0, (fh - 2 - text_h) / 2) })
    imgui.PushStyleVar(M.VAR.FrameRounding, S(4))
    imgui.PushStyleVar(M.VAR.FrameBorderSize, 0)
    M.push(fonts.text, BODY - 0.5)
    -- 64: EnterReturnsTrue, and Enter itself checked (as the presets' name)
    local entered = imgui.InputTextWithHint(id .. '.name', 'New group, e.g. Healers', add_name, 32, 64)
    entered = entered and imgui.IsKeyPressed ~= nil and imgui.IsKeyPressed(525)
    M.pop()
    imgui.PopStyleVar(3)
    imgui.PopStyleColor(3)
    local named = (add_name[1] or ''):match('%S') ~= nil
    local clicked = M.button(id .. '.add', right - bw, cy, 'Add Group', 'plus', 'success', named, alpha, 24, bw)
    if clicked or (entered and named) then
        local ok, why = chars.add_group(add_name[1])
        if ok then
            add_name[1] = ''
        else
            print('VanaCore: couldn\'t add the group: ' .. why .. '.')
        end
    end
end

-- the three copies (copy.lua): each asked twice, then Sent for a moment, as the cards' were
local function draw_copies(row, id, lx, right, cy, alpha)
    local copies = row.copies
    local gap = S(10)
    local w = right - lx
    local cw = math.floor((w - gap * (#copies - 1)) / #copies)
    local now = clock()
    local busy = M.copy ~= nil and M.copy.busy()
    local st = M.st
    for i, c in ipairs(copies) do
        local bx = lx + (i - 1) * (cw + gap)
        local cw = i == #copies and right - bx or cw -- (the last to the page's edge: the widths are rounded down)
        local armed = st.armed ~= nil and st.armed[1] == c.action and now < st.armed[2]
        local sent = st.copied ~= nil and st.copied[1] == c.action and now < st.copied[2]
        local label, icon, kind = c.label, c.icon, 'ghost'
        if sent then
            label, icon, kind = 'Sent', 'check', 'success'
        elseif armed then
            label, icon, kind = 'Click again to copy', nil, 'danger'
        end
        if icon ~= nil and M.button_width(label, icon) > cw then
            icon = nil
        end
        label = M.fit(label, cw - S(18), fonts.text, SMALL + 0.5)
        local clicked = M.button(id .. '.' .. c.action, bx, cy, label, icon, kind, not busy, alpha, 26, cw)
        if M.over(bx, cy - S(13), cw, S(26)) then
            M.tooltip(busy and 'A copy is under way: wait for it to finish'
                      or (c.tip .. '\nFrom ' .. (chars.from() ~= '' and chars.from() or 'the Main') .. ' to ' .. chars.to_text()))
        end
        if clicked then
            if not armed then
                st.armed = { c.action, now + 5 }
            else
                st.armed = nil
                local ok, done = pcall(row.run, c.kind)
                if ok and done then
                    st.copied = { c.action, now + 2.5 }
                end
            end
        end
    end
end

function chars.draw(row, id, lx, right, y, h, cy, alpha)
    refresh_live() -- (a game that came or went makes the page again)
    if row.kind == 'character' then
        draw_character(row, id, lx, right, cy, alpha)
    elseif row.kind == 'chargroup' then
        draw_group(row, id, lx, right, cy, alpha)
    elseif row.kind == 'chargroup_add' then
        draw_group_add(row, id, lx, right, cy, alpha)
    elseif row.kind == 'charcopy' then
        draw_copies(row, id, lx, right, y + h / 2, alpha)
    end
end

M.chars = chars
return chars
