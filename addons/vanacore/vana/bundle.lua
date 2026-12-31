--[[
vana\bundle.lua: what an exported preset carries of this install's addons, and taking it in (the Presets page's Export and
Import, vana.lua; the unloading, writing and loading is copy.lua's).

Carried, for each addon loaded now, are its name and kind and the settings files VanaCore knows the shape of:

  json  settings\addons\<Addon>\ and its presets\ folder: *.json (vana.settings'), and the same in the character's folder
  lua   config\addons\<addon>\<Name>_<server id>\*.lua, where the Ashita settings library wrote it
  xml   addons\windower\<Addon>\data\settings.xml: its <global> and this character's part

No addon's code is: an addon that isn't installed where the preset goes is only named. What's in them is somebody else's the
moment it's sent on, so nothing that names the player's characters, is a path on this PC or is kept under a word like password or
token is carried (private): that setting is left out, and the addon has its default for it. The character's own files say
only that they are the character's.

Coming in, nothing in the file is trusted: a file goes only in the settings of an installed addon the file names, under a plain
name; JSON must read as JSON, XML as settings; and a .lua file, which the Ashita library runs, must be nothing but the
assignments of plain values that library writes (lua_lines). What's written over is kept in config\before-import\.

Loaded by vana.lua with `local M = ...`; the functions are M.bundle.
--]]

local M = ...
local bundle = {}

local FILE_MAX = 512 * 1024  -- a settings file longer than this isn't settings (a cache)
local FILES_MAX = 400
local KINDS = { vanacore = true, ashita = true, windower = true }
-- never carried, nor loaded from a file: this window, the MCP server, and the one CatsEyeXI requires
local NEVER = { vana = true, mcp = true, customcolors = true }
-- files that are this install's or this session's, not settings
local NOT_SETTINGS = { session = true, update = true, installed = true, catalog = true }
local PRIVATE_KEYS = { 'password', 'passwd', 'token', 'secret', 'webhook', 'apikey', 'api_key', 'email', 'username', 'account', 'cookie' }
local XML_CHARACTER = 'this-character' -- the character's part of a settings.xml, in place of the name

local function norm(name)
    return (tostring(name or ''):lower():gsub('[^%w]', ''))
end

-- its text, or nil: there's none, or it can't be read
local function read_file(path)
    local file = io.open(path, 'rb')
    if file == nil then
        return nil
    end
    local text = file:read('*a')
    file:close()
    return text
end

-- a file's or a folder's name with nothing in it that leads elsewhere
local function plain(name)
    return type(name) == 'string' and #name <= 80 and name:match('^[%w_][%w_ %-%.]*$') ~= nil and not name:find('..', 1, true)
           and name:match('[%. ]$') == nil
end

-- this game's character: { name, id }, nil before it's in
local function character()
    local name, id = vana.game.character()
    if name == nil or name == '' or id == nil then
        return nil
    end
    return { name = name, ashita = string.format('%s_%.0f', name, id), own = (name:gsub('[^%w_%-]', '')) }
end

-------------------------------------------------------------------------------
-- What isn't carried
-------------------------------------------------------------------------------

-- the player's characters' names, lower case: this one, those in Client > Characters, those with settings of their own
local function known_names(me)
    local names = { [me.name:lower()] = true }
    for _, e in ipairs(M.chars ~= nil and M.chars.data().list or {}) do
        names[(e.name or ''):lower()] = true
    end
    local root = vana.paths.install .. '\\config\\addons\\'
    for _, addon in ipairs(vana.fs.list(root, '', 'folders') or {}) do
        for _, folder in ipairs(vana.fs.list(root .. addon, '', 'folders') or {}) do
            local name = folder:match('^(%a+)_%d+$')
            if name ~= nil then
                names[name:lower()] = true
            end
        end
    end
    names[''] = nil
    return names
end

-- a text with one of `names` in it as a word, or a path of this PC's
local function private(text, names)
    if text:find('%f[%w]%a:[\\/]') then
        return true
    end
    for word in text:lower():gmatch('%w+') do
        if names[word] then
            return true
        end
    end
    return false
end

local function private_key(key)
    key = tostring(key):lower()
    for _, word in ipairs(PRIVATE_KEYS) do
        if key:find(word, 1, true) then
            return true
        end
    end
    return false
end

-- `value` (a table of a JSON file's) without what's private: the table, and whether anything was taken out
local function scrub_table(value, names)
    local out, cut = {}, false
    local n = #value
    for key, v in pairs(value) do
        local drop = type(key) == 'string' and private(key, names)
        if type(v) == 'string' then
            drop = drop or private(v, names) or (v ~= '' and private_key(key))
        elseif type(v) == 'table' and not drop then
            local inner
            v, inner = scrub_table(v, names)
            cut = cut or inner
        end
        cut = cut or drop
        if not drop then
            out[key] = v
        end
    end
    if cut and n > 0 then -- (a list closed up over what's gone)
        local list = {}
        for i = 1, n do
            if out[i] ~= nil then
                list[#list + 1] = out[i]
            end
            out[i] = nil
        end
        for i, v in ipairs(list) do
            out[i] = v
        end
    end
    return out, cut
end

local function scrub_json(text, names)
    local ok, value = pcall(vana.json.decode, text)
    if not ok or type(value) ~= 'table' then
        return nil
    end
    local out, cut = scrub_table(value, names)
    return cut and vana.json.encode(out) or text
end

-------------------------------------------------------------------------------
-- The Ashita settings library's files: Lua, read here as data
-------------------------------------------------------------------------------

-- the string literal at `pos` of `line` (its closing quote on the same line, as %q with its line breaks as \n): where it ends
local function string_end(line, pos)
    local at = pos + 1
    while at <= #line do
        local c = line:sub(at, at)
        if c == '\\' then
            at = at + 2
        elseif c == '"' then
            return at
        else
            at = at + 1
        end
    end
    return nil
end

local NUMBERS = { ['1/0'] = true, ['-1/0'] = true, ['0/0'] = true, ['-nan'] = true }
local function plain_value(text)
    return text == 'true' or text == 'false' or NUMBERS[text] or tonumber(text) ~= nil and text:match('^%-?[%d%.]+[eE]?[%+%-]?%d*$') ~= nil
end

-- One `settings["a"][1] = value;` line: its path (the text up to the =), its last key, its value's text and whether that is a
-- table or a string; nil when it's anything else
local function assignment(line)
    if line:sub(1, 9) ~= 'settings[' then
        return nil
    end
    local pos, key = 9, nil
    while line:sub(pos, pos) == '[' do
        local close
        if line:sub(pos + 1, pos + 1) == '"' then
            local quote = string_end(line, pos + 1)
            close = quote ~= nil and line:sub(quote + 1, quote + 1) == ']' and quote + 1 or nil
        else
            close = line:find(']', pos, true)
            if close ~= nil and not plain_value(line:sub(pos + 1, close - 1)) then
                close = nil
            end
        end
        if close == nil then
            return nil
        end
        key, pos = line:sub(pos + 1, close - 1), close + 1
    end
    if line:sub(pos, pos + 2) ~= ' = ' or line:sub(-1) ~= ';' then
        return nil
    end
    local path, value = line:sub(1, pos - 1), line:sub(pos + 3, -2)
    if value == 'T{ }' then
        return path, key, value, 'table'
    elseif value:sub(1, 1) == '"' and string_end(value, 1) == #value then
        return path, key, value, 'string'
    elseif plain_value(value) then
        return path, key, value, 'plain'
    end
    return nil
end

local LUA_FIXED = { [''] = true, ["require('common');"] = true, ['local settings = T{ };'] = true, ['return settings;'] = true }

-- Such a file's lines, or nil when a line of it is anything but that library's
local function lua_lines(text)
    if not text:gsub('\r', ''):match("^require%('common'%);\n%s*local settings = T{ };\n") then
        return nil
    end
    local lines = {}
    for line in (text:gsub('\r', '') .. '\n'):gmatch('([^\n]*)\n') do
        local entry = { text = line }
        if not LUA_FIXED[line] then
            entry.path, entry.key, entry.value, entry.kind = assignment(line)
            if entry.path == nil then
                return nil
            end
        end
        lines[#lines + 1] = entry
    end
    return lines
end

local function scrub_lua(text, names)
    local lines = lua_lines(text)
    if lines == nil then
        return nil
    end
    local out, gone = {}, {}
    for _, line in ipairs(lines) do
        local drop = false
        if line.path ~= nil then
            for _, path in ipairs(gone) do
                drop = drop or line.path:sub(1, #path) == path
            end
            if not drop and (private(line.key, names)
                             or line.kind == 'string' and (private(line.value:gsub('\\\\', '\\'), names) or line.value ~= '""' and private_key(line.key))) then
                drop = true
                gone[#gone + 1] = line.path
            end
        end
        if not drop then
            out[#out + 1] = line.text
        end
    end
    return table.concat(out, '\n')
end

-------------------------------------------------------------------------------
-- Windower's settings.xml: a part for everyone (<global>) and one a character
-------------------------------------------------------------------------------

-- its text without a byte order mark, comments and the <?xml ?> line (one written by hand can be without that)
local function xml_plain(text)
    return (text:gsub('^\239\187\191', ''):gsub('<!%-%-.-%-%->', ''):gsub('^%s*<%?xml[^>]*%?>', ''))
end

-- { order = { names }, [name] = its inside }, the names lower case, or nil when it isn't one
local function xml_parts(text)
    local body = xml_plain(text):match('^%s*<settings[^>]*>(.*)</settings>%s*$')
    if body == nil then
        return nil
    end
    local parts, pos = { order = {} }, 1
    while true do
        local from, to, tag, closed = body:find('^%s*<([%w_%-%.]+)%s*(/?)>', pos)
        if from == nil then
            return body:match('^%s*$', pos) and #parts.order > 0 and parts or nil
        end
        local inside, after = '', to + 1
        if closed == '' then
            local close = '</' .. tag .. '>'
            local at = body:find(close, to + 1, true)
            if at == nil then
                return nil
            end
            inside, after = body:sub(to + 1, at - 1), at + #close
        end
        local name = tag:lower()
        if parts[name] == nil then
            parts.order[#parts.order + 1] = name
        end
        parts[name], pos = inside, after
    end
end

local function xml_text(parts)
    local out = { '<?xml version="1.1" ?>\n<settings>' }
    for _, name in ipairs(parts.order) do
        out[#out + 1] = '    <' .. name .. '>' .. parts[name] .. '</' .. name .. '>'
    end
    return table.concat(out, '\n') .. '\n</settings>\n'
end

-- `inside` without the elements named after a character, all of each
local function drop_named(inside, names)
    local pos = 1
    while true do
        local from, to, tag = inside:find('<([%w_%-%.]+)>', pos)
        if from == nil then
            return inside
        end
        pos = to + 1
        if private(tag, names) then
            local _, stop = inside:find('</' .. tag .. '>', pos, true)
            inside = inside:sub(1, from - 1) .. inside:sub((stop or #inside) + 1)
            pos = from
        end
    end
end

local function scrub_xml(text, names, me)
    local parts = xml_parts(text)
    if parts == nil then
        return nil
    end
    local out = { order = {} }
    for from, to in pairs({ global = 'global', [me.name:lower()] = XML_CHARACTER }) do
        if parts[from] ~= nil then
            local function leaf(key, value)
                return (private(value, names) or value ~= '' and private_key(key)) and '' or nil
            end
            out[to] = drop_named(parts[from], names):gsub('<([%w_%-%.]+)>([^<]*)</%1>', leaf):gsub('<([%w_%-%.]+)><!%[CDATA%[(.-)%]%]></%1>', leaf)
        end
    end
    for _, name in ipairs({ 'global', XML_CHARACTER }) do
        if out[name] ~= nil then
            out.order[#out.order + 1] = name
        end
    end
    return #out.order > 0 and xml_text(out) or nil
end

-- a settings.xml with nothing in it: an empty file, or an empty <settings>
local function xml_empty(text)
    local plain_text = xml_plain(text)
    return plain_text:match('^%s*$') ~= nil or plain_text:match('^%s*<settings[^>]*/>%s*$') ~= nil
           or plain_text:match('^%s*<settings[^>]*>%s*</settings>%s*$') ~= nil
end

-- What came in, over the file there is now (`before`; nil: none): the other characters' parts stay. nil when either can't be
-- made out: a file there is isn't written over without what's in it.
local function merge_xml(text, before, me)
    local new, old = xml_parts(text), { order = {} }
    if before ~= nil and not xml_empty(before) then
        old = xml_parts(before)
    end
    if new == nil or old == nil then
        return nil
    end
    local mine = me.name:lower()
    local out = { order = {} }
    local function put(name, inside)
        if inside ~= nil and out[name] == nil then
            out.order[#out.order + 1], out[name] = name, inside
        end
    end
    put('global', new.global or old.global)
    put(mine, new[XML_CHARACTER])
    for _, name in ipairs(old.order) do
        if name ~= mine or new.global == nil then -- (his old part would go over the new one for everyone)
            put(name, old[name])
        end
    end
    return xml_text(out)
end

-------------------------------------------------------------------------------
-- Out
-------------------------------------------------------------------------------

-- the folders in `path` by their names as they compare
local function folders(path)
    local by = {}
    for _, name in ipairs(vana.fs.list(path, '', 'folders') or {}) do
        by[norm(name)] = name
    end
    return by
end

-- What's carried now: { addons = { { kind, name } }, files = { { kind, addon, store, character, folder, file, text } } }; or nil and
-- why. `folder` is 'presets' or ''.
function bundle.collect()
    local me = character()
    if me == nil then
        return nil, 'log a character in first'
    end
    local names = known_names(me)
    local install = vana.paths.install
    local own, config = folders(install .. '\\settings\\addons'), folders(install .. '\\config\\addons')
    local data = { addons = {}, files = {} }
    local function take(addon, path, record, scrub)
        local text = #data.files < FILES_MAX and read_file(path) or nil
        text = text ~= nil and #text <= FILE_MAX and scrub(text, names, me) or nil
        if text ~= nil then
            record.kind, record.addon, record.text = addon.kind, addon.name, text
            data.files[#data.files + 1] = record
        end
    end
    local function take_json(addon, root, for_character)
        for _, folder in ipairs({ '', 'presets' }) do
            local from = root .. (folder ~= '' and '\\' .. folder or '')
            for _, file in ipairs(vana.fs.list(from, '.+\\.json', 'files') or {}) do
                if plain(file) and not NOT_SETTINGS[file:sub(1, -6):lower()] and not private(file, names) then
                    take(addon, from .. '\\' .. file, { store = 'json', character = for_character, folder = folder, file = file }, scrub_json)
                end
            end
        end
    end
    for _, a in ipairs(vana.addons.loaded()) do
        local n = norm(a.name)
        if KINDS[a.source] and not NEVER[a.name:lower()] and plain(a.name) then
            local addon = { kind = a.source, name = a.name }
            data.addons[#data.addons + 1] = addon
            if own[n] ~= nil and n ~= 'vanastore' then -- (VanaStore's are what's installed here)
                local root = install .. '\\settings\\addons\\' .. own[n]
                take_json(addon, root, false)
                take_json(addon, root .. '\\' .. me.own, true)
            end
            if a.source == 'ashita' and config[n] ~= nil then
                local root = install .. '\\config\\addons\\' .. config[n] .. '\\' .. me.ashita
                for _, file in ipairs(vana.fs.list(root, '.+\\.lua', 'files') or {}) do
                    if plain(file) and not private(file, names) then
                        take(addon, root .. '\\' .. file, { store = 'lua', character = true, folder = '', file = file }, scrub_lua)
                    end
                end
            elseif a.source == 'windower' then
                take(addon, vana.paths.addons .. '\\windower\\' .. a.name .. '\\data\\settings.xml',
                     { store = 'xml', character = false, folder = '', file = 'settings.xml' }, scrub_xml)
            end
        end
    end
    table.sort(data.addons, function (a, b) return a.name:lower() < b.name:lower() end)
    if #data.addons == 0 then
        return nil, 'no addon is loaded'
    end
    return data
end

-------------------------------------------------------------------------------
-- In
-------------------------------------------------------------------------------

-- What an exported file says it carries ("addons" and "addon_files" of its JSON), as collect's; what isn't well made is
-- left out. nil when it carries none.
function bundle.read(object)
    if type(object.addons) ~= 'table' then
        return nil
    end
    local data, has = { addons = {}, files = {} }, {}
    for _, a in ipairs(object.addons) do
        if type(a) == 'table' and KINDS[a.kind] and plain(a.name) and not NEVER[a.name:lower()] and not has[a.kind .. '/' .. a.name:lower()] then
            has[a.kind .. '/' .. a.name:lower()] = true
            data.addons[#data.addons + 1] = { kind = a.kind, name = a.name }
        end
    end
    local SUFFIX = { json = '%.json$', lua = '%.lua$', xml = '^settings%.xml$' }
    for _, f in ipairs(type(object.addon_files) == 'table' and object.addon_files or {}) do
        if #data.files < FILES_MAX and type(f) == 'table' and type(f.addon) == 'string' and has[tostring(f.kind) .. '/' .. f.addon:lower()]
           and SUFFIX[f.store] ~= nil and plain(f.file) and f.file:lower():match(SUFFIX[f.store]) and type(f.text) == 'string' and #f.text <= FILE_MAX
           and (f.folder == '' or f.folder == 'presets' and f.store == 'json') then
            data.files[#data.files + 1] = { kind = f.kind, addon = f.addon, store = f.store, character = f.character == true, folder = f.folder, file = f.file,
                                            text = f.text }
        end
    end
    return #data.addons > 0 and data or nil
end

-- its folder's name in this install (addons\<kind>\<name>\<name>.lua), or nil when it isn't here
local function installed(addon)
    local root = vana.paths.addons .. '\\' .. addon.kind .. '\\'
    for _, name in ipairs(vana.fs.list(root, '', 'folders') or {}) do
        if name:lower() == addon.name:lower() and vana.fs.exists(root .. name .. '\\' .. name .. '.lua') then
            return name
        end
    end
    return nil
end

-- the names of its addons that are here, and of those that aren't
function bundle.sorted(data)
    local here, missing = {}, {}
    for _, a in ipairs(data.addons) do
        local list = installed(a) ~= nil and here or missing
        list[#list + 1] = a.name
    end
    return here, missing
end

-- where a file of `data` goes here (from VanaCore's folder), and its text as it's written, or (a settings.xml) what makes that
-- from the file there is then; nil when it isn't what it says
local function place_file(f, name, me, own, config)
    local n = norm(name)
    if f.store == 'json' then
        local ok, value = pcall(vana.json.decode, f.text)
        if not ok or type(value) ~= 'table' or n == 'vanastore' then
            return nil
        end
        return 'settings\\addons\\' .. (own[n] or name) .. '\\' .. (f.character and me.own .. '\\' or '')
               .. (f.folder ~= '' and f.folder .. '\\' or '') .. f.file, f.text
    elseif f.store == 'lua' and f.kind == 'ashita' then
        if lua_lines(f.text) == nil then
            return nil
        end
        return 'config\\addons\\' .. (config[n] or name) .. '\\' .. me.ashita .. '\\' .. f.file, f.text
    elseif f.store == 'xml' and f.kind == 'windower' then
        if xml_parts(f.text) == nil then
            return nil
        end
        return 'addons\\windower\\' .. name .. '\\data\\settings.xml', nil, function (before) return merge_xml(f.text, before, me) end
    end
    return nil
end

local FRAMEWORK = { ashita = 'ashita-addon', windower = 'windower' } -- (load_at_start's names)

-- Its addons' settings written for this character and its addons loaded, now and at each start. `from`: the preset's name;
-- `screen` and `windows`: the addons' windows it carries, placed again once their addons have drawn them. True, or nil and why.
function bundle.apply(data, from, screen, windows)
    local me = character()
    if me == nil then
        return nil, 'log a character in first'
    end
    local install = vana.paths.install
    local own, config = folders(install .. '\\settings\\addons'), folders(install .. '\\config\\addons')
    local here, missing, names = {}, {}, {}
    for _, a in ipairs(data.addons) do
        local name = installed(a)
        if name ~= nil then
            here[#here + 1] = { kind = a.kind, name = name }
            names[a.kind .. '/' .. a.name:lower()] = name
        else
            missing[#missing + 1] = a.name
        end
    end
    local plan = { files = {}, unload = {}, plugins = {}, load = {}, added = 0, keep_in = 'config\\before-import' }
    local changed, refused = {}, 0
    for _, f in ipairs(data.files) do
        local name = names[f.kind .. '/' .. f.addon:lower()]
        if name ~= nil then
            local rel, text, merge = place_file(f, name, me, own, config)
            if rel == nil then
                refused = refused + 1
            else
                -- (read again as it's written, once its addon has unloaded: copy.lua's write_files)
                local before = read_file(install .. '\\' .. rel)
                if before == nil or before ~= (merge ~= nil and merge(before) or text) then
                    plan.files[#plan.files + 1] = { rel = rel, text = text, merge = merge, addon = name, source = f.kind }
                    changed[f.kind .. '/' .. name:lower()] = true
                end
            end
        end
    end
    local loaded = {}
    for _, a in ipairs(vana.addons.loaded()) do
        local key = a.source .. '/' .. a.name:lower()
        loaded[key] = true
        if changed[key] then
            plan.unload[#plan.unload + 1] = a.name:lower()
        end
    end
    local added = {}
    for _, a in ipairs(here) do
        local key = a.kind .. '/' .. a.name:lower()
        if not loaded[key] or changed[key] then
            plan.load[#plan.load + 1] = '/addon load ' .. a.name:lower() .. ' ' .. a.kind
        end
        if not loaded[key] then
            added[#added + 1] = a
        end
    end
    plan.added = #added
    return M.copy.start(plan, { screen = screen, windows = windows or {} }, function (done)
        for _, a in ipairs(added) do
            pcall(vana.addons.load_at_start, a.name, FRAMEWORK[a.kind])
        end
        print('VanaCore: addons from "' .. from .. '": ' .. #added .. ' loaded, ' .. done.written .. ' settings '
              .. (done.written == 1 and 'file' or 'files') .. ' written.'
              .. (done.kept ~= nil and ' Your old ones are in ' .. done.kept .. '.' or '')
              .. M.copy.left_text(done.left)
              .. (refused > 0 and ' ' .. refused .. ' left out: not settings files.' or '')
              .. (#missing > 0 and ' Not installed here: ' .. table.concat(missing, ', ') .. '.' or ''))
    end)
end

M.bundle = bundle
return bundle
