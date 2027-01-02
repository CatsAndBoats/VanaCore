-- /vana's presets (addons\vanacore\vana\vana.lua), the real file run over a stand-in vana whose settings are a table: every
-- setting vanacore.example.ini names is in a preset or left out by presets.SKIP; a preset saved, exported (.json and string),
-- imported and loaded into other settings sets every one it holds and touches nothing else; one from before 2027-01-01 leaves
-- alone what it doesn't name; one naming the server, the account or a folder sets none of them. run.cmd runs it:
--   luarun presets_test.lua <repo> <scratch folder> [settings.ini to load into] [an older preset's .json] [settings.ini to save from]
local repo, scratch = arg[1]:gsub('[\\/]+$', ''), arg[2]
local SAY = print
local failures = 0
local function check(ok, what) if not ok then failures = failures + 1 SAY('FAIL ' .. what) end end
os.execute('mkdir "' .. scratch .. '\\config\\vanacore" 2>nul'); os.execute('mkdir "' .. scratch .. '\\presets" 2>nul')
os.remove(scratch .. '\\config\\vanacore\\presets.ini')
local CFG, HANDLERS, OPTIONS, SET_OPTIONS = {}, {}, nil, nil
local stub_mt = {}
local function stub() return setmetatable({}, stub_mt) end
stub_mt.__index = function (t, k) local s = stub() rawset(t, k, s) return s end
stub_mt.__call = function () return nil end
local function ns(t) return setmetatable(t, { __index = function () return nil end }) end
local clock = 100
local function readfile(p) local f = io.open(p, 'rb') if not f then return nil end local t = f:read('*a') f:close() return t end
addon = {}
local function lk(s, k) return (s .. '.' .. k):lower() end
vana = {
    imgui = setmetatable({}, { __index = function () return function () return 0, 0, 0, 0 end end }),
    paths = { install = scratch, addon = repo .. '\\addons\\vanacore\\vana', addons = repo .. '\\addons', boot = scratch .. '\\boot.txt' },
    time = { clock = function () clock = clock + 0.001 return clock end },
    log = function () end,
    config = {
        get = function (s, k) return CFG[lk(s, k)] end,
        set = function (s, k, v) CFG[lk(s, k)] = v ~= nil and tostring(v) or nil return true end,
        set_all = function (list) for _, e in ipairs(list) do vana.config.set(e[1], e[2], e[3]) end return true end,
        info = function () return { file = scratch .. '\\settings.ini', changed = false } end,
    },
    graphics = ns{ reload = function () end, info = function () return {} end, grass_assets = function () return {} end },
    window = ns{ info = function () return {} end },
    fs = { create_dir = function () return true end, exists = function (p) return readfile(p) ~= nil end, is_dir = function () return false end, list = function () return {} end,
           write = function (p, t) local f = io.open(p, 'wb') if not f then return false end f:write(t) f:close() return true end },
    events = { on = function (n, f) HANDLERS[n] = HANDLERS[n] or {} table.insert(HANDLERS[n], f) return {} end },
    ui = ns{ screen = function () return 2560, 1600 end, fonts = function () return {} end, font = function () return {} end },
    game = ns{ options = function () return OPTIONS end, set_options = function (o) SET_OPTIONS = o end, character = function () return 'Tester', 1 end, server = function () return 'catseyexi' end },
    addons = ns{ loaded = function () return {} end }, plugins = ns{ loaded = function () return {} end },
    chat = ns{ run = function () end }, tasks = ns{ once = function () end, oncef = function () end, every = function () end },
    gamepad = ns{ list = function () return {} end }, system = ns{ focused = function () return true end },
    clients = ns{ list = function () return {} end }, gameui = ns{}, camera = ns{}, mcp = ns{ info = function () return {} end },
    json = ns{}, ipc = ns{ send = function () end }, discord = ns{}, layout = ns{ windows = function () return {} end },
}
setmetatable(vana, { __index = function (t, k) local s = stub() rawset(t, k, s) return s end })
vana.settings = { load = function (d) return d or {} end, save = function () return true end }
setmetatable(vana.settings, { __call = function (_, d) return d or {} end })
local src = assert(readfile(repo .. '\\addons\\vanacore\\vana\\vana.lua'))
src = src .. '\nT = { M = M, default_text = default_text, presets = presets, page_rows = page_rows, PAGES = PAGES, rows_by_key = rows_by_key, parse = parse_preset, store = store_preset, share_data = share_data, json_text = json_text, skip = PRESET_SKIP, st = st }\n'
local chunk, err = loadstring(src, '@vana.lua')
assert(chunk, err)
local ok, e = xpcall(chunk, debug.traceback)
if not ok then SAY('LOAD FAILED', e) os.exit(1) end
-- an ini's settings; `all`: its commented-out ones too (vanacore.example.ini's)
local function ini(path, all)
    local t = assert(readfile(path), path); local out, s = {}, ''
    if t:sub(1, 2) == '\255\254' then t = t:sub(3):gsub('(.)%z', '%1') end
    for line in t:gmatch('[^\r\n]+') do
        line = line:gsub('^\239\187\191', ''):gsub('^%s+', ''):gsub('%s+$', '')
        if all then line = line:gsub('^;%s?([%w_%-%.]+%s*=)', '%1') end
        local sec = line:match('^%[(.-)%]')
        if sec then s = sec:lower() elseif not line:match('^[;#]') then
            local k, v = line:match('^([^=]-)%s*=%s*(.*)$')
            if k and v ~= '' then out[s .. '.' .. k:lower()] = v end
        end
    end
    return out
end
-- the game's settings are `cfg` now, in its file too
local function fresh(cfg)
    for k in pairs(CFG) do CFG[k] = nil end
    local sections, out = {}, {}
    for k, v in pairs(cfg) do
        CFG[k] = v
        local s, key = T.presets.split(k)
        if s ~= nil then
            sections[s] = sections[s] or {}
            table.insert(sections[s], key .. '=' .. v)
        end
    end
    for s, lines in pairs(sections) do out[#out + 1] = '[' .. s .. ']\n' .. table.concat(lines, '\n') end
    local f = assert(io.open(scratch .. '\\settings.ini', 'wb'))
    f:write(table.concat(out, '\n') .. '\n')
    f:close()
    T.st.rows = {}
end
local function copy(t) local out = {} for k, v in pairs(t) do out[k] = v end return out end
local ALL = { gfx = true, options = true, hud = true, config = true }
local P = T.presets

-- every setting there is: in a preset, or left out on purpose
local example = ini(repo .. '\\vanacore.example.ini', true)
fresh(example)
local values, left = P.values(ALL), {}
local low = {}
for k in pairs(values) do low[k:lower()] = true end
for k, v in pairs(example) do
    if not low[k] then
        left[#left + 1] = k
        check(P.skipped(k, v) or k:find('^vana%.') or k == 'client.bigweapons' or k:find('^preset'), 'neither saved nor in presets.SKIP: ' .. k)
    end
end
table.sort(left)
for k, v in pairs(values) do check(not P.skipped(k, v), 'saved, and in presets.SKIP: ' .. k) end
SAY(#left .. ' settings left out: ' .. table.concat(left, ' '))

-- saved there, exported, imported here
local function effective() -- what each row shows, and its switches
    local out = {}
    T.st.rows = {}
    for _, page in ipairs(T.PAGES) do
        if page.id == 'graphics' or page.id == 'options' or page.id == 'hud' or page.id == 'mods' or page.id == 'client' then
            for n, row in ipairs(T.page_rows(page)) do
                for m, r in ipairs({ row, row.switch or {}, row.toggle or {}, row.shadow and row.shadow.toggle or {}, unpack(row.parts or {}) }) do
                    local full = r.section and r.key and (r.section .. '.' .. r.key)
                    local ok, v
                    if r.kind ~= nil and full then ok, v = pcall(T.M.read, r) elseif r.get then ok, v = pcall(r.get) end
                    if ok and v ~= nil and type(v) ~= 'table' and not (full and P.skipped(full)) and not row.custom_button then
                        out[page.id .. ' > ' .. tostring(row.label or row.text) .. ' ' .. n .. '.' .. m .. ' ' .. (full or '')] = tostring(v)
                    end
                end
            end
        end
    end
    return out
end
local function differ(a, b)
    local n = 0
    for k, v in pairs(a) do
        if b[k] ~= v then n = n + 1 if n <= 15 then SAY('  ' .. k .. ': ' .. v .. ' / ' .. tostring(b[k])) end end
    end
    return n
end
local function trip(from, into, how)
    fresh(from)
    OPTIONS = { [1] = 5, [2] = 7 }
    os.remove(P.FILE) P.fresh, P.loaded, P.base = false, {}, {}
    check(P.save('Trip', ALL), how .. ': saved')
    local entry, shown = copy(P.find('Trip')), effective()
    local data = T.share_data(entry)
    local text = how:find('string') and T.M.share.pack(data) or T.json_text(data)
    fresh(into)
    os.remove(P.FILE) P.fresh, P.loaded, P.base = false, {}, {}
    local got, why = T.parse(text)
    check(got ~= nil, how .. ': ' .. tostring(why))
    local kept = T.store(got)
    P.fresh = false P.ready() -- (from the file)
    check(P.load(P.find('Trip')), how .. ': loaded')
    local n = 0
    for k, v in pairs(entry.values) do
        if not k:find('^ffxiconfig') and k ~= P.FULL then
            n = n + 1
            check(CFG[k:lower()] == (v ~= '' and v or nil), how .. ': ' .. k .. ' is ' .. tostring(CFG[k:lower()]) .. ', not ' .. v)
        end
    end
    for k, v in pairs(into) do
        check(CFG[k] == v or not P.skipped(k, v) or k:find('^vana%..*preset$'), how .. ': touched ' .. k)
    end
    P.config_tick() for _ = 1, 3000 do clock = clock + 0.001 end P.config_tick()
    check(SET_OPTIONS ~= nil and SET_OPTIONS[1] == 5 and SET_OPTIONS[2] == 7, how .. ': the game\'s Config')
    SET_OPTIONS = nil
    check(differ(shown, effective()) == 0, how .. ': /vana shows the same')
    SAY(how .. ': ' .. n .. ' settings set')
    return entry
end
local other = arg[3] and ini(arg[3]) or { ['client.menu.font'] = 'game', ['camera.fov'] = '50', ['client.chat.font.shadow'] = '1', ['server.user'] = 'me', ['client.fps.max'] = '30' }
local mine = arg[5] and ini(arg[5]) or example
trip(mine, {}, 'json into none')
trip(mine, other, 'json into others')
trip(mine, other, 'string into others')
trip(other, mine, 'json the other way')

-- an older preset: what it names, and nothing else
local old = { name = 'Old', saved = '', parts = { options = true, hud = true }, values = { ['client.menu.font.family'] = 'Calibri', ['client.menu.font.size'] = '14' } }
if arg[4] then old = assert(T.parse(readfile(arg[4]))) end
fresh(other)
P.load(old)
for k, v in pairs(old.values) do
    if not k:find('^ffxiconfig') and k ~= P.FULL and not P.skipped(k, v) then check(CFG[k:lower()] == (v ~= '' and v or nil), 'older preset: ' .. k .. ' is ' .. tostring(CFG[k:lower()]) .. ', not ' .. v) end
end
for k, v in pairs(other) do
    if old.values[k] == nil and CFG[k] ~= v and not k:find('^vana%..*preset$') then
        local row = T.rows_by_key()[k]
        check(CFG[k] == nil, 'older preset: changed ' .. k)
        SAY('older preset: unset ' .. k .. (row and ' (' .. tostring(row.label) .. ')' or ''))
    end
end

-- the Import page's own button: the preset is in the list, whole, and the page says so; no setting changes till it's loaded, one
-- of the same name that was loaded isn't any more (Auto save would write over the new one), and loading it sets everything
do
    local text = arg[4] and readfile(arg[4])
    if not text then fresh(mine) text = T.json_text(T.share_data({ name = 'Sent', saved = '', parts = ALL, values = (P.values(ALL)) })) end
    local sent = assert(T.parse(text))
    vana.imgui.GetWindowDrawList = function () return stub() end
    for _, name in ipairs({ 'IsItemHovered', 'IsItemActive', 'IsItemClicked', 'IsItemActivated', 'IsItemDeactivated', 'IsItemDeactivatedAfterEdit', 'IsItemFocused', 'IsMouseDown', 'IsMouseClicked',
                            'IsMouseReleased', 'IsMouseHoveringRect', 'IsWindowHovered', 'IsKeyPressed', 'InvisibleButton', 'InputText', 'InputTextMultiline' }) do
        vana.imgui[name] = function () return false end -- (nothing pressed but what the test presses)
    end
    local button, banner = T.M.button, T.M.banner
    for _, replaces in ipairs({ false, true }) do
        local how = replaces and 'Import over the loaded one: ' or 'Import: '
        fresh(other)
        os.remove(P.FILE) P.fresh, P.loaded, P.base = false, {}, {}
        if replaces then P.save(sent.name, ALL) P.load(P.find(sent.name)) end
        local before, placed = copy(CFG), false
        T.M.layout.place = function () placed = true end
        T.st.import, T.st.imported = { text = { '' }, long = text, file_name = 'Sent' }, nil
        T.M.button = function (id) return id == '##import.go' end
        local ok, why = pcall(P.draw_import, 0, 0, 800)
        T.M.button = button
        check(ok, how .. tostring(why))
        for k, v in pairs(CFG) do check(before[k] == v or k:find('^vana%..*preset$'), how .. 'set ' .. k) end
        for k in pairs(before) do check(CFG[k] ~= nil or k:find('^vana%..*preset$'), how .. 'took out ' .. k) end
        check(not placed, how .. 'moved addon windows')
        for _, id in ipairs({ 'gfx', 'options', 'hud' }) do check(P.current(id) ~= sent.name, how .. id .. ' counts as loaded') end
        local said
        T.M.banner = function (_, _, row) said = row.text end
        ok, why = pcall(P.draw_list, 0, 0, 800)
        check(ok, how .. tostring(why))
        check(said ~= nil and said:find(sent.name, 1, true) and said:find('imported successfully'), how .. 'the page says it is ready')
        P.autosave()
        P.fresh = false P.ready() -- (from the file)
        local kept, n, sharp = P.find(sent.name), 0, 0
        for k, v in pairs(sent.values) do check(kept.values[k] == v, how .. 'in the list: ' .. k .. ' is ' .. tostring(kept.values[k]) .. ', not ' .. v) end
        check(P.load(kept), how .. 'loaded')
        for k, v in pairs(sent.values) do
            if not k:find('^ffxiconfig') and k ~= P.FULL and not P.skipped(k, v) then
                n = n + 1
                sharp = sharp + (v == 'sharp' and CFG[k:lower()] == 'sharp' and 1 or 0)
                check(CFG[k:lower()] == (v ~= '' and v or nil), how .. k .. ' is ' .. tostring(CFG[k:lower()]) .. ', not ' .. v)
            end
        end
        said = nil
        pcall(P.draw_list, 0, 0, 800)
        check(said == nil, how .. 'the message goes once it is loaded')
        T.M.banner = banner
        SAY(how .. 'nothing set; then loaded: ' .. n .. ' settings, ' .. sharp .. ' True Font switches on')
    end
end

-- somebody else's, naming what isn't a preset's
fresh(other)
local before = copy(CFG)
P.load({ name = 'Bad', saved = '', parts = ALL, values = { ['server.server'] = 'x', ['server.password'] = 'x', ['client.ffxi'] = 'x', ['client.window.image'] = 'C:\\x.png',
         ['client.made.up'] = 'a\n[server]\nserver=x', ['mcp.enabled'] = '1', ['graphics.renderer'] = 'd3d8', [P.FULL] = 'gfx,options,hud' } })
for k, v in pairs(CFG) do check(before[k] == v or k:find('^vana%..*preset$'), 'somebody else\'s preset set ' .. k) end

-- Auto save completes an older preset with the settings as they are
fresh(mine)
os.remove(P.FILE) P.fresh, P.loaded, P.base = false, {}, {}
P.put({ name = 'Old', saved = '', parts = { options = true, hud = true }, values = { ['client.menu.font.size'] = '14' } })
P.load(P.find('Old'))
local check_run = coroutine.create(P.autosave) -- (over a few frames, as /vana runs it)
local frames = 0
repeat local ok, why = coroutine.resume(check_run, coroutine.yield) check(ok, 'Auto save: ' .. tostring(why)) frames = frames + 1 until coroutine.status(check_run) == 'dead'
check(frames > 3, 'Auto save: over a few frames')
P.fresh = false P.ready()
check(P.find('Old').values[P.FULL] == 'options,hud' and P.find('Old').values['client.menu.font'] == (mine['client.menu.font'] or ''), 'Auto save')

SAY(failures == 0 and 'presets: all passed' or 'presets: ' .. failures .. ' FAILED')
os.exit(failures == 0 and 0 or 1)
