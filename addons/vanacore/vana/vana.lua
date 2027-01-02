--[[
vana: VanaCore's own window, loaded at start. The settings (data.lua: the tabs, their rows and the write path to
vanacore.ini) drawn on ImGui's draw lists (draw.lua): the pages in a list down the left with a search box over them,
the page's settings on the right in sections that reset on their own, a line each.

In game (//vana works the same):
  /vana                   opens or closes the window
  /vana <page>            opens it at a page (/vana graphics; the old tabs' names and aliases work)
  /vana close             closes it
  /vana reload            reloads the addon (/addon reload vana) and opens it again at the same page
  /vana scale 2           makes it twice its usual size (1 puts it back; 0.5 to 3, or 50% to 300%)
  /vana layout            the Addons page's Layout: addons' windows on screen
  /vana toggles           the Graphics page's Toggles: each effect switched on and off, one at a time (/vana layers too)
  /vana toggle shadows    switches one of them from the chat, a bind or a macro (on or off after it sets it; alone, the names)
  /vana gamepad           the Client page's Gamepads (/gamepad too)
  /vana discord           the Client page's Discord: the status on your Discord profile and what it shows
  /vana pivot             the Pivot page: the DAT overlays (/pivot too)
  /vana hud               the HUD Manager, as /hud
  /vana presets           the Presets page: save, load and export presets (/vana import: its Import)
  /vana preset <name>     loads the preset of that name, all it holds (a scripts\boot.txt line can); alone, Presets
  /vana hudpreset <name>  loads the Game Options and HUD Layout of the preset of that name; alone, Presets
  /hud [element]          the HUD Manager (hud.lua): every game window's box, and the one picked's settings
  /hud addons             the HUD Manager in its Addon View: the addons' windows' boxes; /hud <addon> at its first,
                          /hud <addon> <window> at that one
  /vana hud manager       the HUD Manager opened or closed, as /hud (the game's Config > HUD runs it)
  /vana commands          the Client page's Commands: VanaCore's commands, each switched on or off ([commands])
  /vana boot              the Client page's Boot.txt: scripts\boot.txt in a box to edit and save
  /vana install [file]    installs an addon or plugin package (.vcaddon): what's in it shown first; alone, Windows' Open dialog
  /vana reset ui          moves every addon's and plugin's window to the top-left corner (0,0)
  /vana grass capture     Mass Grass: the plants around you into the library (list, reload)
  /vana help <addon>      opens it at that addon's (or plugin's) read me and details
  /vana debug             opens or closes the Debug window (debug.lua): DLSS crash tests, frame recording
  /vana statsdump         the Equipment window's stats into the log, each step: items, modifiers, augments, sets, sums
  /vana help              the commands; stats, graph, debug <seconds>, console, abtest, telemetry, logs, trace, window
                          and lua are VanaCore's own (addons.cpp, console.cpp)

[vana] scale sizes the window; the screen's height sets the rest. Folded sections are kept in
config\addons\vana\settings.lua. Presets (named sets of settings: GFX, Game Options, HUD Layout) go to
config\vanacore\presets.ini; Export shows one as a string to copy (or saves a .json), Import takes either, with the addons'
window places if asked (share.lua).
--]]

addon.name    = 'vana'
addon.author  = 'Vekien'
addon.version = '2.4'
addon.desc    = "VanaCore's window: what's running, and its settings."

local imgui = vana.imgui
if imgui == nil then
    print('vana needs a newer VanaCore.Core.dll (vana.imgui)')
    return
end

-------------------------------------------------------------------------------
-- The modules: draw.lua (the look and the controls) and data.lua (the settings), beside this file, given M
-------------------------------------------------------------------------------

local M = {}

local st = {
    open = false,
    minimised = false, -- the window shrunk to its tile, a 64 x 64 square with the logo in it (the minimize button); a click opens it again
    time_open = false, -- the Time of Day bar shown under the header (its clock icon)
    tile_at = nil,     -- { x, y }: where the tile goes at the next frame (its saved place or the window's top right corner, the first minimize)
    tile_placed = false, -- the tile has been put somewhere this session: ImGui keeps it there from then on
    tile_press = nil,  -- { x, y }: where the mouse pressed the tile (let go without moving: the window opens; moved: it was dragged)
    page = nil,        -- the page shown
    rows = {},         -- page id -> its rows as last built (tab.rows(), the marks attached, the hidden kinds out)
    rebuild_wanted = false, -- every page's rows built again at the next frame (a change that locks or unlocks others)
    anim = {},         -- id -> an eased 0..1 (draw.lua's ease)
    sidebar = true,    -- the list of pages shown at the left (hidden, the window narrows by it; settings.lua)
    size = nil,        -- { w, h }: the window's size dragged at its resize corner, unscaled as WIN_W and WIN_H (settings.lua); nil: theirs
    grab = nil,        -- { x, y }: the resize corner held, the mouse's distance from the window's corner
    sub = {},          -- page id -> the title of its section shown (its sub-tab in the list; settings.lua)
    navopen = {},      -- page id -> true / false: its sub-tabs open in the list or shut by its chevron (settings.lua)
    tabs = {},         -- a tab bar's id (row kind 'tabs') -> the tab picked, from 1 (settings.lua)
    groups = {},       -- a hidden group's id (M.toggle_group) -> true while its button has it shown (settings.lua)
    search = { '' },   -- the search box's text (ImGui writes it)
    last = 0, dt = 0,  -- the clock at the last frame, and the frame's length
    sliding = nil,     -- the slider id held (draw.lua)
    drag = nil,        -- { id, value }: where the held slider is, shown while it's held and written when it's let go
    picker = nil,      -- { kind = 'colour' | 'number', row, id, y, seen }: the picker open beside the window
    armed = nil,       -- { action, until }: a button that asks twice, pressed once
    copied = nil,      -- { action, until }: a Characters copy just sent (its button says Sent)
    hover_key = nil, hover_since = 0, hover_seen = false, -- the row the mouse rests on, for its tooltip
    live = {},         -- row -> { text, aside, mine, at }: a live value (About's, a status row's), read twice a second
    flash = nil,       -- { name, what, at }: "saved" / "loaded" by a preset for a moment
    confirm = nil,     -- { name, at }: a preset's Delete asked once
    presets = { name = { '' }, parts = { gfx = true, options = true, hud = true } }, -- the Presets page: the name typed, and what's ticked to save
    import = nil,      -- the Presets page's Import: what's in its box (presets.draw_import)
    imported = nil,    -- { name, at }: the preset just imported, which the Presets page says is ready
    number = nil,      -- the number box's buffer: { text }, and focus
    layout_next = 0,   -- when the Layout page looks at the windows again
    dlss5_next = 0,    -- when the Graphics page's DLSS 5 rows are checked against vana.graphics.info() again
    resolution_next = 0, -- when the Client page's Resolution is checked against the window's dragged size again
    fps = 0, frames = 0, since = 0,
}
M.st = st

-- this addon's folder, without a trailing backslash
M.folder = vana.paths.addon
if M.folder == nil or M.folder == '' then
    M.folder = vana.paths.addons .. '\\vanacore\\vana'
end
M.folder = M.folder:gsub('[\\/]+$', '')

local function load_module(name)
    local chunk, err = loadfile(M.folder .. '\\' .. name .. '.lua')
    if chunk == nil then
        error('vana: ' .. tostring(err))
    end
    chunk(M)
end

load_module('draw')
load_module('data')
load_module('share') -- a preset as a string, and addons' windows fitted to another screen
load_module('addons') -- the Addons and Plugins pages' list (in data.lua's place) and each one's help
load_module('addonpresets') -- the Addons page's Presets: named sets of addons, loaded by hand or by zone, battlefield or job
load_module('weatherpreview') -- Weather preview's weather held through the game too: its sky, fog and light
load_module('demo') -- Developer > Demo Showcase: timelapse, snow, rain, a weather tour, a camera orbit, each put back after
load_module('install') -- the addon package prompt (a .vcaddon opened, or dropped in addons\install)
load_module('debug') -- the Debug window (/vana debug): debug views, DLSS crash tests, frame recording
load_module('gamepadtest') -- the Gamepad Test window (/gamepad test): buttons, sticks and stats of each controller
load_module('hud') -- the HUD Manager window (/hud): the game windows' boxes and the one picked's settings
load_module('addonsettings') -- where addons' settings files are, and reading them: copy's and bundle's
load_module('copy') -- Client > Characters' copies of one character's settings, addons and windows to others
load_module('bundle') -- the addons and their settings an exported preset carries, and taking them in
load_module('characters') -- Client > Characters' list: every character logged in on this PC, groups, waiting copies
load_module('windows') -- the Arrange windows window: the monitors and the games' windows on them
load_module('partypreview') -- Party / Alliance's Preview: made-up members in the party and alliance lists
load_module('rumble') -- Custom Rumble (Client > Gamepads): the events the player picked rumble the controller
load_module('datmods') -- the DAT mods VanaStore has installed, each with its switch (Mods > DAT Mods)
load_module('relief') -- Stone Relief's textures: the Mods page's Textures line, and VanaStore's Downloads when they're missing
load_module('zonename') -- the zone's name in the middle of the screen when you zone in (Mods > Zones > Zone Name)
load_module('zonelight') -- a zone's own lighting (Graphics > Lighting's Zone Lighting), and /ambient
do -- /vana2: a look at a redesigned window (vana2.lua, drawn with made-up values); one that fails to load never takes /vana with it
    local ok, err = pcall(load_module, 'vana2')
    if not ok then
        print('VanaCore: /vana2 isn\'t available: ' .. tostring(err))
    end
end

local S, P, fonts = M.S, M.P, M.fonts
local BODY, SMALL = M.BODY, M.SMALL

function M.rebuild()
    st.rebuild_wanted = true
end

-- many settings written at once: { { section, key, value or nil }, ... } in one write of the file. One at a time each is
-- a write of the whole file, and a preset's 1,400 froze the game for 20 seconds. (One at a time still in a VanaCore without
-- it.) True when they were written: all of them, or none where it's one write.
function M.set_all(list)
    if vana.config.set_all ~= nil then
        local at = vana.time.clock()
        if vana.config.set_all(list) then
            return true
        end
        return vana.time.clock() - at < 1 and vana.config.set_all(list) == true -- (a moment's hiccup: once more)
    end
    for _, e in ipairs(list) do
        if not vana.config.set(e[1], e[2], e[3]) then
            return false
        end
    end
    return true
end

-- the clock, as draw.lua's helpers read it too
local function clock()
    return vana.time.clock()
end

-------------------------------------------------------------------------------
-- The pages: the old window's tabs, then Mods and Presets
-------------------------------------------------------------------------------

-- a tab's page: its id (/vana <id>), icon and group
local PAGE_META = {
    Client = { id = 'client', icon = 'chip', group = 'Settings' }, -- (VanaCore, with About's banner and Info, is its first sub-tab: data.lua)
    Graphics = { id = 'graphics', icon = 'display', group = 'Settings' },
    -- (the HUD page isn't in the list: its Settings are a window of the HUD Manager's, hud.lua; its sections are the
    -- HUD Manager's elements)
    HUD = { id = 'hud', icon = 'hud', group = 'Settings', color = P.hud, hidden = true },
    ['Game Options'] = { id = 'options', icon = 'sliders', group = 'Settings' },
    Pivot = { id = 'pivot', icon = 'layers', group = 'System' },
    Addons = { id = 'addons', icon = 'puzzle', group = 'System' },
    Plugins = { id = 'plugins', icon = 'plug', group = 'System' },
}
local GROUP_ORDER = { 'Settings', 'System' }

local PAGES = {}  -- in the list's order
local GROUPS = {} -- { name, pages }
do
    local by_group = {}
    for _, name in ipairs(GROUP_ORDER) do
        by_group[name] = { group = name, pages = {} }
        GROUPS[#GROUPS + 1] = by_group[name]
    end
    local function add(tab)
        local meta = PAGE_META[tab.name] or { id = tab.name:lower(), icon = 'gear', group = 'Settings' }
        local page = { id = meta.id, name = tab.name, icon = meta.icon, color = meta.color, tab = tab, aliases = tab.aliases or {},
                       hidden = meta.hidden, buttons = meta.buttons }
        PAGES[#PAGES + 1] = page
        local pages = by_group[meta.group].pages
        if not meta.hidden then
            pages[#pages + 1] = page
        end
        return pages
    end
    for _, tab in ipairs(M.TABS) do
        local pages = add(tab)
        if tab.name == 'Game Options' then
            -- (the Experimental page, the Graphics tab's experimental panels under a heading of their own, is gone since
            -- 2026-11-27: Water Shader is the Mods page's, Normals (WIP) Graphics' own)
            -- Mods, after Game Options: the Graphics tab's Mass Grass, Snow Trails, Weather Effects and Water Shader and Game
            -- Options' Loading Screen, moved
            -- here (MOVED_PANELS, MOVED_OPTIONS); a tab in the header
            local mods = { id = 'mods', name = 'Mods', icon = 'wand', tab = M.tab_named('graphics'), virtual = true,
                           aliases = { 'grass', 'snow', 'weather', 'water', 'sky', 'loadscreen', 'zonelines', 'zones', 'zone', 'zonename', 'birds', 'datmods' }, buttons = {} }
            PAGES[#PAGES + 1] = mods
            pages[#pages + 1] = mods
            -- Presets, the last tab: GFX, Game Options and HUD Layout saved under a name (presets.draw_list), and Import. No rows
            -- of its own (no tab)
            local saved = { id = 'presets', name = 'Presets', icon = 'save', aliases = { 'preset' }, buttons = {} }
            PAGES[#PAGES + 1] = saved
            pages[#pages + 1] = saved
        end
    end
end

-- the Graphics tab's panels shown on another page instead, by their heading: that page and their order there (Reflections
-- and Glow Effects: Graphics' own). Mass Grass and Snow Trails: the Mods page's (Mass Grass was Game Options' last sub-tab
-- from 2026-11-06, the Experimental page's before)
local MOVED_PANELS = { ['Snow Trails'] = { 'mods', 2 }, ['Mass Grass'] = { 'mods', 1 },
                       ['Weather Effects'] = { 'mods', 3 }, -- (Graphics' till 2026-11-27)
                       ['Water Shader'] = { 'mods', 4 }, -- (the Experimental page's till 2026-11-27)
                       ['Stone Relief (WIP)'] = { 'mods', 5 },
                       ['True Sky'] = { 'mods', 6 }, -- (2026-11-29)
                       ['Mass Birds'] = { 'mods', 7 }, -- (2026-12-04)
                       ['Living Sand'] = { 'mods', 8 }, -- (2026-12-05)
                       ['Snow Effects'] = { 'mods', 10 }, -- (2026-12-19: Settling snow, Weather Effects' before)
                       ['Portfix'] = { 'mods', 9 } } -- (2026-12-16: voetre's portfix, plugins\mods)
-- the Game Options tab's sections shown on the Mods page instead, by their heading (after the Graphics tab's)
local MOVED_OPTIONS = { ['Zones'] = true, ['Loading Screen'] = true, ['Sparkles'] = true, ['???'] = true }
-- the pages showing them, which a preset's GFX reads too (presets.keys)
local PANEL_HOSTS = {}
for _, to in pairs(MOVED_PANELS) do
    PANEL_HOSTS[to[1]] = true
end

local function page_named(name)
    name = (name or ''):lower()
    for _, page in ipairs(PAGES) do
        if page.id == name or page.name:lower() == name then
            return page
        end
        for _, alias in ipairs(page.aliases) do
            if alias == name then
                return page
            end
        end
    end
    return nil
end

-- A page's rows, built by its tab when first shown and again after a change that asks for it (M.rebuild): the marks
-- row attached to the slider after it, the kinds that are the old window's own drawing left out ('none', 'search').
local function page_rows(page)
    if page.tab == nil then
        return {}
    end
    local rows = st.rows[page.id]
    if rows ~= nil then
        return rows
    end
    if page.id == 'mods' then
        -- the Graphics tab's Mass Grass and Snow Trails, then Game Options' Zones and Loading Screen (each page builds its own
        -- rows first, which files these: graphics_to_mods, options_to_mods), then the DAT mods (datmods.lua)
        page_rows(page_named('graphics'))
        page_rows(page_named('options'))
        -- its sections (a heading and its rows to the next) in A-Z order by heading, whichever tab they came from
        -- (2026-12-04; MOVED_PANELS' order numbers no longer place them here); rows before the first heading stay first
        local lead, sections, section = {}, {}, nil
        for _, list in ipairs({ st.rows.graphics_to_mods or {}, st.rows.options_to_mods or {}, M.dat_mod_rows() }) do
            for _, row in ipairs(list) do
                if row.kind == 'header' then
                    -- (Snow Effects goes after Snow Trails, not before it; DAT Mods before them all)
                    local name = row.text == 'Snow Effects' and 'snow trails' or row.text == 'DAT Mods' and '' or (row.text or ''):lower()
                    section = { name = name, at = #sections + 1 }
                    sections[#sections + 1] = section
                end
                local into = section or lead
                into[#into + 1] = row
            end
        end
        table.sort(sections, function (a, b)
            if a.name ~= b.name then
                if a.name == '???' or b.name == '???' then return b.name == '???' end
                return a.name < b.name
            end
            return a.at < b.at
        end)
        rows = lead
        for _, s in ipairs(sections) do
            for _, row in ipairs(s) do
                rows[#rows + 1] = row
            end
        end
        st.rows.mods = rows
        return rows
    end
    local ok, built = pcall(page.tab.rows)
    if not ok then
        built = { M.rows.header('This page failed to build'), { kind = 'warning', text = tostring(built) } }
    end
    rows = {}
    local marks = nil
    for _, row in ipairs(built) do
        if row.kind == 'marks' then
            marks = row
        elseif row.kind ~= 'none' and row.kind ~= 'search' then
            if marks ~= nil and row.kind == 'slider' then
                row.marks = marks.marks
            end
            marks = nil
            rows[#rows + 1] = row
        end
    end
    if page.tab.name == 'Graphics' then
        -- Mass Grass's library: an asset's switch and its Share slider as one row (the share is the switch: 0 is off),
        -- under a Grass Library sub-heading
        local merged, i, first = {}, 1, true
        local catalogue = {}
        local ok_assets, assets = pcall(vana.graphics.grass_assets)
        for _, a in ipairs(ok_assets and assets or {}) do
            catalogue[a.id] = a
        end
        while i <= #rows do
            local row, after = rows[i], rows[i + 1]
            if row.kind == 'toggle' and row.key ~= nil and row.key:match('^grass%.asset%.') and after ~= nil and after.kind == 'slider'
               and after.key == row.key .. '.amount' then
                local id = row.key:sub(#'grass.asset.' + 1)
                local asset = catalogue[id]
                after.asset_id = id
                after.asset_own = asset ~= nil and not asset.shipped and id ~= 'blades'
                if first then
                    merged[#merged + 1] = { kind = 'subheader', text = 'Grass Library', tag = 'what grows, by its share of the mix' }
                    first = false
                end
                -- a captured asset is named "Zone 132 plants 18": the zone by its name (the game's own list)
                local label = row.label:gsub('^Zone (%d+)', function (n)
                    local ok, name = false, nil
                    if vana.ashita ~= nil and vana.ashita.string ~= nil then
                        ok, name = pcall(vana.ashita.string, 'zones.names', tonumber(n))
                    end
                    return ok and type(name) == 'string' and name ~= '' and name or ('Zone ' .. n)
                end)
                after.label, after.asset, after.tip, after.needs_dx = label, row, row.tip, row.needs_dx or after.needs_dx
                merged[#merged + 1] = after
                i = i + 2
            else
                merged[#merged + 1] = row
                i = i + 1
            end
        end
        rows = merged
        -- the panels shown on another page (a heading and its rows to the next heading): the Experimental page's, and
        -- Mass Grass on Game Options (MOVED_PANELS)
        local kept, chunks, chunk = {}, {}, nil
        for _, row in ipairs(rows) do
            if row.kind == 'header' then
                local to = MOVED_PANELS[row.text]
                chunk = to ~= nil and { page = to[1], order = to[2] } or nil
                if chunk ~= nil then
                    chunks[#chunks + 1] = chunk
                end
            end
            local into = chunk or kept
            into[#into + 1] = row
        end
        table.sort(chunks, function (a, b) return a.order < b.order end)
        local moved = { experimental = {}, mods = {} }
        for _, c in ipairs(chunks) do
            local into = moved[c.page]
            for _, row in ipairs(c) do
                -- a Graphics preset's, filed as the Experimental page's wherever it's shown (presets.keys, presets.load)
                row.preset_page = 'experimental'
                if row.asset ~= nil then
                    row.asset.preset_page = 'experimental' -- (a library asset's switch: with_assets)
                end
                into[#into + 1] = row
            end
        end
        st.rows.graphics, st.rows.experimental, st.rows.graphics_to_mods = kept, moved.experimental, moved.mods
        return page.virtual and moved.experimental or kept
    end
    if page.id == 'options' then
        -- the sections shown on the Mods page (MOVED_OPTIONS): a heading and its rows to the next, out of this page's; a
        -- preset's Game Options still (row.preset_page, as the Graphics panels' are filed as its GFX)
        local kept, moved, into = {}, {}, nil
        for _, row in ipairs(rows) do
            if row.kind == 'header' then
                into = MOVED_OPTIONS[row.text] and moved or nil
            end
            local list = into or kept
            list[#list + 1] = row
        end
        for _, row in ipairs(moved) do
            row.preset_page = 'options'
        end
        rows = kept
        st.rows.options_to_mods = moved
    end
    if page.id == 'client' then
        -- the window's scale ([vana] scale), under VanaCore's Info: after its Version (the big row), else first
        for i, row in ipairs(rows) do
            if row.kind == 'subheader' and row.text == 'Info' then
                local at = rows[i + 1] ~= nil and rows[i + 1].big and i + 2 or i + 1
                table.insert(rows, at, { kind = 'scale', label = 'Window scale', tip = M.TIPS.rows['vana.scale'] })
                break
            end
        end
    end
    st.rows[page.id] = rows
    return rows
end

-- A page's sections: a header row starts one (its rows until the next); rows before any header make a section with no
-- heading. A subheader stays a row of its section (drawn as a sub-heading that greys the rows after it by its switch).
local function sections_of(page, rows)
    local sections, current = {}, nil
    for _, row in ipairs(rows) do
        if row.kind == 'header' then
            local title = page.virtual and (row.text:gsub(' %([Ee]xperimental%)$', '')) or row.text
            current = { head = row, title = title, rows = {}, key = page.tab.name .. '/' .. row.text }
            sections[#sections + 1] = current
        else
            if current == nil then
                current = { head = nil, title = nil, rows = {}, key = page.tab.name .. '/' }
                sections[#sections + 1] = current
            end
            current.rows[#current.rows + 1] = row
        end
    end
    return sections
end

-- A page's sub-tabs: its sections with a heading, when it has two or more (the list shows them under the page, and the
-- page only the one picked). Returns them and the one picked (the first if none is, or the one picked has gone).
local ADDONS_ALL = { title = 'List', all = true } -- (the addons' list; each addon after it in italics)
M.ADDONS_PRESETS = { title = 'Presets', all = true } -- (after List: the addon presets, addonpresets.lua)
local addons_layout = { at = -1, rows = {} } -- Layout's rows for the list while List is shown, built twice a second

-- The Addons page's: List, Presets, then each addon with a window on Layout, named without its kind ("partyfinder"), even one.
-- List is picked on List; an addon clicked shows Layout at it; on Layout, none picked shows every addon's windows.
local function addons_subtabs(page)
    local on_layout = M.layout.page == 'layout'
    local rows = addons_layout.rows
    if on_layout then
        rows = page_rows(page)
    elseif clock() - addons_layout.at >= 0.5 then
        addons_layout.at = clock()
        local ok, built = pcall(M.layout.rows)
        addons_layout.rows = ok and built or {}
        rows = addons_layout.rows
    end
    local subs = { ADDONS_ALL, M.ADDONS_PRESETS }
    for _, sec in ipairs(sections_of(page, rows)) do
        local windows = false
        for _, row in ipairs(sec.rows) do
            windows = windows or row.kind == 'layout'
        end
        if sec.head ~= nil and windows then
            sec.nav = (sec.title:gsub(' %([^()]*%)$', ''))
            subs[#subs + 1] = sec
        end
    end
    if not on_layout then
        return subs, M.layout.page == 'presets' and M.ADDONS_PRESETS or ADDONS_ALL -- (List is picked on List)
    end
    for _, sec in ipairs(subs) do
        if sec ~= ADDONS_ALL and sec ~= M.ADDONS_PRESETS and sec.title == st.sub[page.id] then
            return subs, sec
        end
    end
    return subs, nil -- (Layout with every addon's windows)
end

-- the Presets page's two, in its list: drawn by `draw` (presets.draw_list and presets.draw_import), not sections of rows
local PRESET_SUBS = { { title = 'Presets', draw = 'draw_list' }, { title = 'Import', draw = 'draw_import' } }
-- Game Options' first, not a page: the HUD Manager window opened (hud.lua), this one hidden till it's closed
local HUD_OPEN_SUB = { title = 'HUD Manager', rows = {}, head = { nav_icon = 'open', nav_color = P.hud },
                       tip = "Every game window's box, to move it, and its settings (/hud)", run = function () M.hud.open_manager() end }

-- Game Options' and Graphics' sub-tabs in the list: those with an icon (Settings, True Font; Toggles, Display) as they come,
-- then each of these sets in its order, then the rest by name, a line between them (nav_line: sub_rows draws it over the
-- sub-tab)
local SUB_SETS = {
    options = { { 'Windows', 'Chat', 'Menus', 'Buttons', 'Party / Alliance', 'Inventory' } },
    graphics = { { 'DLSS / FSR', 'Shadows', 'Lighting', 'Ambient Occlusion', 'Reflections', 'Bounce Lighting' },
                 { 'Draw distance', 'Depth of Field', 'Height Fog', 'God Rays' } },
}

local function subtabs_of(page)
    if page.id == 'presets' and st.search[1] == '' then
        return PRESET_SUBS, st.sub.presets == 'Import' and PRESET_SUBS[2] or PRESET_SUBS[1]
    end
    -- (Pivot's Overlays and Available are one page, no sub-tabs)
    if page.tab == nil or page.id == 'pivot' or st.search[1] ~= '' then
        return nil, nil
    end
    if page.id == 'addons' then
        return addons_subtabs(page)
    end
    local subs = {}
    for _, sec in ipairs(sections_of(page, page_rows(page))) do
        if sec.head ~= nil and not sec.head.element then -- (the HUD's game windows: the HUD Manager's)
            subs[#subs + 1] = sec
        end
    end
    if #subs < 2 and page.id ~= 'hud' then
        return nil, nil
    end
    local sets = SUB_SETS[page.id]
    if sets ~= nil then
        -- each sub-tab's set (0 with an icon, then the sets, then the rest), its place in it (the rest: its name) and where
        -- it came
        local order = {}
        for at, sec in ipairs(subs) do
            local set, place = sec.head.nav_icon ~= nil and 0 or #sets + 1, 0
            if set ~= 0 then
                for n, titles in ipairs(sets) do
                    for i, title in ipairs(titles) do
                        if (sec.nav or sec.title):lower() == title:lower() then
                            set, place = n, i
                        end
                    end
                end
            end
            order[sec] = { set, place, set > #sets and (sec.nav or sec.title):lower() or '', at }
        end
        table.sort(subs, function (a, b)
            local x, y = order[a], order[b]
            for i = 1, 4 do
                if x[i] ~= y[i] then
                    return x[i] < y[i]
                end
            end
            return false
        end)
        for at = 2, #subs do
            subs[at].nav_line = order[subs[at]][1] ~= order[subs[at - 1]][1] or nil
        end
    end
    if page.id == 'mods' then -- (DAT Mods, first when it's there, has a line under it)
        for at, sec in ipairs(subs) do
            sec.nav_line = at == 2 and subs[1].title == 'DAT Mods' or nil
        end
    end
    local first = subs[1] -- (shown when none is picked: Graphics' first section, not Toggles)
    if page.id == 'graphics' and first.title == 'Toggles' and subs[2] ~= nil then
        first = subs[2]
    end
    if page.id == 'options' then
        table.insert(subs, 1, HUD_OPEN_SUB) -- (first in Game Options' list, in yellow: opens the HUD Manager)
    end
    for _, sec in ipairs(subs) do
        if sec.title == st.sub[page.id] then
            return subs, sec
        end
    end
    return subs, first
end

-- the tooltip of a row: its own, else TIPS.rows by its key
local function tip_of(row)
    if row.hides ~= nil then -- a Hide switch an addon holds on (data.lua's hides): who, and what it takes to bring the window back
        local by = M.hidden_by(row.hides)
        if by ~= nil then
            return 'Hidden by ' .. by .. '. It is shown again when that addon unhides it or is unloaded.'
        end
    end
    local text = row.tip
    if type(text) == 'function' then
        local ok, value = pcall(text)
        text = ok and value or nil
    end
    if text == nil and row.section ~= nil and row.key ~= nil then
        text = M.TIPS.rows[row.section .. '.' .. row.key]
    end
    return text
end

-- a live value (an info or status row's function), read again twice a second
local function live_value(row)
    local entry = st.live[row]
    local now = clock()
    if entry == nil or now - entry.at >= 0.5 then
        local ok, value, aside, mine = pcall(row.value)
        entry = { text = ok and tostring(value) or '?', aside = ok and aside ~= nil and tostring(aside) or nil, mine = ok and mine or false, at = now }
        st.live[row] = entry
    end
    return entry
end

-------------------------------------------------------------------------------
-- Folded sections (config\addons\vana\settings.lua)
-------------------------------------------------------------------------------

local SETTINGS_DIR = vana.paths.install .. '\\config\\addons\\vana'
local SETTINGS = SETTINGS_DIR .. '\\settings.lua'

local function load_settings()
    local chunk = loadfile(SETTINGS)
    if chunk == nil then
        return
    end
    setfenv(chunk, {})
    local ok, saved = pcall(chunk)
    if ok and type(saved) == 'table' and saved.sidebar == false then
        st.sidebar = false
    end
    if ok and type(saved) == 'table' and type(saved.size) == 'table' and tonumber(saved.size[1]) and tonumber(saved.size[2]) then
        st.size = { tonumber(saved.size[1]), tonumber(saved.size[2]) }
    end
    if ok and type(saved) == 'table' and type(saved.nav) == 'table' then
        for id, on in pairs(saved.nav) do
            if type(id) == 'string' and type(on) == 'boolean' then
                st.navopen[id] = on
            end
        end
    end
    if ok and type(saved) == 'table' and type(saved.sub) == 'table' then
        -- each page opens at the sub-tab it was last on, but Client: always at its VanaCore (its first) at a game's start
        for id, title in pairs(saved.sub) do
            if type(id) == 'string' and type(title) == 'string' and id ~= 'client' then
                st.sub[id] = title
            end
        end
    end
    if ok and type(saved) == 'table' and type(saved.tabs) == 'table' then
        for id, index in pairs(saved.tabs) do
            if type(id) == 'string' and type(index) == 'number' then
                st.tabs[id] = index
            end
        end
    end
    if ok and type(saved) == 'table' and type(saved.groups) == 'table' then
        for id, shown in pairs(saved.groups) do
            if type(id) == 'string' and shown == true then
                st.groups[id] = true
            end
        end
    end
end

local function save_settings()
    vana.fs.create_dir(SETTINGS_DIR)
    local f = io.open(SETTINGS, 'w')
    if not f then
        return
    end
    f:write("-- The /vana window's settings (written by it)\nreturn {\n")
    if not st.sidebar then
        f:write('    -- the list of pages hidden\n    sidebar = false,\n')
    end
    if st.size ~= nil then
        f:write(string.format("    -- the window's size, dragged at its resize corner (at 100%%)\n    size = { %d, %d },\n", st.size[1], st.size[2]))
    end
    local nav = {}
    for id in pairs(st.navopen) do
        nav[#nav + 1] = id
    end
    if #nav > 0 then
        table.sort(nav)
        f:write("    -- each page's sub-tabs open (true) or shut (false) in the list\n    nav = {\n")
        for _, id in ipairs(nav) do
            f:write(string.format('        [%q] = %s,\n', id, tostring(st.navopen[id])))
        end
        f:write('    },\n')
    end
    local ids = {}
    for id in pairs(st.sub) do
        ids[#ids + 1] = id
    end
    if #ids > 0 then
        table.sort(ids)
        f:write("    -- each page's sub-tab shown: page = 'heading'\n    sub = {\n")
        for _, id in ipairs(ids) do
            f:write(string.format('        [%q] = %q,\n', id, st.sub[id]))
        end
        f:write('    },\n')
    end
    local bars = {}
    for id in pairs(st.tabs) do
        bars[#bars + 1] = id
    end
    if #bars > 0 then
        table.sort(bars)
        f:write("    -- each tab bar's tab picked: bar = number\n    tabs = {\n")
        for _, id in ipairs(bars) do
            f:write(string.format('        [%q] = %d,\n', id, st.tabs[id]))
        end
        f:write('    },\n')
    end
    local shown = {}
    for id in pairs(st.groups) do
        shown[#shown + 1] = id
    end
    if #shown > 0 then
        table.sort(shown)
        f:write("    -- the groups shown by their button (Shadows' Advanced Settings)\n    groups = {\n")
        for _, id in ipairs(shown) do
            f:write(string.format('        [%q] = true,\n', id))
        end
        f:write('    },\n')
    end
    f:write('}\n')
    f:close()
end

-- A group hidden until its button shows it (Shadows' Advanced Settings: its heading's show_if reads st.groups, and
-- draw_section leaves a hidden group's box out): shown or hidden again, and kept. A field of M: data.lua's rows call it.
M.toggle_group = function (id)
    st.groups[id] = not st.groups[id] or nil
    save_settings()
end

-------------------------------------------------------------------------------
-- Quality presets: Low, Medium, High, Max over the Graphics settings that cost frames (not the resolution, DLSS or the
-- renderer), as vanacore.ini's text; '' is the default (the key unset). High is the defaults.
-------------------------------------------------------------------------------

local FX = M.FX
local QUALITY = {
    names = { 'Low', 'Medium', 'High', 'Max' },
    values = {
        [FX .. '.sun.enabled'] = { '0', '', '', '' },
        [FX .. '.sun_detail'] = { '1024', '2048', '', '8192' },
        [FX .. '.sun_distance'] = { '60', '80', '', '150' },
        [FX .. '.ao.enabled'] = { '0', '', '', '' },
        [FX .. '.ao_quality'] = { '0', '0', '', '4' }, -- (the default is Max, the 24 taps: Low and Medium keep the taps they had; 4 is 32, past Max: the box lights none)
        [FX .. '.sun_rings'] = { '', '', '', '0' },
        [FX .. '.fog.enabled'] = { '0', '', '', '' },
        [FX .. '.bloom.enabled'] = { '0', '', '', '' },
        [FX .. '.rays.enabled'] = { '0', '', '', '' },
        [FX .. '.elight.enabled'] = { '0', '', '', '' },
        [FX .. '.refl'] = { '', '', '', '0.5' },
        [FX .. '.refl_quality'] = { '', '', '', '3' },
        [FX .. '.filter'] = { '0', '', '', '' },
        [FX .. '.aniso'] = { '2', '8', '', '' },
        ['graphics.drawdistance'] = { '0y', '750y', '', '2000y' },
        ['graphics.drawdistance.objects'] = { '0y', '750y', '', '2000y' },
        ['graphics.drawdistance.mobs'] = { '1', '3', '', '8' },
        ['graphics.antialias'] = { '', '', '', 'fxaa' },
        ['graphics.glow.quality'] = { '0', '', '', '3' },
    },
}

-- a key's section and name: 'graphics.effects.sun_detail' is section graphics.effects, key sun_detail
local function split_key(full)
    local section, key = full:match('^(graphics%.effects)%.(.+)$')
    if section == nil then
        section, key = full:match('^([^.]+)%.(.+)$')
    end
    return section, key
end

-- the rows by 'section.key', from every page (for the presets' defaults and parsing)
local function rows_by_key()
    local map = {}
    for _, page in ipairs(PAGES) do
        for _, row in ipairs(page_rows(page)) do
            if row.section ~= nil and row.key ~= nil then
                map[row.section .. '.' .. row.key] = row
            end
        end
    end
    return map
end

-- a value as vanacore.ini's text, normalised through its row (so an unset key and one set to its default compare equal)
local function normal_text(row, text)
    if row == nil then
        return text or ''
    end
    -- read() goes through vana.config.get: for a moment, one that answers with `text` for this row's key
    local saved = vana.config.get
    local swapped = pcall(function ()
        vana.config.get = function (section, key)
            if section == row.section and key == row.key then
                return text
            end
            return saved(section, key)
        end
    end)
    local ok, got = pcall(M.read, row)
    if swapped then
        pcall(function () vana.config.get = saved end)
    end
    local value = ok and got or row.default
    return tostring(M.format_value(row, value))
end

local function quality_now()
    local rows = rows_by_key()
    for i = 1, #QUALITY.names do
        local all = true
        for full, levels in pairs(QUALITY.values) do
            local section, key = split_key(full)
            local now = vana.config.get(section, key)
            local want = levels[i]
            if key:match('%.enabled$') then
                -- an effect's switch: on unless 0
                if ((tonumber(now or '') or 1) ~= 0) ~= ((tonumber(want ~= '' and want or '') or 1) ~= 0) then
                    all = false
                end
            else
                local row = rows[full]
                if normal_text(row, now) ~= normal_text(row, want ~= '' and want or nil) then
                    all = false
                end
            end
            if not all then
                break
            end
        end
        if all then
            return i
        end
    end
    return nil
end

local function apply_quality(i)
    M.flush()
    local list = {}
    for full, levels in pairs(QUALITY.values) do
        local section, key = split_key(full)
        local value = levels[i]
        list[#list + 1] = { section, key, value ~= '' and value or nil }
    end
    if not M.set_all(list) then
        return false
    end
    vana.graphics.reload()
    M.rebuild()
    return true
end

-------------------------------------------------------------------------------
-- The user's presets: named sets of settings, one list, each holding the parts ticked when it was saved (asked 2026-12-18;
-- till then two lists, vanacore.presets.ini Graphics' and vanacore.hudpresets.ini the HUD's with Game Options'):
--   gfx      GFX           the Graphics page's settings and the Graphics tab's panels on Mods
--   options  Game Options  Game Options', Client's and Addons', and any other setting but presets.SKIP's
--   hud      HUD Layout    the HUD Manager's: the windows' places, scales and Hide switches, its grid
--   config   FFXI Config   what the game's own Config menu sets for the character (vana.game.options()), as
--                          ffxiconfig.<number>=<value>: the game's, not vanacore.ini's
-- In config\vanacore\presets.ini, shared by every character: a section each, parts=gfx,options,hud and saved=<when>, then
-- section.key=value for every setting of its parts, as vanacore.ini has it, a setting left at its default written out as
-- that default (so loading or importing one sets what it says, whatever the other install has); a setting no row can give
-- a default for (a colour picked or not) is left out when unset. The file is read again before each write, so two games
-- open at once don't undo each other's. With no such file the two old ones are taken in, and left as they were.
-- Which preset each part was loaded from is the account's: [vana] preset (gfx), options.preset and hud.preset.
-------------------------------------------------------------------------------

local presets = {
    FOLDER = vana.paths.install .. '\\config\\vanacore',
    FILE = vana.paths.install .. '\\config\\vanacore\\presets.ini',
    PARTS = {
        { id = 'gfx', label = 'GFX', key = 'preset', pages = { graphics = true, experimental = true },
          tip = 'Every Graphics setting, and Mass Grass, weather, water and the other graphics on Mods.\nNot the resolution, the window or the frame rate.' },
        { id = 'options', label = 'Game Options', key = 'options.preset', pages = { options = true },
          tip = 'Every other setting: the chat, menus, fonts, items, nameplates, damage numbers, camera, loading screen and the rest.\nNot your login, folders, controllers, Discord or window.' },
        { id = 'hud', label = 'HUD Layout', key = 'hud.preset', pages = { hud = true },
          tip = 'Where the game\'s windows are, their scale and which are hidden: what the HUD Manager sets.' },
        { id = 'config', label = 'FFXI Config', pages = {}, -- (no `key`: which one a character's is from isn't kept)
          tip = 'What the game\'s own Config menu sets for this character: text colours, windows, camera and the rest.\nNot the chat filters or your macros.' },
    },
    CONFIG = 'ffxiconfig.', -- a config setting's key: this and its number
    UI = { options = true, hud = true }, -- what a HUD preset was, and what the HUD Manager's list loads
    -- the old files: what each one's presets hold, and what goes after a name both files have
    OLD = { { file = 'vanacore.presets.ini', parts = { gfx = true } },
            { file = 'vanacore.hudpresets.ini', parts = { options = true, hud = true }, suffix = ' HUD' } },
    NONE = '*',    -- options.preset for none loaded (unset, it goes by hud.preset, from when the two were one)
    list = {},     -- { name, saved, parts = { gfx = true, ... }, values = { ['section.key'] = text } }
    fresh = false, -- the list has been read
    shown_at = -10, -- when the page last drew the list (read again as it comes up: another game may have saved one)
    loaded = {},   -- part id -> the preset it was loaded from (false: none), looked up once
    base = {},     -- part id -> { name, values }: the settings Auto save last saw, for the preset loaded
}
-- A preset holds every setting but these (until 2027-01-01 it held the ones listed for it, and what was forgotten in the list
-- was lost: the fonts' True Font switches, the text shadows', the camera, the damage numbers): the display's, the account's,
-- this PC's and install's, and what isn't a setting (the windows' places, logs, debug views). Patterns on 'section.key' in
-- lower case. Read as a preset loads too, so one from somebody else never sets them. A new setting that's none of a preset's
-- goes here; tools\luatest\presets_test.lua lists what's left out.
presets.SKIP = {
    -- the display: the resolutions, the window, the frame rate
    '^graphics%.renderer$', '^graphics%.background$', '^graphics%.resolution$', '^graphics%.aspect$', '^graphics%.vsync',
    '^graphics%.framegen%.fps%.', '^client%.fps%.max$', '^client%.fps%.cutscene$', '^client%.fps%.background$', '^ui%.aspect$', '^ui%.native$',
    '^ffxi%.mode$', '^ffxi%.resolution%.', '^ffxi%.renderer$', '^ffxi%.gamma$', '^ffxi%.lcd_3d$', '^window%.position', '^window%.last',
    '^window%.resizable$', '^window%.dpiaware$', '^vana%.scale$',
    -- the account, the server, other characters, the Discord profile
    '^server%.', '^characters%.', '^client%.autologin', '^client%.retail', '^discord%.', '^app%.', '^launcher%.', '^preboot', '^vana%.chars%.',
    'password', 'token', 'guid',
    -- this PC and install: folders, controllers, what it needs to run, what it loads at start
    '^client%.pol$', '^client%.ffxi$', '^pivot%.', '^pivot$', '^graphics%.dlss%.exe$', '^ffxi%.registry', '^ffxi%.gamepad%.', '^ffxi%.screenshot%.',
    '^ffxi%.ime_mode$', '^language%.', '^datmods%.', '^gamepads%.', '^input%.gamepad%.allow', '^input%.gamepad%.disable', '^input%.gamepad%.s', '^input%.%d+$', '^input%.keyboard%.hookthread$', '^input%.mouse%.unhook$',
    '^client%.dep$', '^client%.bootloader$', '^client%.priority$', '^client%.cpu%.', '^client%.timer%.', '^graphics%.dxvk%.', '^graphics%.d3d8%.',
    '^graphics%.d3d12%.', '^addons%.layout%.', '^addons%.own%.', '^addons%.boot', '^addons%.ashita%.', '^addons%.keybinds$', '^addons%.vanastore$',
    -- the developer's: consoles, logs, debug views; and what the windows remember
    '^mcp%.', '^logging%.', '^client%.ini%.', '^client%.attached$', '^client%.autoclose$', '^client%.console$', '^client%.defaults$', '^commands%.abtest$',
    '%.log$', '%.trace$', '%.debug$', '%.probe$', '^graphics%.damage%.preview$', '_view$', '^graphics%.drawlog', '^graphics%.profile$', '^graphics%.tex_debug$',
    '^graphics%.collision%.show$', '^graphics%.grass%.rings%.show$', '^graphics%.grass%.cover%.show$', '^camera%.distance$', '^freecam%.', '^layout%.',
    '^vana%.hud%.autosave$', '^vana%.tile%.', '^vana%.demo%.', '^vana%.daytime', '^vana%.preset$', '^vana%.options%.preset$', '^vana%.hud%.preset$',
}
presets.FULL = 'preset.full' -- among a preset's values: the parts (as parts=) it holds every setting of, one not set as ''
-- whether section.key is none of a preset's (`text`: its value, a full path never is)
local skip_known = {} -- 'section.key' -> whether a pattern has it, looked for once (Auto save asks for every setting)
function presets.skipped(full, text)
    local skip = skip_known[full]
    if skip == nil then
        skip = false
        for _, pattern in ipairs(presets.SKIP) do
            if full:lower():find(pattern) then
                skip = true
                break
            end
        end
        skip_known[full] = skip
    end
    return skip or text ~= nil and (text:find('^"?%a:[\\/]') or text:find('^"?\\\\')) ~= nil
end

-- the parts a preset holds in words: "GFX, Game Options and HUD Layout"
function presets.words(parts)
    local names = {}
    for _, part in ipairs(presets.PARTS) do
        if parts[part.id] then
            names[#names + 1] = part.label
        end
    end
    local last = table.remove(names)
    return #names > 0 and (table.concat(names, ', ') .. ' and ' .. last) or last or 'no'
end

-- 'gfx,options,hud' as a set (the ones there are), and back
function presets.parse_parts(text)
    local parts = {}
    for _, part in ipairs(presets.PARTS) do
        if (',' .. (text or ''):gsub('%s', '') .. ','):find(',' .. part.id .. ',', 1, true) then
            parts[part.id] = true
        end
    end
    return parts
end

function presets.parts_text(parts)
    local ids = {}
    for _, part in ipairs(presets.PARTS) do
        if parts[part.id] then
            ids[#ids + 1] = part.id
        end
    end
    return table.concat(ids, ',')
end

-- A preset's keys from before (2026-11-27) as they are now, as registry.cpp move_old_keys moves vanacore.ini's: the height
-- fog's fog_sun (0 to 2) is fog_sunlight (0 to 10: times 5), fog_g fog_glow (low, medium or high where it's one of theirs)
function M.old_preset_keys(values)
    local function glow(v)
        local n = tonumber(v)
        if n == nil then
            return v
        end
        return math.abs(n - 0.95) < 0.001 and 'low' or math.abs(n - 0.75) < 0.001 and 'medium'
            or math.abs(n - 0.6) < 0.001 and 'high' or v
    end
    local function times5(v)
        local n = tonumber(v)
        return n ~= nil and string.format('%g', n * 5) or v
    end
    for _, m in ipairs({ { 'fog_sun', 'fog_sunlight', times5 }, { 'fog_g', 'fog_glow', glow } }) do
        local old, new = 'graphics.effects.' .. m[1], 'graphics.effects.' .. m[2]
        if values[old] ~= nil then
            if values[new] == nil then
                values[new] = m[3](values[old])
            end
            values[old] = nil
        end
    end
    return values
end

-- a presets file's text as a list; `parts`: what its presets hold when they don't say (the old files')
function presets.parse(text, parts)
    local list, entry = {}, nil
    for raw in (text .. '\n'):gmatch('([^\n]*)\n') do
        local line = raw:gsub('\r$', '')
        local name = line:match('^%[(.-)%]%s*$')
        if name ~= nil then
            entry = { name = name, saved = '', parts = {}, values = {} }
            for id in pairs(parts or {}) do
                entry.parts[id] = true
            end
            list[#list + 1] = entry
        elseif entry ~= nil and not line:match('^%s*;') then
            local key, value = line:match('^([^=]-)%s*=%s*(.-)%s*$')
            if key == 'saved' then
                entry.saved = value
            elseif key == 'parts' then
                entry.parts = presets.parse_parts(value)
            elseif key ~= nil and key ~= '' then
                entry.values[key] = value
            end
        end
    end
    for _, e in ipairs(list) do
        M.old_preset_keys(e.values)
    end
    return list
end

-- The preset of a name (in any case). With `part`, one that holds it: a HUD preset whose name a Graphics one had too got
-- " HUD" after it as the two files became one, and its old name still finds it (the account's hud.preset, a boot.txt line).
function presets.find(name, part)
    local function named(want)
        for _, e in ipairs(presets.list) do
            if e.name:lower() == want and (part == nil or e.parts[part]) then
                return e
            end
        end
        return nil
    end
    name = (name or ''):lower()
    return named(name) or (part ~= nil and part ~= 'gfx' and named(name .. presets.OLD[2].suffix:lower())) or nil
end

-- the list into the file, whole or not at all
function presets.write()
    local out = { '; VanaCore presets, saved by the /vana window: a section each, what it holds (parts), then every setting as vanacore.ini has it (defaults too).' }
    for _, entry in ipairs(presets.list) do
        out[#out + 1] = '\n[' .. entry.name .. ']'
        out[#out + 1] = 'parts=' .. presets.parts_text(entry.parts)
        out[#out + 1] = 'saved=' .. entry.saved
        local keys = {}
        for key in pairs(entry.values) do
            keys[#keys + 1] = key
        end
        table.sort(keys)
        for _, key in ipairs(keys) do
            out[#out + 1] = key .. '=' .. entry.values[key]
        end
    end
    vana.fs.create_dir(presets.FOLDER)
    if not vana.fs.write(presets.FILE, table.concat(out, '\n') .. '\n') then
        print('VanaCore: couldn\'t save the presets (' .. presets.FILE .. ').')
        return false
    end
    return true
end

-- The list read from the file (the old two, when there's none yet). False when the file is there and can't be read: the
-- list stays as it was, and nothing may be written over the file.
function presets.read()
    local function text_of(path)
        local file = io.open(path, 'rb')
        if file == nil then
            return nil
        end
        local text = file:read('*a')
        file:close()
        return text
    end
    local text = text_of(presets.FILE)
    if text == nil and vana.fs.exists(presets.FILE) then
        return false
    end
    presets.fresh, presets.loaded = true, {}
    if text ~= nil then
        presets.list = presets.parse(text)
        presets.sort()
        return true
    end
    presets.list = {}
    for _, old in ipairs(presets.OLD) do
        for _, entry in ipairs(presets.parse(text_of(vana.paths.install .. '\\' .. old.file) or '', old.parts)) do
            local name, n = entry.name, 1
            while presets.find(entry.name) ~= nil do
                entry.name = name .. (old.suffix or '') .. (n > 1 and ' ' .. n or '')
                n = n + 1
            end
            presets.list[#presets.list + 1] = entry
        end
    end
    presets.sort()
    if #presets.list > 0 then
        presets.write()
    end
    return true
end

function presets.ready()
    if not presets.fresh then
        presets.read()
    end
end

-- the newest saved first (asked 2026-12-18), those saved in the same minute as they were in the list
function presets.sort()
    local place = {}
    for i, entry in ipairs(presets.list) do
        place[entry] = i
    end
    table.sort(presets.list, function (a, b)
        if a.saved ~= b.saved then
            return a.saved > b.saved -- ('2026-12-18 13:44')
        end
        return place[a] < place[b]
    end)
end

-- the list read again, changed by `change` and written; false when it couldn't be
function presets.edit(change)
    presets.checking = nil -- (Auto save's look at the settings, under way: started again by the next change)
    if not presets.read() then
        print('VanaCore: couldn\'t read the presets (' .. presets.FILE .. '): nothing was saved.')
        return false
    end
    change(presets.list)
    presets.sort()
    presets.loaded = {}
    return presets.write()
end

-- the name of the preset a part was last loaded from, or false (none, or it's deleted or no longer holds that part)
function presets.current(id)
    if id == 'config' then
        return false
    end
    local now = presets.loaded[id]
    if now == nil then
        presets.ready()
        local key = id == 'gfx' and 'preset' or id .. '.preset'
        local name = vana.config.get('vana', key)
        if id == 'options' and (name == nil or name == '') then
            name = vana.config.get('vana', 'hud.preset')
        end
        local entry = name ~= nil and name ~= '' and presets.find(name, id) or nil
        now = entry ~= nil and entry.name or false
        presets.loaded[id] = now
    end
    return now
end

-- `parts` are now from the preset `name` (nil: from none). `list`: the settings to write with it (M.set_all), all at once,
-- so what reads them again does it once. False when they couldn't be written: the parts are still from the preset they were
-- from (Auto save would write the settings there are over the new one).
function presets.set_current(parts, name, list)
    list = list or {}
    if parts.hud and not parts.options then -- (an options.preset not set goes by hud.preset: kept as it is)
        list[#list + 1] = { 'vana', 'options.preset', presets.current('options') or presets.NONE }
    end
    for _, part in ipairs(presets.PARTS) do
        if parts[part.id] and part.key ~= nil then
            list[#list + 1] = { 'vana', part.key, name or (part.id == 'options' and presets.NONE or nil) }
        end
    end
    if not M.set_all(list) then
        return false
    end
    for _, part in ipairs(presets.PARTS) do
        if parts[part.id] and part.key ~= nil then
            presets.loaded[part.id] = name or false
            presets.base[part.id] = nil
        end
    end
    return true
end

-- said when a preset, Vanilla UI or a graphics quality couldn't be written: nothing changed
function presets.not_loaded(what)
    print('VanaCore: ' .. what .. " wasn't loaded: the settings file is in use. Try again.")
end

-- a preset's name: letters, digits, spaces, - and _ (it names the file an export writes)
local function clean_name(name)
    name = name:gsub('[^%w _%-]', '')
    name = name:gsub('^%s+', '')
    name = name:gsub('%s+$', '')
    return name
end

-- `rows` with the switch row of each asset row beside it (merged into one on the page)
local function with_assets(rows)
    local out = {}
    for _, row in ipairs(rows) do
        out[#out + 1] = row
        if row.asset ~= nil then
            out[#out + 1] = row.asset
        end
    end
    return out
end

-- The settings on a row that it has beside its own section.key and its parts: a font line's True Font switch and its Text
-- Shadow (row.shadow: its sliders and switch), Buttons' Enable, the player's own menu buttons. Each { section, key }: a
-- switch's own, or the `saved` of what has none (data.lua)
local function beside(row)
    local out = {}
    local function add(section, key)
        if section ~= nil and key ~= nil then
            out[#out + 1] = { section, key }
        end
    end
    for _, item in ipairs({ row, row.switch or {}, row.toggle or {}, row.shadow and row.shadow.toggle or {} }) do
        if item.saved ~= nil then
            add(item.saved[1], item.saved[2])
        end
    end
    if row.switch ~= nil then
        add(row.switch.section, row.switch.key)
    end
    for _, part in ipairs(row.shadow and row.shadow.parts or {}) do
        add(part.section, part.key)
    end
    return out
end

-- Every setting the settings file has, { section, key } (a UTF-16 one too), for those no page shows. The file is the game's own
-- copy written out within seconds; the values are read from the game.
function presets.in_file()
    local info = vana.config.info ~= nil and vana.config.info() or nil
    local file = info ~= nil and info.file ~= nil and io.open(info.file, 'rb') or nil
    if file == nil then
        return {}
    end
    local text = file:read('*a')
    file:close()
    if text:sub(1, 2) == '\255\254' then
        text = text:sub(3):gsub('(.)%z', '%1')
    end
    local out, section = {}, nil
    for line in text:gmatch('[^\r\n]+') do
        local name = line:match('^%s*%[(.-)%]')
        local key = line:match('^%s*([%w_%-%.]+)%s*=')
        if name ~= nil then
            section = name:match('^[%w_%-%.]+$')
        elseif section ~= nil and key ~= nil then
            out[#out + 1] = { section, key }
        end
    end
    return out
end
-- 'section.key' back to its two; nil where it isn't one a preset names
function presets.split(full)
    local key = full:sub(#'graphics.' + 1):lower()
    if key == 'effects.grab' or key == 'effects.aftersky' then -- ([graphics]'s own, not [graphics.effects]')
        return 'graphics', key
    end
    return split_key(full)
end

-- The settings of `parts`, all but presets.SKIP's: every row's of their pages that resets, what's beside it, and (Game
-- Options) the Client and Addons pages'; then those in the settings file no page shows (`loose`), a [graphics] one GFX's, any
-- other Game Options'. A Graphics panel shown on another page (Mods' Mass Grass) is the page its row.preset_page names.
-- `new`: one presets didn't hold until 2027-01-01, which a preset from before leaves alone.
-- `copy`: Client > Characters' copies' instead, without the Client page, Graphics > Display, Game Options > Settings and `loose`.
function presets.keys(parts, copy)
    local homes = {} -- page id -> the part's, for the parts asked for
    for _, part in ipairs(presets.PARTS) do
        for id in pairs(parts[part.id] and part.pages or {}) do
            homes[id] = part
        end
    end
    if parts.options and not copy then
        homes.client, homes.addons = homes.options, homes.options
    end
    local keys, seen, others = {}, {}, {}
    local function add(into, k)
        local full = (k.section .. '.' .. k.key):lower()
        if not seen[full] and not presets.skipped(full) then
            seen[full] = true
            into[#into + 1] = k
            if k.effect then
                seen[full .. '.enabled'] = true
            end
        end
    end
    for _, page in ipairs(PAGES) do
        if homes[page.id] or PANEL_HOSTS[page.id] or (not copy and (page.id == 'hud' or page.id == 'graphics' or page.id == 'options')) then
            for _, whole in ipairs(with_assets(page_rows(page))) do
                local home = whole.preset_page or page.id
                local part = homes[home]
                local into = part ~= nil and keys or others -- (another part's: known, so not `loose`)
                if not (copy and (part == nil or whole.no_preset)) then
                    local new = whole.no_preset or home == 'client' or home == 'addons' or (whole.old_tab ~= nil and whole.old_tab == 'Options')
                    for _, row in ipairs(whole.parts or { whole }) do -- (a chat window's place: its sliders and switch)
                        if M.resettable(row) and row.section ~= 'layout' and row.section ~= 'gamepads' then
                            add(into, { section = row.section, key = row.key, effect = row.effect, row = row, page = home, new = new })
                        end
                    end
                    for _, one in ipairs(beside(whole)) do
                        add(into, { section = one[1], key = one[2], row = {}, page = home, new = true })
                    end
                end
            end
        end
    end
    if not copy and (parts.options or parts.gfx) then
        for _, one in ipairs(presets.in_file()) do
            local full = one[1] .. '.' .. one[2]
            local section, key = presets.split(full)
            local gfx = one[1]:lower():find('^graphics') ~= nil
            if section ~= nil and section:lower() == one[1]:lower() and key:lower() == one[2]:lower() and one[1]:lower() ~= 'vana'
               and parts[gfx and 'gfx' or 'options'] then
                add(keys, { section = section, key = key, row = {}, page = gfx and 'graphics' or 'options', new = true, loose = true })
            end
        end
    end
    return keys
end

-- Client > Characters' copies (copy.lua): the settings each sends. 'graphics': a preset's GFX (the Graphics and
-- Experimental pages, Mass Grass) and Graphics > Display's renderer, background resolution, frame rate and picture rows (not the
-- window's mode, resolution or place: the Alt's own). 'options': a preset's Game Options and HUD Layout and the rest of Game
-- Options (the world, camera, trusts, zone lines and damage numbers rows a preset leaves out). With each, the loaded
-- presets' names. { { section, key, restart } }, an effect's switch (<key>.enabled) after its strength.
presets.COPY_EXTRA = {
    graphics = { { 'graphics', 'renderer', true }, { 'graphics', 'background', true }, { 'client', 'fps.max' },
                 { 'client', 'fps.cutscene' }, { 'client', 'cutscene.speed' }, { 'client', 'fps.background' }, { 'graphics', 'vsync' }, { 'graphics', 'vsync.cutscene' },
                 { 'graphics', 'antialias' }, { 'graphics', 'aspect' }, { 'vana', 'preset' } },
    options = { { 'vana', 'hud.preset' }, { 'vana', 'options.preset' } },
}
function M.copy_keys(kind)
    local keys = presets.keys(kind == 'graphics' and { gfx = true } or presets.UI, true)
    local out, seen = {}, {}
    local function add(section, key, restart)
        local full = section .. '.' .. key
        if not seen[full] then
            seen[full] = true
            out[#out + 1] = { section = section, key = key, restart = restart == true }
        end
    end
    for _, k in ipairs(keys) do
        add(k.section, k.key, k.row ~= nil and k.row.restart)
        if k.effect then
            add(k.section, k.key .. '.enabled')
        end
    end
    for _, k in ipairs(presets.COPY_EXTRA[kind] or {}) do
        add(k[1], k[2], k[3])
    end
    return out
end

-- the loaded presets' names read again (a copy from the Main changed them), and the list with them
function M.presets_reread()
    presets.fresh, presets.loaded, presets.base = false, {}, {}
end

-- what a setting left unset runs with, as vanacore.ini's text; nil where its row can't say (kept elsewhere than the ini,
-- or a colour: unset is "none picked" there, which its default colour isn't)
local function default_text(row)
    if row ~= nil and row.kept_default ~= nil then
        return row.kept_default
    end
    if row == nil or row.get ~= nil or row.default == nil or row.kind == 'colour' then
        return nil
    end
    local ok, text = pcall(M.format_value, row, row.default)
    if ok and text ~= nil and text ~= '' then
        return tostring(text)
    end
    return nil
end

-- the settings `parts` hold, as they are now: every one, a setting left unset as its default, or as '' where its row can't
-- say one (a colour, a switch that follows another: loaded, it's unset again); and the list of their keys ('section.key').
-- `pause`: called after every 200 of them (Auto save's: the rest at the next frame)
function presets.values(parts, pause)
    local values, keys = {}, {}
    for i, k in ipairs(presets.keys(parts)) do
        if pause ~= nil and i % 200 == 0 then
            pause()
        end
        local full = k.section .. '.' .. k.key
        local text = vana.config.get(k.section, k.key)
        if text == nil or text == '' then
            text = default_text(k.row)
        end
        if presets.skipped(full, text) then -- (a file or folder of this PC's)
            text = nil
        else
            keys[#keys + 1] = full
            -- (Big Weapons only while it's on)
            if full ~= 'client.bigweapons' or text == '1' then
                values[full] = text or ''
            end
        end
        if k.effect then
            local on = vana.config.get(k.section, k.key .. '.enabled')
            if on == nil or on == '' then
                on = '1' -- an effect's switch is on unless it says 0
            end
            keys[#keys + 1] = full .. '.enabled'
            values[full .. '.enabled'] = on
        end
    end
    return values, keys
end

-- the game's own Config settings now, by number, or nil (no character in, or a VanaCore without them)
function presets.config_now()
    return vana.game.options ~= nil and vana.game.options() or nil
end

-- A preset's Config settings set in the game, once a character is in (presets.config_tick: a boot script's /vana preset
-- comes before). One that holds another set of them than this game has is from another version of the game, where a number can
-- mean something else: left alone.
function presets.load_config(entry)
    local options, n = {}, 0
    for full, text in pairs(entry.values) do
        local number = full:match('^ffxiconfig%.(%d+)$')
        if number ~= nil and tonumber(text) ~= nil then
            options[tonumber(number)] = tonumber(text)
            n = n + 1
        end
    end
    presets.config_wanted = n > 0 and { options = options, at = clock() + 1 } or nil
end

function presets.config_tick()
    local wanted = presets.config_wanted
    if wanted == nil or clock() < wanted.at then
        return
    end
    wanted.at = clock() + 1
    local now = presets.config_now()
    if now == nil then
        if vana.game.options == nil then
            presets.config_wanted = nil
        end
        return
    end
    presets.config_wanted = nil
    for number in pairs(now) do
        if wanted.options[number] == nil then
            print('VanaCore: the FFXI Config settings in that preset are from another version of the game: left as they were.')
            return
        end
    end
    vana.game.set_options(wanted.options)
end

-- The settings as they are now saved as `name`, `parts` of them (one of that name is replaced). Returns whether it was.
function presets.save(name, parts)
    name = clean_name(name)
    if name == '' or next(parts) == nil then
        return false
    end
    M.flush()
    local entry = { name = name, saved = os.date('%Y-%m-%d %H:%M'), parts = {}, values = (presets.values(parts)) }
    entry.values[presets.FULL] = presets.parts_text(parts)
    for id in pairs(parts) do
        entry.parts[id] = true
    end
    if parts.config then
        presets.ready()
        local now, old = presets.config_now(), presets.find(name)
        for number, value in pairs(now or {}) do
            entry.values[presets.CONFIG .. number] = string.format('%d', value)
        end
        for full, text in pairs(now == nil and old ~= nil and old.values or {}) do -- (updated with no character in: kept)
            if full:sub(1, #presets.CONFIG) == presets.CONFIG then
                entry.values[full] = text
            end
        end
        if now == nil and (old == nil or not old.parts.config) then
            entry.parts.config = nil
        end
    end
    if next(entry.parts) == nil or not presets.put(entry) then
        return false
    end
    st.flash = { name = entry.name, what = 'saved', at = clock() }
    return true
end

-- `entry` into the file, for the one of its name (whose spelling it keeps)
function presets.put(entry)
    local ok = presets.edit(function (list)
        for i, e in ipairs(list) do
            if e.name:lower() == entry.name:lower() then
                entry.name = e.name
                table.remove(list, i)
                break
            end
        end
        table.insert(list, 1, entry)
    end)
    for id, base in pairs(presets.base) do
        if base.name == entry.name then
            presets.base[id] = nil -- (Auto save goes on from what it holds now)
        end
    end
    return ok
end

-- A preset's settings written (`only`: just these of its parts): every one it names, but presets.SKIP's. One it doesn't name
-- stays as it is: it came after the preset was saved, or presets didn't hold it then. But for a preset from before 2027-01-01
-- (no presets.FULL), which left out a setting of its parts that was unset and had no default to say (a colour): that one is
-- unset. False, and said, when they couldn't be written: nothing changed.
function presets.load(entry, only)
    M.flush()
    local parts = {}
    for id in pairs(entry.parts) do
        parts[id] = (only == nil or only[id]) and true or nil
    end
    local full_parts = presets.parse_parts(entry.values[presets.FULL])
    local keys = presets.keys(parts)
    local has_experimental = false
    for _, k in ipairs(keys) do
        local full = k.section .. '.' .. k.key
        if k.page == 'experimental' and (entry.values[full] ~= nil or entry.values[full .. '.enabled'] ~= nil) then
            has_experimental = true
            break
        end
    end
    local part_of = {} -- page id -> its part's id
    for _, part in ipairs(presets.PARTS) do
        for id in pairs(part.pages) do
            part_of[id] = part.id
        end
    end
    local list, known = {}, {}
    local function put(section, key, text)
        if text ~= nil and not text:find('%c') and not presets.skipped(section .. '.' .. key, text) then
            list[#list + 1] = { section, key, text ~= '' and text or nil }
        end
    end
    for _, k in ipairs(keys) do
        local full = k.section .. '.' .. k.key
        local text = entry.values[full]
        known[full:lower()] = true
        if text == nil and not k.new and not full_parts[part_of[k.page] or 'options'] and not k.row.preset_optional
           and (k.page ~= 'experimental' or has_experimental) and default_text(k.row) == nil then
            text = ''
        end
        put(k.section, k.key, text)
        if k.effect then
            known[full:lower() .. '.enabled'] = true
            put(k.section, k.key .. '.enabled', entry.values[full .. '.enabled'])
        end
    end
    -- those it names that no page shows and this settings file hasn't yet
    for _, k in ipairs(not (parts.gfx and parts.options and parts.hud) and presets.keys({ gfx = true, options = true, hud = true }) or {}) do
        known[(k.section .. '.' .. k.key):lower()] = true
    end
    for full, text in pairs(entry.values) do
        local section, key = presets.split(full)
        local low = full:lower()
        if section ~= nil and not known[low] and not low:find('^vana%.') and not low:find('^ffxiconfig%.') and not low:find('^preset%.')
           and parts[low:find('^graphics%.') and 'gfx' or 'options'] then
            put(section, key, text)
        end
    end
    if not presets.set_current(parts, entry.name, list) then
        presets.not_loaded('preset "' .. entry.name .. '"')
        return false
    end
    if parts.config then
        presets.load_config(entry)
    end
    vana.graphics.reload()
    M.rebuild()
    st.imported = nil
    st.flash = { name = entry.name, what = 'loaded', at = clock() }
    return true
end

-- Auto save ([vana] hud.autosave): the presets HUD Layout and Game Options were loaded from take what changed here since
-- the last look (hud.autosave says when). Only what changed is written: another game's changes to the same preset stay.
function presets.autosave(pause)
    local changed, any = {}, false -- preset name -> { ['section.key'] = text or false }
    local seen = {}
    for id in pairs(presets.UI) do
        local name = presets.current(id)
        local entry = name and presets.find(name, id) or nil
        if entry ~= nil then
            local base = presets.base[id]
            local was = base ~= nil and base.name == name and base.values or entry.values
            local values, keys = presets.values({ [id] = true }, pause)
            for _, full in ipairs(keys) do
                if values[full] ~= was[full] then
                    changed[name] = changed[name] or {}
                    changed[name][full] = values[full] or false
                    any = true
                end
            end
            seen[id] = { name = name, values = values }
        end
    end
    if any and not presets.edit(function ()
        for name, keys in pairs(changed) do
            local entry = presets.find(name)
            if entry ~= nil then
                for full, text in pairs(keys) do
                    entry.values[full] = text or nil
                end
                local full_parts = presets.parse_parts(entry.values[presets.FULL]) -- (every setting of these was looked at)
                for id, now in pairs(seen) do
                    full_parts[id] = now.name == name or full_parts[id]
                end
                entry.values[presets.FULL] = presets.parts_text(full_parts)
                entry.saved = os.date('%Y-%m-%d %H:%M')
            end
        end
    end) then
        return -- (not saved: looked at again at the next change)
    end
    for id, base in pairs(seen) do
        presets.base[id] = base
    end
end

-- Vanilla UI (the Presets page's button): every Game Options and HUD Layout setting a preset holds back to its default, the
-- game's own look: the HUD Manager's windows' places, sizes, frames, Hide and Solid buttons switches, and Game Options'
-- interface (the windows' and buttons' looks, True Font, chat, menus, items, nameplates...); but the HUD Manager's own
-- ([vana]: the grid, snap, anchors) and the title screen's switches (row.preset_optional). Until 2026-11-06 only the places, a
-- few sizes and the Hide switches, so a flat button style or a hidden frame stayed. No preset is loaded for them after, so Auto save leaves the one that was as it is.
-- True Font off too: each area's switch at the end of its font line ([client] menu.font, buttons.font, chat.font... sharp or
-- game) taken out, which is off (the game's letters; chatfont.cpp read_want), on both pages, Options' rows too. A line's own
-- reset and a preset leave a switch alone, so Vanilla UI kept True Font on (2026-11-10). Not the nameplates' or the damage
-- numbers' ([graphics] nameplates.font, damage.font): theirs stay as they are.
function presets.vanilla_ui()
    M.flush()
    local list = {}
    for _, k in ipairs(presets.keys(presets.UI)) do
        if k.section ~= 'vana' and not k.new and not k.row.preset_optional then
            list[#list + 1] = { k.section, k.key }
            if k.effect then
                list[#list + 1] = { k.section, k.key .. '.enabled' }
            end
        end
    end
    local switched_off = {}
    for _, page in ipairs(PAGES) do
        if page.id == 'hud' or page.id == 'options' then
            for _, whole in ipairs(page_rows(page)) do
                for _, row in ipairs({ whole, unpack(whole.parts or {}) }) do
                    local switch = row.switch
                    if switch ~= nil and switch.section == 'client' and switch.key ~= nil and not switched_off[switch.key] then
                        switched_off[switch.key] = true
                        list[#list + 1] = { 'client', switch.key }
                    end
                end
            end
        end
    end
    if not presets.set_current(presets.UI, nil, list) then
        presets.not_loaded('Vanilla UI')
        return
    end
    vana.graphics.reload() -- (the nameplates' settings are [graphics])
    M.rebuild()
    st.flash = { name = 'Vanilla UI', what = 'loaded', at = clock() }
end

function presets.delete(name)
    local was = {} -- (the parts loaded from it: from none now)
    for _, part in ipairs(presets.PARTS) do
        was[part.id] = presets.current(part.id) == name or nil
    end
    if presets.edit(function (list)
        for i, e in ipairs(list) do
            if e.name == name then
                table.remove(list, i)
                break
            end
        end
    end) and next(was) ~= nil then
        presets.set_current(was, nil)
    end
end

-- What a preset from before parts were kept holds (an older export), by whose settings most of its keys are: it was a
-- Graphics preset or a HUD one (Game Options with it), never a mix.
function presets.guess_parts(values)
    local function count(parts)
        local n = 0
        for _, k in ipairs(presets.keys(parts)) do
            n = n + (values[k.section .. '.' .. k.key] ~= nil and 1 or 0)
        end
        return n
    end
    if count({ gfx = true }) >= count(presets.UI) then
        return { gfx = true }
    end
    return { options = true, hud = true }
end

-- Export and import: a preset as <install>\presets\<name>.json ({ "name", "saved", "settings": { "section.key": "value" } }),
-- the folder opened after an export; Import picks a file with Windows' own dialog (comdlg32, through FFI).
local PRESETS_DIR = vana.paths.install .. '\\presets'
local ffi_ok, ffi = pcall(require, 'ffi')
if ffi_ok then
    pcall(ffi.cdef, [[
        typedef struct {
            unsigned long lStructSize; void* hwndOwner; void* hInstance; const char* lpstrFilter; char* lpstrCustomFilter;
            unsigned long nMaxCustFilter; unsigned long nFilterIndex; char* lpstrFile; unsigned long nMaxFile;
            char* lpstrFileTitle; unsigned long nMaxFileTitle; const char* lpstrInitialDir; const char* lpstrTitle;
            unsigned long Flags; unsigned short nFileOffset; unsigned short nFileExtension; const char* lpstrDefExt;
            long lCustData; void* lpfnHook; const char* lpTemplateName; void* pvReserved; unsigned long dwReserved;
            unsigned long FlagsEx;
        } VANA_OPENFILENAMEA;
        int __stdcall GetOpenFileNameA(VANA_OPENFILENAMEA* ofn);
        void* __stdcall ShellExecuteA(void* hwnd, const char* op, const char* file, const char* params, const char* dir, int show);
        void* __stdcall GetForegroundWindow(void);
    ]])
end

local function json_string(text)
    text = tostring(text):gsub('[%c"\\]', function (c)
        if c == '"' then return '\\"' elseif c == '\\' then return '\\\\' elseif c == '\n' then return '\\n'
        elseif c == '\r' then return '\\r' elseif c == '\t' then return '\\t' end
        return string.format('\\u%04x', c:byte())
    end)
    return '"' .. text .. '"'
end

-- a small JSON reader: objects, arrays, strings, numbers, true, false, null; returns the value, or nil and why
local function json_decode(text)
    local pos = 1
    local function skip()
        pos = text:find('[^%s]', pos) or #text + 1
    end
    local value
    local function fail(why)
        error({ why = why .. ' at ' .. pos }, 0)
    end
    local function read_string()
        pos = pos + 1
        local out = {}
        while true do
            local stop = text:find('["\\]', pos) or #text + 1
            if stop > pos then -- (a run with nothing to turn, all at once: an addon's settings file is one string)
                out[#out + 1] = text:sub(pos, stop - 1)
                pos = stop
            end
            local c = text:sub(pos, pos)
            if c == '' then fail('an unfinished string') end
            if c == '"' then pos = pos + 1 break end
            if c == '\\' then
                local e = text:sub(pos + 1, pos + 1)
                local map = { ['"'] = '"', ['\\'] = '\\', ['/'] = '/', b = '\b', f = '\f', n = '\n', r = '\r', t = '\t' }
                if e == 'u' then
                    local hex = text:sub(pos + 2, pos + 5)
                    local cp = tonumber(hex, 16) or 63
                    out[#out + 1] = cp < 128 and string.char(cp) or '?'
                    pos = pos + 6
                else
                    out[#out + 1] = map[e] or e
                    pos = pos + 2
                end
            end
        end
        return table.concat(out)
    end
    value = function ()
        skip()
        local c = text:sub(pos, pos)
        if c == '{' then
            pos = pos + 1
            local object = {}
            skip()
            if text:sub(pos, pos) == '}' then pos = pos + 1 return object end
            while true do
                skip()
                if text:sub(pos, pos) ~= '"' then fail('a key expected') end
                local key = read_string()
                skip()
                if text:sub(pos, pos) ~= ':' then fail('a colon expected') end
                pos = pos + 1
                object[key] = value()
                skip()
                local d = text:sub(pos, pos)
                pos = pos + 1
                if d == '}' then return object end
                if d ~= ',' then fail('a comma expected') end
            end
        elseif c == '[' then
            pos = pos + 1
            local list = {}
            skip()
            if text:sub(pos, pos) == ']' then pos = pos + 1 return list end
            while true do
                list[#list + 1] = value()
                skip()
                local d = text:sub(pos, pos)
                pos = pos + 1
                if d == ']' then return list end
                if d ~= ',' then fail('a comma expected') end
            end
        elseif c == '"' then
            return read_string()
        elseif text:sub(pos, pos + 3) == 'true' then
            pos = pos + 4
            return true
        elseif text:sub(pos, pos + 4) == 'false' then
            pos = pos + 5
            return false
        elseif text:sub(pos, pos + 3) == 'null' then
            pos = pos + 4
            return nil
        else
            local number = text:match('^-?%d+%.?%d*[eE]?[-+]?%d*', pos)
            if number == nil or number == '' then fail('a value expected') end
            pos = pos + #number
            return tonumber(number)
        end
    end
    local ok, result = pcall(value)
    if not ok then
        return nil, type(result) == 'table' and result.why or tostring(result)
    end
    return result
end

local function open_folder(path)
    if not ffi_ok then
        return
    end
    pcall(function ()
        local shell32 = ffi.load('shell32')
        shell32.ShellExecuteA(nil, 'open', path, nil, nil, 1)
    end)
end
-- (data.lua's too: the DLSS panel's log buttons open a file with it, as Windows opens it)
M.open_path = open_folder

-- Addons' windows as they're placed now, for a preset to carry with the screen they're placed on ({ w, h }): every one that's
-- showing (moved or scaled or not) and those config\layout.json has, not this window's own. nil, nothing, when VanaCore can't say.
local function layout_now()
    if vana.layout == nil then
        return nil
    end
    local sw, sh = vana.ui.screen()
    if not sw or sw <= 0 or not sh or sh <= 0 then
        return nil
    end
    local windows = {}
    for _, w in ipairs(vana.layout.windows()) do
        local own = w.owner == 'vanacore/vana' or w.name:sub(-7) == '###vana'
        if not own and (w.shown or (w.saved and not w.pinned)) then -- (a window its addon places, not drawn now: its place is stale)
            windows[#windows + 1] = { name = w.name, x = w.x, y = w.y, w = w.w, h = w.h, scale = w.scale }
        end
    end
    return { sw, sh }, windows
end
M.layout_now = layout_now -- (Characters' Copy Addons/Plugins sends them: copy.lua)

-- what an export carries: the preset and the parts it holds, with `windows` the addons' windows as they are now (if any have
-- been placed), and with `addons` (bundle.lua's collect) the addons loaded and their settings
local function share_data(entry, windows, addons)
    local data = { name = entry.name, saved = entry.saved, parts = presets.parts_text(entry.parts), values = entry.values }
    if windows then
        local screen, list = layout_now()
        if list ~= nil and #list > 0 then
            data.screen, data.windows = screen, list
        end
    end
    data.addons = addons
    return data
end

-- the JSON of an export: { name, saved, parts: 'gfx,options,hud', screen: [w, h], windows: [ { name, x, y, w, h, scale } ],
-- addons: [ { kind, name } ], addon_files: [ { kind, addon, store, character, folder, file, text } ] (bundle.lua), settings: { key: value } }
local function json_text(data)
    local num = M.share.num
    local out = { '{\n  "name": ' .. json_string(data.name) .. ',\n  "saved": ' .. json_string(data.saved)
                  .. ',\n  "parts": ' .. json_string(data.parts) }
    if data.windows ~= nil then
        out[#out + 1] = ',\n  "screen": [' .. num(data.screen[1]) .. ', ' .. num(data.screen[2]) .. '],\n  "windows": ['
        for i, w in ipairs(data.windows) do
            out[#out + 1] = (i > 1 and ',' or '') .. '\n    { "name": ' .. json_string(w.name) .. ', "x": ' .. num(w.x) .. ', "y": ' .. num(w.y)
                            .. ', "w": ' .. num(w.w) .. ', "h": ' .. num(w.h) .. ', "scale": ' .. num(w.scale) .. ' }'
        end
        out[#out + 1] = '\n  ]'
    end
    if data.addons ~= nil then
        out[#out + 1] = ',\n  "addons": ['
        for i, a in ipairs(data.addons.addons) do
            out[#out + 1] = (i > 1 and ',' or '') .. '\n    { "kind": ' .. json_string(a.kind) .. ', "name": ' .. json_string(a.name) .. ' }'
        end
        out[#out + 1] = '\n  ],\n  "addon_files": ['
        for i, f in ipairs(data.addons.files) do
            out[#out + 1] = (i > 1 and ',' or '') .. '\n    { "kind": ' .. json_string(f.kind) .. ', "addon": ' .. json_string(f.addon)
                            .. ', "store": ' .. json_string(f.store) .. ', "character": ' .. (f.character and 'true' or 'false')
                            .. ', "folder": ' .. json_string(f.folder) .. ', "file": ' .. json_string(f.file) .. ', "text": ' .. json_string(f.text) .. ' }'
        end
        out[#out + 1] = '\n  ]'
    end
    out[#out + 1] = ',\n  "settings": {\n'
    local keys = {}
    for key in pairs(data.values) do
        keys[#keys + 1] = key
    end
    table.sort(keys)
    for i, key in ipairs(keys) do
        out[#out + 1] = '    ' .. json_string(key) .. ': ' .. json_string(data.values[key]) .. (i < #keys and ',' or '') .. '\n'
    end
    out[#out + 1] = '  }\n}\n'
    return table.concat(out)
end

-- a preset as <install>\presets\<name>.json (with `windows`, the addons' windows too; `addons`, them and their settings), the
-- folder opened
local function export_preset(entry, windows, addons)
    vana.fs.create_dir(PRESETS_DIR)
    local path = PRESETS_DIR .. '\\' .. entry.name .. '.json'
    local file, why = io.open(path, 'wb')
    if file == nil then
        print('VanaCore: can\'t write ' .. path .. ': ' .. tostring(why))
        return false
    end
    file:write(json_text(share_data(entry, windows, addons)))
    file:close()
    st.flash = { name = entry.name, what = 'exported', at = clock() }
    open_folder(PRESETS_DIR)
    return true
end

-- vana.window.block_mouse (VanaCore 0.8.x and later): no mouse button reaches the game. on: for `ms` more (the window
-- asks again every frame it's drawn); off: half a second more, then every button the game holds is let go.
local function block_game_mouse(on, ms)
    local window = vana.window
    if window ~= nil and window.block_mouse ~= nil then
        window.block_mouse(on, ms or 400)
    end
end

-- Windows' Open dialog: the path picked, or nil. The game's thread waits in it (the frame goes on when it closes).
local function pick_file()
    if not ffi_ok then
        print('VanaCore: no file dialog here (no FFI).')
        return nil
    end
    local ok, result = pcall(function ()
        vana.fs.create_dir(PRESETS_DIR)
        local comdlg32, user32 = ffi.load('comdlg32'), ffi.load('user32')
        local keep = { 'VanaCore preset (*.json)\0*.json\0All files (*.*)\0*.*\0\0', PRESETS_DIR, 'Import a VanaCore preset', 'json' }
        local buffer = ffi.new('char[?]', 2048)
        local ofn = ffi.new('VANA_OPENFILENAMEA')
        ofn.lStructSize = ffi.sizeof(ofn)
        ofn.hwndOwner = user32.GetForegroundWindow()
        ofn.lpstrFilter = keep[1]
        ofn.nFilterIndex = 1
        ofn.lpstrFile = buffer
        ofn.nMaxFile = 2048
        ofn.lpstrInitialDir = keep[2]
        ofn.lpstrTitle = keep[3]
        ofn.lpstrDefExt = keep[4]
        ofn.Flags = 0x1000 + 0x800 + 0x4 + 0x8 -- FILEMUSTEXIST, PATHMUSTEXIST, HIDEREADONLY, NOCHANGEDIR
        block_game_mouse(true, 600000) -- the dialog holds the game's thread: no frame renews it
        local picked = comdlg32.GetOpenFileNameA(ofn) ~= 0
        block_game_mouse(true, 400)
        local path = picked and ffi.string(buffer) or nil
        keep = nil
        return path
    end)
    if not ok then
        print('VanaCore: the file dialog failed: ' .. tostring(result))
        return nil
    end
    return result
end

-- a file's text, or nil (and why in the log)
local function read_text(path)
    local file, why = io.open(path, 'rb')
    if file == nil then
        print('VanaCore: can\'t read ' .. path .. ': ' .. tostring(why))
        return nil
    end
    local text = file:read('*a')
    file:close()
    return text
end

-- A preset in text: the string Export shows (share.lua's) or the .json it writes ({ name, saved, settings }, or a flat object
-- of settings; "screen" and "windows" when it carries the addons' windows). { name, saved, parts, values, screen, windows } and how
-- many settings, or nil and what's wrong (nil, nil for nothing yet). `fallback`: the name for one that gives none.
local function parse_preset(text, fallback)
    text = (text or ''):gsub('^%s+', ''):gsub('%s+$', '')
    if text == '' then
        return nil, nil
    end
    local data
    if text:sub(1, 1) == '{' then
        local object, problem = json_decode(text)
        if type(object) ~= 'table' then
            return nil, 'That JSON can\'t be read: ' .. tostring(problem or 'not an object') .. '.'
        end
        local settings = type(object.settings) == 'table' and object.settings or object
        data = { name = type(object.name) == 'string' and object.name or fallback or '', saved = type(object.saved) == 'string' and object.saved or '',
                 parts = type(object.parts) == 'string' and object.parts or nil, values = {} }
        for key, value in pairs(settings) do
            if type(key) == 'string' and key:find('.', 1, true) and (type(value) == 'string' or type(value) == 'number' or type(value) == 'boolean') then
                data.values[key] = type(value) == 'boolean' and (value and '1' or '0') or tostring(value)
            end
        end
        data.addons = M.bundle.read(object)
        local screen = object.screen
        if type(screen) == 'table' and tonumber(screen[1]) and tonumber(screen[2]) and type(object.windows) == 'table' then
            local windows = {}
            for _, w in ipairs(object.windows) do
                if type(w) == 'table' and type(w.name) == 'string' and w.name ~= '' and tonumber(w.x) and tonumber(w.y) then
                    windows[#windows + 1] = { name = w.name, x = tonumber(w.x), y = tonumber(w.y), w = tonumber(w.w) or 0, h = tonumber(w.h) or 0,
                                              scale = tonumber(w.scale) or 1 }
                end
            end
            if #windows > 0 then
                data.screen, data.windows = { tonumber(screen[1]), tonumber(screen[2]) }, windows
            end
        end
    else
        local why
        data, why = M.share.unpack(text)
        if data == nil then
            return nil, why
        end
    end
    local n = 0
    for _ in pairs(data.values) do
        n = n + 1
    end
    if n == 0 and data.windows == nil and data.addons == nil then
        return nil, 'That preset holds no settings.'
    end
    M.old_preset_keys(data.values)
    data.parts = presets.parse_parts(data.parts)
    if n > 0 and next(data.parts) == nil then
        data.parts = presets.guess_parts(data.values) -- (from before an export said)
    end
    data.name = clean_name(data.name)
    if data.name == '' then
        data.name = clean_name(fallback or '') ~= '' and clean_name(fallback) or 'Imported'
    end
    if data.saved == '' then
        data.saved = os.date('%Y-%m-%d %H:%M')
    end
    return data, nil, n
end

-- a parsed preset kept with the user's (one of the same name is replaced); nil when it couldn't be. The parts loaded from one
-- of its name are from none then: the settings aren't the new one's, and Auto save would write them over it
local function store_preset(data)
    local entry = { name = data.name, saved = os.date('%Y-%m-%d %H:%M'), parts = data.parts, values = data.values } -- (the newest: on top)
    if not presets.put(entry) then
        return nil
    end
    local was = {}
    for _, part in ipairs(presets.PARTS) do
        was[part.id] = presets.current(part.id) == entry.name or nil
    end
    if next(was) ~= nil then
        presets.set_current(was, nil)
    end
    st.flash = { name = entry.name, what = 'imported', at = clock() }
    return entry
end

-- A parsed preset's windows placed on this screen (share.fit: the same places in proportion to the screen). The layout file
-- (vana.paths.layout) is copied to config\layout-before-import-<date>-<time>.json first, for the layout before to have back. Returns how many were
-- placed, the factor their scales were multiplied by and the copy's name; or nil and why.
local function place_windows(data)
    if vana.layout == nil then
        return nil, 'This VanaCore can\'t move addons\' windows: update it.'
    end
    local sw, sh = vana.ui.screen()
    if not sw or sw <= 0 or not sh or sh <= 0 then
        return nil, 'The game\'s resolution isn\'t known yet.'
    end
    local dir = vana.paths.install .. '\\config\\'
    local kept = nil
    local from = io.open(vana.paths.layout or dir .. 'layout.json', 'rb')
    if from ~= nil then
        local text = from:read('*a')
        from:close()
        local name = 'layout-before-import-' .. os.date('%Y-%m-%d-%H%M%S') .. '.json'
        local to = io.open(dir .. name, 'wb')
        if to ~= nil then
            to:write(text)
            to:close()
            kept = name
        end
    end
    local placed, factor = M.share.fit(data.windows, data.screen[1], data.screen[2], sw, sh)
    for _, p in ipairs(placed) do
        if M.layout.is_whole(p.name, placed) then
            p.x, p.y = nil, nil -- (its corner is that of what was showing there: its parts have their own places)
        end
    end
    M.layout.place(placed)
    return #placed, factor, kept
end

-------------------------------------------------------------------------------
-- Rows
-------------------------------------------------------------------------------

local ROW_H = 31
local CONTROLS_H = 70 -- a controls row's panel (the HUD's Settings: what the mouse does to the boxes)
local FILTER_GAP = 8 -- above the Addons and Plugins pages' search row
local PAD = 18     -- the sidebar's margin, and the page's title line's
local LEFT = 12    -- the page's margin on the left: the names, and every box, field, tab bar and button at the left, start on it
local RIGHT = 9    -- the page's margin on the right: every box, control, icon and button at the right ends on it
local PAD_ROW = 40 -- a gamepad's line: its name, its id under it
local LAYOUT_TITLE_W = 96 -- the Layout page's window names, before their X, Y and Scale
-- Graphics > Toggles: a chip a layer, three to a line (LAYER_GAP between them)
local LAYER_H, LAYER_COLS, LAYER_GAP = 22, 3, 4
-- Client > Boot.txt (textfile.draw): the box's height and the line under it with Save; one table, its functions with it
-- (this chunk is near LuaJIT's 200 locals)
local textfile = { BOX = 380, BAR = 40, BOM = '\239\187\191' }
-- the GUID in a gamepad status row's value: that row is drawn as a pad
local function pad_guid(text)
    return text:match('^(%b{})')
end

-- a note's lines, one under the next (its text wrapped by draw.lua's M.wrap_lines; the banners are draw.lua's too)
local NOTE_LINE = 20

-- the room a page's notes wrap to: its width less the margins and the icon's column, the same for the height and the draw
local function note_width(w) return w - S(LEFT) - S(RIGHT) - S(20) end

-- The notes without an icon that still show: what a page has or hasn't got right now, and a limit or warning that's true
-- now, not an explanation (those are the rows' tooltips). By how they start.
local SHOWN_NOTES = {
    "^This VanaCore can't", '^Nothing matches', '^None ', '^Every ', '^No addon or plugin is drawing', '^No overlays in',
    '^Top to bottom: the first', '^This is a resource intensive',
}

local function shown_note(row)
    if row.glyph ~= nil then
        return true
    end
    local text = tostring(row.text or '')
    for _, pattern in ipairs(SHOWN_NOTES) do
        if text:find(pattern) then
            return true
        end
    end
    return false
end

-- the room above a sub-panel's heading: less when it's the first row of its section (right under the section's title)
local function sub_room(row, sec)
    return (sec ~= nil and sec.rows[1] == row) and S(2) or S(16)
end

local function row_height(row, sec, room)
    if row.show_if ~= nil then -- a row shown only while show_if says so (looked at each frame)
        local ok, shown = pcall(row.show_if)
        if not (ok and shown) then
            return 0
        end
    end
    -- a tab bar (kind 'tabs') and its rows (row.tab_of): only the picked tab's rows; while searching, the bar left out and
    -- every tab's rows found shown, each tab's under its name (search_results)
    local searching = st.search[1] ~= ''
    if row.tab_of ~= nil and not searching and (st.tabs[row.tab_of.id] or 1) ~= row.tab_of.index then
        return 0
    elseif row.kind == 'tabs' then
        return searching and 0 or S(M.TABS_H) + S(0)
    end
    if row.kind == 'layers' then
        local lines = math.ceil(#row.items / LAYER_COLS)
        return S(ROW_H) + lines * S(LAYER_H) + math.max(0, lines - 1) * S(LAYER_GAP) + S(8)
    elseif row.kind == 'banner' then
        return S(M.BANNER_H) + S(12)
    elseif row.kind == 'discord_card' then
        return S(M.DISCORD_H) + S(12)
    elseif row.kind == 'title_sample' then
        return (M.title_sample_h or S(40)) + S(16)
    elseif row.kind == 'charcopy' then
        return S(ROW_H) + S(8)
    elseif row.kind == 'textfile' then
        return S(4) + S(textfile.BOX) + S(textfile.BAR)
    elseif row.kind == 'slider' and row.marks ~= nil then
        return S(ROW_H) + S(12)
    elseif row.kind == 'layout' and row.under then
        return S(ROW_H) + S(10) -- (the values under the tracks: draw_row)
    elseif row.kind == 'status' and sec ~= nil and sec.title == 'Gamepads' and pad_guid(live_value(row).text) then
        return S(PAD_ROW)
    elseif row.kind == 'note' and not shown_note(row) then
        return 0 -- explanations are the tooltips' (an iconed note stays, and the short state lines SHOWN_NOTES names)
    elseif M.BANNER_KINDS[row.kind] then
        return M.banner_height(row, room)
    elseif row.kind == 'note' then
        return math.max(1, #M.wrap_lines(row, room)) * S(NOTE_LINE) + S(7)
    elseif row.kind == 'controls' then
        return S(CONTROLS_H) + S(14)
    elseif row.kind == 'action' and row.big then
        return S(ROW_H) + S(14) -- a larger button alone on its line, in the middle (draw_row)
    elseif row.kind == 'action' and (row.action == 'gamepad_rescan' or row.action == 'reset_all') then
        return 0 -- the icon beside the Gamepad choice; no reset of everything here
    elseif row.kind == 'subheader' and row.headline then
        return S(8 + 36 + 2) + S(M.hy.TITLE_PAD) -- drawn as a section's heading, HEAD_H high (M.draw_headline), with room under
    elseif row.kind == 'subheader' and row.text == 'Reset' then
        return 0 -- the heading of that reset
    elseif row.kind == 'subheader' then
        return S(ROW_H) + sub_room(row, sec) + S(8) -- room above it (sub_room) and below it (8): draw_row
    elseif row.kind == 'extension_filter' then
        return S(ROW_H) + S(FILTER_GAP) -- room above it, at the top of the page
    elseif M.mod_cards.is(row) then
        return M.mod_cards.height(row) -- Mods > DAT Mods' cards (datmods.lua)
    elseif M.apresets ~= nil and M.apresets.KINDS[row.kind] then
        return M.apresets.height(row, room + S(20)) -- the Addons page's Presets (addonpresets.lua): a card a preset (note_width's 20 back)
    elseif row.kind == 'columns' then
        -- (draw_row's columns: a title line, then each slider's name over its track, the longest column's)
        local n = 0
        for _, col in ipairs(row.columns) do
            n = math.max(n, #col.rows)
        end
        return S(24) + n * (S(20) + S(ROW_H)) + S(2)
    end
    return S(ROW_H)
end

-- how a row is drawn and whether it takes clicks: `enabled` from its section's switches and locks (lock_if), faded
-- where it needs another renderer than the game draws with (DirectX 12, or 11/12: half there, doing nothing here) but
-- still settable: a setting can always be turned off from any renderer (Kujita 2026-11-29: Reflections hung his card on
-- DirectX 12 and he couldn't switch them off from DirectX 11)
local function row_state(row, ctx)
    local alpha, enabled = 1, true
    if (row.needs_dx12 and not M.dx12()) or (row.needs_dx and not M.effects_available()) then
        alpha = M.FADED
    end
    if row.lock_if ~= nil then
        local ok, locked = pcall(row.lock_if)
        if ok and locked then
            enabled = false
        end
    end
    if ctx.off then
        alpha = math.min(alpha, 0.55) -- its panel's effect or sub-panel's switch is off: greyed, still settable
    end
    return alpha, enabled
end

-- The renderer a row needs that the game isn't drawing with, as its pill says it ("DX12", "DX11+"), or nil. An effect's
-- heading needs DirectX 11 or 12 without saying so (its switch is locked without them).
local function dx_pill(row)
    if row.needs_dx12 and not M.dx12() then
        return 'DX12'
    end
    if (row.needs_dx or row.kind == 'header' and row.effect) and not M.effects_available() then
        return 'DX11+'
    end
    return nil
end

-- A row's pill (dx_pill) at x, its tooltip saying where the renderer is changed; none on a row whose section's heading
-- has the same one. Returns its width (0 without one) and whether the mouse is on it.
local function draw_dx_pill(dl, sec, row, x, cy)
    local label = dx_pill(row)
    if label == nil or sec ~= nil and sec.head ~= nil and sec.head ~= row and dx_pill(sec.head) == label then
        return 0, false
    end
    local pw, ph = M.pill(dl, x, cy, label)
    local over = M.over(x, cy - ph / 2, pw, ph)
    if over then
        M.tooltip((label == 'DX12' and 'Needs DirectX 12' or 'Needs DirectX 11 or 12')
                  .. '. The renderer is under Graphics > Display, and changes at the next start.')
    end
    return pw, over
end

-- a plant of the player's library deleted: its file (config\grass\<id>.json, and a picture beside it), its keys, and the
-- catalogue read again
local function delete_asset(id)
    local dir = vana.paths.install .. '\\config\\grass\\'
    os.remove(dir .. id .. '.json')
    pcall(os.remove, dir .. id .. '.png')
    M.flush()
    vana.config.set('graphics', 'grass.asset.' .. id, nil)
    vana.config.set('graphics', 'grass.asset.' .. id .. '.amount', nil)
    if vana.graphics.grass_reload ~= nil then
        pcall(vana.graphics.grass_reload)
    end
    vana.graphics.reload()
    M.rebuild()
end

-- Mass Grass's library: one plant grown alone, whole (its row's eye), or (nil) the mix again; never saved
-- (vana.graphics.grass_solo). st.grass_solo the one shown, taken from the game at load (an addon reload keeps it)
M.grass_solo = function (id)
    if vana.graphics.grass_solo == nil then
        return
    end
    local ok, now = pcall(vana.graphics.grass_solo, id)
    st.grass_solo = ok and now or nil
end
if vana.graphics.grass_solo ~= nil then
    local ok, now = pcall(vana.graphics.grass_solo)
    st.grass_solo = ok and now or nil
end

-- a change of `row` written, with what follows it (its own changed hook, the pages built again when it locks others;
-- a grass asset's switch follows its share: on from 1%, off at 0)
local function changed(row, value, now)
    if now and st.drag == nil and M.edit_note ~= nil then -- (a drag's release was noted when it began)
        M.edit_note(row, value)
    end
    M.write(row, value, now)
    if now and row.asset ~= nil then
        local on = value >= 1
        if M.read(row.asset) ~= on then
            M.write(row.asset, on, true)
        end
    end
    if now and row.changed ~= nil then
        pcall(row.changed)
    end
    if now and row.rebuild then
        M.rebuild()
    end
end

-- A setting's reset (its ↺, draw.lua M.reset_icon), every kind's as a slider's. It's lit while the setting isn't its
-- default (`shown`: the value shown, a slider's while it's dragged). A row that follows another setting while its own
-- key is unset (row.follows: a True Font area's font line and outline the area they follow, the Default Font's) isn't
-- its default while that key is set, and is put back by taking the key out, so it follows again; any other is written
-- its default by its own path (changed: its set, or vanacore.ini). A row of parts (a True Font line, a damage number's
-- colours, a chat window's place) is all of them; a part that is only a key ({ section, key }) is taken out.
function M.differs(row, shown)
    if row.parts ~= nil then
        for _, part in ipairs(row.parts) do
            if not part.other and M.differs(part) then -- (part.other: a key of the line's not shown now, data.lua M.every_font)
                return true
            end
        end
        return false
    end
    if row.follows or row.kind == nil then
        local text = row.section ~= nil and row.key ~= nil and vana.config.get(row.section, row.key) or nil
        return text ~= nil and text ~= ''
    end
    if shown == nil then
        local ok, value = pcall(M.read, row)
        if not ok then
            return false
        end
        shown = value -- (false: a switch off)
    end
    if shown == nil or row.default == nil then
        return false
    end
    return M.format_value(row, shown) ~= M.format_value(row, row.default)
end

function M.put_back(row)
    M.flush()
    if row.parts ~= nil then
        for _, part in ipairs(row.parts) do
            if not part.other and M.differs(part) then
                M.put_back(part)
            end
        end
        if row.rebuild then
            M.rebuild()
        end
        return
    end
    if row.follows or row.kind == nil then
        if row.set ~= nil then
            row.set(nil, true) -- (a follower's own set takes nil as taking its key out)
        else
            vana.config.set(row.section, row.key, nil)
        end
        if M.LIVE_GRAPHICS[row.section] then
            vana.graphics.reload()
        end
        if row.changed ~= nil then
            pcall(row.changed)
        end
        if row.rebuild then
            M.rebuild()
        end
        return
    end
    changed(row, row.default, true)
end

-- The ↺ of a setting (or a row of parts) at x, its control after it (M.RESET_W): none for one with no default (no key:
-- the NVIDIA overlay's), one a reset leaves as it is (kept: the renderer), a controller's own (the gamepads') or a
-- no_reset. Returns the room it took.
function M.row_reset(row, id, x, cy, enabled, alpha)
    if row.no_reset or row.keep or row.section == 'gamepads'
       or (row.parts == nil and (row.section == nil or row.key == nil or row.default == nil)) then
        return 0
    end
    if M.reset_icon(id .. '.reset', x, cy, M.differs(row), enabled, alpha) then
        M.put_back(row)
        st.picker = nil
    end
    return S(M.RESET_W)
end

-- the number box opened for a slider's typed value; `title` in place of the row's name (a two-pin slider's: which pin)
local function open_number(row, id, y, title)
    st.picker = { kind = 'number', row = row, id = id, y = y, seen = true, title = title }
    st.number = { M.format_value(row, M.read(row)) }
    st.number_focus = true
end

-- a choice's options as the segments' words and the dropdown's list; segments when they're few and short (4, or 5 for a row
-- marked `segments`: data.lua's as_buttons) and fit. A dropdown alone
-- on its row is one width whatever its options, its reset where a slider's is (a slider and its reset are M.SLIDER_W)
local function choice_shape(row)
    local labels = {}
    for _, option in ipairs(row.options) do
        if not option.sep then
            labels[#labels + 1] = option[2]
        end
    end
    local total = M.segments_width(labels)
    local as_segments = not row.dropdown and #labels <= (row.segments and 5 or 4) and total <= S(290)
    return labels, as_segments, total, S(M.SLIDER_W - M.RESET_W)
end

-- a setting's control at the right of its row: toggle, choice, slider, colour
-- a slider's value as its row shows it
local function slider_text(row, value)
    local fmt = row.fmt or '%.2f'
    local shown = fmt:find('%%d') and math.floor(value + 0.5) or value
    return row.format ~= nil and row.format(value) or string.format(fmt, shown)
end

-- The value column of a section's plain slider rows: as wide as the widest of their values at their min and max, so the
-- tracks end together and a "5" isn't 40 px from its track (a 48 px column for every slider till 2026-11-27). Kept on the
-- section till the scale changes.
local function section_value_w(sec)
    if sec._value_w ~= nil and sec._value_w_scale == M.scale then
        return sec._value_w
    end
    local w = 0
    for _, row in ipairs(sec.rows) do
        if row.kind == 'range' then -- (a two-pin slider's: both its values, M.range_text)
            local ok, text = pcall(M.range_text, row, row.max - row.step, row.max)
            if ok and text ~= nil then
                w = math.max(w, M.measure(tostring(text), fonts.text, SMALL + 0.5))
            end
        elseif row.kind == 'slider' and row.min ~= nil and row.max ~= nil then
            for _, v in ipairs({ row.min, row.max }) do
                local ok, text = pcall(slider_text, row, v)
                if ok and text ~= nil then
                    w = math.max(w, M.measure(tostring(text), fonts.text, SMALL + 0.5))
                end
            end
        end
    end
    sec._value_w, sec._value_w_scale = math.max(S(16), math.ceil(w + S(4))), M.scale
    return sec._value_w
end

-- a two-pin slider's values as its row shows them: the least and the most, or one when they're the same; a unit they share
-- once, after the most ("45 - 200 s")
function M.range_text(row, lo, hi)
    local a, b = slider_text(row.parts[1], lo), slider_text(row.parts[2], hi)
    if row.cross then -- (two of their own: both always, the night's first)
        return a .. '   ' .. b, { a, b }
    end
    if a == b then
        return a
    end
    local ua, ub = a:match('^[%d%.%-]+(.*)$'), b:match('^[%d%.%-]+(.*)$')
    if ua ~= nil and ua ~= '' and ua == ub then
        a = a:sub(1, #a - #ua)
    end
    return a .. ' - ' .. b
end

-- A two-pin slider row's control at sx (data.lua's pinned: its parts the least's setting and the most's), as a slider's: its
-- reset (both back), the track, then its values (a press on either opens a typed number for it). Each pin written as it's
-- dragged, as a slider is.
local function draw_range(row, id, sx, cy, enabled, alpha, width, value_w)
    local lo_row, hi_row = row.parts[1], row.parts[2]
    local lo, hi = M.read(lo_row), M.read(hi_row)
    if lo > hi and not row.cross then
        lo, hi = hi, lo
    end
    if st.drag ~= nil and st.drag.id == id and st.sliding == id then
        lo, hi = st.drag.lo, st.drag.hi
    end
    local text, texts = M.range_text(row, lo, hi)
    local nlo, nhi, moved, released, reset_clicked, value_clicked = M.range_slider(id, sx, cy, lo, hi, row.min, row.max, row.step, enabled,
        { text = text, texts = texts, cross = row.cross, reset = true, can_reset = M.differs(lo_row, lo) or M.differs(hi_row, hi),
          alpha = alpha, width = width, value_w = value_w })
    if moved then
        if st.drag == nil and M.edit_note ~= nil then
            M.edit_note(lo_row)
            M.edit_note(hi_row)
        end
        st.drag = { id = id, lo = nlo, hi = nhi }
        M.write(lo_row, nlo, false)
        M.write(hi_row, nhi, false)
    end
    if released then
        changed(lo_row, nlo, true)
        changed(hi_row, nhi, true)
        st.drag = nil
    end
    if value_clicked ~= nil then
        local part = row.parts[value_clicked]
        if st.picker ~= nil and st.picker.id == id and st.picker.row == part then
            st.picker = nil
        else
            open_number(part, id, cy, row.label .. ', ' .. (row.pins or { 'lowest', 'highest' })[value_clicked])
        end
    end
    if reset_clicked then
        M.put_back(row)
        st.picker = nil
    end
    if st.picker ~= nil and st.picker.id == id then
        st.picker.y, st.picker.seen = cy, true
    end
end

-- A slider row's control at sx: its reset icon (unless no_reset), the track, then the value (a press on it opens a typed
-- number). `width` and `value_w` size it (draw.lua's usual when nil); `under`: no reset, the value under the track (the
-- HUD Manager's X, Y and Scale on one line)
local function draw_slider(row, id, sx, cy, enabled, alpha, width, value_w, under)
    local value = M.read(row)
    -- while it's held: where it's been dragged to, not the setting. A row that writes only once it's let go (DLSS's and
    -- FSR's Quality, the chat's and camera's previews) still reads its old value, and the knob snapped back to it each
    -- frame and was let go there: it never moved off 35%
    if st.drag ~= nil and st.drag.id == id and st.sliding == id then
        value = st.drag.value
    end
    local text = slider_text(row, value)
    local can_reset = M.differs(row, value)
    local v, moved, released, value_clicked, reset_clicked = M.slider(id, sx, cy, value, row.min, row.max, row.step, enabled,
        { text = text, reset = not row.no_reset and not under, can_reset = can_reset, marks = row.marks, alpha = alpha, width = width,
          value_w = value_w, under = under, curve = row.curve })
    if moved then
        if st.drag == nil and M.edit_note ~= nil then
            M.edit_note(row) -- (the setting as it is before the drag's first write; the HUD Manager's undo)
        end
        st.drag = { id = id, value = v }
        M.write(row, v, false)
        st.slid = row
    end
    if released then
        changed(row, v, true)
        st.slid = nil
        st.drag = nil
    end
    if value_clicked then
        if st.picker ~= nil and st.picker.id == id then
            st.picker = nil
        else
            open_number(row, id, cy)
        end
    end
    if reset_clicked then
        M.put_back(row)
        st.picker = nil
    end
    if st.picker ~= nil and st.picker.id == id then
        st.picker.y, st.picker.seen = cy, true
    end
end

-- A line typed in, `width` wide from `left` on the row's middle `cy`: written when the box is left or on Enter (Escape puts
-- back what was there), row.digits only its digits; row.fits(text), what's typed past it taken back as it's typed. While it
-- isn't typed in it shows the setting. The 'text' rows' and each of a 'text_pair' row's two
local function text_box(row, id, left, width, cy, enabled, alpha)
    local dl, h = imgui.GetWindowDrawList(), S(24)
    -- Tab (Shift+Tab back) goes to the next box on the page: the window's NoNavInputs keeps ImGui's own tabbing off, Tab
    -- being the game's. The boxes are noted in the order they're drawn, and the one tabbed to is focused the frame after
    local frame = imgui.GetFrameCount()
    if st.boxes_frame ~= frame then
        local tab, last = st.tab_from, st.boxes or {}
        st.boxes_frame, st.boxes, st.tab_from = frame, {}, nil
        for i, each in ipairs(tab ~= nil and last or {}) do
            if each == tab.id then
                st.tab_to = last[tab.back and i - 1 or i + 1]
            end
        end
    end
    st.boxes[#st.boxes + 1] = id
    st.fields = st.fields or {}
    local field = st.fields[id] or { text = { '' }, active = false }
    st.fields[id] = field
    if not field.active then
        field.text[1] = tostring(M.read(row) or '')
    end
    local fade = (enabled and 1 or 0.4) * (alpha or 1)
    M.fill(dl, left, cy - h / 2, width, h, P.well, S(5), nil, fade)
    M.outline(dl, left, cy - h / 2, width, h, P.text2, S(5), nil, 1, 0.45 * fade)
    imgui.SetCursorScreenPos({ left + S(2), cy - h / 2 + 1 })
    imgui.SetNextItemWidth(width - S(4))
    imgui.PushStyleColor(M.COL.FrameBg, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgHovered, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgActive, M.rgba(P.well, 0))
    imgui.PushStyleVar(M.VAR.FramePadding, { S(8), math.max(0, (h - 2 - S(BODY - 0.5)) / 2) })
    imgui.PushStyleVar(M.VAR.FrameBorderSize, 0)
    M.push(fonts.text, BODY - 0.5)
    imgui.BeginDisabled(not enabled)
    -- 1: CharsDecimal (ImGui 1.92's), for a row of digits. row.fits(text): what's typed past it is taken back as it's
    -- typed (8388608: CallbackEdit), the letters before the caret, those just typed or pasted
    if row.fits ~= nil and field.keep == nil then
        field.keep = function (data)
            while data.BufTextLen > 0 and not row.fits(data.Buf) do
                data:DeleteChars(data.CursorPos > 0 and data.CursorPos - 1 or data.BufTextLen - 1, 1)
            end
            return 0
        end
    end
    local flags = (row.digits and 1 or 0) + (field.keep ~= nil and 8388608 or 0)
    if st.tab_to == id and enabled then
        st.tab_to = nil
        imgui.SetKeyboardFocusHere()
    end
    imgui.InputTextWithHint('##' .. id .. '.text', row.placeholder or '', field.text, 64, flags, field.keep)
    local active, left_box = imgui.IsItemActive(), imgui.IsItemDeactivatedAfterEdit()
    if active and imgui.IsKeyPressed(512, false) then -- Tab (ImGui 1.92's); 528, 532: the Shift keys
        st.tab_from = { id = id, back = imgui.IsKeyDown(528) or imgui.IsKeyDown(532) }
    end
    imgui.EndDisabled()
    M.pop()
    imgui.PopStyleVar(2)
    imgui.PopStyleColor(3)
    field.active = active
    if left_box then
        local typed = row.digits and field.text[1]:gsub('%D', '') or field.text[1]
        if typed ~= tostring(M.read(row) or '') then
            changed(row, typed, true)
        end
    end
end

-- a colour's swatch, its right edge at `right` (or its left at `left`): opens the picker beside the window. Returns its left.
local function draw_colour(row, id, right, cy, enabled, alpha, left, bare)
    local value = M.read(row)
    local label = value ~= '' and value or (row.none or "Game's") -- (row.none: what an unset colour is, when not the game's)
    label = bare and '' or label -- (bare: its swatch alone)
    local w = S(23) + M.measure(label, fonts.text, SMALL + 0.5) -- (M.swatch's box, gap and text)
    if left ~= nil then
        right = left + w
    end
    left = right - w
    local open = st.picker ~= nil and st.picker.id == id
    if M.swatch(id, right, cy, value ~= '' and value or row.game, label, enabled, open, alpha) then
        if open then
            st.picker = nil
        else
            st.picker = { kind = 'colour', row = row, id = id, y = cy, seen = true, rgb = nil }
        end
    end
    if st.picker ~= nil and st.picker.id == id then
        st.picker.y, st.picker.seen = cy, true
    end
    return left
end

-- Graphics > Display's resolutions typed in (data.lua's typed, issue 83). A pencil before the drop-down swaps it for a
-- width box, a height box and Save, in the drop-down's place; the pencil again, or Escape, puts the drop-down back. Save
-- (or Enter) sets the size at once and a small window asks for M.KEEP_SECONDS whether to keep it (M.draw_size_keep); not
-- kept, the size before it is set back, as Windows does with a display's. All of it in st.size_edit and st.size_keep.
M.PENCIL_W, M.KEEP_SECONDS = 22, 10

-- A typed size set, and what it was kept to go back to: the row's own (typed.back: the game's, the dragged window's size)
-- or the setting as it is ('' unset). The same size again just closes the boxes.
function M.typed_save(row, size)
    st.size_edit = nil
    local back = row.typed.back ~= nil and row.typed.back() or (vana.config.get(row.section, row.key) or '')
    if back:lower():gsub('%s', '') == size then
        return
    end
    changed(row, size, true)
    M.rebuild() -- (a size the list hasn't is added to it)
    st.size_keep = { row = row, size = size, back = back, at = clock() }
end

-- The keep window answered (`keep`), or its time up (false): a size not kept goes back
function M.typed_keep(keep)
    local k = st.size_keep
    st.size_keep = nil
    if k ~= nil and not keep then
        changed(k.row, k.back, true)
        M.rebuild()
    end
end

-- A typed size's box, `w` wide from x: digits only, `hint` while empty. Returns Enter pressed in it, Escape pressed in it.
function M.typed_box(id, x, cy, w, buffer, hint, focus, enabled, fade)
    local dl = imgui.GetWindowDrawList()
    local h = S(24)
    M.fill(dl, x, cy - h / 2, w, h, P.well, S(5), nil, fade)
    M.outline(dl, x, cy - h / 2, w, h, P.text2, S(5), nil, 1, 0.45 * fade)
    imgui.SetCursorScreenPos({ x + S(1), cy - h / 2 + 1 })
    imgui.SetNextItemWidth(w - S(2))
    imgui.PushStyleColor(M.COL.FrameBg, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgHovered, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgActive, M.rgba(P.well, 0))
    imgui.PushStyleVar(M.VAR.FramePadding, { S(6), math.max(0, (h - 2 - S(BODY - 0.5)) / 2) })
    imgui.PushStyleVar(M.VAR.FrameBorderSize, 0)
    M.push(fonts.text, BODY - 0.5)
    imgui.BeginDisabled(not enabled)
    if focus then
        imgui.SetKeyboardFocusHere()
    end
    -- CharsDecimal, EnterReturnsTrue, AutoSelectAll (ImGui 1.92's numbers); Enter itself checked, so a keystroke never saves
    local entered = imgui.InputTextWithHint('##' .. id, hint, buffer, 6, 1 + 64 + 4096)
    entered = entered and imgui.IsKeyPressed(525)
    -- (Escape lets go of the box in the same call: deactivated by it, or still active)
    local escaped = imgui.IsKeyPressed(526) and (imgui.IsItemActive() or imgui.IsItemDeactivated())
    imgui.EndDisabled()
    M.pop()
    imgui.PopStyleVar(2)
    imgui.PopStyleColor(3)
    return entered, escaped
end

-- A typed-size row's pencil, before the drop-down at `left`, and while it's pressed the boxes and Save from `left` to
-- `right`. True while the boxes are shown (the drop-down isn't drawn then).
function M.typed_size(row, id, left, right, cy, enabled, alpha)
    local edit = st.size_edit
    local open = edit ~= nil and edit.id == id
    if open and not enabled then -- (locked meanwhile: the background's, by DLSS)
        st.size_edit, open = nil, false
    end
    local clicked, hovered = M.icon_button(id .. '.pencil', left - S(M.PENCIL_W) / 2, cy, 'pencil', 10, P.text,
                                           open and P.accent or P.dim, enabled)
    if hovered then
        M.tooltip(open and 'Back to the list' or 'Type a size')
    end
    if clicked and open then
        st.size_edit, open = nil, false
    elseif clicked then
        -- the boxes start at the size shown: the setting's, or the one its pick names ("Screen (auto) - 1920 x 1080")
        local value = tostring(M.read(row) or '')
        local w, h = value:match('^(%d+)%s*[xX]%s*(%d+)$')
        if w == nil and value:match('^%d+$') then -- (one number: a square background)
            w, h = value, value
        end
        for _, option in ipairs(w == nil and row.options or {}) do
            if option[1] == value and option[2] ~= nil then
                w, h = tostring(option[2]):match('(%d+) x (%d+)')
            end
        end
        st.size_edit = { id = id, w = { w or '' }, h = { h or '' }, focus = true }
        edit, open = st.size_edit, true
    end
    if not open then
        return false
    end
    local fade = (enabled and 1 or 0.4) * (alpha or 1)
    local dl = imgui.GetWindowDrawList()
    local save_w, times_w = M.button_width('Save', nil) + S(4), S(14)
    local box_w = math.floor((right - left - save_w - S(6) - times_w) / 2)
    local enter_w, esc_w = M.typed_box(id .. '.w', left, cy, box_w, edit.w, 'Width', edit.focus, enabled, fade)
    M.text_mid(dl, left + box_w + times_w / 2 - M.measure('x', fonts.text, SMALL) / 2, cy, 'x', P.dim, fonts.text, SMALL, fade)
    local enter_h, esc_h = M.typed_box(id .. '.h', left + box_w + times_w, cy, box_w, edit.h, 'Height', false, enabled, fade)
    edit.focus = false
    local t = row.typed
    local w, h = tonumber(edit.w[1]), tonumber(edit.h[1])
    local fits = w ~= nil and h ~= nil and w >= t.low and h >= t.low and w <= t.high and h <= t.high
    local save = M.button(id .. '.save', right - save_w, cy, 'Save', nil, 'success', enabled and fits, alpha, 24, save_w)
    if not fits and M.over(right - save_w, cy - S(12), save_w, S(24)) then
        M.tooltip(string.format('Width and height from %d to %d', t.low, t.high))
    end
    if esc_w or esc_h then
        st.size_edit = nil
    elseif fits and enabled and (save or enter_w or enter_h) then
        M.typed_save(row, string.format('%dx%d', w, h))
    end
    return true
end

-- The keep window over the /vana window while a typed size waits (st.size_keep): the size, the seconds left, Keep and
-- Revert (Escape too). Drawn with the window; its time is kept by the tick either way, so a window shut meanwhile still
-- goes back. Not dimmed behind, so the new size is seen.
function M.draw_size_keep(wx, wy, ww, wh, flags)
    local k = st.size_keep
    if k == nil then
        return
    end
    local left = M.KEEP_SECONDS - (clock() - k.at)
    local open = imgui.IsPopupOpen('##sizekeep')
    if left <= 0 and not open then
        M.typed_keep(false)
        return
    end
    block_game_mouse(true)
    local title = 'Keep this resolution?'
    local note = k.row.label .. ' is now ' .. (k.size:gsub('x', ' x ')) .. '.'
    local seconds = math.max(1, math.ceil(left))
    local count = 'Going back in ' .. seconds .. (seconds == 1 and ' second.' or ' seconds.')
    local dw = math.max(S(340), M.measure(title, fonts.semi, BODY + 1) + S(44), M.measure(note, fonts.text, SMALL) + S(44))
    local dh = S(136)
    if not open then
        imgui.OpenPopup('##sizekeep')
    end
    imgui.SetNextWindowPos({ wx + ww / 2, wy + wh / 2 }, 1, { 0.5, 0.5 }) -- (Always: the /vana window moves with a new size)
    imgui.SetNextWindowSize({ dw, dh }, 0)
    M.push_popup_style()
    imgui.PushStyleColor(M.COL.ModalWindowDimBg, { 0, 0, 0, 0 })
    local shown = imgui.BeginPopupModal('##sizekeep', nil, flags)
    imgui.PopStyleColor(1)
    if shown then
        local px, py = imgui.GetWindowPos()
        local dl = imgui.GetWindowDrawList()
        local pad = S(22)
        local x, right = px + pad, px + dw - pad
        local button_cy = py + dh - S(32)
        M.text_mid(dl, x, py + S(26), title, P.text, fonts.semi, BODY + 1)
        M.text_mid(dl, x, py + S(50), note, P.dim, fonts.text, SMALL)
        M.text_mid(dl, x, py + S(70), count, P.amber, fonts.text, SMALL)
        local kw = M.button_width('Keep', 'check') + S(8)
        local rw = M.button_width('Revert', 'reset') + S(8)
        local revert = M.button('##keep.revert', right - kw - S(8) - rw, button_cy, 'Revert', 'reset', 'ghost', true, nil, 28, rw)
                       or imgui.IsKeyPressed(526) or left <= 0
        local keep = M.button('##keep.keep', right - kw, button_cy, 'Keep', 'check', 'accent', true, nil, 28, kw)
        if keep or revert then
            M.typed_keep(keep)
            imgui.CloseCurrentPopup()
            block_game_mouse(false)
        end
        imgui.EndPopup()
    end
    M.pop_popup_style()
end

-- A bin at the end of a row (row.delete { run, tip }), asked twice as a saved row's bin is
function M.row_bin(row, id, right, cy, enabled)
    local now = clock()
    local asking = st.confirm ~= nil and st.confirm.name == 'delete:' .. id and now - st.confirm.at < 3
    local clicked, hov = M.icon_button(id .. '.delete', right - S(6), cy, 'trash', 13, P.rose, asking and P.rose or P.faint, enabled)
    if hov then
        M.tooltip(asking and 'Click again to remove it' or row.delete.tip)
    end
    if clicked then
        if asking then
            st.confirm = nil
            pcall(row.delete.run)
            M.rebuild()
        else
            st.confirm = { name = 'delete:' .. id, at = now }
        end
    end
end

-- A setting's control at the right of its row (toggle, choice, slider, colour), at the row's end as ever, and its reset
-- (M.row_reset) just before it, as a slider's is before its track. `label_end`: where the row's name ends; segments that
-- would run into it are a drop-down instead (the Keyboard hook thread's three ran over "(Linux / Proton)")
local function draw_control(page, sec, row, id, right, cy, enabled, alpha, label_end)
    local dl = imgui.GetWindowDrawList()
    local left = nil -- (the control's left edge: its reset goes before it)
    if row.kind == 'toggle' then
        local value = M.read(row)
        left = right - S(M.SW_W)
        local on, flipped = M.switch(id, left, cy, value, enabled, alpha, row.colour)
        if flipped then
            changed(row, on, true)
        end
    elseif row.kind == 'choice' then
        local value = M.read(row)
        local labels, as_segments, total, width = choice_shape(row)
        if as_segments and label_end ~= nil and right - total - S(M.RESET_W) - S(12) < label_end then
            as_segments = false
        end
        if row.arrows then
            local w = M.dropdown_arrows_width(labels)
            left = right - w
            local picked, moved = M.dropdown_arrows(id, right - w, cy, w, row.options, value, enabled, alpha)
            if moved then
                changed(row, picked, true)
            end
        elseif as_segments then
            left = right - total
            local index = 0
            local k = 0
            for _, option in ipairs(row.options) do
                if not option.sep then
                    k = k + 1
                    if option[1] == value then
                        index = k
                    end
                end
            end
            local picked, moved, over = M.segments(id, right - total, cy, labels, index, enabled, nil, alpha)
            -- an option's own tooltip (its tip) while the mouse is on it
            k = 0
            for _, option in ipairs(row.options) do
                if not option.sep then
                    k = k + 1
                    if k == over and option.tip ~= nil then
                        M.tooltip(option.tip)
                    end
                end
            end
            if moved then
                k = 0
                for _, option in ipairs(row.options) do
                    if not option.sep then
                        k = k + 1
                        if k == picked then
                            changed(row, option[1], true)
                        end
                    end
                end
            end
        else
            -- row.also: a second drop-down on the line, beside the first and as wide (Zone Name's Slide To after its Slide From);
            -- row.prefix (and its): a word dim in the box before the pick
            local also = row.also
            left = right - width - (also ~= nil and width + S(8) or 0)
            if also ~= nil then
                local picked2, moved2 = M.dropdown(id .. '.also', right - width, cy, width, also.options, M.read(also), enabled, alpha,
                                                   true, true, also.prefix ~= nil and { prefix = also.prefix } or nil)
                if moved2 then
                    changed(also, picked2, true)
                end
            end
            -- row.typed: a pencil before it, and the size's boxes in its place while that's pressed (M.typed_size)
            if row.typed == nil or not M.typed_size(row, id, left, right, cy, enabled, alpha) then
                local picked, moved = M.dropdown(id, left, cy, width, row.options, value, enabled, alpha, true, true,
                                                 row.prefix ~= nil and { prefix = row.prefix } or nil)
                if moved then
                    changed(row, picked, true)
                end
            end
            if row.typed ~= nil then
                left = left - S(M.PENCIL_W) -- (its reset before the pencil)
            end
        end
    elseif row.kind == 'slider' then
        -- (its own reset, before its track; the value's column the section's, section_value_w; row.wide: longer than the rest
        -- (data.lua's curved), as far as the row's name leaves room)
        local width = S(M.SLIDER_W)
        if row.wide ~= nil and label_end ~= nil then
            width = math.max(width, math.min(S(row.wide), right - label_end - S(16)))
        end
        if row.delete ~= nil then -- (a bin after it: a Custom Rumble event's)
            M.row_bin(row, id, right, cy, enabled)
            right = right - S(26)
        end
        draw_slider(row, id, right - width, cy, enabled, alpha, width, sec ~= nil and section_value_w(sec) or nil)
    elseif row.kind == 'range' then
        draw_range(row, id, right - S(M.SLIDER_W), cy, enabled, alpha, S(M.SLIDER_W), sec ~= nil and section_value_w(sec) or nil)
    elseif row.kind == 'colour' then
        left = draw_colour(row, id, right, cy, enabled, alpha)
    elseif row.kind == 'text' then
        -- a line typed in (Client > Discord's Application ID; data.lua), a drop-down's width (text_box)
        local width = S(M.SLIDER_W - M.RESET_W)
        left = right - width
        text_box(row, id, left, width, cy, enabled, alpha)
    elseif row.kind == 'text_pair' then
        -- two lines typed in on one row, an arrow between (a menu button's name -> its command; data.lua's own_buttons), and
        -- a bin after them: row.parts their rows (text_box), row.delete { run, tip }, asked twice as a saved row's bin is
        local first, second = S(130), S(M.SLIDER_W - M.RESET_W)
        local at = right - S(26) - second
        -- (the name's box first: Tab goes from box to box in the order they're drawn)
        text_box(row.parts[1], id .. '.1', at - S(22) - first, first, cy, enabled, alpha)
        local arrow = '\u{2192}' -- (text_mid's x is its left: the arrow centred in the gap between the boxes)
        M.text_mid(dl, at - S(11) - M.measure(arrow, fonts.text, BODY) / 2, cy, arrow, P.faint, fonts.text, BODY, alpha)
        text_box(row.parts[2], id .. '.2', at, second, cy, enabled, alpha)
        M.row_bin(row, id, right, cy, enabled)
    end
    if left ~= nil then
        M.row_reset(row, id, left - S(M.RESET_W), cy, enabled, alpha)
    end
end

-- A number setting as a small drop-down ending at `right` (a True Font line's size and outline): part.icon (the outline's
-- hollow A) or part.short in the box before its value (its " px" left out then; a size is "16 px" alone), the list every value
-- from its min to its max at its step (40 or so at most), as its format has it less the zeros after the point, part.zero
-- naming 0 ("Off"); one set outside them (typed into vanacore.ini) in it too, in its place. Every row's box is as wide for
-- one kind of part, so a page's line up. No reset of its own: its line's puts it back. Returns the box's left.
function M.number_drop(part, id, right, cy, enabled, alpha)
    local function label(v)
        if v == 0 and part.zero ~= nil then
            return part.zero
        end
        local fmt = part.fmt or '%.2f'
        local text = part.format ~= nil and part.format(v) or string.format(fmt, fmt:find('%%d') and math.floor(v + 0.5) or v)
        text = (part.short ~= nil or part.icon ~= nil) and text:gsub(' px$', '') or text
        return (text:gsub('(%.%d-)0+(%D*)$', '%1%2'):gsub('%.(%D*)$', '%1'))
    end
    local scale = S(100)
    if part.drop_options == nil or part.drop_scale ~= scale then
        local options, longest = {}, 0
        local n = math.floor((part.max - part.min) / part.step + 0.5)
        for i = 0, n, math.max(1, math.ceil((n + 1) / 40)) do
            local v = part.min + i * part.step
            options[#options + 1] = { M.format_value(part, v), label(v) }
            longest = math.max(longest, M.measure(options[#options][2], fonts.text, M.SEG_SIZE))
        end
        if part.step < 1 then -- (room for a value between its steps, from vanacore.ini or before them: an outline's 1.25 was "1...")
            longest = math.max(longest, M.measure(label(part.min + part.step / 2), fonts.text, M.SEG_SIZE))
        end
        part.drop_options, part.drop_scale = options, scale
        part.drop_look = { prefix = part.icon == nil and part.short or nil, icon = part.icon, search = false, to_pick = true, compact = true }
        -- (as M.dropdown fits a compact box to its text: its icon or word, the padding both sides, the chevron, a hair of slack)
        local fit = M.DROP_COMPACT
        local prefix_w = part.icon ~= nil and S(M.DROP_ICON_W) + S(fit.gap)
                         or part.short ~= nil and M.measure(part.short, fonts.text, M.SEG_SIZE) + S(fit.gap) or 0
        part.drop_w = prefix_w + longest + S(fit.pad) * 2 + S(fit.chevron) + S(2)
    end
    local value = M.read(part)
    local current = M.format_value(part, value)
    local list = part.drop_options
    local found = false
    for _, option in ipairs(list) do
        found = found or option[1] == current
    end
    if not found then
        list = {}
        for _, option in ipairs(part.drop_options) do
            if not found and (tonumber(option[1]) or 0) > value then
                list[#list + 1], found = { current, label(value) }, true
            end
            list[#list + 1] = option
        end
        if not found then
            list[#list + 1] = { current, label(value) }
        end
    end
    local left = right - part.drop_w
    local picked, moved = M.dropdown(id, left, cy, part.drop_w, list, current, enabled, alpha, true, true, part.drop_look)
    if moved and tonumber(picked) ~= nil then
        changed(part, tonumber(picked), true)
    end
    if M.over(left, cy - S(12), part.drop_w, S(24)) and not (imgui.IsPopupOpen ~= nil and imgui.IsPopupOpen(id .. '.list')) then
        M.tooltip(part.tip or part.label)
    end
    return left
end

-- A True Font line (data.lua: font_line): its label (row.column: the widest of the lines sharing it, so they line up), one reset for the
-- whole line (its outline's too), the font's list, Bold, Italic and (an area's) Uppercase, its size and (an area's) outline
-- as small drop-downs (M.number_drop), and on True Font's page the area's switch at the end (row.switch: off, the line greyed,
-- still settable, as a switched-off sub-panel's rows were). Each part is its own setting, its id the row's and its key.
local function draw_font_row(row, id, lx, right, cy, enabled, alpha)
    local dl = imgui.GetWindowDrawList()
    local font, size, italic, bold, upper = row.font, row.size, row.italic, row.bold, row.upper
    -- a part's own lock_if on top of the row's (the inventory count's size is every letters', its font True Font's alone)
    local function on(part)
        if not enabled or part.lock_if == nil then
            return enabled
        end
        local ok, locked = pcall(part.lock_if)
        return not (ok and locked)
    end
    if row.switch ~= nil then
        local ok, now = pcall(row.switch.get)
        now = ok and now or false
        local new, flipped = M.switch(id .. '.switch', right - S(M.SW_W), cy, now, enabled, alpha)
        if flipped then
            M.flush()
            pcall(row.switch.set, new)
            M.rebuild()
        end
        alpha = now and alpha or math.min(alpha, 0.55)
        right = right - S(M.SW_W) - S(12)
    end
    M.text_mid(dl, lx, cy, row.label, P.text, fonts.text, BODY, alpha)
    local sx = right
    for _, part in ipairs({ row.outline or false, size }) do
        if part then
            sx = M.number_drop(part, id .. '.' .. part.key, sx, cy, on(part), alpha) - S(4)
        end
    end
    -- Bold, Italic and Uppercase joined as one control (M.chip_bar), each its own button
    local chips = {}
    for _, c in ipairs({ { bold, 'B', fonts.semi }, { italic, 'I', fonts.semi_italic or fonts.italic or fonts.text }, { upper or false, 'AA', fonts.semi } }) do
        local part = c[1]
        if part then
            chips[#chips + 1] = { c[2], c[3], M.read(part), on(part), id = id .. '.' .. part.key, part = part }
        end
    end
    local x = sx - S(6) - M.chip_bar_width(chips)
    local pressed, over = M.chip_bar(x, cy, chips, alpha)
    if pressed ~= nil then
        changed(chips[pressed].part, not chips[pressed][3], true)
    end
    if over ~= nil then
        M.tooltip(chips[over].part.label)
    end
    -- the line's reset before its font's list: every part back, the size and outline too
    local label_w = M.measure(row.label, fonts.text, BODY) + S(14)
    if row.column ~= nil then
        local scale = S(100)
        if row.column.scale ~= scale then
            row.column.scale, row.column.w = scale, 0
        end
        row.column.w = math.max(row.column.w, label_w)
        label_w = row.column.w
    end
    -- what the area mostly draws (row.tip: True Font's Fonts lines) once the mouse has rested on its name, as a row's tooltip
    if row.tip ~= nil and M.over(lx, cy - S(10), label_w - S(14), S(20)) then
        local now = clock()
        if st.hover_key ~= id .. '.label' then
            st.hover_key, st.hover_since = id .. '.label', now
        elseif now - st.hover_since > 0.4 then
            M.tooltip(tip_of(row))
        end
        st.hover_seen = true
    end
    local dx = lx + label_w
    dx = dx + M.row_reset(row, id, dx, cy, enabled, alpha)
    local picked, moved = M.dropdown(id .. '.' .. font.key, dx, cy, x - S(12) - dx, font.options, M.read(font), on(font), alpha, true, true)
    if moved then
        changed(font, picked, true)
    end
end

-- A damage number kind's colours on one line (data.lua: damage_colours): its label, its colour, the gradient's second
-- colour (greyed while Gradient is off: one colour then, the first) and the Gradient checkbox at the row's end, the colours
-- in columns down the page. Each part its own setting, its id the row's and its key, its lock_if on top of the row's.
-- (On M: the main chunk is near LuaJIT's 200 locals and draw_row near its 60 upvalues.)
function M.draw_colours_row(row, id, lx, right, cy, enabled, alpha)
    if row.line then
        M.draw_colours_line(row, id, lx, right, cy, enabled, alpha)
        return
    end
    local dl = imgui.GetWindowDrawList()
    local function on(part)
        if not enabled or part.lock_if == nil then
            return enabled
        end
        local ok, locked = pcall(part.lock_if)
        return not (ok and locked)
    end
    local first, gradient, second = row.parts[1], row.parts[2], row.parts[3]
    M.text_mid(dl, lx, cy, row.label, enabled and P.text or P.dim, fonts.text, BODY, alpha)
    local bx = right - M.checkbox_width(gradient.label)
    local set, flipped = M.checkbox(id .. '.' .. gradient.key, bx, cy, gradient.label, M.read(gradient), on(gradient), alpha)
    if flipped then
        changed(gradient, set, true)
    end
    if M.over(bx, cy - S(10), right - bx, S(20)) then
        M.tooltip(tip_of(gradient) or gradient.label)
    end
    -- each colour's column as wide as a swatch and its #RRGGBB, an arrow from the first to the second
    local col = S(23) + M.measure('#DDDDDD', fonts.text, SMALL + 0.5)
    local x2 = bx - S(22) - col
    local x1 = x2 - S(26) - col
    M.row_reset(row, id, x1 - S(M.RESET_W), cy, enabled, alpha) -- (both colours and Gradient back)
    M.icon_centred(dl, x2 - S(13), cy, 'right', P.dim, 8, (on(second) and 1 or 0.4) * alpha)
    for _, at in ipairs({ { first, x1 }, { second, x2 } }) do
        local part, x = at[1], at[2]
        draw_colour(part, id .. '.' .. part.key, nil, cy, on(part), alpha, x)
        if M.over(x, cy - S(10), col, S(20)) then
            M.tooltip(tip_of(part) or part.label)
        end
    end
end

-- Colours on one line (data.lua: colours_line; the Status window's HP / MP / TP): the name, the reset (every part back),
-- the colours in their order with their values (their swatches alone where the line hasn't room, the value then in the
-- tooltip), and the switch that turns them on at the line's end (row.toggle, none for some). Each part its own setting,
-- its id the row's and its key, its lock_if (the switch off) on top of the row's.
function M.draw_colours_line(row, id, lx, right, cy, enabled, alpha)
    local dl = imgui.GetWindowDrawList()
    local function on(part)
        if not enabled or part.lock_if == nil then
            return enabled
        end
        local ok, locked = pcall(part.lock_if)
        return not (ok and locked)
    end
    M.text_mid(dl, lx, cy, row.label, enabled and P.text or P.dim, fonts.text, BODY, alpha)
    local switch = row.toggle
    if switch ~= nil then
        local sx = right - S(M.SW_W)
        local set, flipped = M.switch(id .. '.' .. switch.key, sx, cy, M.read(switch), on(switch), alpha)
        if flipped then
            changed(switch, set, true)
        end
        if M.over(sx, cy - S(10), S(M.SW_W), S(20)) then
            M.tooltip(tip_of(switch) or switch.label)
        end
        right = sx - S(16)
    end
    local colours, text, need = {}, {}, 0
    for _, part in ipairs(row.parts) do
        if part ~= switch then
            local value = M.read(part)
            colours[#colours + 1] = part
            text[#colours] = value ~= '' and value or (part.none or "Game's")
            need = need + S(35) + M.measure(text[#colours], fonts.text, SMALL + 0.5)
        end
    end
    local bare = need > right - (lx + M.measure(row.label, fonts.text, BODY) + S(M.RESET_W) + S(16))
    local x = right
    for i = #colours, 1, -1 do
        local part = colours[i]
        local w = S(23) + (bare and 0 or M.measure(text[i], fonts.text, SMALL + 0.5))
        draw_colour(part, id .. '.' .. part.key, x, cy, on(part), alpha, nil, bare)
        if M.over(x - w, cy - S(10), w, S(20)) then
            M.tooltip(part.label .. (bare and (': ' .. text[i]) or ''))
        end
        x = x - w - S(12)
    end
    M.row_reset(row, id, x + S(12) - S(M.RESET_W), cy, enabled, alpha)
end

-- A row's switches and colours after its sliders (row.extras; data.lua: a tooltip part's Size line): each switch a chip from x
-- (its letters row.chip: B, I, AA), the colours at the row's end, with their values where there's room, else their swatches alone
-- (the value in the tooltip). Each its own setting and lock, under the row's; one reset before them puts them all back (the
-- sliders have their own).
local function draw_extras(row, id, x, right, cy, enabled, alpha)
    local function on(part)
        if not enabled or part.lock_if == nil then
            return enabled
        end
        local ok, locked = pcall(part.lock_if)
        return not (ok and locked)
    end
    row.extras_reset = row.extras_reset or { parts = row.extras }
    x = x + M.row_reset(row.extras_reset, id .. '.extras', x, cy, enabled, alpha)
    local colours, text, chips = {}, {}, {}
    for _, part in ipairs(row.extras) do
        if part.kind == 'colour' then
            colours[#colours + 1] = part
        else
            local face = part.chip == 'I' and (fonts.semi_italic or fonts.italic or fonts.text) or fonts.semi
            chips[#chips + 1] = { part.chip, face, M.read(part), on(part), id = id .. '.' .. part.key, part = part }
        end
    end
    if #chips > 0 then -- (its switches joined as one control, as a True Font line's: M.chip_bar)
        local pressed, over = M.chip_bar(x, cy, chips, alpha)
        if pressed ~= nil then
            changed(chips[pressed].part, not chips[pressed][3], true)
        end
        if over ~= nil then
            M.tooltip(chips[over].part.label)
        end
        x = x + M.chip_bar_width(chips) + S(4)
    end
    local need = 0
    for i, part in ipairs(colours) do
        local value = M.read(part)
        text[i] = value ~= '' and value or (part.none or "Game's")
        need = need + S(35) + M.measure(text[i], fonts.text, SMALL + 0.5)
    end
    local bare = need > right - x - S(10)
    for i = #colours, 1, -1 do
        local part = colours[i]
        local w = S(23) + (bare and 0 or M.measure(text[i], fonts.text, SMALL + 0.5))
        draw_colour(part, id .. '.' .. part.key, right, cy, on(part), alpha, nil, bare)
        if M.over(right - w, cy - S(10), w, S(20)) then
            M.tooltip(part.label .. (bare and (': ' .. text[i]) or ''))
        end
        right = right - w - S(12)
    end
end

-- an action's button: its text, or its confirm text in red once pressed, for 5 seconds
local function draw_action(row, id, right, cy, enabled, alpha)
    -- a row.release row runs once the click is let go: Windows' own loop (a dialog) mustn't open with a button held
    if st.release == row and not imgui.IsMouseDown(0) then
        st.release = nil
        pcall(row.run)
        if row.rebuild then
            M.rebuild()
        end
    end
    local armed = st.armed
    local asking = row.confirm ~= nil and armed ~= nil and armed[1] == (row.action or row.text) and clock() < armed[2]
    local label = asking and row.confirm or row.text
    local w = M.button_width(label, row.icon)
    -- row.also (read once: a row's may come and go, Zone Lighting's Reset Zone): its width, so row.value goes left of both
    local also = row.also
    local also_w = also ~= nil and M.button_width(also.text, also.icon) + S(8) or 0
    -- row.value: what the button set (a picked file's name) left of it, with an x that clears it (row.clear)
    if row.value ~= nil then
        local dl = imgui.GetWindowDrawList()
        local ok, value = pcall(row.value)
        value = ok and value or ''
        if #value > 32 then
            value = value:sub(1, 29) .. '...'
        end
        local tw = M.measure(value ~= '' and value or 'None', fonts.text, BODY)
        local tx = right - w - also_w - S(12) - tw
        M.text_mid(dl, tx, cy, value ~= '' and value or 'None', value ~= '' and P.text2 or P.faint, fonts.text, BODY, alpha)
        if value ~= '' and row.clear ~= nil then
            local gone, hov = M.icon_button(id .. '.clear', tx - S(14), cy, 'close', 11, P.rose, P.faint, enabled)
            if hov then
                M.tooltip(row.clear_tip or 'Remove')
            end
            if gone then
                pcall(row.clear)
                if row.rebuild then
                    M.rebuild()
                end
            end
        end
    end
    -- row.also: a second button, left of this one ({ text, icon, action }: Zone Name's Show beside Preview)
    if also ~= nil then
        if M.button(id .. '.also', right - w - also_w, cy, also.text, also.icon, 'ghost', enabled, alpha)
            and also.action ~= nil and M[also.action] ~= nil then
            pcall(M[also.action])
        end
    end
    local clicked = M.button(id, right - w, cy, label, row.icon, asking and 'danger' or row.look or 'ghost', enabled, alpha)
    if clicked then
        if row.confirm ~= nil and not asking then
            st.armed = { row.action or row.text, clock() + 5 }
            return
        end
        st.armed = nil
        if row.run ~= nil and row.release then
            st.release = row
        elseif row.run ~= nil then
            pcall(row.run)
            if row.rebuild then
                M.rebuild()
            end
        elseif row.action ~= nil and M[row.action] ~= nil then
            pcall(M[row.action])
        end
    end
end

-- the widest kind's name (VanaCore, Ashita, Windower) at this scale: the kinds' column in the Addons and Plugins lists
local kind_column = { scale = nil, w = 0 }
local function kind_width()
    if kind_column.scale ~= M.scale then
        kind_column.scale, kind_column.w = M.scale, 0
        for _, kind in pairs(M.KIND_NAMES) do
            kind_column.w = math.max(kind_column.w, M.measure(kind, fonts.text, SMALL))
        end
    end
    return kind_column.w
end

-- An addon or plugin, in columns that line up down the list: its name (a click shows its panel), an addon's star (a
-- favourite's always, the others' while the mouse is on the row: addons.lua's favourites), ? for its panel, Reload
-- while it's loaded, the kind it is, and the switch that loads or unloads it (on and locked for those CatsEyeXI
-- requires). The row whose help is open is tinted.
local function draw_extension(row, id, x, w, lx, right, cy, alpha)
    local dl = imgui.GetWindowDrawList()
    local reading = M.help_showing(row)
    if reading then
        M.fill(dl, x + S(4), cy - S(ROW_H) / 2, w - S(8), S(ROW_H), P.accent_bg, S(M.ROW_ROUND), 0, 0.9)
    end
    local sx = right - S(M.SW_W)
    local on, flipped = M.switch(id, sx, cy, row.on, not row.fixed, alpha)
    if imgui.IsItemHovered() then
        M.tooltip(row.fixed and 'CatsEyeXI needs it: it stays loaded' or row.on and 'Switch off (unload it)' or 'Switch on (load it)')
    end
    if flipped then
        row.on = on
        M.set_extension(row, on)
    end
    local kind = M.KIND_NAMES[row.place or row.source] or row.source
    local kind_color = ({ windower = P.teal, ashita = P.amber, vanacore = P.accent })[row.place or row.source] or P.dim
    M.text_right_mid(dl, sx - S(12), cy, kind, row.on and kind_color or P.faint, fonts.text, SMALL, alpha)
    local rx = sx - S(12) - kind_width() - S(18)
    if row.on and not row.fixed then
        local clicked, hovered = M.icon_button(id .. '.reload', rx, cy, 'reload', 10, P.text, P.dim)
        if hovered then
            M.tooltip('Reload: unload it and load it again')
        end
        if clicked then
            M.reload_extension(row)
        end
    end
    local hx = rx - S(24)
    local help_clicked, help_hovered = M.icon_button(id .. '.help', hx, cy, 'question', 10, P.accent2, reading and P.accent or P.faint)
    if help_hovered then
        M.tooltip('Read me and details')
    end
    local fx = hx
    if row.what == 'addon' then
        fx = hx - S(24)
        local r, top = S(10), cy - S(ROW_H) / 2
        -- (always there to click, drawn or not: held, it would otherwise go, as the row isn't `over` while a button is)
        local star_hovered, star_clicked, star_held = M.hit(id .. '.fav', fx - r, cy - r, r * 2, r * 2)
        if star_clicked then
            M.favourites.toggle(row)
        end
        local favourite = M.favourites.has(row)
        if favourite or star_hovered or star_held or M.over(x, top, w, S(ROW_H)) then
            M.icon_centred(dl, fx, cy, 'star', (favourite or star_hovered) and P.amber or P.faint, 10,
                           star_hovered and not favourite and 0.6 or 1)
        end
        if star_hovered then
            M.tooltip(favourite and 'Remove from Favourites' or 'Favourite')
        end
    end
    local room = fx - S(16) - lx
    local name = M.fit(row.label, room, fonts.text, BODY)
    local name_hovered, name_clicked = M.hit(id .. '.name', lx, cy - S(10), M.measure(name, fonts.text, BODY), S(20))
    local color = reading and P.accent or name_hovered and P.accent2 or row.on and P.text or P.dim
    M.text_mid(dl, lx, cy, name, color, fonts.text, BODY, alpha)
    if help_clicked or name_clicked then
        if reading then
            M.help_close()
        else
            M.help_open(row)
        end
    end
    if M.apresets ~= nil then
        M.apresets.row_menu(row, id, x, cy - S(ROW_H) / 2, w, S(ROW_H)) -- a right-click: Favourite, the presets, Keep visible during cutscene
    end
end

-- a Pivot overlay: its name; in use, arrows to move it and a switch to take it out; the server's own locked on. Its name is
-- red while Pivot is off (row.pivot_off), as none is used then: a switched off one's fainter
local function draw_overlay(row, id, lx, right, cy, alpha)
    local dl = imgui.GetWindowDrawList()
    if row.server then
        M.switch(id, right - S(M.SW_W), cy, true, false, alpha)
        M.icon_centred(dl, lx + S(6), cy, 'lock', P.server, 9)
        M.text_mid(dl, lx + S(20), cy, row.label, row.pivot_off and P.rose or P.server, fonts.text, BODY, alpha)
        if M.over(lx, cy - S(12), right - lx, S(24)) then
            M.tooltip(row.tip)
        end
        return
    end
    local on, flipped = M.switch(id, right - S(M.SW_W), cy, row.on, true, alpha)
    if flipped then
        M.set_overlay(row.name, on)
        M.rebuild()
    end
    if row.on then
        local bx = right - S(M.SW_W) - S(16)
        local down_ok, up_ok = row.index < row.count, row.index > 1
        local down = M.icon_button(id .. '.down', bx - S(8), cy, 'down', 9, P.text, P.dim, down_ok)
        local up = M.icon_button(id .. '.up', bx - S(30), cy, 'up', 9, P.text, P.dim, up_ok)
        if down then
            M.move_overlay(row.index, 1)
            M.rebuild()
        elseif up then
            M.move_overlay(row.index, -1)
            M.rebuild()
        end
    end
    M.icon_centred(dl, lx + S(6), cy, 'folder', row.on and P.accent or P.faint, 9)
    if row.pivot_off then
        M.text_mid(dl, lx + S(20), cy, row.label, P.rose, fonts.text, BODY, row.on and alpha or (alpha or 1) * 0.5)
    else
        M.text_mid(dl, lx + S(20), cy, row.label, row.on and P.text or P.dim, fonts.text, BODY, alpha)
    end
end

-- The banner at the top of Client > VanaCore, as the README's: banner.png (the logo and VANACORE) centred and the line
-- under it, on a dark card
M.BANNER_H = 126 -- (unscaled: 16 + the picture 64 + 8 + the line 22 + 16)
local function draw_banner(row, lx, right, y)
    local dl = imgui.GetWindowDrawList()
    local bx, bw, r = lx, right - lx, S(10)
    M.fill(dl, bx, y, bw, S(M.BANNER_H), P.well, r)
    M.outline(dl, bx, y, bw, S(M.BANNER_H), P.well_edge, r)
    local cx, iy, ih = bx + bw / 2, y + S(16), S(64)
    if M.logo.banner ~= nil then
        local iw = ih * 4 -- banner.png is 1024 x 256
        dl:AddImage(M.logo.banner, { cx - iw / 2, iy }, { cx + iw / 2, iy + ih })
    else -- (banner.png couldn't be loaded)
        M.text_centred(dl, bx, iy, bw, ih, 'VANACORE', P.accent, fonts.semi, BODY + 18)
    end
    local ty = iy + ih + S(8)
    M.text_centred(dl, bx, ty, bw, S(22), row.tagline or '', P.white, fonts.semi, BODY)
end

-- At the top of Game Options > Title Screen (data.lua title_rows): two of its buttons as VanaCore draws them there, the selected
-- one and another, in the font and colours as they're set now (vana.ui.title_button), at the title screen's size or as large as fits
function M.draw_title_sample(lx, right, y, alpha)
    local dl = imgui.GetWindowDrawList()
    local gap = S(14)
    local x, tall = math.floor(lx), nil
    local room = math.floor((right - x - gap) / 2)
    y = math.floor(y)
    for which = 1, 2 do
        local texture, w, h, box_w, box_h, px, py, u, v = vana.ui.title_button(which, room)
        if texture == nil then
            break
        end
        dl:AddImage(texture, { x + px, y + py }, { x + px + w, y + py + h }, { 0, 0 }, { u, v }, M.u32(P.white, alpha))
        x, tall = x + box_w + gap, box_h
    end
    M.title_sample_h = tall or M.title_sample_h
end

-- The card at the top of Client > Discord: the status as the Discord profile shows it now (vana.discord.preview, looked at
-- twice a second): the app's picture, the title, the two lines and the time, and at its top right whether it's up. Faded
-- while it's off
M.DISCORD_H = 136 -- (unscaled: 12 + the top line 18 + 8 + the picture 84 + 14)
M.DISCORD_STATES = { off = 'Off', searching = 'Looking for Discord', shown = 'Showing now', other = 'Another character is shown' }
function M.draw_discord_card(lx, right, y)
    local dl = imgui.GetWindowDrawList()
    local now = clock()
    if st.discord == nil or now - st.discord.at >= 0.5 then
        local ok, got = pcall(vana.discord.preview)
        st.discord = { at = now, card = ok and got or {} }
    end
    local card = st.discord.card
    local w, r, fade = right - lx, S(10), card.state == 'off' and 0.4 or 1
    M.fill(dl, lx, y, w, S(M.DISCORD_H), P.well, r)
    M.outline(dl, lx, y, w, S(M.DISCORD_H), P.well_edge, r)
    M.text_mid(dl, lx + S(16), y + S(21), 'Playing', P.text2, fonts.text, SMALL, fade)
    M.text_right_mid(dl, right - S(16), y + S(21), M.DISCORD_STATES[card.state] or '', card.state == 'shown' and P.green or P.dim,
                     fonts.text, SMALL)
    local ix, iy, side = lx + S(16), y + S(38), S(84)
    local picture = nil
    if card.app == 'vanacore' then
        picture = M.logo.texture
    elseif card.app == 'catseyexi' then
        picture = M.logo.gem
    end
    if picture ~= nil then
        dl:AddImage(picture, { ix, iy }, { ix + side, iy + side }, { 0, 0 }, { 1, 1 }, M.u32(P.white, fade))
    else -- (a Custom app's own picture isn't known here)
        M.fill(dl, ix, iy, side, side, P.hover, S(8), nil, fade)
        M.icon_centred(dl, ix + side / 2, iy + side / 2, 'gamepad', P.dim, 28, fade)
    end
    -- the title, the lines there are and the time, centred beside the picture
    local tx = ix + side + S(16)
    local room = right - S(16) - tx
    local lines = { { card.title or 'Your application', P.white, fonts.semi, BODY + 2, 24 } }
    for _, key in ipairs({ 'line1', 'line2' }) do
        if card[key] ~= nil then
            lines[#lines + 1] = { card[key], P.text, fonts.text, BODY, 20 }
        end
    end
    local tall = 20 -- (the time's)
    for _, line in ipairs(lines) do
        tall = tall + line[5]
    end
    local ty = iy + (side - S(tall)) / 2
    for _, line in ipairs(lines) do
        M.text_mid(dl, tx, ty + S(line[5]) / 2, M.fit(line[1], room, line[3], line[4]), line[2], line[3], line[4], fade)
        ty = ty + S(line[5])
    end
    local played = math.max(0, os.time() - (card.start or os.time()))
    local hours, minutes, seconds = math.floor(played / 3600), math.floor(played / 60) % 60, played % 60
    M.icon_centred(dl, tx + S(7), ty + S(10), 'gamepad', P.green, 12, fade)
    M.text_mid(dl, tx + S(20), ty + S(10), hours > 0 and string.format('%d:%02d:%02d', hours, minutes, seconds)
                                           or string.format('%d:%02d', minutes, seconds), P.green, fonts.semi, SMALL, fade)
end

-- Graphics > Toggles (data.lua: layers): a line with how many are on and All off and Put back, then a chip a layer, two to a
-- line, on a dark well with a green border and tick while it's on and grey with a cross while it's off (eased between); a
-- click switches it. One
-- that can't be switched now (it needs DirectX 12, or a card it doesn't run on) is grey with a lock, and one that was on
-- before All off and is off now has an amber dot at its end. The tooltips wait for the mouse to rest, and again after a
-- click, so a video of the clicks doesn't show them.
local function draw_layers(row, id, lx, right, y)
    local dl = imgui.GetWindowDrawList()
    local now = clock()
    local function rested(key, clicked, text)
        if st.hover_key ~= key or clicked then
            st.hover_key, st.hover_since = key, now
        elseif now - st.hover_since > 0.6 and text ~= '' then
            M.tooltip(text)
        end
        st.hover_seen = true
    end
    local items, kept = row.items, M.layers.kept()
    local on, why, count, any_kept = {}, {}, 0, false
    for k, item in ipairs(items) do
        why[k] = item.why()
        on[k] = why[k] == nil and item.get()
        count = count + (on[k] and 1 or 0)
        any_kept = any_kept or kept[item.id] == true
    end
    local cy = y + S(ROW_H) / 2
    M.text_mid(dl, lx, cy, count .. ' of ' .. #items .. ' on', P.text2, fonts.text, BODY - 1)
    local bw = M.button_width('Put back', 'reset')
    local back = M.button(id .. '.back', right - bw, cy, 'Put back', 'reset', 'ghost', any_kept)
    if imgui.IsItemHovered() then
        rested(id .. '.back', back, any_kept and 'The layers that were on before All off on again, the others off'
                                    or 'Nothing to put back: All off remembers the layers that were on')
    end
    local ow = M.button_width('All off', 'power')
    local off = M.button(id .. '.off', right - bw - S(8) - ow, cy, 'All off', 'power', 'ghost', count > 0)
    if imgui.IsItemHovered() then
        rested(id .. '.off', off, 'Every layer off. The ones on now are remembered for Put back')
    end
    local gap, ch = S(LAYER_GAP), S(LAYER_H)
    local cw = math.floor((right - lx - gap * (LAYER_COLS - 1)) / LAYER_COLS)
    local top = y + S(ROW_H) + S(2)
    local flip = nil
    for k, item in ipairs(items) do
        local col, line = (k - 1) % LAYER_COLS, math.floor((k - 1) / LAYER_COLS)
        local x0, y0 = lx + col * (cw + gap), top + line * (ch + gap)
        local cw = col == LAYER_COLS - 1 and right - x0 or cw -- (the last to the page's edge: the widths are rounded down)
        local locked, was = why[k] ~= nil, kept[item.id] == true and not on[k]
        local hovered, clicked = M.hit(id .. '.' .. item.id, x0, y0, cw, ch)
        local t = M.ease(id .. '.' .. item.id .. '.on', on[k] and 1 or 0, 16)
        local lit = M.ease(id .. '.' .. item.id .. '.lit', hovered and not locked and 1 or 0, 14)
        local hue = locked and P.faint or M.mix(P.dim, P.green, t)
        local round = S(3)
        M.fill(dl, x0, y0, cw, ch, P.well, round, 0, 0.85)
        M.fill(dl, x0, y0, cw, ch, hue, round, 0, 0.06 * lit)
        if t > 0.01 then
            -- on: green from the left, fading out to the right (inset a pixel, inside the rounded outline)
            local l, r = M.u32(P.green, 0.42 * t), M.u32(P.green, 0.03 * t)
            dl:AddRectFilledMultiColor({ x0 + 1, y0 + 1 }, { x0 + cw - 1, y0 + ch - 1 }, l, r, r, l)
        end
        M.outline(dl, x0, y0, cw, ch, hue, round, 0, 1, 0.30 + 0.10 * t + 0.25 * lit)
        -- the tick or cross centred in a square as tall as the chip, the name a clear gap after it
        local ax, ay = x0 + ch / 2 + S(2), y0 + ch / 2
        M.icon_centred(dl, ax, ay, locked and 'lock' or on[k] and 'check' or 'close', hue, 9)
        local nx = ax + S(11)
        local name = M.fit(item.label, x0 + cw - S(was and 16 or 6) - nx, fonts.text, BODY - 2)
        M.text_mid(dl, nx, ay, name, locked and P.dim or M.mix(on[k] and P.text or P.text2, P.white, lit), fonts.text, BODY - 2)
        if was then
            M.circle(dl, x0 + cw - S(8), ay, S(2.5), P.amber)
        end
        if clicked and not locked then
            flip = k
        end
        if hovered then
            local lines = {}
            if locked then
                lines[#lines + 1] = why[k]
            end
            if was then
                lines[#lines + 1] = 'On before All off.'
            end
            if type(item.tip) == 'string' then
                lines[#lines + 1] = item.tip
            end
            rested(id .. '.' .. item.id, clicked, table.concat(lines, '\n'))
        end
    end
    if off then
        M.layers.all_off(items)
    elseif back then
        M.layers.put_back(items)
    elseif flip ~= nil then
        M.layers.switch({ items[flip] }, function () return not on[flip] end)
    end
end

-- a gamepad found (a status row of the Gamepads section; data.lua: "<guid>\t<kind>\t<use|idle|gone|off|disabled>"): its
-- name over what it is and its id, a tile for its icon, "In use" and a teal edge while the game reads it now; "Gamepad off"
-- or "Disabled" in rose, the row greyed, while the game reads no controller at all
local function draw_pad(row, lx, right, y)
    local PAD_STATES = { use = 'In use', idle = 'Available', gone = 'Gone', off = 'Gamepad off', disabled = 'Disabled' }
    local dl = imgui.GetWindowDrawList()
    local cy = y + S(PAD_ROW) / 2
    local entry = live_value(row)
    local guid = pad_guid(entry.text) or entry.text
    local kind = entry.text:match('^%b{}\t([^\t]*)\t') or ''
    local state = entry.text:match('%s+(%a+)$')
    local in_use = state == 'use'
    -- gone, or no controller read at all (gamepad off, disabled): the name greyed, the state in rose
    local dead = state == 'gone' or state == 'off' or state == 'disabled'
    local tile = S(28)
    if in_use then
        M.fill(dl, lx - S(8), y + S(3), right - lx + S(13), S(PAD_ROW) - S(6), P.teal, S(6), 0, 0.07)
    end
    -- in use: the tile and its icon green
    M.fill(dl, lx, cy - tile / 2, tile, tile, in_use and M.mix(P.well, P.teal, 0.18) or P.well, S(7))
    M.outline(dl, lx, cy - tile / 2, tile, tile, in_use and M.mix(P.well_edge, P.teal, 0.7) or P.well_edge, S(7))
    M.icon_centred(dl, lx + tile / 2, cy, 'gamepad', in_use and P.teal or (dead and P.faint or P.dim), 11)
    local text_x = lx + tile + S(10)
    local state_text = PAD_STATES[state] or 'Available'
    local state_colour = in_use and P.teal or (dead and P.rose or P.dim)
    local state_w = M.measure(state_text, fonts.text, SMALL)
    local room = right - text_x - state_w - S(28)
    M.text_mid(dl, text_x, cy - S(8), M.fit(row.label, room, fonts.text, BODY - 0.5), dead and P.dim or P.text, fonts.text, BODY - 0.5)
    local sub = kind ~= '' and (kind .. '  ·  ' .. guid) or guid
    M.text_mid(dl, text_x, cy + S(9), M.fit(sub, room, fonts.text, SMALL - 1), P.faint, fonts.text, SMALL - 1)
    M.text_right_mid(dl, right, cy, state_text, state_colour, fonts.text, SMALL)
    M.circle(dl, right - state_w - S(8), cy, S(2.5), in_use and P.teal or (dead and P.rose or P.faint))
end

-- a Gamepads status line's value colour: teal when it's working, rose when it's off, grey when there's nothing
local function gamepad_status_tone(label, text)
    if label == 'Game uses' then
        if text:find('^none') or text:find('^Nothing') then
            return P.rose
        end
        return (text == 'DirectInput' or text == 'XInput') and P.teal or P.dim
    elseif label == 'XInput' then
        return text:find('^slot') and P.teal or P.faint
    end
    return nil
end

-- a field in a sunken box, its text in the body font (the Export and Import dialog's, Client > Boot.txt's)
local function dialog_box(id, x, y, w, h, buffer, size, flags, focus)
    local dl = imgui.GetWindowDrawList()
    M.fill(dl, x, y, w, h, P.well, S(5))
    M.outline(dl, x, y, w, h, P.well_edge, S(5))
    imgui.SetCursorScreenPos({ x + S(2), y + S(2) })
    imgui.PushStyleColor(M.COL.FrameBg, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgHovered, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgActive, M.rgba(P.well, 0))
    imgui.PushStyleVar(M.VAR.FramePadding, { S(8), S(6) })
    imgui.PushStyleVar(M.VAR.FrameBorderSize, 0)
    M.push(fonts.text, SMALL + 0.5)
    if focus then
        imgui.SetKeyboardFocusHere()
    end
    local changed = imgui.InputTextMultiline(id, buffer, size, { w - S(4), h - S(4) }, flags)
    M.pop()
    imgui.PopStyleVar(2)
    imgui.PopStyleColor(3)
    return changed
end

-- Client > Boot.txt (data.lua): a text file to edit in a box (row.path: scripts\boot.txt), Save and Revert under it. What's
-- typed stays (st.files, by path) across page switches and rebuilds till it's saved or reverted. The file is read again
-- each second while it shows: a change made to it meanwhile (an Addons switch, a typed /addon load, the launcher) is taken
-- into a box not edited, and an edited box says so (Revert takes it up). Saved with the line ends and BOM the file had
-- (CRLF for a new one); Ctrl+S saves while typing in it. Its table is with the rows' sizes (textfile).

-- the file's text with \n line ends, whether it had \r\n and a BOM; nil when it isn't there
function textfile.read(path)
    local file = io.open(path, 'rb')
    if file == nil then
        return nil
    end
    local raw = file:read('*a') or ''
    file:close()
    local bom = raw:sub(1, 3) == textfile.BOM
    if bom then
        raw = raw:sub(4)
    end
    return (raw:gsub('\r\n', '\n')), raw:find('\r\n', 1, true) ~= nil, bom
end

-- the file as it is now into f.disk; a box not edited (and not being typed in) takes it up
function textfile.check(f, path)
    local text, crlf, bom = textfile.read(path)
    f.missing = text == nil
    if text ~= nil then
        f.crlf, f.bom = crlf, bom
    end
    f.disk = text or ''
    if f.text[1] == f.base and not f.active then
        f.text[1], f.base = f.disk, f.disk
    end
end

function textfile.save(f, path)
    local text = f.text[1]
    local out = (f.bom and textfile.BOM or '') .. (f.crlf ~= false and (text:gsub('\n', '\r\n')) or text)
    local folder = path:match('^(.+)\\[^\\]+$')
    if folder ~= nil and vana.fs ~= nil and vana.fs.create_dir ~= nil then
        pcall(vana.fs.create_dir, folder)
    end
    local file, why = io.open(path, 'wb')
    local ok = file ~= nil
    if file ~= nil then
        ok, why = file:write(out)
        file:close()
    end
    if not ok then
        f.error, f.saved = (tostring(why or 'the file is in use'):gsub('^.*: ', '')), nil -- (the reason, not the path)
        return
    end
    f.base, f.disk, f.missing, f.error, f.saved, f.checked = text, text, false, nil, clock(), clock()
end

function textfile.draw(row, id, lx, right, y)
    local dl = imgui.GetWindowDrawList()
    st.files = st.files or {}
    local f = st.files[row.path]
    if f == nil then
        f = { text = { '' }, base = '' }
        st.files[row.path] = f
    end
    local now = clock()
    if f.checked == nil or now - f.checked >= 1 then
        f.checked = now
        textfile.check(f, row.path)
    end
    local w, top, box_h = right - lx, y + S(4), S(textfile.BOX)
    dialog_box(id .. '.text', lx, top, w, box_h, f.text, #f.text[1] + 65536, 0)
    f.active = imgui.IsItemActive()
    local save = false
    if f.active and imgui.IsKeyPressed ~= nil then
        local ok, keys = pcall(imgui.GetIO)
        save = ok and keys ~= nil and keys.KeyCtrl and not keys.KeyAlt and imgui.IsKeyPressed(0x53, false) -- (Ctrl+S)
    end
    -- under the box: what state it's in on the left, Revert and Save on the right
    local cy = top + box_h + S(textfile.BAR) / 2
    local edited = f.text[1] ~= f.base
    local stale = edited and f.disk ~= f.base
    local sw = M.button_width('Save', 'save') + S(8)
    local rw = M.button_width('Revert', 'reset') + S(8)
    if M.button(id .. '.save', right - sw, cy, 'Save', 'save', 'accent', edited or f.missing, nil, 26, sw) then
        save = true
    end
    if M.over(right - sw, cy - S(13), sw, S(26)) then
        M.tooltip('Saves ' .. row.label .. ' (Ctrl+S while typing). VanaCore runs it at the next start')
    end
    if M.button(id .. '.revert', right - sw - S(8) - rw, cy, 'Revert', 'reset', 'ghost', edited, nil, 26, rw) then
        textfile.check(f, row.path)
        f.text[1], f.base, f.error = f.disk, f.disk, nil
    end
    if M.over(right - sw - S(8) - rw, cy - S(13), rw, S(26)) then
        M.tooltip('Puts the box back to ' .. row.label .. ' as it is on disk, dropping what was typed')
    end
    if save and (edited or f.missing) then
        textfile.save(f, row.path)
        edited, stale = false, false
    end
    local status, colour
    if f.error ~= nil then
        status, colour = "Couldn't save: " .. f.error, P.rose
    elseif stale then
        status, colour = 'Changed on disk while you were editing: Revert takes that up', P.amber
    elseif edited then
        status, colour = 'Unsaved changes', P.amber
    elseif f.saved ~= nil and now - f.saved < 3 then
        status, colour = 'Saved: it runs at the next start', P.green
    elseif f.missing then
        status, colour = "Not there yet: Save makes it", P.dim
    else
        local _, breaks = f.text[1]:gsub('\n', '')
        local lines = breaks + ((f.text[1] ~= '' and f.text[1]:sub(-1) ~= '\n') and 1 or 0)
        status, colour = lines .. (lines == 1 and ' line' or ' lines'), P.faint
    end
    local room = right - sw - S(8) - rw - S(12) - lx
    M.text_mid(dl, lx, cy, M.fit(status, room, fonts.text, SMALL), colour, fonts.text, SMALL)
end

-- A row: its name on the left (a dot in the margin when it takes effect at the next start), its control on the right;
-- the kinds that aren't settings drawn their own way. Returns its height.
local function draw_row(page, sec, row, x, y, w, ctx)
    local dl = imgui.GetWindowDrawList()
    local h = row_height(row, sec, note_width(w))
    if h == 0 then
        return 0
    end
    -- a row scrolled out of the page's box costs nothing: only its height is kept. A sub-panel's heading is drawn
    -- anyway, it sets whether the rows under it are greyed.
    local view_top, view_bottom = st.view_top, st.view_bottom
    if view_top ~= nil and row.kind ~= 'subheader' and (y + h < view_top or y > view_bottom) then
        return h
    end
    -- (a row with no setting of its own, a mover or a pair, goes by its first slider's too: the Main Menu's Sub-menu rows,
    -- one name in one section, were one control, their switches and eyes flipping together, 2026-10-22)
    local first = row.key == nil and row.sliders ~= nil and row.sliders[1] ~= nil and row.sliders[1].key or nil
    local key = page.id .. '.' .. (row.section or sec.title or '') .. '.' .. tostring(row.key or row.label or row.text or row.name or '')
                .. (first ~= nil and ('.' .. first) or '') .. (row.source ~= nil and ('.' .. row.source) or '')
                -- (a sub-panel's heading has its own: an effect_sub's key is its strength slider's too, and its switch at the
                -- line's end took the slider with it to its far end, Day & Night's Warmth to 2 and Darkness to 1, 2026-11-04)
                .. (row.kind == 'subheader' and '.sub' or '')
    -- (ImGui reads an id as a C string: a key with a NUL in it, a Layout slider's window and X/Y/Scale, ended there, and a window's
    -- three sliders were one control)
    local id = '##' .. (key:gsub('%z', '|'))
    local lx = x + S(LEFT)
    local right = x + w - S(RIGHT)
    local cy = y + S(ROW_H) / 2
    -- a sub-panel's heading is greyed by its panel's switch (nested, by the sub-panel it's in), never by the sub-panel before
    -- it: on True Font, an area switched off greyed the next area's switch (reported 2026-11-06)
    if row.kind == 'subheader' and row.nested ~= true then
        ctx.off = ctx.panel_off == true
        if row.own_panel == 'rows' and row.switch ~= nil then
            -- a sub-panel that works with its panel switched off (Reflections' Shiny Gear): its heading is never greyed and its
            -- rows are greyed by its own switch alone (below); the sub-panels after it by the panel's, as before
            ctx.off = false
        elseif row.own_panel and row.switch ~= nil then
            -- a headline that's a panel of its own (FSR, beside DLSS): its rows are greyed by its switch, not the section's
            local ok, on = pcall(row.switch.get)
            ctx.off = not (ok and on)
            ctx.panel_off = ctx.off
        end
    end
    local alpha, enabled = row_state(row, ctx)

    if M.mod_cards.is(row) then
        M.mod_cards.draw(row, id, lx, right, y, alpha, enabled, function (on) changed(row, on, true) end,
                         function (px, pcy) return draw_dx_pill(dl, sec, row, px, pcy) end)
        return h
    elseif row.kind == 'banner' then
        draw_banner(row, lx, right, y + S(4))
        return h
    elseif row.kind == 'discord_card' then
        M.draw_discord_card(lx, right, y + S(4))
        return h
    elseif row.kind == 'title_sample' then
        M.draw_title_sample(lx, right, y + S(8), alpha)
        return h
    elseif row.kind == 'layers' then
        draw_layers(row, id, lx, right, y)
        return h
    elseif row.kind == 'textfile' then
        textfile.draw(row, id, lx, right, y)
        return h
    elseif row.kind == 'tabs' then
        -- a tab bar: the tab clicked picked (its rows shown in place of the others: row_height), kept in settings.lua
        local picked, changed = M.tabs(id, lx - S(M.TAB_PAD) + S(4), y + S(2), right, row.labels, st.tabs[row.id] or 1, alpha)
        if changed then
            st.tabs[row.id] = picked
            st.picker = nil
            save_settings()
        end
        return h
    end

    local hovered = M.over(x, y, w, h)
    -- no hover band on a sub-panel's heading, nor on the Addons and Plugins pages' search row (controls, not a setting)
    if hovered and row.kind ~= 'subheader' and row.kind ~= 'extension_filter' and row.kind ~= 'controls' and row.kind ~= 'columns'
        and not M.BANNER_KINDS[row.kind] and not row.big and not (M.apresets ~= nil and M.apresets.KINDS[row.kind]) then
        M.fill(dl, x + S(4), y, w - S(8), h, P.hover, S(M.ROW_ROUND), 0, 0.8)
        if row.window ~= nil and vana.layout ~= nil then
            vana.layout.highlight(row.window) -- a Layout window's row: it's outlined in the game
        end
    end

    if row.kind == 'subheader' and row.headline then
        M.draw_headline(row, id, x, y, w, alpha, enabled, ctx.panel_head == true)
        return h
    elseif row.kind == 'subheader' then
        -- a sub-panel's heading (sub_room below the row above, 8 above the next: row_height): its title in capitals, semibold
        -- italic and spaced, in teal (rose for danger), then a tag, a line in the title's colour and its switch
        -- (a group's heading, Shadows' Advanced Settings, in rose too: asked for in game, 2026-11-09)
        local color = (row.danger or row.group) and P.rose or P.teal
        cy = y + sub_room(row, sec) + S(ROW_H) / 2
        local line_end = right
        local title, spacing = row.text:upper(), S(1.2)
        local sub_font = fonts.semi_italic or fonts.semi
        if row.lock_if ~= nil then -- (a heading whose rows are locked: greyed with them, Chat's Game font while True Font is on)
            local ok, locked = pcall(row.lock_if)
            if ok and locked then
                color, alpha = P.dim, math.min(alpha, 0.7) -- (grey, not the heading's green)
            end
        end
        local sw_on = nil
        if row.switch ~= nil then
            local ok, on = pcall(row.switch.get)
            sw_on = ok and on or false
            local new, flipped = M.switch(id, right - S(M.SW_W), cy, sw_on, enabled, alpha, nil, M.SW_GREEN)
            if flipped then
                M.flush()
                pcall(row.switch.set, new)
                if row.section == nil or M.LIVE_GRAPHICS[row.section] then
                    vana.graphics.reload()
                end
                M.rebuild()
            end
            line_end = right - S(M.SW_W) - S(10)
        end
        -- row.modes (Lighting's Night: Off, Dark, Bright; data.lua) in place of a switch: segments at the line's end, each
        -- its own tooltip (modes.tips)
        local over_mode = nil
        if row.modes ~= nil then
            local ok, index = pcall(row.modes.get)
            local total = M.segments_width(row.modes.labels, SMALL)
            local picked, moved, over = M.segments(id .. '.modes', right - total, cy, row.modes.labels, ok and index or 1, enabled, SMALL, alpha)
            if moved then
                M.flush()
                pcall(row.modes.set, picked)
                vana.graphics.reload()
                M.rebuild()
            end
            over_mode = over ~= nil and row.modes.tips ~= nil and row.modes.tips[over] or nil
            if over_mode ~= nil then
                M.tooltip(over_mode)
            end
            line_end = right - total - S(10)
        end
        -- reset: this sub-panel's rows (to the next sub-panel) back to their defaults, its switches left as they are (the
        -- panel's Reset, draw_heading, puts those back too; Position without the colours)
        local sub_rows, after = {}, false
        for _, other in ipairs(ctx.list or sec.rows) do
            if after then
                if other.kind == 'subheader' then
                    break
                end
                sub_rows[#sub_rows + 1] = other
            elseif other == row then
                after = true
            end
        end
        -- (the green headings have no reset: the section's own resets them all; the red ones, a group's, keep theirs)
        local no_reset = not (row.danger or row.group)
        for _, other in ipairs(M.ROW_RESETS and not M.hide_resets and not no_reset and sub_rows or {}) do
            if M.resettable(other) or other.reset ~= nil then
                local reset_clicked, reset_hovered = M.icon_button(id .. '.reset', line_end - S(8), cy, 'reset', 9, P.text, P.faint)
                if reset_clicked then
                    M.reset_rows(sub_rows)
                    st.picker = nil
                end
                if reset_hovered then
                    M.tooltip('Reset ' .. row.text .. ' to the defaults')
                end
                line_end = line_end - S(24)
                break
            end
        end
        local tx = lx
        -- (a card's heading, M.hy.row: the line across under it in place of the one after the title)
        local card_head = ctx.panel_head == true
        tx = tx + M.text_spaced(dl, tx, cy, title, color, sub_font, SMALL, alpha, spacing) + S(10)
        if row.tag ~= nil then
            M.text_mid(dl, tx, cy, row.tag, P.dim, fonts.text, SMALL - 0.5, alpha)
            tx = tx + M.measure(row.tag, fonts.text, SMALL - 0.5) + S(8)
        end
        local pill_w, over_pill = draw_dx_pill(dl, sec, row, tx, cy)
        if pill_w > 0 then
            tx = tx + pill_w + S(8)
        end
        if card_head then
            M.hline(dl, lx, right, cy + S(18), M.hy.LINE, 0.16)
        elseif line_end > tx then
            M.hline(dl, tx, line_end, cy, color, 0.8 * alpha)
        end
        local panel_tip = row.tip or M.TIPS.panels[row.text] -- (its own, where two tabs' sub-panels share a title)
        if hovered and not over_pill and over_mode == nil and panel_tip ~= nil then
            M.tooltip(panel_tip)
        end
        -- its rows greyed with its panel (ctx.off from the top of draw_row) or, a sub-panel inside another (row.nested), with
        -- that one (DLSS 5's Advanced Settings while DLSS 5 is off); and while its own switch is off
        ctx.off = ctx.off == true or (row.switch ~= nil and sw_on == false)
        return h
    elseif M.BANNER_KINDS[row.kind] then
        -- the one banner (draw.lua's M.banner: THE BANNER STANDARD)
        M.banner(dl, id, row, lx, right, y, h, note_width(w), alpha, hovered and tip_of(row) or nil)
        return h
    elseif row.kind == 'note' then
        -- an icon, then the text wrapped over as many lines as it takes
        local color = row.glyph_color == 'danger' and P.rose or row.glyph_color == 'experimental' and P.amber or P.dim
        local icon = row.glyph == 'warning' and 'warning' or row.glyph == 'favorite' and 'heart' or row.glyph == 'lock' and 'lock' or 'info'
        local lines = M.wrap_lines(row, note_width(w))
        local ly = y + S(4) + S(NOTE_LINE) / 2
        if row.glyph == 'star' then -- (a footnote to a red "*" beside a setting's name: data.lua's restart_note)
            M.text_mid(dl, lx + S(4), ly, '*', P.rose, fonts.semi, BODY + 1, alpha)
        else
            M.icon_centred(dl, lx + S(6), ly, icon, color, 10)
        end
        for _, line in ipairs(lines) do
            M.text_mid(dl, lx + S(row.glyph == 'star' and 14 or 20), ly, line, P.text2, fonts.text, BODY - 1, alpha)
            ly = ly + S(NOTE_LINE)
        end
        return h
    elseif row.kind == 'scale' then
        -- the window's scale: a left / right selector over the usual sizes, the one set shown even when it isn't one of them
        M.text_mid(dl, lx, cy, row.label, P.text, fonts.text, BODY)
        local SCALES = { 75, 90, 100, 110, 125, 150, 175, 200 }
        local percent = math.floor(M.user_scale() * 100 + 0.5)
        local step = M.arrows(id, right - S(M.ARROWS_W), cy, percent .. '%', true)
        -- its reset before it, as every setting's: 100% (the key taken out)
        if M.reset_icon(id .. '.reset', right - S(M.ARROWS_W) - S(M.RESET_W), cy, percent ~= 100, true) then
            vana.config.set('vana', 'scale', nil)
            M.compute_scale(clock(), st.screen_h or 1080, 100, true)
        end
        if step ~= 0 then
            local next_percent = nil
            if step > 0 then
                for _, p in ipairs(SCALES) do
                    if p > percent and next_percent == nil then next_percent = p end
                end
            else
                for _, p in ipairs(SCALES) do
                    if p < percent then next_percent = p end
                end
            end
            if next_percent ~= nil then
                vana.config.set('vana', 'scale', next_percent ~= 100 and tostring(next_percent) or nil)
                M.compute_scale(clock(), st.screen_h or 1080, next_percent, true)
            end
        end
        local mx = imgui.GetMousePos()
        if hovered and mx < x + w * 0.5 and row.tip ~= nil then
            M.tooltip(row.tip)
        end
        return h
    elseif row.kind == 'info' and row.chip then
        -- a state as a chip at the row's end (its value: the text and its tone), its name and edges where the settings' are
        local entry = live_value(row)
        M.text_mid(dl, lx, cy, row.label, P.text, fonts.text, BODY, alpha)
        M.state_chip(dl, right, cy, entry.text, entry.aside, alpha)
        local tip = hovered and tip_of(row) or nil
        if tip ~= nil then
            M.tooltip(tip)
        end
        return h
    elseif row.kind == 'info' then
        local entry = live_value(row)
        -- row.delete ({ tip, run }): a delete icon at the end of the row (True Font's Custom Fonts), its text before it
        local edge = row.delete ~= nil and right - S(26) or right
        if not row.big then
            M.text_mid(dl, lx, cy, row.label, P.dim, fonts.text, BODY)
        end
        local room = edge - lx - M.measure(row.label, fonts.text, BODY) - S(16)
        local full = entry.text .. (entry.aside ~= nil and ('  ' .. entry.aside) or '')
        local size = M.measure(full, fonts.text, BODY) > room and SMALL or BODY
        if row.big then -- (Client > VanaCore's Version: its label in grey and its value larger, bold, in bright yellow, centred)
            local bold, gap = fonts.bold or fonts.semi, S(8)
            local lw, vw = M.measure(row.label, fonts.text, BODY), M.measure(entry.text, bold, BODY + 4)
            local x = math.floor((lx + edge - lw - gap - vw) / 2)
            M.text_mid(dl, x, cy, row.label, P.dim, fonts.text, BODY)
            M.text_mid(dl, x + lw + gap, cy, entry.text, '#FFE04A', bold, BODY + 4)
        elseif entry.aside ~= nil then
            M.text_right_mid(dl, edge, cy, entry.aside, P.dim, fonts.text, size)
            M.text_right_mid(dl, edge - M.measure(entry.aside, fonts.text, size) - S(6), cy, entry.text, P.text, fonts.text, size)
        else
            M.text_right_mid(dl, edge, cy, entry.text, P.text, fonts.text, size)
        end
        if row.delete ~= nil then
            -- asked twice: the first click turns the icon red, a second within 3 seconds deletes
            local now = clock()
            local confirm = st.confirm
            local asking = confirm ~= nil and confirm.name == 'delete:' .. row.label and now - confirm.at < 3
            local clicked, hov = M.icon_button(id .. '.delete', right - S(6), cy, 'trash', 13, P.rose, asking and P.rose or P.faint)
            if hov then
                M.tooltip(asking and 'Click again to delete it' or row.delete.tip)
            end
            if clicked then
                if asking then
                    st.confirm = nil
                    pcall(row.delete.run)
                    M.rebuild()
                else
                    st.confirm = { name = 'delete:' .. row.label, at = now }
                end
            end
        end
        return h
    elseif row.kind == 'status' then
        if sec.title == 'Gamepads' and pad_guid(live_value(row).text) then
            draw_pad(row, lx, right, y)
            return h
        end
        local entry = live_value(row)
        M.text_mid(dl, lx, cy, row.label, P.dim, fonts.text, BODY, alpha)
        local room = right - lx - M.measure(row.label, fonts.text, BODY) - S(16)
        local size = M.measure(entry.text, fonts.text, BODY) > room and SMALL or BODY
        local tone = sec.title == 'Gamepads' and gamepad_status_tone(row.label, entry.text) or nil
        local shown = M.fit(entry.text, room - (tone ~= nil and S(14) or 0), fonts.text, size)
        M.text_right_mid(dl, right, cy, shown, tone or P.text, fonts.text, size, alpha)
        if tone ~= nil then -- a dot before the value: teal working, rose off, grey nothing
            M.circle(dl, right - M.measure(shown, fonts.text, size) - S(9), cy, S(3), tone, alpha)
        end
        return h
    elseif row.kind == 'layout' then
        -- an addon's window on the Layout page: its name, then its X, Y and Scale sliders along the row (data.lua:
        -- layout.rows). The name's tooltip says when it isn't shown or its addon places it. A chat window's place (data.lua:
        -- mover) is drawn the same, its Move switch at the row's end locking the sliders while it's off
        local title_w = S(row.title_w or LAYOUT_TITLE_W)
        local name = M.fit(row.label, title_w - S(8), fonts.text, BODY)
        local on = true
        if row.under then -- (its values under the tracks: the name and tracks lifted, the values in the room below)
            cy = cy - S(3)
            right = right - M.row_reset(row, id, right - S(M.RESET_W), cy, enabled, alpha) - S(6)
        end
        if row.toggle ~= nil then
            local ok, value = pcall(row.toggle.get)
            on = ok and value or false
            local new, flipped = M.switch(id .. '.move', right - S(M.SW_W), cy, on, enabled, alpha)
            if flipped then
                M.flush()
                pcall(row.toggle.set, new)
                on = new
            end
            right = right - S(M.SW_W)
        elseif row.modes ~= nil then
            -- (data.lua: placed) its modes at the row's end in place of the switch: Game, Chat, Custom
            local ok, index = pcall(row.modes.get)
            index = ok and index or 1
            local total = M.segments_width(row.modes.labels, SMALL)
            local picked, moved = M.segments(id .. '.mode', right - total, cy, row.modes.labels, index, enabled, SMALL, alpha)
            if moved then
                M.flush()
                pcall(row.modes.set, picked)
            end
            right = right - total
        end
        if row.toggle ~= nil or row.modes ~= nil then
            -- the row's reset before its switch: the edges (no room for one each) and the switch back
            right = right - M.row_reset(row, id, right - S(M.RESET_W), cy, enabled, alpha) - S(14)
        end
        if row.flags ~= nil then -- (an addon's window: its Lock and No Pointer Events at the row's end)
            right = right - M.icon_switches(row.flags, id .. '.flags', right, cy, enabled) - S(8)
        end
        M.text_mid(dl, lx, cy, name, (row.tag == 'Not shown' or not on) and P.dim or P.text, fonts.text, BODY, alpha)
        if (row.tag ~= nil or row.tip ~= nil or name ~= row.label) and M.over(lx, y, title_w, h) then
            M.tooltip(row.tag ~= nil and (row.label .. ' (' .. row.tag:lower() .. ')') or row.tip or row.label)
        end
        if row.drops then
            -- (row.drops: its parts are number drop-downs, each its name in its box, from the row's end back: the Buttons' Shadow)
            local dx, bar, bar_on = right, nil, false
            for k = #row.sliders, 1, -1 do
                local sub = row.sliders[k]
                local sub_on = enabled and on
                if sub.lock_if ~= nil then
                    local ok, locked = pcall(sub.lock_if)
                    sub_on = sub_on and not (ok and locked)
                end
                if sub.bar then -- (a slider among them: it takes the room left, after the row's name)
                    bar, bar_on = sub, sub_on
                else
                    dx = M.number_drop(sub, id .. '.' .. tostring(sub.key), dx, cy, sub_on, alpha) - S(6)
                end
            end
            if bar ~= nil then
                local bx = lx + title_w
                M.text_mid(dl, bx, cy, bar.label, P.dim, fonts.text, SMALL, alpha)
                local label_w = M.measure(bar.label, fonts.text, SMALL) + S(5)
                draw_slider(bar, id .. '.' .. tostring(bar.key), bx + label_w, cy, bar_on, alpha, dx - S(6) - bx - label_w, S(34))
            end
            return h
        end
        if row.under then
            -- (data.lua plate_line: a nameplate part's X, Y and Size) a third each from the name's right, the values under
            -- the tracks, no reset each (the row's, at its end), as the HUD Manager's X, Y and Scale
            local gap, slots = S(16), math.max(row.slots or 0, #row.sliders)
            local third = (right - lx - title_w - gap * (slots - 1)) / slots
            for i, sub in ipairs(row.sliders) do
                local at = lx + title_w + (third + gap) * (i - 1)
                local sub_on = enabled
                if sub.lock_if ~= nil then
                    local ok, locked = pcall(sub.lock_if)
                    sub_on = sub_on and not (ok and locked)
                end
                local label_w = M.measure(sub.label, fonts.text, SMALL) + S(row.label_gap or 5)
                M.text_mid(dl, at, cy, sub.label, P.dim, fonts.text, SMALL, alpha)
                if M.TIPS.rows[(sub.section or '') .. '.' .. (sub.key or '')] ~= nil and M.over(at, y, label_w, h) then
                    M.tooltip(M.TIPS.rows[sub.section .. '.' .. sub.key])
                end
                draw_slider(sub, id .. '.' .. (tostring(sub.key or sub.label):gsub('%z', '|')), at + label_w, cy, sub_on, alpha,
                            third - label_w, 0, true)
            end
            return h
        end
        -- the labels and the values take their widths, the tracks share what's left
        local sx, fixed = lx + title_w, 0
        for i, sub in ipairs(row.sliders) do
            sub.label_w = M.measure(sub.label, fonts.text, SMALL) + S(row.label_gap or 5)
            sub.value_w = S(sub.value_w_base or (sub.label == 'Scale' and 38 or 32))
            fixed = fixed + sub.label_w + sub.value_w + S(8) + (sub.no_reset and 0 or S(20)) + (i > 1 and S(10) or 0)
        end
        local slots = math.max(row.slots or 0, #row.sliders)
        if slots > #row.sliders then -- room kept for the slots it hasn't, as wide as its last (labelled row.slot_label)
            local last = row.sliders[#row.sliders]
            local label_w = row.slot_label ~= nil and M.measure(row.slot_label, fonts.text, SMALL) + S(row.label_gap or 5) or last.label_w
            fixed = fixed + (slots - #row.sliders) * (label_w + last.value_w + S(8) + (last.no_reset and 0 or S(20)) + S(10))
        end
        local track = math.max(S(24), (right - sx - fixed) / slots)
        for i, sub in ipairs(row.sliders) do
            if i > 1 then
                sx = sx + S(10)
            end
            local sub_on = enabled
            if sub.lock_if ~= nil then
                local ok, locked = pcall(sub.lock_if)
                sub_on = sub_on and not (ok and locked)
            end
            M.text_mid(dl, sx, cy, sub.label, P.dim, fonts.text, SMALL, alpha)
            sx = sx + sub.label_w
            local width = track + sub.value_w + S(8) + (sub.no_reset and 0 or S(20))
            -- (by its setting: two rows of a name in one section, the Chat window's Opacity and the Chat input's, were one control)
            local sub_id = id .. '.' .. (tostring(sub.key or sub.label):gsub('%z', '|'))
            if sub.kind == 'colour' then -- (a colour pair: its reset and swatch where a slider's are, so the rows line up)
                draw_colour(sub, sub_id, nil, cy, sub_on, alpha, sx + M.row_reset(sub, sub_id, sx, cy, sub_on, alpha))
            else
                draw_slider(sub, sub_id, sx, cy, sub_on, alpha, width, sub.value_w)
            end
            if M.TIPS.rows[(sub.section or '') .. '.' .. (sub.key or '')] ~= nil and M.over(sx - sub.label_w, y, sub.label_w, h) then
                M.tooltip(M.TIPS.rows[sub.section .. '.' .. sub.key])
            end
            sx = sx + width
        end
        if row.extras ~= nil then -- (its switches and colours in the slots it hasn't sliders for)
            draw_extras(row, id, sx + S(10), right, cy, enabled, alpha)
        end
        return h
    elseif row.kind == 'columns' then
        -- sliders in columns side by side (Lighting's Night: Dark night | Bright night; data.lua), each column its title,
        -- then each slider's name over its track. A column whose dim_if says so is drawn at 40% (the night not picked; 60%
        -- till fainter was asked for, 2026-11-07), still settable, as a greyed sub-panel's rows are
        local gap = S(28)
        local cw = (right - lx - gap * (#row.columns - 1)) / #row.columns
        for c, col in ipairs(row.columns) do
            local cx = lx + (c - 1) * (cw + gap)
            local ca = alpha
            if col.dim_if ~= nil then
                local ok, dim = pcall(col.dim_if)
                if ok and dim then
                    ca = math.min(ca, 0.4)
                end
            end
            M.text_mid(dl, cx, y + S(12), col.title, P.text, fonts.semi, SMALL, ca)
            if col.tip ~= nil and M.over(cx, y, M.measure(col.title, fonts.semi, SMALL), S(24)) then
                M.tooltip(col.tip)
            end
            local iy = y + S(24)
            for _, sub in ipairs(col.rows) do
                M.text_mid(dl, cx, iy + S(10), sub.label, P.text2, fonts.text, SMALL + 0.5, ca)
                local tip = M.TIPS.rows[(sub.section or '') .. '.' .. (sub.key or '')]
                if tip ~= nil and M.over(cx, iy, M.measure(sub.label, fonts.text, SMALL + 0.5), S(20)) then
                    M.tooltip(tip)
                end
                draw_slider(sub, id .. '.' .. sub.key, cx, iy + S(20) + S(ROW_H) / 2, enabled, ca, cw, S(38))
                iy = iy + S(20) + S(ROW_H)
            end
        end
        return h
    elseif row.kind == 'controls' then
        -- a panel of what the mouse does, side by side: each its keys as key caps, what it does under them
        local py, ph = y + S(2), S(CONTROLS_H)
        M.fill(dl, lx, py, right - lx, ph, P.well, S(5), 0, 0.6 * alpha)
        M.outline(dl, lx, py, right - lx, ph, P.well_edge, S(5), 0, 1, alpha)
        local n = #row.items
        local cw = (right - lx) / n
        local kh, kcy, tcy = S(22), py + S(24), py + S(52)
        for i, item in ipairs(row.items) do
            local cx = lx + cw * (i - 1)
            if i > 1 then
                M.vline(dl, cx, py + S(12), py + ph - S(12), P.well_edge)
            end
            -- the keys' width, + between them, to centre them in the column
            local total = 0
            for k, key in ipairs(item.keys) do
                total = total + M.measure(key, fonts.semi, SMALL) + S(16) + (k > 1 and S(18) or 0)
            end
            local kx = cx + (cw - total) / 2
            for k, key in ipairs(item.keys) do
                if k > 1 then
                    M.text_mid(dl, kx + S(5), kcy, '+', P.dim, fonts.text, SMALL, alpha)
                    kx = kx + S(18)
                end
                local kw = M.measure(key, fonts.semi, SMALL) + S(16)
                M.fill(dl, kx, kcy - kh / 2, kw, kh, P.bg, S(4), 0, alpha)
                M.fill(dl, kx, kcy + kh / 2 - S(2), kw, S(2), P.well_edge, S(4), 0, alpha) -- a key cap's lower lip
                M.outline(dl, kx, kcy - kh / 2, kw, kh, P.border, S(4), 0, 1, alpha)
                M.text_mid(dl, kx + S(8), kcy, key, P.hud, fonts.semi, SMALL, alpha)
                kx = kx + kw
            end
            local tw = M.measure(item.text, fonts.text, SMALL)
            M.text_mid(dl, cx + (cw - tw) / 2, tcy, item.text, P.text2, fonts.text, SMALL, alpha)
        end
        return h
    elseif row.kind == 'font' then
        draw_font_row(row, id, lx, right, cy, enabled, alpha)
        return h
    elseif row.kind == 'colours' then
        M.draw_colours_row(row, id, lx, right, cy, enabled, alpha)
        return h
    elseif row.kind == 'action' and row.big then
        -- a button alone on its line, in the middle of the page: taller, its text semibold in the danger red (Shadows'
        -- Toggle Advanced Settings; asked for, 2026-11-12). Its row.run only
        local bw = M.measure(row.text, fonts.semi, BODY + 1) + S(40)
        if M.button(id, math.floor((lx + right - bw) / 2), y + h / 2, row.text, nil, 'danger', enabled, alpha, 30, bw, fonts.semi, BODY + 1) then
            pcall(row.run)
        end
        if hovered and tip_of(row) ~= nil then
            M.tooltip(tip_of(row))
        end
        return h
    elseif row.kind == 'action' then
        if row.live ~= nil then
            -- row.live: its button's text, icon and look as what it runs is now (Demo Showcase's Play, Stop while it plays);
            -- its label as a setting's
            local ok, text, icon, look = pcall(row.live)
            if ok then
                row.text, row.icon, row.look = text, icon, look
            end
        end
        local label = row.label ~= row.text and row.label or ''
        M.text_mid(dl, lx, cy, label, (row.value ~= nil or row.live ~= nil) and enabled and P.text or P.dim, fonts.text, BODY, alpha) -- (a value: a setting's name)
        local _, over_pill = draw_dx_pill(dl, sec, row, lx + (label ~= '' and M.measure(label, fonts.text, BODY) + S(8) or 0), cy)
        draw_action(row, id, right, cy, enabled, alpha)
        if row.more ~= nil then
            -- row.more: more buttons on its line before its own, in their order (the damage numbers' tests), each its own
            -- id, and each button's tooltip its own
            local main_w = M.button_width(row.text, row.icon)
            local bx = right - main_w
            for _, more in ipairs(row.more) do
                bx = bx - S(8) - M.button_width(more.text, more.icon)
            end
            local tipped = M.over(right - main_w, cy - S(12), main_w, S(24)) and tip_of(row) or nil
            for i, more in ipairs(row.more) do
                local bw = M.button_width(more.text, more.icon)
                draw_action(more, id .. '.more' .. i, bx + bw, cy, enabled, alpha)
                if M.over(bx, cy - S(12), bw, S(24)) then
                    tipped = tip_of(more)
                end
                bx = bx + bw + S(8)
            end
            if hovered and tipped ~= nil then
                M.tooltip(tipped)
            end
        elseif hovered and not over_pill and tip_of(row) ~= nil then
            M.tooltip(tip_of(row))
        end
        return h
    elseif row.kind == 'extension' then
        draw_extension(row, id, x, w, lx, right, cy, alpha)
        return h
    elseif M.chars ~= nil and M.chars.KINDS[row.kind] then
        M.chars.draw(row, id, lx, right, y, h, cy, alpha) -- Client > Characters' list, groups and copies (characters.lua)
        return h
    elseif M.apresets ~= nil and M.apresets.KINDS[row.kind] then
        M.apresets.draw(row, id, lx, right, y, h, cy, alpha) -- the Addons page's Presets (addonpresets.lua)
        return h
    elseif row.kind == 'overlay' then
        draw_overlay(row, id, lx, right, cy, alpha)
        return h
    elseif row.kind == 'extension_filter' then
        M.draw_extension_filter(id, row.what, lx, right, cy + S(FILTER_GAP), alpha) -- the Addons and Plugins pages' search and filters (addons.lua)
        return h
    end

    -- a setting: its name (and "restart" after it when it takes effect at the next start), its control
    -- (a library plant: lit with a share; while one is shown alone, only that one)
    local lit = enabled and (row.asset == nil or M.read(row) >= 1)
    if row.asset_id ~= nil and st.grass_solo ~= nil then
        lit = enabled and row.asset_id == st.grass_solo
    end
    if row.sub then
        -- an option under the row above: a bent arrow, the name set in; dimmer only while it's locked (its lock_if: the
        -- row above off), its name as bright as any other while it can be set
        M.sub_arrow(dl, lx + S(4), cy - S(ROW_H) / 2, cy, 12, P.faint, alpha)
        M.text_mid(dl, lx + S(22), cy, row.label, lit and (row.colour or P.text) or P.dim, row.bold and fonts.semi or fonts.text, BODY, lit and alpha or alpha * 0.6)
    else
        -- (row.colour: its name in that colour, its switch's track too, draw_control: the Buttons tabs' Enable; row.bold: its
        -- name in the semibold, True Font's Disable)
        M.text_mid(dl, lx, cy, row.label, lit and (row.colour or P.text) or P.dim, row.bold and fonts.semi or fonts.text, BODY, alpha)
    end
    if row.restart then
        -- (after the name where it's drawn: a sub row's is set in)
        M.text_mid(dl, (row.sub and lx + S(22) or lx) + M.measure(row.label, row.bold and fonts.semi or fonts.text, BODY) + S(5), cy - S(1), '*', row.restart_red and P.rose or P.amber,
                   fonts.semi, BODY + 1, alpha)
    end
    if row.asset_own then
        -- a red × beside the name: the plant out of the library, asked twice
        local now = clock()
        local confirm = st.confirm
        local asking = confirm ~= nil and confirm.name == 'asset:' .. row.asset_id and now - confirm.at < 3
        local xx = lx + M.measure(row.label, fonts.text, BODY) + S(16)
        local clicked, hov = M.icon_button(id .. '.delete', xx, cy, 'close', 11, P.rose, asking and P.rose or P.faint)
        if hov then
            M.tooltip('Delete this plant from your library (config\\grass\\' .. row.asset_id .. '.json)')
        end
        if clicked then
            if asking then
                st.confirm = nil
                delete_asset(row.asset_id)
            else
                st.confirm = { name = 'asset:' .. row.asset_id, at = now }
            end
        end
    end
    -- a library plant's eye, after its name (and ×): it alone, whole, till clicked again or the window closes (M.grass_solo)
    local after = row.asset_own and 22 or 0
    if row.asset_id ~= nil and vana.graphics.grass_solo ~= nil then
        local alone = st.grass_solo == row.asset_id
        local ex = lx + M.measure(row.label, fonts.text, BODY) + S(after + 16)
        local clicked, hov = M.icon_button(id .. '.solo', ex, cy, 'eye', 11, P.teal, alone and P.teal or P.faint, enabled)
        if hov then
            M.tooltip(alone and 'Showing only this one: click to put the mix back' or 'Show only this one, to see what it looks like')
        end
        if clicked then
            M.grass_solo(not alone and row.asset_id or nil)
        end
        after = after + 22
    end
    -- the renderer it needs, after the name (and its "*", × or eye)
    local name_end = (row.sub and lx + S(22) or lx) + M.measure(row.label, fonts.text, BODY)
    local pill_x = name_end + S(after > 0 and after + 8 or row.restart and 18 or 8)
    local pill_w, over_pill = draw_dx_pill(dl, sec, row, pill_x, cy)
    -- where the name and what's after it (its "*", ×, eye, pill) end: the control mustn't run into it
    local label_end = pill_w > 0 and pill_x + pill_w or name_end + S(after > 0 and after or row.restart and 14 or 0)
    if row.hint ~= nil then
        -- a short note after all that, dim and smaller (data.lua's hinted: Max FPS's "before frame gen")
        local hx = label_end + S(8)
        M.text_mid(dl, hx, cy, row.hint, P.dim, fonts.text, SMALL - 0.5, alpha)
        label_end = hx + M.measure(row.hint, fonts.text, SMALL - 0.5)
    end
    if sec.title == 'Gamepads' and row.key == 'gamepad.guid' then
        -- the rescan beside the choice (the Rescan gamepads action's), locked while gamepads are disabled
        local pads_off = (tonumber(vana.config.get('input', 'gamepad.disable') or '') or 0) ~= 0
        local clicked, hov = M.icon_button(id .. '.rescan', right - S(5), cy, 'reload', 11, P.text, P.dim, not pads_off)
        if hov and not pads_off then
            M.tooltip('Looks for gamepads again, as plugging one in does')
        end
        if clicked then
            pcall(M.gamepad_rescan)
        end
        right = right - S(26)
    end
    draw_control(page, sec, row, id, right, cy, enabled, alpha, label_end)

    -- the description as a tooltip, once the mouse has rested on the name's side of the row (the pill has its own)
    local mx = imgui.GetMousePos()
    if hovered and not over_pill and mx < x + w * 0.5 then
        local text = tip_of(row)
        if text ~= nil then
            local now = clock()
            if st.hover_key ~= key then
                st.hover_key, st.hover_since = key, now
            elseif now - st.hover_since > 0.4 then
                M.tooltip(text)
            end
            st.hover_seen = true
        end
    end
    return h
end

-------------------------------------------------------------------------------
-- Sections
-------------------------------------------------------------------------------

local HEAD_H = 36
-- a section's title: bold italic, white, bigger than the rows' (a sub-panel's is small capitals in a band)
local function head_font() return fonts.bold_italic or fonts.semi, BODY + 5 end

-- A section's heading: its title, a tag, a line to the right, its reset and its switch at the end. Returns whether the
-- panel's effect or switch is off.
local function draw_heading(page, sec, x, y, w, over_title)
    local dl = imgui.GetWindowDrawList()
    local head = sec.head
    local cy = y + S(HEAD_H) / 2 + S(2)
    local alpha, enabled = row_state(head, {})
    local off = false
    local line_end = x + w - S(RIGHT)
    local switch_id = '##' .. sec.key .. '.switch'
    if head.effect then
        -- an effect's switch: on while it isn't switched off and its strength is above 0
        local on = M.effect_on(head)
        local new, flipped = M.switch(switch_id, line_end - S(M.SW_W), cy, on, enabled, alpha, nil, M.SW_GREEN)
        if flipped then
            M.flush()
            M.set_effect(head, new)
            vana.graphics.reload()
            M.rebuild()
        end
        off = not on
        line_end = line_end - S(M.SW_W) - S(10)
    elseif head.switch ~= nil then
        local ok, on = pcall(head.switch.get)
        on = ok and on or false
        local new, flipped = M.switch(switch_id, line_end - S(M.SW_W), cy, on, enabled, alpha, nil, M.SW_GREEN)
        if flipped then
            M.flush()
            pcall(head.switch.set, new)
            if head.section == nil or M.LIVE_GRAPHICS[head.section] then
                vana.graphics.reload()
            end
            M.rebuild()
        end
        off = not on
        line_end = line_end - S(M.SW_W) - S(10)
    end
    -- reset: this section's settings back to their defaults
    local has_settings = false
    for _, row in ipairs(sec.rows) do
        if M.resettable(row) or row.reset ~= nil then
            has_settings = true
            break
        end
    end
    -- Reset: everything in the panel back to its default, its switches too (data.lua reset_rows with switches) and the
    -- settings its heading names that aren't on the panel (reset_also); the heading's own switch (the panel's on/off) stays as
    -- it is. A button with its name, asked twice as Vanilla UI is. Till 2026-11-23 an arrow that left every switch, so a
    -- player's "reset your shadows" kept Blend with the game's shading on ("the main reset on the top should reset
    -- EVERYTHING for that category"). A sub-panel's arrow (draw_row's, on its line) still leaves its switches.
    if has_settings or M.resettable(head) then
        local now, confirm_id = clock(), '##reset.' .. sec.key
        local asking = st.confirm ~= nil and st.confirm.name == confirm_id and now - st.confirm.at < 3
        local bw = math.max(M.button_width('Reset', 'reset'), M.button_width('Sure?', 'reset'))
        local clicked = M.button('##' .. sec.key .. '.reset', line_end - bw, cy, asking and 'Sure?' or 'Reset', 'reset',
                                 asking and 'danger' or 'neutral', true, nil, nil, bw)
        if imgui.IsItemHovered() then
            M.tooltip(asking and 'Click again to put everything in ' .. sec.title .. ' back to its default'
                      or 'Everything in ' .. sec.title .. ' back to its default, its switches too.'
                         .. ((head.effect or head.switch ~= nil) and '\nThe switch beside this stays as it is.' or ''))
        end
        if clicked then
            if asking then
                st.confirm = nil
                local rows = { head }
                for _, row in ipairs(with_assets(sec.rows)) do
                    rows[#rows + 1] = row
                end
                M.reset_rows(rows, true)
                st.picker = nil
            else
                st.confirm = { name = confirm_id, at = now }
            end
        end
        line_end = line_end - bw - S(10)
    end
    -- an addon's page (Layout's section): Unload beside the reset, what its switch on the List does when switched off
    -- (unloaded, and not loaded at the next start either). Its windows go with it, so the List shows after.
    local ext = page.id == 'addons' and head.extension or nil
    if ext ~= nil and not M.extension_fixed(ext.what, ext.name) then
        local unload_clicked, unload_hovered = M.icon_button('##' .. sec.key .. '.unload', line_end - S(8), cy, 'eject', 9, P.rose, P.faint)
        if unload_clicked then
            M.flush()
            M.set_extension({ what = ext.what, name = ext.name, source = ext.source }, false)
            st.sub[page.id] = ADDONS_ALL.title
            M.layout.page = 'list'
            st.picker = nil
            save_settings()
            M.rebuild()
        end
        if unload_hovered then
            M.tooltip('Unload ' .. ext.name .. ' (as its switch on the List: it stays off at the next start)')
        end
        line_end = line_end - S(24)
    end
    -- the title lines up with the rows' names
    local tx = x + S(LEFT)
    local title_color = head.danger and P.rose or head.warn and P.amber or P.white
    local head_face, head_size = head_font()
    -- the panel (M.hy.card): a line under the heading in a card's (a page's title, 'title' mode, is a card of its
    -- own with only the title in it: no line)
    local card = M.hy.mode ~= nil
    local titled = card and M.hy.mode == 'title'
    local function title_draw(px, text, colour)
        text = M.hy.caps(text) -- (titles in capitals)
        M.text_mid(dl, px, cy, text, colour, head_face, head_size, alpha)
        return M.measure(text, head_face, head_size)
    end
    local title_w = M.measure(M.hy.caps(sec.title), head_face, head_size)
    if over_title ~= nil then
        M.text_mid(dl, tx, cy, over_title, P.dim, fonts.text, SMALL)
        tx = tx + M.measure(over_title, fonts.text, SMALL) + S(6)
    end
    local hovered = M.over(tx, cy - S(12), title_w, S(24)) -- (the title: its tooltip)
    if head.parts ~= nil then
        -- a title in parts, each green while it's the one running (DLSS / FSR: one or the other), else white: no title is greyed
        local px = tx
        for _, part in ipairs(head.parts) do
            local ok, active = pcall(part[2] or function () return false end)
            local colour = (ok and active) and P.green or title_color
            px = px + title_draw(px, part[1], colour)
        end
        title_w = px - tx
    else
        title_draw(tx, sec.title, off and M.mix(title_color, P.dim, 0.5) or title_color)
    end
    tx = tx + title_w + S(8)
    if head.icon ~= nil then
        M.icon_centred(dl, tx + S(6), cy, head.icon, P.dim, 10, alpha)
        tx = tx + S(20)
    end
    if head.warn and not head.danger then
        M.text_mid(dl, tx, cy, 'in progress', P.amber, fonts.text, SMALL - 0.5, alpha)
        tx = tx + M.measure('in progress', fonts.text, SMALL - 0.5) + S(8)
    end
    local pill_w, over_pill = draw_dx_pill(dl, sec, head, tx, cy)
    if pill_w > 0 then
        tx = tx + pill_w + S(8)
    end
    -- a tag after the title (a string, or a function that says it as it's drawn: the Addons list's "7 of 31 loaded")
    local tag = head.tag
    if type(tag) == 'function' then
        local ok, text = pcall(tag)
        tag = ok and text or nil
    end
    if type(tag) == 'string' and tag ~= '' then
        M.text_mid(dl, tx, cy, tag, P.dim, fonts.text, SMALL - 0.5, alpha)
        tx = tx + M.measure(tag, fonts.text, SMALL - 0.5) + S(8)
    end
    if hovered and not over_pill and M.TIPS.panels[sec.title] ~= nil then
        M.tooltip(M.TIPS.panels[sec.title])
    end
    if not card and line_end > tx then -- (main titles have no line)
        M.hline(dl, tx, line_end, cy, P.line)
    end
    return off
end

-- A sub-panel's heading drawn as a section's is (row.headline: DLSS 5 in the DLSS panel): the bold title, its Reset
-- button (row.reset, asked twice) and its switch at the line's end, a line between. It greys nothing after it. Its height
-- is row_height's (8 above, HEAD_H, 2 below). A field of M: this chunk is near LuaJIT's 200 locals.
M.draw_headline = function (row, id, x, y, w, alpha, enabled, carded)
    local dl = imgui.GetWindowDrawList()
    local cy = y + S(8) + S(HEAD_H) / 2 + S(2)
    local line_end = x + w - S(RIGHT)
    local off = false
    if row.switch ~= nil then
        local ok, on = pcall(row.switch.get)
        on = ok and on or false
        local new, flipped = M.switch(id .. '.switch', line_end - S(M.SW_W), cy, on, enabled, alpha, nil, M.SW_GREEN)
        if flipped then
            M.flush()
            pcall(row.switch.set, new)
            if row.section == nil or M.LIVE_GRAPHICS[row.section] then
                vana.graphics.reload()
            end
            M.rebuild()
        end
        off = not on
        line_end = line_end - S(M.SW_W) - S(10)
    end
    if row.reset ~= nil then
        local now, confirm_id = clock(), id .. '.reset'
        local asking = st.confirm ~= nil and st.confirm.name == confirm_id and now - st.confirm.at < 3
        local bw = math.max(M.button_width('Reset', 'reset'), M.button_width('Sure?', 'reset'))
        local clicked = M.button(id .. '.button', line_end - bw, cy, asking and 'Sure?' or 'Reset', 'reset',
                                 asking and 'danger' or 'neutral', true, nil, nil, bw)
        if imgui.IsItemHovered() then
            M.tooltip(asking and 'Click again to put everything in ' .. row.text .. ' back to its default'
                      or 'Everything in ' .. row.text .. ' back to its default.\nThe switch beside this stays as it is.')
        end
        if clicked then
            if asking then
                st.confirm = nil
                pcall(row.reset)
                st.picker = nil
            else
                st.confirm = { name = confirm_id, at = now }
            end
        end
        line_end = line_end - bw - S(10)
    end
    local head_face, head_size = head_font()
    local tx = x + S(LEFT)
    local title = M.hy.caps(row.text) -- (titles in capitals)
    local title_w = M.measure(title, head_face, head_size)
    local hovered = M.over(tx, cy - S(12), title_w, S(24))
    -- (green_on: its title green while its switch is on)
    local colour = (row.green_on and not off) and P.green or P.white
    M.text_mid(dl, tx, cy, title, colour, head_face, head_size) -- (full alpha: a panel's heading isn't greyed with its rows)
    tx = tx + title_w + S(8)
    if hovered and M.TIPS.panels[row.text] ~= nil then
        M.tooltip(M.TIPS.panels[row.text])
    end
    if not carded and line_end > tx then -- (carded: no line)
        M.hline(dl, tx, line_end, cy, P.line)
    end
end

-- a section: its heading (none for the rows before the first), then its rows; returns its height
-- A group's rows (list[a..b], under its heading: Shadows' Advanced Settings) inset in a sunken box, as the status rows
-- are: their heights first, then the box, then the rows drawn narrower inside it. A field of M, not a local: this chunk is
-- near LuaJIT's 200 locals. Returns the y after.
M.draw_group = function (page, sec, list, a, b, x, y, w, ctx)
    -- the box from the page's names to its controls' ends (lx to right: draw_row), as its heading's line runs, so it stands
    -- off the page's edges (it ran to them, the divider and the scrollbar: asked for in game, 2026-11-09); the rows set
    -- in so their hover band (4 in from a row's edges: draw_row) stands 6 off the box on every side
    local inset, inset_right = S(LEFT) + S(2), S(RIGHT) + S(2)
    local room = note_width(w - inset - inset_right)
    local total = 0
    for k = a, b do
        total = total + row_height(list[k], sec, room)
    end
    local bx, by = x + S(LEFT), y + S(2)
    local bw, bh = w - S(LEFT) - S(RIGHT), total + S(14)
    local view_top, view_bottom = st.view_top, st.view_bottom
    if view_top == nil or (by + bh >= view_top and by <= view_bottom) then
        local dl = imgui.GetWindowDrawList()
        -- (darker than the status rows' box: P.side_l, the list of pages' left edge, solid; asked for in game, 2026-11-09)
        local status = list[a].kind == 'status'
        M.fill(dl, bx, by, bw, bh, status and P.well or P.side_l, S(5), 0, status and 0.7 or 1)
        M.outline(dl, bx, by, bw, bh, P.line, S(5))
    end
    local ry = y + S(8)
    local drawn = false
    for k = a, b do
        local rh = draw_row(page, sec, list[k], x + inset, ry, w - inset - inset_right, ctx)
        -- (list[a].box_lines, the Addons list: a faint line between one row and the next, as a panel's rows have)
        if list[a].box_lines and rh > 0 then
            if drawn and (view_top == nil or (ry >= view_top and ry <= view_bottom)) then
                M.hline(imgui.GetWindowDrawList(), x + inset + S(LEFT), x + w - inset_right - S(RIGHT), ry, M.hy.LINE, 0.07)
            end
            drawn = true
        end
        ry = ry + rh
    end
    return math.max(ry, by + bh) + S(6)
end

-- `hy`: where the sections are panels (M.hy.begin: ctx.cards)
local function draw_section(page, sec, x, y, w, over_title, rows, hy)
    local ry = y
    M.hide_resets = sec.title == 'DLSS' -- (no reset icons beside the DLSS panel's settings: draw.lua reset_icon)
    local ctx = { off = false, panel_off = false } -- (panel_off: the heading's switch or effect, for each sub-panel's: draw_row)
    -- status rows (what the panel reports, not a setting: DLSS's Resolution and Frame generation, the gamepads) sit in
    -- a sunken box, a run of them in one
    local list = M.with_shadows(rows or sec.rows)
    ctx.list = list -- (a sub-panel's reset: the rows under it, as drawn)
    M.hy.mode = nil
    local cards = hy and M.hy.begin(ctx, page, sec, list, x, w, rows) or nil
    -- (a bare heading isn't drawn but in a search's results: Client > VanaCore's, the banner under it says it)
    if sec.head ~= nil and not (sec.head.bare and st.search[1] == '') then
        -- (the heading in a card: with the rows after it, or alone when the cards are the sub-panels' under it)
        if cards ~= nil then
            M.hy.open(cards, cards.key .. '|head', y, S(HEAD_H) + S(2) + (cards.mode == 'card' and M.hy.span(cards, 1, false) + S(2) or 0))
        end
        local off = draw_heading(page, sec, x, y, w, over_title)
        ctx.off, ctx.panel_off = off, off
        ry = y + S(HEAD_H) + S(2)
        if cards ~= nil and cards.mode == 'title' then
            M.hy.close(cards, ry)
            ry = ry + S(10) -- (room before the cards)
        elseif cards ~= nil then
            ry = ry + S(M.hy.TITLE_PAD) -- (room under the title)
        end
    end
    local i = 1
    while i <= #list do
        local row = list[i]
        if cards ~= nil then
            M.hy.row(ctx, row, i, ry)
        end
        if row.kind == 'status' then
            local j, total = i, 0
            while j <= #list and list[j].kind == 'status' do
                total = total + row_height(list[j], sec, note_width(w))
                j = j + 1
            end
            if total > 0 then
                ry = M.draw_group(page, sec, list, i, j - 1, x, ry, w, ctx)
            end
            i = j
        elseif row.box_span and st.search[1] == '' then
            -- this row and the ones after it (box_span in all) in a box of their own (the main menu's Font line and its shadow, the Addons list)
            local last = math.min(#list, i + row.box_span - 1)
            local shown = 0 -- (another tab's box, its rows with no height: nothing to draw)
            for k = i, last do
                shown = shown + row_height(list[k], sec, note_width(w))
            end
            if shown > 0 then
                ry = M.draw_group(page, sec, list, i, last, x, ry + S(8), w, ctx) -- (room above it, under the row before)
            end
            i = last + 1
        elseif row.boxed and st.search[1] == '' then
            -- one row alone in the Advanced Settings' box (Disable True Font)
            ry = M.draw_group(page, sec, list, i, i, x, ry, w, ctx)
            i = i + 1
        elseif row.group and st.search[1] == '' then
            -- a group of sub-panels (Shadows' Advanced Settings): its heading, then its rows inset in a box (M.draw_group)
            -- up to a sub-panel that isn't in it, a heading or the status rows. A heading hidden by its show_if (no
            -- height: M.toggle_group's button hasn't shown it) takes its rows with it; a search finds them all the same
            local hidden = row_height(row, sec, note_width(w)) == 0
            ry = ry + draw_row(page, sec, row, x, ry, w, ctx)
            local j = i + 1
            while j <= #list and list[j].kind ~= 'status' and list[j].kind ~= 'header'
                and not (list[j].kind == 'subheader' and not list[j].in_group) do
                j = j + 1
            end
            if not hidden then
                ry = M.draw_group(page, sec, list, i + 1, j - 1, x, ry, w, ctx)
            end
            i = j
        else
            local rh = draw_row(page, sec, row, x, ry, w, ctx)
            ry = ry + rh
            -- (a panel's rows: a faint line between one and the next)
            if cards ~= nil and cards.cur ~= nil and rh > 0 and i < #list and not M.hy.NOSEP[row.kind] and not M.mod_cards.is(row) and list[i + 1].kind ~= 'subheader' then
                M.hline(imgui.GetWindowDrawList(), x + S(LEFT), x + w - S(RIGHT), ry, M.hy.LINE, 0.07)
            end
            i = i + 1
        end
    end
    if cards ~= nil then
        M.hy.finish(cards, ry)
    end
    M.hide_resets = false
    return ry - y + S(4)
end


-------------------------------------------------------------------------------
-- The Presets page: its Presets (save, the saved ones, the bundled ones) and its Import, the two in its list
-------------------------------------------------------------------------------

-- Bundled presets: Low, Medium, High and Max (QUALITY: some of GFX) as a list under the saved ones; the one the graphics
-- settings are at with a green tick, as a loaded saved preset has. Returns the height drawn.
presets.BUNDLED_WORDS = {
    'Effects off, draw distance 1x',
    'Lighter shadows, draw distance 3x',
    "VanaCore's defaults",
    'Everything up, draw distance 8x, FXAA',
}

function presets.draw_bundled(x, y, w)
    local dl = imgui.GetWindowDrawList()
    local now = clock()
    local lx, right = x + S(LEFT), x + w - S(RIGHT)
    local at = y
    M.text_mid(dl, lx, at + S(HEAD_H) / 2 + S(2), M.hy.caps('Bundled presets'), P.white, head_font())
    at = at + S(HEAD_H) + S(2) + S(M.hy.TITLE_PAD)
    local now_at = quality_now()
    -- a line: its name loads it (white and underlined under the mouse), then its words; what it sets at the right
    local function line(name, words, ticked, enabled, tip)
        local cy = at + S(ROW_H) / 2
        if M.over(x, at, w, S(ROW_H)) then
            M.fill(dl, x + S(4), at, w - S(8), S(ROW_H), P.hover, S(M.ROW_ROUND), 0, 0.8)
        end
        local name_w = M.measure(name, fonts.text, BODY)
        local over, clicked = M.hit('##bundled.' .. name .. '.name', lx - S(4), at, name_w + S(8), S(ROW_H))
        local colour = (over and enabled) and P.white or P.cyan
        M.text_mid(dl, lx, cy, name, colour, fonts.text, BODY)
        if ticked then -- (the settings as they are: a green tick after its name)
            M.icon_centred(dl, lx + name_w + S(10), cy, 'check', P.green, 11)
            name_w = name_w + S(16)
        end
        if over then
            if enabled then
                M.hline(dl, lx, lx + name_w, cy + S(BODY) / 2 + S(1), colour, 0.7)
            end
            M.tooltip(tip)
        end
        M.text_mid(dl, lx + name_w + S(8), cy, words, P.faint, fonts.text, SMALL)
        local flash = st.flash
        local loaded = flash ~= nil and flash.name == name and flash.what == 'loaded' and now - flash.at < 2.5
        M.text_right_mid(dl, right, cy, loaded and 'loaded' or 'GFX', loaded and P.teal or P.faint, fonts.text, SMALL)
        at = at + S(ROW_H)
        return clicked and enabled
    end
    local enabled = M.effects_available()
    for i, name in ipairs(QUALITY.names) do
        if line(name, presets.BUNDLED_WORDS[i], i == now_at, enabled,
                enabled and ('Load ' .. name .. ': shadows, occlusion, fog, bloom, god rays, reflections, texture filtering, draw distance, anti-aliasing and glow together.\nNot the resolution, DLSS or the renderer.')
                or "Needs VanaCore's renderer") then
            if apply_quality(i) then
                st.flash = { name = name, what = 'loaded', at = now }
            else
                presets.not_loaded(name)
            end
        end
    end
    return at - y
end

-- Vanilla UI, a button of its own under them (asked 2026-12-18): Game Options and HUD Layout back to the game's own look, asked
-- twice, as Delete is. Returns the height drawn.
function presets.draw_vanilla(x, y, w)
    local dl = imgui.GetWindowDrawList()
    local now = clock()
    local lx, right = x + S(LEFT), x + w - S(RIGHT)
    M.text_mid(dl, lx, y + S(HEAD_H) / 2 + S(2), M.hy.caps('Reset'), P.white, head_font())
    local at = y + S(HEAD_H) + S(2) + S(M.hy.TITLE_PAD)
    local cy = at + S(presets.SAVE_H) / 2
    local flash, confirm = st.flash, st.confirm
    local asking = confirm ~= nil and confirm.name == '##vanilla' and now - confirm.at < 3
    local done = flash ~= nil and flash.name == 'Vanilla UI' and now - flash.at < 2.5
    local vw = M.button_width('Vanilla UI', 'reset') + S(8)
    M.text_mid(dl, lx, cy, done and 'UI back to vanilla' or 'Puts your Game Options and HUD Layout back to the defaults.', done and P.teal or P.text2,
               fonts.text, SMALL + 0.5)
    local clicked = M.button('##presets.vanilla', right - vw, cy, asking and 'Sure?' or 'Vanilla UI', 'reset', asking and 'danger' or 'neutral',
                             true, nil, presets.SAVE_H, vw)
    if imgui.IsItemHovered() then
        M.tooltip(asking and 'Click again to put the UI back to the game\'s own'
                  or 'Windows in the game\'s own places, frames shown, buttons and letters the game\'s.\nThe HUD Manager\'s grid and snap stay, and so do your graphics. Save a preset first to come back to this one.')
    end
    if clicked then
        if asking then
            st.confirm = nil
            presets.vanilla_ui()
        else
            st.confirm = { name = '##vanilla', at = now }
        end
    end
    return at + S(presets.SAVE_H) - y
end

presets.SAVE_H = 30  -- the name field and Save
presets.TICKS_H = 30 -- the checkboxes' line under them
presets.ENTRY_H = 46 -- a saved preset: its name, then what it holds and when it was saved under it

-- the name field in a well of its own and Save at the end of the line, all one height; what to save under them
function presets.draw_save(id, lx, right, y)
    local dl = imgui.GetWindowDrawList()
    local now = clock()
    local gap = S(10)
    local cy = y + S(presets.SAVE_H) / 2
    local sw_ = M.button_width('Save', 'check') + S(8)
    local fh = S(presets.SAVE_H)
    local input_w = right - lx - sw_ - gap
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
    -- 64: EnterReturnsTrue (ImGui 1.92's), so the call is true on Enter alone; and Enter itself is checked, so a keystroke never saves
    local entered = imgui.InputTextWithHint('##preset.name', 'Preset name', st.presets.name, 48, 64)
    entered = entered and imgui.IsKeyPressed ~= nil and imgui.IsKeyPressed(525)
    M.pop()
    imgui.PopStyleVar(3)
    imgui.PopStyleColor(3)
    local parts = st.presets.parts
    local can = clean_name(st.presets.name[1]) ~= '' and next(parts) ~= nil
    local clicked = M.button(id .. '.save', right - sw_, cy, 'Save', 'check', 'success', can, nil, presets.SAVE_H, sw_)
    if imgui.IsItemHovered() and next(parts) == nil then
        M.tooltip('Tick something to include')
    end
    if (clicked or entered) and can and presets.save(st.presets.name[1], parts) then
        st.presets.name[1] = ''
    end
    local flash = st.flash
    if flash ~= nil and flash.what == 'saved' and now - flash.at < 2.5 then
        -- in the name field's well, at its right (the field is empty after a save)
        M.text_right_mid(dl, lx + input_w - S(10), cy, 'saved ' .. flash.name, P.teal, fonts.text, SMALL)
    end
    -- what goes in it, each a checkbox
    local ty = y + fh + S(4) + S(presets.TICKS_H) / 2
    local tx = lx
    M.text_mid(dl, tx, ty, 'Include', P.dim, fonts.text, SMALL + 0.5)
    tx = tx + M.measure('Include', fonts.text, SMALL + 0.5) + S(14)
    for _, part in ipairs(presets.PARTS) do
        local width = M.checkbox_width(part.label)
        local can_part = part.id ~= 'config' or (vana.game.options ~= nil and vana.game.character() ~= nil) -- (the character's: once it's in)
        local on, flipped = M.checkbox(id .. '.part.' .. part.id, tx, ty, part.label, parts[part.id] == true, can_part)
        if flipped then
            parts[part.id] = on or nil
        end
        if M.over(tx, ty - S(10), width, S(20)) then
            M.tooltip(part.tip)
        end
        tx = tx + width + S(18)
    end
    return fh + S(4) + S(presets.TICKS_H)
end

function presets.draw_entry(id, entry, lx, right, y)
    local dl = imgui.GetWindowDrawList()
    local now = clock()
    local cy, cy2 = y + S(15), y + S(33)
    -- its name loads it, asked first (the dialog below): white and underlined under the mouse
    local name = M.fit(entry.name, right - lx - S(230), fonts.text, BODY)
    local name_w = M.measure(name, fonts.text, BODY)
    local name_over, name_click = M.hit(id .. '.name', lx - S(4), cy - S(12), name_w + S(8), S(24))
    local colour = name_over and P.white or P.cyan
    M.text_mid(dl, lx, cy, name, colour, fonts.text, BODY)
    if name_over then
        M.hline(dl, lx, lx + name_w, cy + S(BODY) / 2 + S(1), colour, 0.7)
        M.tooltip('Load ' .. entry.name)
    end
    if name_click then
        st.dialog = { kind = 'load', entry = entry, opens = true }
    end
    -- what it holds, in green where your settings are from it (and a green tick after its name), then when it was saved
    local tx, active = lx, false
    for _, part in ipairs(presets.PARTS) do
        if entry.parts[part.id] then
            local from_it = presets.current(part.id) == entry.name
            active = active or from_it
            if tx > lx then
                M.text_mid(dl, tx, cy2, '·', P.faint, fonts.text, SMALL)
                tx = tx + M.measure('·', fonts.text, SMALL) + S(5)
            end
            M.text_mid(dl, tx, cy2, part.label, from_it and P.green or P.text2, fonts.text, SMALL)
            tx = tx + M.measure(part.label, fonts.text, SMALL) + S(5)
        end
    end
    M.text_mid(dl, tx + S(6), cy2, entry.saved, P.faint, fonts.text, SMALL)
    if active then
        M.icon_centred(dl, lx + name_w + S(10), cy, 'check', P.green, 11)
    end
    -- its buttons, icons only, no frame (each its tooltip), from the right: Delete (asked twice), Export, and Update first,
    -- in green; each brightens under the mouse (Load is the name)
    local confirm = st.confirm
    local asking = confirm ~= nil and confirm.name == entry.name and now - confirm.at < 3
    local step, size = S(28), 13
    local by = y + S(presets.ENTRY_H) / 2
    local cx = right - S(6)
    local del, del_over = M.icon_button(id .. '.delete', cx, by, 'trash', size, '#FF8A9A', asking and '#FF8A9A' or P.rose)
    if del_over then
        M.tooltip(asking and 'Click again to delete ' .. entry.name or 'Delete ' .. entry.name)
    end
    cx = cx - step
    local export, export_over = M.icon_button(id .. '.export', cx, by, 'share', size, P.white, P.text2)
    if export_over then
        M.tooltip('Export: shows ' .. entry.name .. ' as a string to copy, or saves it as a .json file in ' .. PRESETS_DIR)
    end
    cx = cx - step
    local update, update_over = M.icon_button(id .. '.update', cx, by, 'save', size, P.white, P.green)
    if update_over then
        M.tooltip('Update: saves the ' .. presets.words(entry.parts) .. ' settings you have now into ' .. entry.name)
    end
    local at = cx - S(10)
    local flash = st.flash
    if asking then
        M.text_right_mid(dl, at - S(4), by, 'Click the bin again to delete', P.rose, fonts.text, SMALL)
    elseif flash ~= nil and flash.name == entry.name and flash.what ~= 'saved' and now - flash.at < 2.5 then
        M.text_right_mid(dl, at - S(4), by, flash.what, P.teal, fonts.text, SMALL)
    end
    if update and presets.save(entry.name, entry.parts) then
        st.flash = { name = entry.name, what = 'updated', at = now }
    end
    if export then
        st.dialog = { kind = 'export', entry = entry, windows = false, text = { '' }, opens = true }
    end
    if del then
        if asking then
            st.confirm = nil
            presets.delete(entry.name)
        else
            st.confirm = { name = entry.name, at = now }
        end
    end
end

-- The page's Presets: Save, the saved presets, the bundled ones, then Vanilla UI; returns the height drawn
function presets.draw_list(x, y, w)
    local dl = imgui.GetWindowDrawList()
    if not presets.fresh or clock() - presets.shown_at > 1 then
        presets.read() -- (just come up: what another game saved meanwhile is in it)
    end
    -- the one just imported: ready, until it's loaded or deleted or the page is left
    local new = st.imported
    if new ~= nil and (presets.find(new.name) == nil or clock() - math.max(new.at, presets.shown_at) > 1) then
        st.imported, new = nil, nil
    end
    presets.shown_at = clock()
    local lx, right = x + S(LEFT), x + w - S(RIGHT)
    local at = y + S(6)
    at = at + presets.draw_save('##presets.save', lx, right, at) + S(8)
    if new ~= nil then
        new.row = new.row or { kind = 'callout', tone = 'success', title = 'Preset imported',
                               text = '"' .. new.name .. '" imported successfully and is ready. Click its name to load it.' }
        local h = M.banner_height(new.row, note_width(w))
        M.banner(dl, '##presets.imported', new.row, lx, right, at, h, note_width(w), 1)
        at = at + h + S(6)
    end
    M.text_mid(dl, lx, at + S(HEAD_H) / 2 + S(2), M.hy.caps('Saved presets'), P.white, head_font())
    at = at + S(HEAD_H) + S(2) + S(M.hy.TITLE_PAD)
    if #presets.list == 0 then
        M.icon_centred(dl, lx + S(6), at + S(ROW_H) / 2, 'info', P.dim, 10)
        M.text_mid(dl, lx + S(20), at + S(ROW_H) / 2, 'No presets yet: name the settings you have now and save them.', P.text2, fonts.text, BODY - 1)
        at = at + S(ROW_H)
    end
    for _, entry in ipairs(presets.list) do -- (a delete or an update puts a new list in its place: this frame draws the old one)
        if M.over(x, at, w, S(presets.ENTRY_H)) then
            M.fill(dl, x + S(4), at, w - S(8), S(presets.ENTRY_H), P.hover, S(M.ROW_ROUND), 0, 0.8)
        end
        presets.draw_entry('##preset.' .. entry.name, entry, lx, right, at)
        at = at + S(presets.ENTRY_H)
    end
    at = at + S(10)
    at = at + presets.draw_bundled(x, at, w) + S(14)
    at = at + presets.draw_vanilla(x, at, w)
    return at - y + S(4)
end

-- "2560 x 1440"
local function size_text(size)
    return M.share.num(size[1]) .. ' x ' .. M.share.num(size[2])
end

-- The page's Import: a string pasted, or a .json opened; what's in it under the box. Import puts the preset in the list and
-- loads nothing (asked 2027-01-02): the list says it's ready (st.imported). The addons' windows it carries are placed, and its
-- addons loaded with their settings, if switched on (both off till then: they go over yours). st.import: { text = { the box }, long (a file too
-- long for the box, kept beside it), place (the addons' windows too), addons (them and their settings too), parsed_for, data,
-- problem, count }. Once it's in, the page goes to its Presets, where it is. Returns the height drawn.
function presets.draw_import(x, y, w)
    local dl = imgui.GetWindowDrawList()
    presets.ready()
    st.import = st.import or { text = { '' } }
    local d = st.import
    local lx, right = x + S(LEFT), x + w - S(RIGHT)
    local at = y
    local function line(text, color)
        M.text_mid(dl, lx, at + S(10), text, color, fonts.text, SMALL + 0.5)
        at = at + S(20)
    end
    M.text_mid(dl, lx, at + S(HEAD_H) / 2 + S(2), M.hy.caps('Import a preset'), P.white, head_font())
    at = at + S(HEAD_H) + S(2) + S(M.hy.TITLE_PAD)
    line('Paste a preset string, or open a .json file that Export saved.', P.dim)
    at = at + S(6)
    local bh = S(150)
    dialog_box('##import.text', lx, at, right - lx, bh, d.text, 65536, 0)
    -- `text` into the box, or beside it when it's more than the box takes (an export with addons in it, a long string)
    local function take(text, name)
        d.long = #text > 60000 and text or nil
        d.text[1], d.file_name, d.parsed_for = d.long == nil and text or '', name, nil
    end
    if d.text[1] == '' then
        M.text_mid(dl, lx + S(12), at + S(16), d.long ~= nil and (d.file_name ~= nil and d.file_name .. '.json is open' or 'Pasted') or 'Paste the string here',
                   d.long ~= nil and P.text2 or P.faint, fonts.text, SMALL + 0.5)
    else
        d.long = nil
    end
    at = at + bh + S(10)
    local source = d.long or d.text[1]
    if d.parsed_for ~= source then
        d.parsed_for = source
        d.data, d.problem, d.count = parse_preset(source, d.file_name)
        d.here, d.missing = nil, nil
        d.place = d.data ~= nil and next(d.data.parts) == nil -- (on where the addons' windows are all there is)
        if d.data ~= nil and d.data.addons ~= nil then
            d.here, d.missing = M.bundle.sorted(d.data.addons)
        end
    end
    -- the buttons, at the box's foot: Paste and Open file at the left, Clear and Import at the right
    local data = d.data
    local cy = at + S(14)
    local pw_ = M.button_width('Paste', 'paste') + S(8)
    local fw = M.button_width('Open file', 'folder') + S(8)
    local cw = M.button_width('Clear', nil) + S(8)
    local iw = M.button_width('Import', 'downloading') + S(8)
    if M.button('##import.paste', lx, cy, 'Paste', 'paste', 'secondary', true, nil, 28, pw_) then
        take(imgui.GetClipboardText() or '', nil)
    end
    if imgui.IsItemHovered() then
        M.tooltip('The text you last copied, into the box')
    end
    if M.button('##import.file', lx + pw_ + S(8), cy, 'Open file', 'folder', 'ghost', true, nil, 28, fw) then
        d.pick = true
    end
    if imgui.IsItemHovered() then
        M.tooltip('A .json file Export saved (in ' .. PRESETS_DIR .. ')')
    end
    -- the dialog once the click is let go (it's taken on the press): Windows' own loop mustn't open with a button held
    if d.pick and not imgui.IsMouseDown(0) then
        d.pick = nil
        local path = pick_file()
        local text = path ~= nil and read_text(path) or nil
        if text ~= nil then
            local name = path:match('([^\\/]+)%.%w+$')
            take(text, name and (name:gsub('%.gfx$', ''):gsub('%.hud$', '')))
        end
    end
    if M.button('##import.clear', right - iw - S(8) - cw, cy, 'Clear', nil, 'ghost', d.text[1] ~= '' or d.long ~= nil, nil, 28, cw) then
        st.import = nil
        return at + S(28) - y
    end
    local import = M.button('##import.go', right - iw, cy, 'Import', 'downloading', 'accent', data ~= nil, nil, 28, iw) and data ~= nil
    at = at + S(28) + S(12)
    -- what's in the box
    if data ~= nil then
        line('"' .. data.name .. '": ' .. d.count .. (d.count == 1 and ' setting' or ' settings')
             .. (data.windows ~= nil and (', ' .. #data.windows .. (#data.windows == 1 and ' addon window' or ' addon windows')) or ''), P.teal)
        if next(data.parts) ~= nil then
            line('Holds ' .. presets.words(data.parts) .. '.', P.text2)
        end
        if presets.find(data.name) ~= nil then
            line('Replaces your preset of the same name.', P.amber)
        end
    elseif d.problem ~= nil then
        line(d.problem, P.rose)
    end
    -- the addons' windows it carries: placed now, in proportion to this screen
    if data ~= nil and data.windows ~= nil then
        at = at + S(6)
        local on, switched = M.switch('##import.place', lx, at + S(10), d.place, true)
        if switched then
            d.place = on
        end
        M.text_mid(dl, lx + S(M.SW_W) + S(10), at + S(10), 'Place the addon windows too', P.text, fonts.text, BODY - 1)
        at = at + S(22)
        local sw, sh = vana.ui.screen()
        local _, factor = M.share.fit({}, data.screen[1], data.screen[2], sw or 0, sh or 0)
        line(size_text(data.screen) == size_text({ sw or 0, sh or 0 }) and 'Made on the same resolution as yours.'
             or ('Made on ' .. size_text(data.screen) .. '; this is ' .. size_text({ sw or 0, sh or 0 }) .. ', sizes x' .. M.share.num(factor) .. '.'), P.faint)
    end
    -- the addons it carries: loaded here with their settings, those that are installed
    if data ~= nil and data.addons ~= nil then
        at = at + S(6)
        local can = #d.here > 0 and vana.game.character() ~= nil
        local on, switched = M.switch('##import.addons', lx, at + S(10), d.addons == true and can, can)
        if switched then
            d.addons = on
        end
        M.text_mid(dl, lx + S(M.SW_W) + S(10), at + S(10), 'Load its addons and use their settings', can and P.text or P.dim, fonts.text, BODY - 1)
        at = at + S(22)
        local function names(label, list, color)
            if #list > 0 then
                line(M.fit(label .. table.concat(list, ', '), right - lx, fonts.text, SMALL + 0.5), color)
                if M.over(lx, at - S(20), right - lx, S(20)) then
                    M.tooltip((table.concat(list, ', '):gsub(('[^,]*, '):rep(6), '%0\n')))
                end
            end
        end
        names('Addons: ', d.here, P.text2)
        names('Not installed here: ', d.missing, P.amber)
        line(vana.game.character() == nil and 'Log a character in to load them.' or 'Your own settings for them are kept in config\\before-import.', P.faint)
    end
    if import then
        local entry = next(data.parts) ~= nil and store_preset(data) or nil -- (an export of addons' windows alone has no preset to keep)
        local stored = next(data.parts) == nil or entry ~= nil
        if stored and d.place and data.windows ~= nil then
            local placed, factor, kept = place_windows(data)
            if placed ~= nil then
                print('VanaCore: ' .. placed .. (placed == 1 and ' addon window' or ' addon windows') .. ' placed for this screen ('
                      .. size_text(data.screen) .. ' to ' .. size_text({ vana.ui.screen() }) .. ').'
                      .. (kept ~= nil and (' The layout before is in config\\' .. kept .. '.') or ''))
            else
                print('VanaCore: ' .. tostring(factor))
            end
        end
        if stored and d.addons and data.addons ~= nil and #d.here > 0 then
            local ok, why = M.bundle.apply(data.addons, data.name, d.place and data.screen or nil, d.place and data.windows or nil)
            if not ok then
                print('VanaCore: the addons weren\'t loaded: ' .. tostring(why) .. '.')
            end
        end
        if stored then
            st.import = nil
            st.imported = entry ~= nil and { name = entry.name, at = clock() } or nil
            st.sub.presets = 'Presets'
        end
    end
    return at - y + S(4)
end

-------------------------------------------------------------------------------
-- Export and Load: the dialog over the window (st.dialog)
--   { kind = 'export', entry, windows, addons (the switches; addons: bundle.lua's collect, for the .json alone) }  the preset as a string to copy, or a .json to save
--   { kind = 'load', entry }  a saved preset's name clicked: "Load the preset: <name>", Cancel or Load
-------------------------------------------------------------------------------

local DIALOG_W, DIALOG_H = 560, 372
-- NoTitleBar, NoResize, NoMove, NoScrollbar, NoScrollWithMouse, NoCollapse, NoSavedSettings
local DIALOG_FLAGS = 1 + 2 + 4 + 8 + 16 + 32 + 256
local B64_SAMPLE = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
local INPUT_READ_ONLY = 512 -- (ImGui 1.92's number)

-- `text` broken into lines of `n` characters (the box doesn't wrap: a string is one line that scrolls); Base64 decoding
-- ignores the breaks, so what's copied from the box by hand works as well as the Copy button's
local function broken(text, n)
    return ((text:gsub(('.'):rep(n), '%0\n'):gsub('\n$', '')))
end

-- the Export box's string, again for the ticked option and the box's width
local function export_refresh(d, per_line)
    local data = share_data(d.entry, d.windows)
    d.packed = M.share.pack(data)
    d.text[1] = broken(d.packed, per_line)
    d.state = tostring(d.windows) .. '/' .. per_line
end

-- Load's question, a small dialog: its two lines, its size (as wide as the name needs), then its contents (true when
-- it's answered)
local function load_question(d)
    return 'Load the preset: ' .. d.entry.name, 'Sets your ' .. presets.words(d.entry.parts) .. ' settings to the ones it holds.'
end

local function load_size(d)
    local title, note = load_question(d)
    local w = math.max(S(360), M.measure(title, fonts.semi, BODY + 1) + S(44) + S(28), M.measure(note, fonts.text, SMALL) + S(44))
    return w, S(128)
end

local function draw_load_dialog(d, px, py, dw, dh)
    local dl = imgui.GetWindowDrawList()
    local pad = S(22)
    local x, right = px + pad, px + dw - pad
    local button_cy = py + dh - S(32)
    local title, note = load_question(d)
    M.text_mid(dl, x, py + S(26), title, P.text, fonts.semi, BODY + 1)
    M.text_mid(dl, x, py + S(50), note, P.dim, fonts.text, SMALL)
    local done = M.icon_button('##dlg.close', right - S(2), py + S(26), 'close', 11, P.rose)
    local lw = M.button_width('Load', 'download') + S(8)
    local cw = M.button_width('Cancel', nil) + S(8)
    if M.button('##dlg.cancel', right - lw - S(8) - cw, button_cy, 'Cancel', nil, 'ghost', true, nil, 28, cw) then
        done = true
    end
    if M.button('##dlg.load', right - lw, button_cy, 'Load', 'download', 'accent', true, nil, 28, lw) then
        presets.load(d.entry)
        done = true
    end
    return done
end

local function draw_dialog(wx, wy, ww, wh)
    local d = st.dialog
    if d == nil then
        return
    end
    d.frames = (d.frames or 0) + 1
    block_game_mouse(true) -- no click reaches the game while this window is open (its own buttons still work)
    local dw, dh = S(DIALOG_W), S(DIALOG_H)
    if d.kind == 'load' then
        dw, dh = load_size(d)
    end
    if d.opens then
        d.opens = false
        imgui.OpenPopup('##presetdlg')
        if d.kind == 'export' then
            local screen, list = layout_now()
            d.screen, d.count = screen, list ~= nil and #list or 0
        end
    end
    imgui.SetNextWindowPos({ wx + ww / 2, wy + wh / 2 }, 8, { 0.5, 0.5 }) -- (Appearing)
    imgui.SetNextWindowSize({ dw, dh }, 0)
    M.push_popup_style()
    imgui.PushStyleColor(M.COL.ModalWindowDimBg, { 0, 0, 0, 0.4 }) -- the screen dimmed behind the dialog: the game takes no click
    local shown = imgui.BeginPopupModal('##presetdlg', nil, DIALOG_FLAGS)
    imgui.PopStyleColor(1)
    local done = false
    if shown and d.kind == 'load' then
        local px, py = imgui.GetWindowPos()
        done = draw_load_dialog(d, px, py, dw, dh)
        if done then
            imgui.CloseCurrentPopup()
        end
        imgui.EndPopup()
    elseif shown then
        local px, py = imgui.GetWindowPos()
        local dl = imgui.GetWindowDrawList()
        local pad = S(22)
        local x, right = px + pad, px + dw - pad
        local bw, bh = right - x, S(150)
        local by = py + S(70)
        local info_cy = by + bh + S(22)
        local option_cy = info_cy + S(30)
        local button_cy = py + dh - S(32)

        M.text_mid(dl, x, py + S(26), 'Export "' .. d.entry.name .. '"', P.text, fonts.semi, BODY + 1)
        M.text_mid(dl, x, py + S(50), 'Copy the string and send it. Presets > Import turns it back into this preset.', P.dim, fonts.text, SMALL)
        if M.icon_button('##dlg.close', right - S(2), py + S(26), 'close', 11, P.rose) then
            done = true
        end

        local inner = bw - S(4) - S(16) - S(12)
        local per_line = math.max(16, math.floor(inner / (M.measure(B64_SAMPLE, fonts.text, SMALL + 0.5) / #B64_SAMPLE)) - 1)
        if d.state ~= tostring(d.windows) .. '/' .. per_line then
            export_refresh(d, per_line)
        end
        dialog_box('##dlg.text', x, by, bw, bh, d.text, #d.text[1] + 16, INPUT_READ_ONLY)
        M.text_mid(dl, x, info_cy, #d.packed .. ' characters  ·  ' .. (d.windows and d.count > 0 and 'settings and addon positions' or 'settings only')
                   .. (d.addons ~= nil and '  ·  addons go in the .json only' or ''), P.faint, fonts.text, SMALL)
        if d.copied and clock() - d.copied < 2.5 then
            M.text_right_mid(dl, right, info_cy, 'copied', P.teal, fonts.text, SMALL)
        end
        -- the addons' windows: ticked to go with it (only if some are showing or have been placed)
        local can = d.count > 0
        local on, switched = M.switch('##dlg.windows', x, option_cy, d.windows and can, can)
        if switched then
            d.windows = on
        end
        local label_x = x + S(M.SW_W) + S(10)
        M.text_mid(dl, label_x, option_cy, 'Include addon positions', can and P.text or P.dim, fonts.text, BODY - 1)
        local label_w = M.measure('Include addon positions', fonts.text, BODY - 1)
        M.text_mid(dl, label_x + label_w + S(8), option_cy,
                   can and ('(' .. d.count .. (d.count == 1 and ' window' or ' windows') .. ' placed on ' .. size_text(d.screen) .. ')')
                       or '(no addon window is showing)', P.faint, fonts.text, SMALL)
        if M.over(x, option_cy - S(10), bw, S(20)) then
            M.tooltip('Where the addons\' windows are, and the resolution they are placed on. Whoever imports it gets them in the same\nplaces in proportion to their screen, and sized for it.')
        end

        -- the addons loaded and their settings: in a file only, they're far longer than a string to paste
        local addons_cy = option_cy + S(28)
        local in_game = vana.game.character() ~= nil
        local with, flipped = M.switch('##dlg.addons', x, addons_cy, d.addons ~= nil, in_game)
        if flipped then
            d.addons, d.why = nil, nil
            if with then
                d.addons, d.why = M.bundle.collect()
            end
        end
        M.text_mid(dl, label_x, addons_cy, 'Include addons and their settings', in_game and P.text or P.dim, fonts.text, BODY - 1)
        local addons_w = M.measure('Include addons and their settings', fonts.text, BODY - 1)
        local n = d.addons ~= nil and #d.addons.addons or 0
        M.text_mid(dl, label_x + addons_w + S(8), addons_cy, d.addons ~= nil and ('(' .. n .. (n == 1 and ' addon' or ' addons') .. ')')
                   or (d.why or not in_game) and ('(' .. (d.why or 'log a character in first') .. ')') or '', P.faint, fonts.text, SMALL)
        if M.over(x, addons_cy - S(10), bw, S(20)) then
            M.tooltip('The addons you have loaded, by name, and your settings for them. Your characters\' names, passwords and\nfile paths are left out, but not other names you typed in an addon: look before you share it.')
        end

        local cw = M.button_width('Copy', 'copy') + S(8)
        local jw = M.button_width('Save JSON', 'save') + S(8)
        local xw = M.button_width('Close', nil) + S(8)
        if M.button('##dlg.close2', right - xw, button_cy, 'Close', nil, 'ghost', true, nil, 28, xw) then
            done = true
        end
        if M.button('##dlg.json', right - xw - S(8) - jw, button_cy, 'Save JSON', 'save', 'success', true, nil, 28, jw) then
            if export_preset(d.entry, d.windows and can, d.addons) then
                done = true
            end
        end
        if imgui.IsItemHovered() then
            M.tooltip('Writes ' .. d.entry.name .. '.json to ' .. PRESETS_DIR .. ' and opens the folder')
        end
        if M.button('##dlg.copy', right - xw - S(8) - jw - S(8) - cw, button_cy, 'Copy', 'copy', 'accent', d.addons == nil, nil, 28, cw) then
            imgui.SetClipboardText(d.packed)
            d.copied = clock()
        end
        if done then
            imgui.CloseCurrentPopup()
        end
        imgui.EndPopup()
    end
    M.pop_popup_style()
    if done or (not shown and d.frames > 2) then
        st.dialog = nil -- (or closed by Escape)
        block_game_mouse(false) -- the game gets the mouse back after half a second, every button up
    end
end

-------------------------------------------------------------------------------
-- Search: the rows of every page whose name has the text (not their tooltips, nor a whole section by its title)
-------------------------------------------------------------------------------

local function search_results(query)
    query = query:lower()
    local results = {}
    for _, page in ipairs(PAGES) do
        if page.tab ~= nil and not page.hidden then
            for _, sec in ipairs(sections_of(page, page_rows(page))) do
                local rows = {}
                local tab = nil -- (a tab bar's rows found: each tab's under its name, row.tab_of.head)
                for _, row in ipairs(sec.rows) do
                    if row.kind ~= 'subheader' and row.kind ~= 'note' and row.kind ~= 'tabs' then
                        local name = (row.label or row.text or row.name or ''):lower()
                        local found = name:find(query, 1, true)
                        -- (a True Font line by its parts' names too: "outline", "size", "bold"; a colours line, "tp colour")
                        for _, part in ipairs(not found and (row.kind == 'font' or row.kind == 'colours') and row.parts or {}) do
                            found = found or (part.label or ''):lower():find(query, 1, true) ~= nil
                        end
                        if found then
                            if row.tab_of ~= nil and row.tab_of ~= tab and row.tab_of.head ~= nil then
                                rows[#rows + 1] = row.tab_of.head
                            end
                            tab = row.tab_of
                            rows[#rows + 1] = row
                        end
                    end
                end
                if #rows > 0 then
                    results[#results + 1] = { page = page, section = sec, rows = rows }
                end
            end
        end
    end
    return results
end

-------------------------------------------------------------------------------
-- The window: the list of pages and the page
-------------------------------------------------------------------------------

local SIDE_W = 159           -- fits the widest name (Experimental, 125 across at 100%), the sub-tabs' and the margin
local WIN_W, WIN_H = 651, 540 -- SIDE_W + the page's 492: the window's size until it's dragged at its resize corner (st.size)
-- the resize corner, bottom right (the page stops above it), and the least the window's dragged to: WIN_W across (the pages are
-- laid out for 492), MIN_H down
local RESIZE = { GRIP = 18, MIN_H = 400 }
local MARGIN = 6
local TILE = 64              -- the minimized window's tile, a square with the logo in it
local SEARCH_H = 30

-- The layout: the pages are the tabs of a header across the top (M.hy.header), so the list at the left is the
-- shown tab's own sub-tabs, drawn as they are under a page in the list of pages (the same rows, the same scrollbar). The
-- System pages (Plugins, Addons, Pivot) are Client's: its list goes on with a line, then them with their icons, then the tools
M.hy = { H = 44, PAD = 11, TIME_H = 46 } -- H: the header's height; TIME_H: the Time of Day bar's under it; PAD: the list's margin at the left
-- the panels' lines (M.hy.card, at a low alpha) and the kinds of row that have no line under them
M.hy.LINE = '#96C3FF'
M.hy.FLAT = true -- no box round a panel, only its heading's line (false: the cards)
M.hy.TITLE_PAD = 6 -- the room under a main title (a section's, a headline's, the presets' lists), where it has no line
-- a main title (a page's section, a headline, the presets' lists) is in capitals
function M.hy.caps(text)
    return text:upper()
end
M.hy.NOSEP = {}
for kind in ('subheader banner warning callout alert notice hint note tabs layers textfile status controls columns extension_filter header title_sample'):gmatch('%S+') do
    M.hy.NOSEP[kind] = true
end

-- the tab a page is under: the System pages are under Client, Experimental under Graphics
function M.hy.home(page)
    if page.id == 'experimental' then
        return page_named('graphics') or page
    end
    for _, group in ipairs(GROUPS) do
        if group.group == 'System' then
            for _, other in ipairs(group.pages) do
                if other == page then
                    return page_named('client') or page
                end
            end
        end
    end
    return page
end

function M.hy.nav(x, top, w, bottom, searching)
    imgui.SetCursorScreenPos({ x, top })
    if imgui.BeginChild('##nav', { w, bottom - top }, 0, M.NO_NAV) then
        local cdl = imgui.GetWindowDrawList()
        local _, ny = imgui.GetCursorScreenPos()
        w = (imgui.GetContentRegionAvail())
        local pad, sh, ih = S(M.hy.PAD), S(22), S(25)
        local home = M.hy.home(st.page)

        -- a page's sub-tabs from `ny`, as under its row in the list of pages; returns where they end. `lined`: the line down from
        -- the page's icon, as under a page row
        local function sub_rows(page, ny0, lined)
            local subs, shown = nil, nil
            if not searching then
                subs, shown = subtabs_of(page)
            end
            local active = st.page == page and not searching
            if subs == nil then
                return ny0, nil, nil
            end
            local gx = x + pad + S(6)
            if lined then
                M.vline(cdl, gx, ny0 + S(2), ny0 + S(2) + #subs * sh, P.line)
            end
            ny0 = ny0 + S(2)
            for _, sec in ipairs(subs) do
                if sec.nav_line then -- (Game Options' and Graphics': a line fading out to the right between their sets of sub-tabs)
                    ny0 = ny0 + S(4)
                    local lit, none = M.u32(P.border, 0.8), M.u32(P.border, 0)
                    cdl:AddRectFilledMultiColor({ x + pad + S(19), ny0 }, { x + w - pad, ny0 + 1 }, lit, none, none, lit)
                    ny0 = ny0 + S(5)
                end
                local on = active and sec == shown
                local shov, sclick = M.hit('##sub.' .. page.id .. '.' .. sec.title, x, ny0, w, sh)
                if sclick and sec.run ~= nil then -- (not a section: the HUD's Open Manager)
                    sec.run()
                elseif sclick and not on then
                    st.sub[page.id] = sec.title
                    st.page = page
                    st.search[1] = ''
                    st.picker = nil
                    -- (List is the addons' list; an addon's windows are on Layout)
                    local want = sec == ADDONS_ALL and 'list' or sec == M.ADDONS_PRESETS and 'presets' or 'layout'
                    if page.id == 'addons' and M.layout.page ~= want then
                        M.layout.page = want
                        M.rebuild()
                    end
                    save_settings()
                end
                if shov and not on then
                    M.fill(cdl, x, ny0, w, sh, P.hover, 0, 0, 0.7)
                end
                if on then
                    M.fill(cdl, gx - S(1), ny0 + S(4), S(3), sh - S(8), P.cyan, S(1.5))
                end
                local full = sec.nav or sec.title
                local an_addon = page.id == 'addons' and sec ~= ADDONS_ALL and sec ~= M.ADDONS_PRESETS
                local nav_icon = sec.head ~= nil and sec.head.nav_icon or nil
                local font = an_addon and fonts.italic or fonts.text
                local sub_color = on and P.cyan or (shov and P.text or P.dim)
                local tx = x + pad + S(19)
                if an_addon then
                    M.icon_centred(cdl, tx + S(4), ny0 + sh / 2, 'cube', on and P.cyan or (shov and P.dim or P.faint), 8)
                    tx = tx + S(13)
                elseif nav_icon ~= nil then
                    sub_color = sec.head.nav_color or sub_color
                    if nav_icon == 'bullet' then
                        M.circle(cdl, tx + S(4), ny0 + sh / 2, S(2.5), sub_color)
                        tx = tx + S(10)
                    else
                        -- an icon is wider than the bullet: a space after it, as an addon's cube has
                        M.icon_centred(cdl, tx + S(4), ny0 + sh / 2, nav_icon, sub_color, 8)
                        tx = tx + S(13)
                    end
                end
                local name = M.fit(full, w - (tx - x) - S(4), font, BODY - 0.5)
                M.text_mid(cdl, tx, ny0 + sh / 2, name, sub_color, font, BODY - 0.5)
                if shov and (name ~= full or sec.tip ~= nil) then
                    M.tooltip(sec.tip or full)
                end
                ny0 = ny0 + sh
            end
            return ny0 + S(4), subs, shown
        end

        ny = ny + S(2)
        ny = sub_rows(home, ny, false)
        if home.id == 'client' then
            -- Client's: Plugins, Addons and Pivot, with their icons, under a line
            local function line()
                ny = ny + S(5)
                M.hline(cdl, x + pad, x + w - pad, ny, P.border, 0.8)
                ny = ny + S(6)
            end
            line()
            for _, group in ipairs(GROUPS) do
                if group.group == 'System' then
                    for _, page in ipairs(group.pages) do
                        local active = st.page == page and not searching
                        local hov, clicked = M.hit('##hy.page.' .. page.id, x, ny, w, ih)
                        local subs, shown = nil, nil
                        if active then
                            subs, shown = subtabs_of(page)
                        end
                        if clicked and not active then
                            st.page = page
                            st.search[1] = ''
                            st.picker = nil
                        end
                        local lit = active and not (subs ~= nil and shown ~= nil)
                        if lit then
                            M.fill(cdl, x, ny, w, ih, P.accent_bg, 0, 0, 0.9)
                            M.fill(cdl, x, ny, S(2), ih, P.accent)
                        elseif hov and not active then
                            M.fill(cdl, x, ny, w, ih, P.hover, 0, 0, 0.7)
                        end
                        M.icon_centred(cdl, x + pad + S(6), ny + ih / 2, page.icon, active and P.accent or P.faint, 10.5)
                        M.text_mid(cdl, x + pad + S(19), ny + ih / 2, page.name, page.color or P.white, fonts.text, BODY + 0.5)
                        ny = ny + ih
                        if active and subs ~= nil then
                            ny = sub_rows(page, ny, true)
                        end
                    end
                end
            end
            -- Keybinds under Pivot: the keybinds addon's window, not a page of this one
            local khov, kclicked = M.hit('##hy.keybinds', x, ny, w, ih)
            if khov then
                M.fill(cdl, x, ny, w, ih, P.hover, 0, 0, 0.7)
                M.tooltip('Make and change key binds (/keybinds)')
            end
            M.icon_centred(cdl, x + pad + S(6), ny + ih / 2, 'keyboard', khov and P.accent or P.faint, 10.5)
            M.text_mid(cdl, x + pad + S(19), ny + ih / 2, 'Keybinds', P.white, fonts.text, BODY + 0.5)
            if kclicked then
                vana.chat.run('/keybinds')
            end
            ny = ny + ih
            -- the tools: Stats, Graphs, Debug and Logs (/vana stats, /vana graph, /vana debug, /vana console)
            line()
            local tools = {
                { 'Stats', 'stats', '/vana stats', 'Where a frame goes (/vana stats)' },
                { 'Graphs', 'chart', '/vana graph', 'FPS and more, 1 minute (/vana graph)' },
                { 'Debug', 'bug', '/vana debug', 'DLSS crash tests, frame recording (/vana debug)' },
                { 'Logs', 'terminal', '/vana console', "Addons' and plugins' output and errors, and a command line (/logs)" },
            }
            for i, tool in ipairs(tools) do
                local hov, clicked = M.hit('##hy.tool.' .. i, x, ny, w, ih)
                if hov then
                    M.fill(cdl, x, ny, w, ih, P.hover, 0, 0, 0.7)
                    M.tooltip(tool[4])
                end
                M.icon_centred(cdl, x + pad + S(6), ny + ih / 2, tool[2], hov and P.accent or P.faint, 10.5)
                M.text_mid(cdl, x + pad + S(19), ny + ih / 2, tool[1], P.white, fonts.text, BODY + 0.5)
                if clicked then
                    vana.chat.run(tool[3])
                end
                ny = ny + ih
            end
        end
        imgui.SetCursorScreenPos({ x, ny })
        imgui.Dummy({ 1, S(4) })
    end
    imgui.EndChild()
end

local function draw_sidebar(x, y, w, h)
    local dl = imgui.GetWindowDrawList()
    local pad = S(M.hy.PAD)

    -- the search box at the top (the name and version are Client > VanaCore's): what's typed finds settings on every
    -- page. A well with a shadow drawn here; ImGui's field sits in it, see-through, left of the red × that clears it
    -- (the × is its own item, outside the field, so it takes the click)
    local sy = y + S(12)
    local sw_, sh_ = w - pad * 2, S(SEARCH_H)
    local sx = x + pad
    M.fill(dl, sx + S(1), sy + S(4), sw_, sh_, '#000000', S(6), 0, 0.18)
    M.fill(dl, sx + S(1), sy + S(2), sw_, sh_, '#000000', S(6), 0, 0.3)
    M.fill(dl, sx, sy, sw_, sh_, P.search, S(6))
    M.outline(dl, sx, sy, sw_, sh_, P.search_edge, S(6))
    local searching = st.search[1] ~= ''
    local field_w = sw_ - S(4) - (searching and S(28) or S(4))
    local text_h = S(SMALL + 1)
    imgui.SetCursorScreenPos({ sx + S(4), sy + 1 })
    imgui.SetNextItemWidth(field_w)
    imgui.PushStyleColor(M.COL.FrameBg, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgHovered, M.rgba(P.well, 0))
    imgui.PushStyleColor(M.COL.FrameBgActive, M.rgba(P.well, 0))
    imgui.PushStyleVar(M.VAR.FramePadding, { S(8), math.max(0, (sh_ - 2 - text_h) / 2) })
    imgui.PushStyleVar(M.VAR.FrameRounding, S(5))
    imgui.PushStyleVar(M.VAR.FrameBorderSize, 0)
    M.push(fonts.text, SMALL + 1)
    imgui.InputTextWithHint('##search', 'Search', st.search, 64)
    M.pop()
    imgui.PopStyleVar(3)
    imgui.PopStyleColor(3)
    if searching then
        if M.icon_button('##search.clear', sx + sw_ - S(15), sy + sh_ / 2, 'close', 12, '#FFA7AE', P.rose) then
            st.search[1] = ''
            searching = false
        end
    end

    -- (the tools are icons in the header, the pages its tabs: only this page's sub-tabs are listed)
    M.hy.nav(x, sy + S(SEARCH_H) + S(8), w, y + h - S(36), searching) -- (a strip under it for the hide button: a child takes the mouse over it)
end

-- THE PANELS: a section is drawn as cards, a faint fill with a hairline edge, 6 round, 8 in from
-- the page's edges. A section with sub-panels (its subheaders that aren't a group's or a headline: Graphics > Display's Screen,
-- Resolution ...) is a title and a card for each sub-panel; any other is one card, its heading and rows in it, and a headline
-- (DLSS 5, FSR beside DLSS) starts another. What isn't in a card (the rows before the first sub-panel, a section with no
-- heading) is on the page. A card's height is what it was drawn at last (the rows set it as they go: M.hy.card_h); the first
-- time, its rows' heights added up. draw_section keeps its state in ctx.cards.
M.hy.card_h = {}

-- A section's rows with each True Font line's Text Shadow (row.shadow: data.lua area_font) put after it, the two in one box
-- (row.box_span, draw_section); the same list each time (the rows are fixed, the list is made once)
M.shadowed = setmetatable({}, { __mode = 'k' }) -- (a field of M: the main chunk is near LuaJIT's 200 locals)
function M.with_shadows(list)
    local done = M.shadowed[list]
    if done ~= nil then
        return done
    end
    local out, any = {}, false
    for _, row in ipairs(list) do
        out[#out + 1] = row
        if row.kind == 'font' and row.shadow ~= nil then
            row.box_span = 2
            row.shadow.tab_of = row.tab_of -- (on its tab with its font line)
            out[#out + 1] = row.shadow
            any = true
        end
    end
    done = any and out or list
    M.shadowed[list] = done
    return done
end

-- the section drawn in the panels' way; returns its height with the gap under it. Inside it the names stand 16 from a card's
-- left edge and the controls 16 from its right (the card is 4 out on the left of draw_section's x, 7 wider than its w)
function M.hy.card(page, sec, x, y, w, over_title, rows)
    return draw_section(page, sec, x + S(12), y, w - S(27), over_title, rows, true) + S(10)
end

-- a row that starts a card of its own: 'sub' (a sub-panel's heading) or 'headline', else nil
function M.hy.start_kind(cards, row)
    if row.kind ~= 'subheader' or row.nested or row.group or row.in_group or row.text == 'Reset'
        or row_height(row, cards.sec, note_width(cards.w)) == 0 then
        return nil
    end
    return row.headline and 'headline' or 'sub'
end

-- the state of a section's cards (ctx.cards), and the way it's drawn: 'card' (the heading in the first card, with the rows
-- up to the first sub-panel) or 'title' (no rows before it: the heading alone in a card); M.hy.mode says it to the headings
-- (draw_heading, draw_row)
function M.hy.begin(ctx, page, sec, list, x, w, rows)
    local cards = { x = x, w = w, sec = sec, list = list, mode = 'card',
                    key = page.id .. '|' .. tostring(sec.key or sec.title) .. (rows ~= nil and '|search' or '') }
    ctx.cards = cards
    -- (a heading with no rows before its first sub-panel is a card of its own, the page's title: no line under it)
    if M.hy.span(cards, 1, false) == 0 then
        cards.mode = 'title'
    end
    M.hy.mode = cards.mode
    return cards
end

-- the heights of the rows from list[from] up to the next card's (list[from] itself is the card's first when `own`)
function M.hy.span(cards, from, own)
    local total = 0
    for j = from, #cards.list do
        local row = cards.list[j]
        if not (own and j == from) and M.hy.start_kind(cards, row) ~= nil then
            break
        end
        total = total + row_height(row, cards.sec, note_width(cards.w))
    end
    return total
end

-- a card from `y0`, drawn before its rows (so it's under them) at the height it had last time, or `est`. With M.hy.FLAT there's
-- no box round the card (boxes in boxes: the Advanced Settings, the status rows): its heading's line and the rows' only.
function M.hy.open(cards, key, y0, est)
    local h = M.hy.card_h[key] or est
    local top, bottom = st.view_top, st.view_bottom
    if not M.hy.FLAT and (top == nil or (y0 + h >= top and y0 <= bottom)) then
        local dl = imgui.GetWindowDrawList()
        local bx, bw = cards.x - S(4), cards.w + S(11)
        M.fill(dl, bx, y0, bw, h, '#FFFFFF', S(6), 0, 0.04)
        M.outline(dl, bx, y0, bw, h, M.hy.LINE, S(6), 0, 1, 0.16)
    end
    cards.cur = { key = key, y0 = y0 }
end

-- the card open ends at `bottom`: that's its height for the next frame
function M.hy.close(cards, bottom)
    if cards.cur ~= nil then
        M.hy.card_h[cards.cur.key] = bottom - cards.cur.y0
        cards.cur = nil
    end
end

-- called for each row at `ry`: one that starts a card closes the one open and opens its own (ctx.panel_head says the row's
-- heading is a card's: draw_row, M.draw_headline). The card's top is 4.5 above the heading's line less its room above
-- (draw_row's subheader: sub_room, the heading's line at ROW_H / 2 below), a headline's 10 down (M.draw_headline)
function M.hy.row(ctx, row, i, ry)
    local cards = ctx.cards
    local kind = M.hy.start_kind(cards, row)
    ctx.panel_head = kind ~= nil
    if kind == nil then
        return
    end
    M.hy.close(cards, ry + (kind == 'sub' and S(3) or S(2)))
    local key = cards.key .. '|' .. i .. '|' .. tostring(row.text)
    if kind == 'sub' then
        local room = sub_room(row, cards.sec)
        M.hy.open(cards, key, ry + room + S(ROW_H) / 2 - S(18), M.hy.span(cards, i, true) + S(8.5) - room)
    else
        M.hy.open(cards, key, ry + S(10), M.hy.span(cards, i, true) - S(8))
    end
end

function M.hy.finish(cards, ry)
    M.hy.close(cards, ry + S(2))
    M.hy.mode = nil
end

local function draw_page(x, y, w, h)
    local dl = imgui.GetWindowDrawList()
    local page = st.page
    local query = st.search[1]
    local searching = query ~= ''
    local results = searching and search_results(query) or nil
    local rows = page.tab ~= nil and page_rows(page) or {}
    -- with sub-tabs, the one picked
    local subs, shown = nil, nil
    if not searching then
        subs, shown = subtabs_of(page)
    end

    -- the header above has the title line's jobs, but the page's own buttons (Refresh ...) are drawn in a line at the top
    -- of the page
    local hy_buttons = {}
    if not searching and page.tab ~= nil then
        for _, b in ipairs(page.buttons or page.tab.buttons or {}) do
            if b[1] ~= 'Frame stats' and b[1] ~= 'Performance graph' then -- (those are Client's tools)
                hy_buttons[#hy_buttons + 1] = b
            end
        end
    end
    local title_h = #hy_buttons > 0 and S(34) or 0
    if #hy_buttons > 0 then
        -- (they end where the page's controls do: `content`, the page's width less its scrollbar, as it was last drawn)
        local by, bx = y + title_h / 2, x + (st.content or w) - S(15) - S(RIGHT)
        for i = #hy_buttons, 1, -1 do
            local b = hy_buttons[i]
            local icon = b[3] == 'refresh' and 'reload' or b[3] == 'folder' and 'folder' or b[3] == 'show_chart' and 'chart' or b[3] == 'account_tree' and 'stats' or b[3] == 'eye' and 'eye' or b[3] == 'hud' and 'hud' or nil
            bx = bx - M.button_width(b[1], icon)
            local clicked = M.button('##hy.button.' .. page.id .. i, bx, by, b[1], icon, 'ghost')
            if imgui.IsItemHovered() and b[4] then
                M.tooltip(b[4])
            end
            if clicked then
                if b[2] ~= nil then
                    pcall(b[2])
                end
                if b[2] == nil or b.rebuild then -- (b.rebuild: the page built again after what it runs, Pivot's Check)
                    M.rebuild()
                end
            end
            bx = bx - S(8)
        end
        M.hline(dl, x, x + w, y + title_h, P.border)
    end

    -- the sections, scrolling: with sub-tabs, the one picked (and any rows before the first heading), each its own scroll.
    -- They stop above the resize corner (a child over it would take its mouse)
    local bottom = y + h - S(RESIZE.GRIP) - S(2)
    if not st.sidebar then
        bottom = y + h - S(36) -- (the hide button's strip at the bottom left, which a child would take the mouse from)
    end
    imgui.SetCursorScreenPos({ x, y + title_h + 1 })
    st.view_top, st.view_bottom = y + title_h + 1, bottom
    local child = searching and 'search' or page.id .. (shown ~= nil and '.' .. shown.title or '')
    if imgui.BeginChild('##page.' .. child, { w, bottom - y - title_h - 1 }, 0, M.NO_NAV) then
        local cx, cy0 = imgui.GetCursorScreenPos()
        local cw = (imgui.GetContentRegionAvail())
        st.content = cw
        local at = cy0 + S(8)
        -- (the sections are panels: M.hy.card)
        local function section(pg, sec, over, rws)
            return M.hy.card(pg, sec, cx, at, cw, over, rws)
        end
        if searching then
            for _, r in ipairs(results) do
                at = at + section(r.page, r.section, r.page.name .. ' ›', r.rows)
            end
        elseif shown ~= nil and shown.draw ~= nil then -- (the Presets page's two)
            at = at + presets[shown.draw](cx + S(12), at, cw - S(27)) -- (the margins M.hy.card gives a section)
        else
            for _, sec in ipairs(sections_of(page, rows)) do
                if shown == nil or shown.all or sec.head == nil or sec.title == shown.title then
                    at = at + section(page, sec)
                end
            end
        end
        imgui.SetCursorScreenPos({ cx, at })
        imgui.Dummy({ 1, S(3) })
    end
    imgui.EndChild()
    st.view_top, st.view_bottom = nil, nil
end

-------------------------------------------------------------------------------
-- The pickers beside the window: ImGui's colour picker, and a typed number for a slider
-------------------------------------------------------------------------------

-- NoAlpha, DisplayRGB, DisplayHex, PickerHueBar
local PICKER_FLAGS = 2 + 1048576 + 4194304 + 33554432

local function hex_of(rgb)
    local function c(v) return math.floor(math.max(0, math.min(1, v or 0)) * 255 + 0.5) end
    return string.format('#%02X%02X%02X', c(rgb[1]), c(rgb[2]), c(rgb[3]))
end

local function rgb_of(hex)
    return { tonumber(hex:sub(2, 3), 16) / 255, tonumber(hex:sub(4, 5), 16) / 255, tonumber(hex:sub(6, 7), 16) / 255 }
end

local function draw_pickers(wx, wy, ww, wh, screen_w, screen_h)
    local p = st.picker
    if p == nil then
        return
    end
    if not p.seen then
        st.picker = nil -- its row isn't drawn any more (scrolled off, another page)
        return
    end
    p.seen = false
    local row = p.row
    local pw, ph = p.kind == 'colour' and S(300) or S(280), p.kind == 'colour' and S(340) or S(120)
    -- placed in ImGui's pixels, where this window and it are drawn k times their size from their top-left corners
    -- (M.display): beside the window, or left of it if that's off the screen
    local dw, dh, k = M.display(screen_w, screen_h)
    local x = wx + (ww + S(8)) * k
    if x + pw * k > dw then
        x = math.max(0, wx - (pw + S(8)) * k)
    end
    local y = math.max(0, math.min(dh - ph * k, wy + (p.y - wy - S(20)) * k))
    imgui.SetNextWindowPos({ x, y }, 1)
    M.push_popup_style()
    M.push(fonts.text, SMALL + 1)
    if p.kind == 'colour' then
        if p.rgb == nil then
            local value = M.read(row)
            p.rgb = rgb_of(value ~= '' and value or row.game)
            p.last = value
        end
        if imgui.Begin('##vana_colour', nil, M.POPUP_WINDOW) then
            imgui.Text(row.label)
            imgui.SetNextItemWidth(S(230))
            if imgui.ColorPicker3('##colour', p.rgb, PICKER_FLAGS) then
                local hex = hex_of(p.rgb)
                if hex ~= p.last then
                    p.last = hex
                    changed(row, hex, true)
                end
            end
            if imgui.Button(row.none or "Game's colour") then
                changed(row, '', true)
                st.picker = nil
            end
            imgui.SameLine()
            if imgui.Button('Done') then
                st.picker = nil
            end
        end
        imgui.End()
    else
        if imgui.Begin('##vana_number', nil, M.POPUP_WINDOW) then
            imgui.Text(p.title or row.label)
            imgui.SetNextItemWidth(S(150))
            if st.number_focus then
                imgui.SetKeyboardFocusHere()
                st.number_focus = false
            end
            -- CharsDecimal, EnterReturnsTrue, AutoSelectAll (ImGui 1.92's numbers)
            local entered = imgui.InputText('##number', st.number, 24, 1 + 64 + 4096)
            local typed = tonumber(st.number[1])
            imgui.SameLine()
            local set = imgui.Button('Set')
            imgui.SameLine()
            local cancel = imgui.Button('Cancel')
            local reset = false
            if not row.no_reset then
                imgui.SameLine()
                reset = imgui.Button('Reset')
                if imgui.IsItemHovered() then
                    imgui.SetTooltip('Back to the default, ' .. M.format_value(row, row.default))
                end
            end
            if row.free and (row.low ~= nil or row.high ~= nil) then
                imgui.TextDisabled(string.format('Any value from %s to %s', row.low ~= nil and M.format_value(row, row.low) or 'any',
                                                 row.high ~= nil and M.format_value(row, row.high) or 'any'))
            elseif row.free then
                imgui.TextDisabled('Any value works')
            else
                imgui.TextDisabled(string.format('%s to %s', M.format_value(row, row.min), M.format_value(row, row.max)))
            end
            if (set or entered) and typed ~= nil then
                typed = M.within(row, typed)
                if row.step >= 1 then
                    typed = math.floor(typed + 0.5)
                end
                changed(row, typed, true)
                st.picker = nil
            elseif reset then
                M.put_back(row) -- (a follower's key taken out: it follows again)
                st.picker = nil
            elseif cancel then
                st.picker = nil
            end
        end
        imgui.End()
    end
    M.pop()
    M.pop_popup_style()
end

-------------------------------------------------------------------------------
-- The window
-------------------------------------------------------------------------------

-- the minimize button: the window shrinks to its tile (draw_tile), at the window's top right corner
local function minimise()
    st.minimised = true
    -- the tile's place: where it was last dragged to ([vana] tile.x and tile.y, saved as it's let go), else the window's
    -- top right corner; once shown, ImGui keeps it where it is for the session (seen 2026-10-21: it went back to the
    -- corner at every minimize)
    if not st.tile_placed then
        local tx, ty = tonumber(vana.config.get('vana', 'tile.x') or ''), tonumber(vana.config.get('vana', 'tile.y') or '')
        if tx ~= nil and ty ~= nil then
            st.tile_at = { tx, ty }
        else
            st.tile_at = { (st.win_x or 0) + (st.win_w or 0) - (S(TILE) + S(MARGIN) * 2) * (st.win_k or 1), st.win_y or 0 }
        end
    end
    -- the tile comes up under the mouse (the window's top right corner, where the button is) while the button's press is
    -- still down: false, the press that minimised, let go without opening (seen 2026-10-21: minimised and opened again at once)
    st.tile_press = nil
    if imgui.IsMouseDown(0) then
        st.tile_press = false
    end
    st.picker = nil
    M.help_close()
    M.flush()
end

-- The resize corner, bottom right, as API Explorer's: three short lines across it, lit under the mouse; dragged, the window's
-- corner follows the mouse (taken at the next frame, no smaller than WIN_W by MIN_H), saved as it's let go (settings.lua).
-- `side`: the list of pages' width now (shut, the window is narrower by it than its size)
function RESIZE.corner(dl, x, y, pw, ph, side, screen_w, screen_h)
    local g = S(RESIZE.GRIP)
    local hovered, _, active = M.hit('##resize', x + pw - g, y + ph - g, g, g)
    if active then
        local mx, my = imgui.GetMousePos()
        st.grab = st.grab or { x + pw - mx, y + ph - my }
        local w = (mx + st.grab[1] - x + S(SIDE_W) - side) / M.scale
        local h = (my + st.grab[2] - y) / M.scale
        st.size = { math.floor(math.max(WIN_W, math.min(w, screen_w / M.scale)) + 0.5),
                    math.floor(math.max(RESIZE.MIN_H, math.min(h, screen_h / M.scale)) + 0.5) }
    elseif st.grab ~= nil then
        st.grab = nil
        save_settings()
    end
    if hovered or active then
        imgui.SetMouseCursor(6) -- ImGuiMouseCursor_ResizeNWSE
    end
    local colour = M.u32((hovered or active) and P.accent or P.dim)
    local right, bottom = x + pw - S(5), y + ph - S(5)
    for _, k in ipairs({ 4, 8, 12 }) do
        dl:AddLine({ right - S(k), bottom }, { right, bottom - S(k) }, colour, math.max(1, S(1.25)))
    end
    if hovered and not active then
        M.tooltip('Drag to resize')
    end
end

-- a rounded rectangle shaded left to right, { colour, alpha } to { colour, alpha }: one gradient rectangle for each pixel row of the
-- corners and one for the middle, so there is no seam to see
function M.hy.gradient(dl, x, y, w, h, left, right, radius)
    local function at(t)
        return M.mix(left[1], right[1], t), left[2] + (right[2] - left[2]) * t
    end
    local function strip(top, bottom, inset)
        local c0, a0 = at(inset / w)
        local c1, a1 = at((w - inset) / w)
        local l, r = M.u32(c0, a0), M.u32(c1, a1)
        dl:AddRectFilledMultiColor({ x + inset, top }, { x + w - inset, bottom }, l, r, r, l)
    end
    local r, top, rows = math.max(1, math.floor(radius + 0.5)), math.floor(y + 0.5), math.floor(h + 0.5)
    for k = 0, r - 1 do
        local inset = r - math.sqrt(r * r - (r - k - 0.5) ^ 2)
        strip(top + k, top + k + 1, inset)
        strip(top + rows - k - 1, top + rows - k, inset)
    end
    strip(top + r, top + rows - r, 0)
end

-- The Time of Day bar, slid down under the header by its clock icon: the hour of the Vana'diel day drawn on this screen alone
-- (data.lua M.daytime, as Shadows' Time of day), a slider and a button that gives the zone's own back. `shown`: how much of
-- it is out now; its contents come down with it.
function M.hy.time_bar(dl, x, y, pw, shown)
    if shown < 1 then
        return
    end
    local lib = M.daytime.lib()
    local held = lib ~= nil and lib.held() or nil
    local enabled = not M.daytime.locked()
    local minute = held or (lib ~= nil and (lib.now() or lib.zone())) or math.floor(M.daytime.at * 60)
    -- sunk into the window: darker than the header and the page, shaded in from its edges, the most under the header
    M.fill(dl, x, y, pw, shown, '#080A10')
    imgui.PushClipRect({ x, y }, { x + pw, y + shown }, true)
    local dark, soft, none = M.u32('#000000', 0.6), M.u32('#000000', 0.35), M.u32('#000000', 0)
    local deep, low, wide = S(14), S(8), S(12)
    dl:AddRectFilledMultiColor({ x, y }, { x + pw, y + deep }, dark, dark, none, none)
    dl:AddRectFilledMultiColor({ x, y + shown - low }, { x + pw, y + shown }, none, none, soft, soft)
    dl:AddRectFilledMultiColor({ x, y }, { x + wide, y + shown }, soft, none, none, soft)
    dl:AddRectFilledMultiColor({ x + pw - wide, y }, { x + pw, y + shown }, none, soft, soft, none)
    M.vline(dl, x, y, y + shown, '#000000')
    M.vline(dl, x + pw - 1, y, y + shown, '#000000')
    -- the label, the time and the reset in the bar's middle; the slider a little over it, its marks' names under its track
    local cy = y + shown - S(M.hy.TIME_H) / 2
    local left, right = x + S(M.hy.PAD + 4), x + pw - S(PAD)
    local alpha = enabled and 1 or 0.4
    local at = left + M.text_spaced(dl, left, cy, 'TIME OF DAY', P.text, fonts.semi, 12.5, alpha, S(1.2)) + S(18)
    local time_w = S(46) -- (the time's column, its text against the reset)
    M.text_right_mid(dl, right - S(40), cy, lib ~= nil and lib.name(minute) or '--:--', held ~= nil and P.cyan or P.white, fonts.semi, 15, alpha)
    -- (the slider's own value left out: its column and the gap before it are the 9 over)
    local value, moved = M.slider('##hy.time', at, cy - S(5), minute / 60, 0, 24 - 1 / 12, 1 / 12, enabled, {
        text = '', width = right - S(40) - time_w - at, value_w = 1,
        marks = { { 0, 'Midnight' }, { 6, 'Dawn' }, { 12, 'Noon' }, { 18, 'Dusk' } },
    })
    if moved and lib ~= nil then
        M.daytime.play = nil -- (dragged: the hour held where it's put)
        M.daytime.at = value
        lib.set(math.floor(value * 60 + 0.5) % 1440)
    end
    -- play: the day run through in a minute, round and round (data.lua M.daytime.play_set); pause while it plays
    local playing = M.daytime.play ~= nil
    local play, over_play = M.icon_button('##hy.time.play', right - S(22), cy, playing and 'pause' or 'play', 11, P.accent2,
                                          playing and P.accent or P.dim, enabled)
    if play then
        M.daytime.play_set(not playing)
    end
    -- the reset: always red, so it's found
    local reset, over = M.icon_button('##hy.time.reset', right, cy, 'reset', 11, '#FFA7AE', P.rose)
    if reset and lib ~= nil then
        lib.off()
    end
    imgui.PopClipRect()
    M.hline(dl, x, x + pw, y + shown, '#000000')
    if over then
        M.tooltip("Back to the zone's own time")
    elseif over_play then
        M.tooltip(playing and 'Pause' or 'Play a whole day in a minute, over and over')
    end
end

-- The header, across the top: the pages as tabs (as the /vana2 prototype's categories were), the
-- System pages left to Client's list, and at the right the Time of Day clock, minimize and close. A tab shows its icon and name; with no room for
-- all of them, the ones not shown keep their icon.
function M.hy.header(dl, x, y, pw, radius)
    local hh = S(M.hy.H)
    local cy = y + hh / 2
    local searching = st.search[1] ~= ''
    local home = M.hy.home(st.page)
    M.fill(dl, x, y, pw, hh, P.side, radius, M.CORNERS.top)
    M.hline(dl, x, x + pw, y + hh, '#000000')

    local rx = x + pw - S(PAD)
    local minimised, over_minimise = M.icon_button('##minimise', rx - S(22), cy, 'minus', 11, P.accent)
    if over_minimise then
        M.tooltip('Minimize: a tile that opens the window again')
    end
    if M.icon_button('##close', rx, cy, 'close', 11, P.rose) then
        st.open = false
    elseif minimised then
        minimise()
    end
    -- the Time of Day bar's clock: lit while it's open, or a time is held
    local timed = M.daytime.mod and M.daytime.mod.held() ~= nil
    local timing, over_time = M.icon_button('##timeofday', rx - S(44), cy, 'clock', 11, P.accent, (st.time_open or timed) and P.accent or nil)
    if timing then
        st.time_open = not st.time_open
    end
    if over_time then
        M.tooltip(timed and 'Time of Day (set)' or 'Time of Day')
    end
    rx = rx - S(44) - S(18)

    local tabs = {}
    for _, group in ipairs(GROUPS) do
        if group.group ~= 'System' then
            for _, tab in ipairs(group.pages) do
                if tab.id ~= 'experimental' then -- (Graphics' list has its panels)
                    tabs[#tabs + 1] = { page = tab, label = tab.name:upper() }
                end
            end
        end
    end
    local FS, TAB_PAD, TAB_GAP = 12.5, S(10), S(6) -- (TAB_PAD: a tab's room each side of its icon and name; TAB_GAP: between the two)
    local function width(tab, full)
        return TAB_PAD + S(14) + (full and (TAB_GAP + M.text_spaced(nil, 0, 0, tab.label, P.white, fonts.semi, FS, 1, S(1.2))) or 0) + TAB_PAD
    end
    local start = x + S(M.hy.PAD - 2) -- (a tab's lit patch begins 2 in: in line with the list's search box)
    local room = rx - S(12) - start
    -- every tab shows its name where there's room: the one shown first, then the others in their order; the rest keep their icon
    for _, tab in ipairs(tabs) do
        tab.active = tab.page == home and not searching
        tab.full = false
        room = room - width(tab, false)
    end
    local order = {}
    for _, tab in ipairs(tabs) do
        if tab.active then
            table.insert(order, 1, tab)
        else
            order[#order + 1] = tab
        end
    end
    for _, tab in ipairs(order) do
        local extra = width(tab, true) - width(tab, false)
        if extra > room then
            break
        end
        tab.full, room = true, room - extra
    end
    local at = start
    for _, tab in ipairs(tabs) do
        local active, full = tab.active, tab.full
        local tw = width(tab, full)
        local hov, clicked = M.hit('##hy.tab.' .. tab.page.id, at, y, tw, hh)
        -- the tab shown: a lit patch behind it, as the list's rows have, and its name in white
        if active then
            M.hy.gradient(dl, at + S(2), cy - S(14), tw - S(4), S(28), { '#243462', 1 }, { P.accent_bg, 0.9 }, S(5)) -- (dark blue, left to right, subtle)
        elseif hov then
            M.fill(dl, at + S(2), cy - S(14), tw - S(4), S(28), P.hover, S(5), 0, 0.7)
        end
        local color = active and P.cyan or (hov and P.white or P.dim)
        M.icon_centred(dl, at + TAB_PAD + S(6), cy, tab.page.icon, color, 12)
        if full then
            M.text_spaced(dl, at + TAB_PAD + S(14) + TAB_GAP, cy, tab.label, color, fonts.semi, FS, 1, S(1.2))
        elseif hov then
            M.tooltip(tab.page.name)
        end
        if clicked and not active then
            st.page = tab.page
            st.search[1] = ''
            st.picker = nil
        end
        at = at + tw
    end
end

local function draw_window()
    local now = clock()
    st.dt = math.max(0, math.min(0.1, now - st.last))
    st.last = now
    local screen_w, screen_h = vana.ui.screen()
    screen_w, screen_h = (screen_w and screen_w > 0) and screen_w or 1920, (screen_h and screen_h > 0) and screen_h or 1080
    st.screen_h = screen_h
    M.compute_scale(now, screen_h, M.user_scale() * 100)
    if not M.logo.tried then
        pcall(M.load_logo)
    end

    local size = st.size or { WIN_W, WIN_H }
    local pw, ph = S(math.max(WIN_W, size[1])), S(math.max(RESIZE.MIN_H, size[2]))
    local m = S(MARGIN)
    -- the list of pages slides shut (and open) and the window narrows by it; its contents draw once it's fully open
    local side = S(SIDE_W) * M.ease('sidebar', st.sidebar and 1 or 0, 14)
    pw = pw - S(SIDE_W) + side
    local ww, wh = math.min(pw + m * 2, screen_w), math.min(ph + m * 2, screen_h)
    pw, ph = ww - m * 2, wh - m * 2

    -- placed in ImGui's pixels, where it's drawn ww * k by wh * k (the game window smaller than the interface: k < 1)
    local dw, dh, k = M.display(screen_w, screen_h)
    imgui.SetNextWindowPos({ (dw - ww * k) / 2, (dh - wh * k) / 2 }, M.FIRST_USE_EVER)
    imgui.SetNextWindowSize({ ww, wh }, 0)

    local COL, VAR = M.COL, M.VAR
    local colours = {
        { COL.Text, P.text }, { COL.TextDisabled, P.faint }, { COL.WindowBg, P.bg }, { COL.ChildBg, P.bg },
        { COL.PopupBg, '#0F1118' }, { COL.Border, P.border }, { COL.FrameBg, P.well }, { COL.ScrollbarBg, P.bg },
        { COL.ScrollbarGrab, '#3A4158' }, { COL.ScrollbarGrabHovered, '#4A5270' }, { COL.ScrollbarGrabActive, P.accent_lo },
    }
    for _, c in ipairs(colours) do
        imgui.PushStyleColor(c[1], M.rgba(c[2], (c[1] == COL.ChildBg or c[1] == COL.ScrollbarBg) and 0 or 1))
    end
    imgui.PushStyleVar(VAR.WindowPadding, { 0, 0 })
    imgui.PushStyleVar(VAR.WindowRounding, 0)
    imgui.PushStyleVar(VAR.WindowBorderSize, 0)
    imgui.PushStyleVar(VAR.ChildRounding, 0)
    imgui.PushStyleVar(VAR.ChildBorderSize, 0)
    imgui.PushStyleVar(VAR.PopupRounding, S(4))
    imgui.PushStyleVar(VAR.PopupBorderSize, 1)
    imgui.PushStyleVar(VAR.FramePadding, { S(8), S(4) })
    imgui.PushStyleVar(VAR.FrameRounding, S(3))
    imgui.PushStyleVar(VAR.ItemSpacing, { 0, 0 })
    imgui.PushStyleVar(VAR.ScrollbarSize, S(6))
    imgui.PushStyleVar(VAR.ScrollbarRounding, S(3))

    local open = { true }
    local wx, wy = 0, 0
    if imgui.Begin('VanaCore###vana', open, M.WINDOW_FLAGS) then
        wx, wy = imgui.GetWindowPos()
        -- kept on the screen: a place saved on a bigger one (imgui.ini), a smaller resolution, or dragged past an edge.
        -- Held there before it's drawn: put back a frame later (SetNextWindowPos), a drag took it out again each other
        -- frame and it shook
        local cx = math.max(0, math.min(wx, dw - ww * k))
        local cy = math.max(0, math.min(wy, dh - wh * k))
        local clipped = false
        if cx ~= wx or cy ~= wy then
            imgui.SetWindowPos({ cx, cy }, 0)
            wx, wy = imgui.GetWindowPos()
            -- Begin set the window's clip rect where the drag had put it: moved here, everything past that rect is
            -- cut off (the window faded away at the edge while it was dragged). The whole screen is the clip now
            imgui.PushClipRect({ 0, 0 }, { dw, dh }, false)
            clipped = true
        end
        st.win_x, st.win_y, st.win_w, st.win_k = wx, wy, ww * k, k
        local x, y = wx + m, wy + m
        local dl = imgui.GetWindowDrawList()
        local radius = S(5)

        M.fill(dl, x - 1, y, pw + 2, ph + 2, '#000000', radius + 1, 0, 0.35)
        M.fill(dl, x, y, pw, ph, P.bg, radius)
        local px = x
        -- a header across the top, the list of pages and the page under it
        local timebar = math.floor(S(M.hy.TIME_H) * M.ease('timebar', st.time_open and 1 or 0, 14))
        local top = S(M.hy.H) + timebar -- (under the Time of Day bar, slid down)
        if side > 0 then
            -- shaded left to right, darker to lighter: the rounded corners in the left colour, the rest one gradient
            M.fill(dl, x, y + top, math.min(side, radius * 2), ph - top, P.side_l, radius, 64)
            if side > radius then
                local l, r = M.u32(P.side_l), M.u32(P.side)
                dl:AddRectFilledMultiColor({ x + radius, y + top }, { x + side, y + ph }, l, r, r, l)
            end
            M.vline(dl, x + side, y + top, y + ph, '#000000')
            px = x + side + 1
        end
        if not st.sidebar then -- the list hidden: the strip at the bottom in the header's colour
            M.fill(dl, x, y + ph - S(36), pw, S(36), P.side, radius, M.CORNERS.bottom)
        end
        M.outline(dl, x, y, pw, ph, '#000000', radius) -- (black, a hard edge against the game)

        if side >= S(SIDE_W) then
            draw_sidebar(x, y + top, side, ph - top)
        end
        draw_page(px, y + top, x + pw - px, ph - top)
        RESIZE.corner(dl, x, y, pw, ph, side, screen_w, screen_h)
        do -- the list at the left hidden or shown again, in the window's bottom-left corner (a search is cleared with it)
            if not st.sidebar then -- (the list hidden: a line across above the strip, between the page and the button)
                M.hline(dl, x + S(1), x + pw - S(1), y + ph - S(36), '#000000')
            end
            local switched, over_switch = M.icon_button('##sidebar', x + S(PAD), y + ph - S(PAD), 'bars', 10.5, P.text, P.dim)
            if switched then
                st.sidebar = not st.sidebar
                if not st.sidebar then
                    st.search[1] = ''
                end
                save_settings()
            end
            if over_switch then
                M.tooltip(st.sidebar and 'Hide the list at the left' or 'Show the list at the left')
            end
        end
        if not st.hover_seen then
            st.hover_key = nil
        end
        st.hover_seen = false

        M.hy.time_bar(dl, x, y + S(M.hy.H), pw, timebar)
        M.hy.header(dl, x, y, pw, radius) -- (with its minimize and close)
        draw_dialog(x, y, pw, ph) -- Export or Load over the window, if one is open
        M.draw_size_keep(x, y, pw, ph, DIALOG_FLAGS) -- a typed resolution's Keep or Revert, while it waits
        if clipped then
            imgui.PopClipRect()
        end
    end
    imgui.End()
    imgui.PopStyleVar(12)
    imgui.PopStyleColor(#colours)

    if not M.hud_owns(st.picker) then -- (the HUD Manager's own is beside it: hud.lua)
        draw_pickers(wx, wy, ww, wh, screen_w, screen_h)
    end
    M.draw_help(wx + m * k, wy + m * k, pw, ph, screen_w, screen_h)
end

-- Minimized: the tile, a 64 x 64 square (at the window's scale) with the logo in it, put at the window's top right corner and
-- dragged anywhere from there (ImGui moves it by its background, as the window). A click opens the window again, where
-- it was.
local function draw_tile()
    local now = clock()
    st.dt = math.max(0, math.min(0.1, now - st.last))
    st.last = now
    if not M.logo.tried then
        pcall(M.load_logo)
    end
    local screen_w, screen_h = vana.ui.screen()
    screen_w, screen_h = (screen_w and screen_w > 0) and screen_w or 1920, (screen_h and screen_h > 0) and screen_h or 1080
    M.compute_scale(now, screen_h, M.user_scale() * 100)

    local m = S(MARGIN)
    local tw = S(TILE)
    local ww = tw + m * 2
    local dw, dh, k = M.display(screen_w, screen_h)
    if st.tile_at ~= nil then
        imgui.SetNextWindowPos({ st.tile_at[1], st.tile_at[2] }, 0)
        st.tile_at = nil
        st.tile_placed = true
    end
    imgui.SetNextWindowSize({ ww, ww }, 0)
    local VAR = M.VAR
    imgui.PushStyleVar(VAR.WindowPadding, { 0, 0 })
    imgui.PushStyleVar(VAR.WindowRounding, 0)
    imgui.PushStyleVar(VAR.WindowBorderSize, 0)
    if imgui.Begin('##vana_tile', nil, M.WINDOW_FLAGS) then
        local wx, wy = imgui.GetWindowPos()
        local cx = math.max(0, math.min(wx, dw - ww * k)) -- kept on the screen, as the window is
        local cy = math.max(0, math.min(wy, dh - ww * k))
        if cx ~= wx or cy ~= wy then
            imgui.SetWindowPos({ cx, cy }, 0)
            wx, wy = imgui.GetWindowPos()
        end
        local x, y = wx + m, wy + m
        local dl = imgui.GetWindowDrawList()
        local r = S(10)
        local hovered = M.over(x, y, tw, tw)
        local t = M.ease('tile', hovered and 1 or 0, 22)
        M.fill(dl, x - 1, y, tw + 2, tw + 2, '#000000', r + 1, 0, 0.35)
        M.fill(dl, x, y, tw, tw, P.bg, r)
        M.fill(dl, x, y, tw, tw, P.accent, r, 0, 0.1 * t)
        M.outline(dl, x, y, tw, tw, M.mix(P.border, P.accent, t), r)
        if M.logo.texture ~= nil then -- the logo (About's), a V where it couldn't be loaded
            local pad = S(6)
            dl:AddImage(M.logo.texture, { x + pad, y + pad }, { x + tw - pad, y + tw - pad })
        else
            M.text_centred(dl, x, y, tw, tw, 'V', M.mix(P.accent, P.white, t), fonts.semi, 40)
        end
        if hovered then
            M.tooltip('VanaCore: click to open the window')
        end
        -- let go where it was pressed: a click, the window opens; moved first: the tile was dragged
        local down = imgui.IsMouseDown(0)
        if down and hovered and st.tile_press == nil then
            local mx, my = imgui.GetMousePos()
            st.tile_press = { mx, my }
        elseif not down and st.tile_press ~= nil then
            local mx, my = imgui.GetMousePos()
            local press = st.tile_press -- (false: the minimize button's own press, let go here)
            local moved = press == false or math.abs(mx - press[1]) + math.abs(my - press[2]) > S(3)
            st.tile_press = nil
            if hovered and not moved then
                st.minimised = false
                st.last = clock()
            elseif press ~= false then -- dragged: where it was left, for the next minimize and the next game
                vana.config.set('vana', 'tile.x', tostring(math.floor(wx + 0.5)))
                vana.config.set('vana', 'tile.y', tostring(math.floor(wy + 0.5)))
            end
        end
    end
    imgui.End()
    imgui.PopStyleVar(3)
end

-------------------------------------------------------------------------------
-- Events and /vana
-------------------------------------------------------------------------------

local failed_at = 0

-- The HUD's Settings ([vana] hud.*, data.lua's rows): its grid and the grid a moved window snaps to; and the HUD Manager
-- window's (hud.lua) boxes, every game window's place in the game. M.hud: hud.lua's way in
local hud = {}
M.hud = hud
-- what hud.lua draws its rows with, as the pages do
M.draw_slider, M.draw_colour, M.changed, M.tip_of, M.row_state, M.draw_pickers = draw_slider, draw_colour, changed, tip_of, row_state, draw_pickers

-- the HUD's switches that are on unless switched off (data.lua's Settings rows have the same defaults)
hud.ON = { ['hud.grid'] = true, ['hud.grid.background'] = true, ['hud.snap'] = true, ['hud.names'] = true, ['hud.autosave'] = true }

function hud.on(key)
    return (tonumber(vana.config.get('vana', key) or '') or (hud.ON[key] and 1 or 0)) ~= 0
end

-- Auto save ([vana] hud.autosave, on by default): the presets HUD Layout and Game Options were loaded from take every change
-- of those settings (presets.autosave), checked while /vana or the HUD Manager is open: as either opens, and after this state
-- writes a setting (hud.changed), at most every second and a half; none loaded, none saved. Not GFX: that's saved by its
-- Update alone. A check reads every one of those settings (~1,500, some 0.1 ms each), so it isn't run on a timer, and is
-- spread over a few frames (presets.checking, hud.autosave_step); a setting written meanwhile starts it again.
function hud.autosave()
    presets.checking = hud.on('hud.autosave') and coroutine.create(presets.autosave) or nil
end
function hud.autosave_step()
    local check = presets.checking
    if hud.changed then
        presets.checking = nil
        return
    end
    local ok, why = coroutine.resume(check, coroutine.yield)
    if not ok then
        print('VanaCore: HUD auto save: ' .. tostring(why))
    end
    if coroutine.status(check) == 'dead' and presets.checking == check then
        presets.checking = nil
    end
end

-- every setting this state writes (the /vana rows, the HUD Manager, presets) marks the auto save's check due
do
    local config_set = vana.config.set
    vana.config.set = function(...)
        hud.changed = true
        return config_set(...)
    end
    local config_set_all = vana.config.set_all
    if config_set_all ~= nil then
        vana.config.set_all = function(...)
            hud.changed = true
            return config_set_all(...)
        end
    end
end

-- a box's name in the game with Show element names on (vana.layout.outline's names -> the HUD Manager's)
hud.NAMES = { action = 'Action Menu', actionmagic = 'Action Menu: Magic Sub-Menu', actionability = 'Action Menu: Abilities Sub-Menu', actionlist = 'Action Menu: Magic/Abilities', actionmount = 'Action Menu: Mounts', jobchange = 'Change Jobs', alliance1 = 'Alliance List 1', alliance2 = 'Alliance List 2', auction = 'Auction Menu', castbar = 'Cast Bar',
              chat = 'Chat: Window 1 (Main)', chat2 = 'Chat: Window 2 (Secondary)', input = 'Chat: Input Line', compass = 'Compass', clock = 'Clock',
              macrobar = 'Macro Bar', macroedit = 'Macro Bar: Editing', macroeditoptions = 'Macro Bar: Edit Options', menus = 'Interaction Menu', party = 'Party List', buffs = 'Status Icons',
              target = 'Target Window', map = 'Map', mainmenu = 'Main Menu', statusmenu = 'Main Menu: Status Sub-Menu',
              missions = 'Main Menu: Mission', magicmenu = 'Main Menu: Magic', abilitymenu = 'Main Menu: Abilities',
              synthmenu = 'Main Menu: Synthesis', partymenu = 'Main Menu: Party', sortmenu = 'Main Menu: Options',
              sortconfirm = 'Main Menu: Options Commands',
              fulllog = 'Chat: Maximized', menucontent = 'Menu Content', inventory = 'Inventory', helptitle = 'Help Bar: Title Box', helpbar = 'Help Bar',
              netwin = 'Network Window', searchmenu = 'Main Menu: Search', regionmenu = 'Main Menu: Region Info',
              housemenu = 'Main Menu: View House', bazaarmenu = 'Main Menu: Bazaar', macromenu = 'Main Menu: Macro', macrooptions = 'Main Menu: Macro Options',
              configmenu = 'Main Menu: Config', storagemenu = 'Storage List', checkwin = 'Check Window', commentwin = 'Comment Window',
              itemdetails = 'Item Details', hpgauge = 'HP Gauge', expwin = 'EXP Window', spellinfo = 'Spell Info', regionmap = 'Region Map',
              conqbalance = 'Conquest: Balance', conqpoints = 'Conquest: Points', conqcontrol = 'Conquest: Regional Control',
              besorders = 'Besieged: Orders', besstanding = 'Besieged: Standing', colorank = 'Colonization: Rank',
              colobayld = 'Colonization: Bayld', mapcontrols = 'Map: Controls', ['equip.stats'] = 'Equipment Stats',
              ['equip.stats.check'] = 'Check Window Stats', battletimer = 'Battle Timer', shopconfirm = 'Shop Confirm', passinput = 'Password Box' }
-- which side of a box snaps to the grid ([vana] hud.anchor.<id>, data.lua's Anchor rows): each its own; the windows at the
-- right of the screen snap their right edges unless set. A box can go by another's instead (its id -> the other's): none do
hud.ANCHOR_OF = {}
hud.RIGHT = { party = true, alliance1 = true, alliance2 = true, mainmenu = true, statusmenu = true, auction = true, missions = true,
              magicmenu = true, abilitymenu = true, synthmenu = true, partymenu = true, sortmenu = true, sortconfirm = true, searchmenu = true,
              regionmenu = true, housemenu = true, bazaarmenu = true, macromenu = true, macrooptions = true, macroeditoptions = true, configmenu = true, storagemenu = true, spellinfo = true,
              conqbalance = true, conqpoints = true, besstanding = true, colobayld = true, mapcontrols = true }
function hud.anchor(what)
    local id = hud.ANCHOR_OF[what] or what
    local value = vana.config.get('vana', 'hud.anchor.' .. id)
    if value == 'left' or value == 'right' then
        return value
    end
    return hud.RIGHT[id] and 'right' or 'left'
end

-- the HUD Manager's element a box's left click picks (vana.layout.clicked), where it isn't its name
hud.SECTIONS = { clock = 'Compass' }

-- a window hidden by its switch ([client] <id>.hide; the Network window's is network.panel=0): its box isn't drawn in the
-- game (nothing there to place). One an addon has hidden (vana.gameui.hide, fancychat's pin: data.lua's hides rows show the
-- switch on and locked) keeps its box: the player can still place it for when the addon lets go, and a window the addon put
-- off the screen has its box at the top left (outline.cpp)
hud.NO_HIDE = { map = true, regionmap = true, mapcontrols = true, menucontent = true, statusmenu = true, missions = true,
                magicmenu = true, abilitymenu = true, synthmenu = true, partymenu = true, sortmenu = true, sortconfirm = true, fulllog = true,
                searchmenu = true, regionmenu = true, housemenu = true, bazaarmenu = true, macromenu = true, macrooptions = true, configmenu = true,
                ['equip.stats'] = true, ['equip.stats.check'] = true } -- (off with equip.stats=0 or .check=0: then it has no box)
function hud.hidden(what)
    if what == 'netwin' then
        return (tonumber(vana.config.get('client', 'network.panel') or '') or 1) == 0
    end
    if what == 'helptitle' then -- (helptitle.hide, or helpbar.title=0 as hid it before)
        return (tonumber(vana.config.get('client', 'helptitle.hide') or '') or 0) ~= 0
            or (tonumber(vana.config.get('client', 'helpbar.title') or '') or 1) == 0
    end
    if hud.NO_HIDE[what] then
        return false
    end
    return (tonumber(vana.config.get('client', what .. '.hide') or '') or 0) ~= 0
end

-- a box's move widget shown in the game while the HUD Manager is open ([vana] hud.widget.<id>=0: not drawn, so it
-- can't be dragged or nudged; its element still picks and its sliders still move it), and those of an element's boxes
-- shown or not (hud.lua's Toggle Move Widget)
function hud.widget_shown(what)
    return (tonumber(vana.config.get('vana', 'hud.widget.' .. what) or '') or 1) ~= 0
end
function hud.show_widgets(ids, on)
    for _, what in ipairs(ids) do
        vana.config.set('vana', 'hud.widget.' .. what, not on and '0' or nil)
    end
end

-- the HUD Manager's elements: the HUD page's sections of a game window (data.lua's element headings), in its order
function hud.elements()
    local page = page_named('hud')
    local list = {}
    for _, sec in ipairs(page ~= nil and sections_of(page, page_rows(page)) or {}) do
        if sec.head ~= nil and sec.head.element then
            list[#list + 1] = sec
        end
    end
    return list
end

-- the HUD Manager's preset drop-down (hud.lua): the presets that hold HUD Layout or Game Options, the one picked loaded (those
-- two of its parts, never its GFX). Returns the box's right edge.
function hud.preset_pick(id, x, cy, w)
    presets.ready()
    local options = {}
    for _, entry in ipairs(presets.list) do
        if entry.parts.hud or entry.parts.options then
            options[#options + 1] = { entry.name, entry.name }
        end
    end
    local none = #options == 0
    if none then
        options[1] = { '', 'No presets saved' }
    end
    local now = presets.current('hud') or presets.current('options') or (none and '' or 'None')
    local picked, moved, right = M.dropdown(id, x, cy, w, options, now, not none, nil, true)
    local entry = moved and presets.find(picked) or nil
    if entry ~= nil then
        presets.load(entry, presets.UI)
    end
    return right
end

-- each frame /vana or the HUD Manager is open: the grid over the game while the HUD page or the HUD
-- Manager is shown; the grid size a dragged box snaps to (vana.layout.outline's second argument), or nil
function hud.grid()
    local page = st.open and st.page ~= nil and st.page.id == 'hud'
    local shown = (page or M.hudman.open) and hud.on('hud.grid')
    local snap = hud.on('hud.snap')
    if not shown and not snap then
        return nil
    end
    local size = math.max(4, math.floor(tonumber(vana.config.get('vana', 'hud.grid.size') or '') or 50))
    if shown and vana.layout.grid ~= nil then
        local color = vana.config.get('vana', 'hud.grid.color') or ''
        local fill = hud.on('hud.grid.background') and (vana.config.get('vana', 'hud.grid.background.color') or '') or nil
        if fill ~= nil and not fill:match('^#%x%x%x%x%x%x$') then
            fill = '#3D5781'
        end
        pcall(vana.layout.grid, size, color:match('^#%x%x%x%x%x%x$') and color or '#A3A3A3',
              (tonumber(vana.config.get('vana', 'hud.grid.opacity') or '') or 16) / 100,
              fill, (tonumber(vana.config.get('vana', 'hud.grid.background.opacity') or '') or 15) / 100,
              (tonumber(vana.config.get('vana', 'hud.grid.center.opacity') or '') or 60) / 100)
    end
    return snap and size or nil
end

-- Undo for the HUD Manager's moves: Ctrl+Z puts back what the last move changed, Ctrl+Y (or Ctrl+Shift+Z) does it again.
-- A step is the settings one move wrote, each as { section, key, text it held before (nil: not set) }: the boxes let go
-- in one frame (hud.boxes; several picked boxes are one step), an X or Y slider dragged, typed or reset (edit_note, from
-- draw_slider and changed). An addon's window moved in the Addon View is { layout = its name, x, y: where it was }. Kept
-- while the game runs, the HUD Manager shut or open.
local UNDO_MAX = 200
hud.history, hud.redo = {}, {}

-- the text `section`/`key` holds now, nil when it isn't set
function hud.held(section, key)
    local text = vana.config.get(section, key)
    return text ~= '' and text or nil
end

function hud.undo_push(step)
    if #step == 0 then
        return
    end
    local list = hud.history
    list[#list + 1] = step
    if #list > UNDO_MAX then
        table.remove(list, 1)
    end
    hud.redo = {}
end

-- An X or Y slider of a place is about to change in the HUD Manager (`value`: the one it gets; nil at the start of a
-- drag, which gets its first write next): its setting as it is now is a step
function hud.edit_note(row, value)
    -- (an addon window's X or Y in the Addon View: where the window is, a step)
    if M.hudman.open and row.kind == 'slider' and row.section == 'layout' and row.window ~= nil and (row.key or ''):match('|[xy]$') then
        local at = hud.layout_at(row.window)
        if at ~= nil and (value == nil or math.floor(value + 0.5) ~= math.floor(row.get() + 0.5)) then
            hud.undo_push({ { layout = row.window, x = at.x, y = at.y } })
        end
        return
    end
    if not M.hudman.open or row.kind ~= 'slider' or row.section ~= 'client' or not (row.key or ''):match('%.[xy]$') then
        return
    end
    if value ~= nil and M.format_value(row, value) == M.format_value(row, M.read(row)) then
        return
    end
    hud.undo_push({ { row.section, row.key, hud.held(row.section, row.key) } })
end
M.edit_note = hud.edit_note

-- the last step undone (`again`: the last undone, done again); false when there is none. What each setting holds now
-- goes the other way.
function hud.undo(again)
    local from, to = hud.history, hud.redo
    if again then
        from, to = to, from
    end
    local step = table.remove(from)
    if step == nil then
        return false
    end
    M.flush() -- (a slider's write meanwhile would land after)
    local back, windows = {}, {}
    for _, entry in ipairs(step) do
        if entry.layout ~= nil then -- an addon's window (the Addon View): put back where it was
            local at = hud.layout_at(entry.layout) or { x = entry.x, y = entry.y }
            back[#back + 1] = { layout = entry.layout, x = at.x, y = at.y }
            windows[#windows + 1] = { name = entry.layout, x = entry.x, y = entry.y }
        else
            back[#back + 1] = { entry[1], entry[2], hud.held(entry[1], entry[2]) }
            vana.config.set(entry[1], entry[2], entry[3])
        end
    end
    M.layout.place(windows)
    to[#to + 1] = back
    M.rebuild()
    return true
end

-- each frame the HUD Manager is open: Ctrl+Z and Ctrl+Y / Ctrl+Shift+Z. Not while a text box has the keyboard, the chat
-- line is open or the mouse is held (a box or slider being dragged).
function hud.undo_keys()
    if imgui.IsKeyPressed == nil or imgui.IsMouseDown(0) then
        return
    end
    local ok, io = pcall(imgui.GetIO)
    if not ok or io == nil or not io.KeyCtrl or io.KeyAlt or io.WantTextInput then
        return
    end
    local z, y = imgui.IsKeyPressed(0x5A), imgui.IsKeyPressed(0x59)
    if not z and not y then
        return
    end
    local world_ok, world = pcall(vana.game.world)
    if world_ok and type(world) == 'table' and world.chat_open then
        return
    end
    hud.undo(y or io.KeyShift)
end

-- The HUD Manager's Open only ([vana] hud.open_only, its title line's filter): only the windows open in the game now have
-- their boxes, and its element list has only theirs. hud.up_now: each box's window up or not (vana.layout.up; one it can't
-- tell, the chat's, the compass's, the clock's, up), worked out once a frame by hud.boxes; nil while it's off, or with a
-- VanaCore.Core.dll that hasn't vana.layout.up
hud.up_now = nil
function hud.open_only()
    return vana.layout.up ~= nil and hud.on('hud.open_only')
end

-- each frame the HUD Manager is open: the boxes in the game, the game windows' (hud.game_boxes) or with Addon View the
-- addons' (hud.addon_boxes), their names and hints in this window's font, as big on the screen as its small text (M.scale
-- and M.display's k)
function hud.boxes(snap)
    local label_font = fonts.semi
    if label_font ~= nil then
        local sw, sh = vana.ui.screen()
        sw, sh = (sw and sw > 0) and sw or 1920, (sh and sh > 0) and sh or 1080
        local _, _, k = M.display(sw, sh)
        imgui.PushFont(label_font, math.max(8, math.floor(SMALL * M.scale * k + 0.5)))
    end
    local ok, err = pcall(hud.addon_view() and hud.addon_boxes or hud.game_boxes, snap)
    if label_font ~= nil then
        imgui.PopFont()
    end
    if not ok then
        error(err, 0)
    end
end

-- every game window's box in the game but a hidden one's (hud.hidden), one whose move widget is toggled off
-- (hud.widget_shown) and, with Open only, one whose window isn't open (hud.up_now), Shift + drag moving it (to the grid
-- hud.grid gives, `snap`); one let go is saved, and one clicked is picked in the HUD Manager
function hud.game_boxes(snap)
    local up = nil
    if hud.open_only() then
        up = {}
        for what in pairs(hud.NAMES) do
            local ok, open = pcall(vana.layout.up, what)
            up[what] = not ok or open ~= false
        end
    end
    hud.up_now = up
    local names = hud.on('hud.names')
    local let_go = {}
    for what, name in pairs(hud.NAMES) do
        if not hud.hidden(what) and hud.widget_shown(what) and (up == nil or up[what]) then
            local ok, _, x, y = pcall(vana.layout.outline, what, snap, names and name or nil, hud.anchor(what))
            if ok and x ~= nil then
                let_go[what] = { x, y }
            end
        end
    end
    local step = {} -- what the boxes let go this frame held before (Ctrl+Z puts it back)
    for what, at in pairs(let_go) do -- let go: saved, and switched on (the sliders show it)
        local switch = what ~= 'map' and what ~= 'regionmap' -- (the maps have no switch: Full screen off is their place)
        local x, y = string.format('%g', at[1]), string.format('%g', at[2])
        local was_x, was_y = hud.held('client', what .. '.x'), hud.held('client', what .. '.y')
        local was_move = switch and hud.held('client', what .. '.move') or nil
        if tonumber(was_x or '') ~= tonumber(x) or tonumber(was_y or '') ~= tonumber(y)
           or (switch and (tonumber(was_move or '') or 0) == 0) then -- (a click that didn't move it isn't a step)
            if switch then
                step[#step + 1] = { 'client', what .. '.move', was_move }
            end
            step[#step + 1] = { 'client', what .. '.x', was_x }
            step[#step + 1] = { 'client', what .. '.y', was_y }
        end
        if switch then
            vana.config.set('client', what .. '.move', '1')
        end
        vana.config.set('client', what .. '.x', x)
        vana.config.set('client', what .. '.y', y)
        M.rebuild()
    end
    hud.undo_push(step)
    local clicked = vana.layout.clicked ~= nil and vana.layout.clicked() or nil
    if clicked ~= nil and (hud.SECTIONS[clicked] or hud.NAMES[clicked]) ~= nil then
        M.hud_pick(hud.SECTIONS[clicked] or hud.NAMES[clicked], clicked)
    end
end

-- The HUD Manager's Addon View ([vana] hud.addons, its title line's puzzle piece): yellow boxes over the addons' and
-- plugins' windows and their text and shapes (vana.layout.box) in place of the game windows' blue ones, and its list
-- those windows. They are Addons > Layout's (data.lua's M.layout), moved the same way (config\layout.json). Needs a
-- VanaCore.Core.dll with vana.layout.box.
function hud.addon_view()
    return vana.layout ~= nil and vana.layout.box ~= nil and hud.on('hud.addons')
end

-- an addon's or plugin's name as its folder spells it, by its owner ('ashita/xiui' -> 'XIUI'); the loaded ones looked at
-- again every two seconds
hud.addon_names = { at = -10, by = {} }
function hud.addon_name(owner)
    local cache = hud.addon_names
    local now = clock()
    if now - cache.at > 2 then
        cache.at, cache.by = now, {}
        for _, entry in ipairs(vana.addons.loaded and vana.addons.loaded() or {}) do
            cache.by[entry.source .. '/' .. entry.name:lower()] = entry.name
        end
        for _, entry in ipairs(vana.plugins.loaded and vana.plugins.loaded() or {}) do
            cache.by['plugin/' .. entry.name:lower()] = entry.name
        end
    end
    local kind, name = owner:match('^(%w+)/(.+)$')
    if kind == nil then
        return owner
    end
    return cache.by[kind .. '/' .. name:lower()] or name
end

-- a window's own name in the Addon View: ImGui's without its id ("Party Finder"), "Text" for an addon's text and shapes,
-- "Drawing" for a plugin's (what it draws itself, its minimap, with its fonts and primitives), and a part of either by its
-- own name (XIUI+'s elements: "Party", "Chat 2", fonts.cpp's "Party##objects/plugin/XIUIplus/party"; Bars' bars: "HP",
-- "Target"), "All" for the whole of an addon that is in parts
function hud.window_title(w)
    if w.whole then
        return 'All'
    end
    if w.name:find('##objects/', 1, true) ~= nil then
        local part = w.name:match('^(.-)##objects/')
        if part ~= nil and part ~= '' and part ~= 'Text and shapes' then
            return part
        end
        return w.owner:match('^plugin/') and 'Drawing' or 'Text'
    end
    return (M.layout.title(w.name))
end

-- XIUI+'s own editor (its /xiuiplus edit), from the HUD Manager's button over its elements: the HUD Manager closed first
-- (not back to /vana), so the editor is in front
function hud.xiuiplus_editor()
    M.hudman.back = nil
    hud.close_manager()
    vana.chat.run('/xiuiplus edit')
end

-- `addon`'s windows as the Addon View names them, { window, addon, title, label } each: its title is its own name
-- (hud.window_title) without the addon's before it ("xihq_hud_minimap" is xihq's "hud_minimap"), its label the addon's and
-- that ("xihq - Character"), or the addon's name alone where that's all it has
function hud.pieces_of(addon)
    local lead = addon.name:lower()
    local pieces, count = {}, {}
    for _, w in ipairs(addon.windows) do
        local whole = hud.window_title(w)
        local title = whole:lower():sub(1, #lead) == lead and whole:sub(#lead + 1):match('^[%s_%-:.]+(.+)$') or whole
        count[title] = (count[title] or 0) + 1
        pieces[#pieces + 1] = { window = w, addon = addon, title = title, full = whole }
    end
    for _, piece in ipairs(pieces) do
        if count[piece.title] > 1 then -- two of its windows go by one name
            local _, id = M.layout.title(piece.window.name)
            piece.title = id ~= nil and piece.title .. ' (' .. id .. ')' or piece.full
        end
        piece.label = (#pieces == 1 or piece.title:lower() == lead) and addon.name or addon.name .. ' - ' .. piece.title
    end
    return pieces
end

-- The Addon View's addons: each owner of a window Addons > Layout has (not this window's), as { owner, name, kind
-- ('ashita', 'plugin', 'vanacore', 'windower'), windows (those on the screen first, then by name), pieces (hud.pieces_of) },
-- by name; and every piece by its window's name
function hud.addons()
    local list, by = {}, {}
    for _, w in ipairs((M.layout.windows())) do
        if w.owner ~= '' then
            local addon = by[w.owner]
            if addon == nil then
                addon = { owner = w.owner, name = hud.addon_name(w.owner), kind = w.owner:match('^(%w+)/') or '', windows = {} }
                by[w.owner] = addon
                list[#list + 1] = addon
            end
            addon.windows[#addon.windows + 1] = w
        end
    end
    table.sort(list, function (a, b)
        if a.name:lower() ~= b.name:lower() then
            return a.name:lower() < b.name:lower()
        end
        return a.owner < b.owner
    end)
    local by_window = {}
    for _, addon in ipairs(list) do
        table.sort(addon.windows, M.layout.before)
        addon.pieces = hud.pieces_of(addon)
        for _, piece in ipairs(addon.pieces) do
            by_window[piece.window.name] = piece
        end
    end
    return list, by_window
end

-- where window `name` is now (vana.layout.windows()'s x and y), or nil
function hud.layout_at(name)
    local _, by_name = M.layout.windows()
    local w = by_name[name]
    return w ~= nil and { x = w.x, y = w.y } or nil
end

-- each frame of the Addon View: a box over every addon window and text and shapes on the screen, its name in the drop-down
-- over its corner (with Show element names), Shift + drag moving it (to the grid hud.grid gives, `snap`) and the picked one
-- (hudman.piece) the arrow keys'. A move let go is a step for Ctrl+Z, and a box clicked is picked in the HUD Manager
function hud.addon_boxes(snap)
    local names = hud.on('hud.names')
    local step = {}
    for _, addon in ipairs((hud.addons())) do
        for _, piece in ipairs(addon.pieces) do
            local w = piece.window
            if w.shown and not w.whole then -- (all of an addon that is in parts has no box: its parts do)
                local ok, _, x, _, from_x, from_y = pcall(vana.layout.box, w.name, names and piece.label or nil, snap,
                                                          w.name == M.hudman.piece)
                if ok and x ~= nil then
                    step[#step + 1] = { layout = w.name, x = from_x, y = from_y }
                end
            end
        end
    end
    hud.undo_push(step)
    local clicked = vana.layout.box_clicked()
    if clicked ~= nil then
        local _, by_name = M.layout.windows()
        local w = by_name[clicked]
        if w ~= nil and w.owner ~= '' then
            M.hud_pick_piece(clicked)
        end
    end
end

-- The Addon View's settings for a window (hud.lua; one of hud.pieces_of's): its X, Y and Scale under its name, as Addons >
-- Layout has them; built again when it changes. As a HUD page section, { title, owner, rows }.
hud.addon_built = { signature = nil, sec = nil }
function hud.addon_section(piece)
    local built = hud.addon_built
    local w, addon = piece.window, piece.addon
    local signature = M.layout.signature_of({ w }) .. '\1' .. piece.label
    if built.signature == signature then
        return built.sec
    end
    local sw, sh = vana.ui.screen()
    local sliders = { M.layout.slider('X', w, 'x', 0, math.max(1, sw or 1920), 1, '%d'),
                      M.layout.slider('Y', w, 'y', 0, math.max(1, sh or 1080), 1, '%d'),
                      M.layout.slider('Scale', w, 'scale', 0.5, 2, 0.05, '%.2fx') }
    -- (ImGui's ids end at a NUL: Addons > Layout's keys have one between the window and the X, Y or Scale)
    for _, sub in ipairs(sliders) do
        sub.key = w.name:gsub('[%z#]', '_') .. '|' .. sub.label:lower()
    end
    local rows = {}
    rows[1] = { kind = 'layout', label = piece.title .. (w.shown and '' or ' (not shown)'), window = w.name, sliders = sliders,
                flags = M.layout.flags_of(w), -- (its Lock and No Pointer Events, at its name's end)
                tip = w.whole and 'All of ' .. addon.name .. ' together: each part\'s own place and scale are on top'
                      or not w.shown and 'Not on the screen now: its place is kept for when it is' or w.pinned
                      and 'Placed by its addon: moved, it keeps that far from where the addon puts it' or nil,
                reset = function () vana.layout.reset(w.name) end }
    if addon.owner:lower() == 'plugin/xiuiplus' then
        table.insert(rows, 1, { kind = 'button', label = 'Open XIUI+ Editor', run = hud.xiuiplus_editor,
                                tip = 'XIUI+\'s own editor (/xiuiplus edit): every element\'s place, size and settings, kept by XIUI+' })
    end
    built.signature = signature
    built.sec = { title = addon.name, owner = addon.owner, rows = rows }
    return built.sec
end

-- the Addon View's reset: what's set for the window forgotten (Addons > Layout's reset: its scale 1 again, one its addon
-- places back there), where it was a step for Ctrl+Z
function hud.addon_reset(piece)
    local w = piece.window
    if w.saved then
        vana.layout.reset(w.name)
        hud.undo_push({ { layout = w.name, x = w.x, y = w.y } })
    end
end

local debug_failed_at = 0
local gptest_failed_at = 0

local function present()
    local now = clock()
    do -- an addon package's prompt (install.lua), with this window open or not
        local ok, err = pcall(M.install.frame, now)
        if not ok and now - (M.install.failed_at or 0) > 2 then
            M.install.failed_at = now
            print('VanaCore: addon package: ' .. tostring(err))
        end
    end
    st.frames = st.frames + 1
    if now - st.since >= 1 then
        st.fps = math.floor(st.frames / (now - st.since) + 0.5)
        M.fps = st.fps
        st.frames, st.since = 0, now
    end
    if M.layout ~= nil then
        M.layout.tick = M.layout.tick + 1
    end
    if st.open and st.page ~= nil and st.page.id == 'mods' and M.dat_mods_changed() then
        st.rebuild_wanted = true -- a DAT mod installed or removed with the page up (datmods.lua)
    end
    -- a change that locks or unlocks others: every page's rows built again (the HUD Manager's too, /vana shut)
    if st.rebuild_wanted then
        st.rebuild_wanted = false
        st.rows = {}
    end
    if M.debug.open then -- the Debug window (debug.lua), with this one open or not
        local ok, err = pcall(M.draw_debug, now)
        if not ok and now - debug_failed_at > 2 then
            debug_failed_at = now
            print('VanaCore: debug: ' .. tostring(err))
        end
    end
    pcall(M.draw_ring_circles) -- the draw distance's rings in the world, while its Debug tab shows them (debug.lua)
    pcall(M.draw_sun_balls) -- the Debug view's Characters in the sun maps, over the picture (debug.lua)
    if M.gptest.recording then -- the Gamepad Test's recording runs with its window shut too
        local ok, err = pcall(M.gamepadtest_tick, now)
        if not ok and now - gptest_failed_at > 2 then
            gptest_failed_at = now
            print('VanaCore: gamepad recording: ' .. tostring(err))
        end
    end
    if M.windows.open then -- the Arrange windows window (windows.lua), with this one open or not
        local ok, err = pcall(M.draw_windows, now)
        if not ok and now - (M.windows.failed_at or -10) > 2 then
            M.windows.failed_at = now
            print('VanaCore: arrange windows: ' .. tostring(err))
        end
    end
    if M.gptest.open then -- the Gamepad Test window (gamepadtest.lua), with this one open or not
        local ok, err = pcall(M.draw_gamepadtest, now)
        if not ok and now - gptest_failed_at > 2 then
            gptest_failed_at = now
            print('VanaCore: gamepad test: ' .. tostring(err))
        end
    end
    local managing = M.hudman.open
    if st.open or managing then
        if not hud.was_open then -- just opened: what changed while shut (commands, other addons) is taken up now
            hud.was_open, hud.changed = true, true
        end
        if hud.changed and now - (hud.saved_at or 0) >= 1.5 then
            hud.changed, hud.saved_at = false, now
            hud.autosave()
        end
    else
        hud.was_open = false
    end
    if presets.checking ~= nil then
        hud.autosave_step()
    end
    if not st.open and st.grass_solo ~= nil then
        M.grass_solo(nil) -- a library plant shown alone (its eye) goes back into the mix with the window closed
    end
    -- a typed resolution not kept in time goes back with the window shut too (open, its keep window does it: M.draw_size_keep)
    if not st.open and st.size_keep ~= nil and now - st.size_keep.at >= M.KEEP_SECONDS then
        pcall(M.typed_keep, false)
    end
    if not st.open and not managing then
        return
    end
    local grid_ok, snap = pcall(hud.grid)
    snap = grid_ok and snap or nil
    if managing then -- the HUD Manager (hud.lua), with this one open or not
        local ok, err = pcall(hud.boxes, snap)
        if ok then
            ok, err = pcall(hud.undo_keys)
        end
        if ok then
            ok, err = pcall(M.draw_hud, now)
        end
        if not ok and now - (hud.failed_at or 0) > 2 then
            hud.failed_at = now
            print('VanaCore: HUD Manager: ' .. tostring(err))
        end
    end
    if not st.open then
        if next(M.pending) ~= nil then
            M.flush() -- (the HUD Manager's sliders)
        end
        return
    end
    if not fonts.ready then
        fonts.ready = true
        local ok, err = pcall(M.load_fonts)
        if not ok then
            print('VanaCore: fonts: ' .. tostring(err))
        end
        return
    end
    if M.refresh_at ~= nil and now >= M.refresh_at then
        M.refresh_at = nil
        M.rebuild()
    end
    -- the Graphics page's DLSS 5 rows: built again when whether it runs here changes (data.lua's dlss5_seen; set again
    -- when they're next built)
    if M.dlss5_built ~= nil and now >= st.dlss5_next then
        st.dlss5_next = now + 0.5
        local ok, seen = pcall(M.dlss5_seen)
        if ok and seen ~= M.dlss5_built then
            M.dlss5_built = nil
            M.rebuild()
        end
    end
    -- the Client page's Resolution: built again when the window's edges were dragged (window.cpp's [window] lastsize) or it's
    -- maximized or restored
    if M.resolution_built ~= nil and now >= st.resolution_next then
        st.resolution_next = now + 0.5
        if (M.resolution_shown()) ~= M.resolution_built then
            M.resolution_built = nil
            M.rebuild()
        elseif M.monitor_built ~= nil and M.monitor_seen() ~= M.monitor_built then
            -- the window on another monitor: its Monitor, and the resolutions' screen sizes
            M.monitor_built = nil
            M.rebuild()
        end
    end
    -- the Addons page's Layout: built again when a window opens or closes, the mouse's window outlined in the game
    if st.page ~= nil and st.page.id == 'addons' and M.layout.page == 'layout' and vana.layout ~= nil then
        if now >= st.layout_next then
            st.layout_next = now + 0.1
            local signature = M.layout.state((M.layout.windows())) -- (the windows, and the addons loaded)
            if signature ~= M.layout.signature and st.sliding == nil then
                M.rebuild()
            end
        end
        if st.slid ~= nil and st.slid.window ~= nil then
            vana.layout.highlight(st.slid.window)
        end
    end
    -- an addon package's prompt up (install.lua): this window is left undrawn meanwhile. A window drawn under an open prompt
    -- came out over it (the game dimmed with the prompt hidden behind the window), and a prompt is answered before anything else
    local ok, err = true, nil
    if M.install.prompt == nil then
        ok, err = pcall(st.minimised and draw_tile or draw_window)
    end
    if not ok then
        if now - failed_at > 2 then
            failed_at = now
            print('VanaCore: ' .. tostring(err))
        end
    end
    if next(M.pending) ~= nil then
        M.flush() -- a slider's writes while it's dragged, once a frame
    end
end

local function open(page)
    st.page = page or st.page or PAGES[1]
    st.open = true
    st.minimised = false
    st.last = clock()
    st.rows = {}
end

local function close()
    st.open = false
    st.minimised = false
    st.picker = nil
    M.help_close()
    M.flush()
end

-- the HUD Manager (hud.lua) opened (/hud, the HUD page's Open Manager): this window hidden meanwhile, and shown again at
-- the page it was on when the HUD Manager is closed (minimized, its tile is left where it is)
function hud.open_manager()
    if M.hudman.open then
        return
    end
    M.hudman.back = nil
    if st.open and not st.minimised then
        M.hudman.back = st.page
        close()
    end
    M.hud_open()
end

-- the window at Addons > Presets (/addons preset; a preset made from the Addons list)
function M.show_presets()
    M.layout.page = 'presets'
    st.sub.addons = M.ADDONS_PRESETS.title
    st.search[1] = ''
    M.rebuild()
    open(page_named('addons'))
end

function hud.close_manager()
    if not M.hudman.open then
        return
    end
    M.hud_close()
    if M.hudman.back ~= nil and not st.open then
        open(M.hudman.back)
    end
    M.hudman.back = nil
end

-- the HUD Manager's presets button (hud.lua): this window at its Presets page, the HUD Manager left open
function hud.edit_presets()
    st.search[1] = ''
    st.sub.presets = 'Presets'
    open(page_named('presets'))
end

-- The HUD page's Settings, the section the HUD Manager's Settings window draws (nil: the page has none)
function hud.settings_section()
    local page = page_named('hud')
    for _, sec in ipairs(page ~= nil and sections_of(page, page_rows(page)) or {}) do
        if sec.head ~= nil and sec.title == 'Settings' then
            return sec
        end
    end
    return nil
end

-- /vana reload: the addon reloaded (/addon reload vana waits for the game's Present, so a /vana after it would reach
-- this copy), and the new one opens itself at the page this one was on, named in a file it reads and deletes at load
local REOPEN = SETTINGS_DIR .. '\\reopen.txt'

local function reload()
    vana.fs.create_dir(SETTINGS_DIR)
    local f = io.open(REOPEN, 'w')
    if f then
        f:write(st.page and st.page.id or '')
        f:close()
    end
    vana.chat.run('/addon reload vana')
end

vana.events.on('load', function ()
    load_settings()
    st.since = clock()
    local f = io.open(REOPEN, 'r')
    if f then
        local id = f:read('*a') or ''
        f:close()
        os.remove(REOPEN)
        open(page_named(id))
    end
end)

vana.events.on('present', present)
vana.events.on('present', presets.config_tick, 'preset_config') -- a preset's FFXI Config set, once a character is in
vana.events.on('present', function () M.daytime.tick() end, 'daytime_play') -- the Time of Day bar's play, the window open or not

-- /vana grass capture [name]: the plant sheets drawn near the player go into the library (config\grass) and the
-- catalogue; list, reload. A capture's answer comes some frames later (waiting).
local grass = { waiting = false }

function grass.command(words)
    local sub = words[3] and words[3]:lower() or ''
    if sub == 'capture' then
        local ok, message = vana.graphics.grass_capture(table.concat(words, ' ', 4))
        print(message)
        grass.waiting = ok
    elseif sub == 'reload' then
        vana.graphics.grass_reload()
        print('Mass Grass: the catalogue and the zones\' dirt levels were read again.')
        M.rebuild()
    elseif sub == 'list' then
        for _, a in ipairs(vana.graphics.grass_assets()) do
            print(string.format('%s (%s%s%s)', a.name, a.id, a.shipped and '' or ', yours', a.picture and ', a picture' or ''))
        end
    else
        print('//vana grass capture [name] | list | reload: capture finds the plants around you in your game files and adds them to your library (config\\grass).')
    end
end

vana.events.on('present', function ()
    if not grass.waiting then
        return
    end
    local status = vana.graphics.grass_capture_status()
    if status ~= nil then
        grass.waiting = false
        print(status)
        M.rebuild()
    end
end, 'grass_capture')

-- /vana scale <size>: [vana] scale, 0.5 to 3 (or 50% to 300%); reset or default puts it back
local function scale_command(size)
    if size == nil then
        print('VanaCore: the window\'s scale is ' .. math.floor(M.user_scale() * 100 + 0.5) .. '%. /vana scale 2 makes it twice the usual size, /vana scale 1 puts it back (0.5 to 3).')
        return
    end
    size = size:lower()
    local percent = nil
    if size == 'reset' or size == 'default' then
        percent = 100
    else
        local number, unit = size:match('^(%d*%.?%d+)([x%%]?)$')
        number = tonumber(number)
        if number ~= nil then
            percent = math.floor(((unit == 'x' or (unit == '' and number <= 10)) and number * 100 or number) + 0.5)
        end
    end
    if percent == nil or percent < 50 or percent > 300 then
        print('VanaCore: /vana scale takes 0.5 to 3 (or 50% to 300%): /vana scale 2 makes the window twice the usual size.')
        return
    end
    vana.config.set('vana', 'scale', percent ~= 100 and tostring(percent) or nil) -- 100: the default
    print('VanaCore: window scale ' .. percent .. '% ([vana] scale)' .. (st.open and '.' or '; /vana opens it.'))
end

-- /vana preset <name> (all the preset holds) and /vana hudpreset <name> (`only` its Game Options and HUD Layout, as when
-- those were presets of their own): loaded as its Load in the window does, so a line in scripts\boot.txt or a macro can load
-- one (asked 2026-10-24). The name is the rest of the line, in any case; one that isn't saved lists those that are.
function presets.command(name, only)
    local ok, why = pcall(function ()
        presets.ready()
        local entry = nil
        if only ~= nil then
            entry = presets.find(name, 'hud') or presets.find(name, 'options')
        else
            entry = presets.find(name)
        end
        if entry ~= nil then
            if presets.load(entry, only) then
                print('VanaCore: preset ' .. entry.name .. ' loaded.')
            end
            return
        end
        local names = {}
        for _, e in ipairs(presets.list) do
            if only == nil or e.parts.hud or e.parts.options then
                names[#names + 1] = e.name
            end
        end
        if #names == 0 then
            print('VanaCore: no ' .. (only ~= nil and 'HUD ' or '') .. 'preset is saved yet: save one at /vana > Presets.')
        else
            print('VanaCore: ' .. name .. ' isn\'t a saved ' .. (only ~= nil and 'HUD ' or '') .. 'preset. Saved: ' .. table.concat(names, ', ') .. '.')
        end
    end)
    if not ok then
        print('VanaCore: preset: ' .. tostring(why))
    end
end

-- /vana help (or a word that isn't a command): a line a command, the command in the colour addons give their name (\30 and
-- a colour: FFXI's). stats to lua are VanaCore's own (addons.cpp).
local function print_commands(command, unknown)
    local ids = {}
    for _, page in ipairs(PAGES) do
        ids[#ids + 1] = page.id
    end
    local help = {
        { '', 'open or close the VanaCore window' },
        { ' <page>', 'open it on ' .. table.concat(ids, ', ') },
        { ' layout', 'move addons\' windows on screen' },
        { ' toggles', 'switch each effect on and off, one at a time' },
        { ' toggle <name> [on|off]', 'switch one from a bind or macro (toggle shadows)' },
        { ' gamepad', 'the gamepads (or /gamepad)' },
        { ' pivot', 'the DAT overlays (or /pivot)' },
        { ' hud', 'the HUD Manager (/hud [element])' },
        { ' hud manager', 'open or close the HUD Manager, as /hud does' },
        { ' commands', 'VanaCore\'s commands, each switched on or off' },
        { ' boot', 'edit scripts\\boot.txt, what runs at each start' },
        { ' install [file]', 'install an addon or plugin package (.vcaddon), shown first' },
        { ' preset <name>', 'load a preset (a boot.txt line can)' },
        { ' hudpreset <name>', 'load only its Game Options and HUD Layout' },
        { ' reset ui', 'every addon\'s window to the top-left corner' },
        { ' close', 'close the window' },
        { ' minimize', 'shrink it to a tile (the logo) that opens it again' },
        { ' reload', 'reload the window\'s addon and open it again' },
        { ' scale <size>', 'the window\'s size: 2 twice as big, 1 the usual' },
        { ' help <addon>', 'an addon\'s or plugin\'s read me and details' },
        { ' stats [on|off|save|<seconds>]', 'where each frame\'s time goes; seconds: record that long' },
        { ' graph [on|off|save]', 'FPS and frame time, last minute' },
        { ' fps [<1-60>|capped|uncapped]', 'the most FPS the game draws' },
        { ' fps cutscene [<1-60>|uncapped|off]', 'the FPS in cutscenes' },
        { ' debug', 'the Debug window: DLSS crash tests, frame recording' },        { ' debug <seconds>|stop', 'record frames and find hitches (logs folder)' },
        { ' console', 'the Logs window, as /logs (works with that switched off)' },
        { ' abtest <setting>=<a>,<b>', 'compare two values\' FPS' },
        { ' telemetry [on|off]', 'clocks, temperatures and power to a CSV' },
        { ' logs [on|off]', 'VanaCore\'s log file' },
        { ' dlss5 [on|off]', 'DLSS 5, off or on' },
        { ' trace <addon> [seconds]|off|list', 'log what an addon does, to find why it doesn\'t work' },
        { ' window help', 'move and size the game window' },
        { ' grass capture|list|reload', 'Mass Grass plant library' },
        { ' lua <code>', 'run a line of Lua' },
        { 'old', 'the old VanaCore window' },
    }
    local lines = {}
    if unknown ~= nil then
        lines[1] = '\30\68' .. command .. ' ' .. unknown .. ' isn\'t a command.\30\1'
    end
    lines[#lines + 1] = '\30\81[\30\6VanaCore\30\81]\30\1 ' .. command .. ' commands:'
    for _, h in ipairs(help) do
        lines[#lines + 1] = '  \30\6' .. command .. h[1] .. '\30\1 - ' .. h[2]
    end
    print(table.concat(lines, '\n'))
end

-- /vana fps [<1-1000>|capped|uncapped]: [client] fps.max. /vana fps cutscene [<1-1000>|uncapped|off]: [client] fps.cutscene,
-- the rate while the player is in an event (framerate.cpp). Both apply at once and are kept in the settings file.
function M.fps_command(words)
    local function fps_rate(word)
        if word == 'uncapped' or word == 'unlocked' or word == 'unlimited' or word == '0' then
            return 0
        elseif word == 'capped' then
            return 60
        end
        local n = tonumber(word)
        if n ~= nil and n >= 1 and n <= 1000 then
            return math.floor(n)
        end
        return nil
    end
    local function fps_text(rate)
        return rate == 0 and 'uncapped' or string.format('%d FPS', rate)
    end
    local function read(key)
        return tonumber(vana.config.get('client', key) or '')
    end
    local sub = words[3] and words[3]:lower() or nil
    if sub == 'cutscene' or sub == 'cs' then
        local word = words[4] and words[4]:lower() or nil
        if word == 'off' or word == 'same' or word == 'clear' then
            vana.config.set('client', 'fps.cutscene', nil)
            print('VanaCore: cutscene FPS is off (fps.max holds in a cutscene too).')
            return
        end
        local rate = word ~= nil and fps_rate(word) or nil
        if rate ~= nil then
            vana.config.set('client', 'fps.cutscene', tostring(rate))
            print('VanaCore: cutscenes now run ' .. fps_text(rate) .. ' (fps.cutscene).')
        else
            local now = read('fps.cutscene')
            print('VanaCore: cutscene FPS is ' .. (now ~= nil and now >= 0 and fps_text(now) or 'off')
                .. '. /vana fps cutscene <1-1000>|uncapped|off')
        end
        return
    end
    local rate = sub ~= nil and fps_rate(sub) or nil
    if rate ~= nil then
        vana.config.set('client', 'fps.max', tostring(rate))
        local smooth = (vana.config.get('client', 'framepacing.smooth') or '1') ~= '0'
        local note = ''
        if rate == 0 or rate > 60 then
            note = smooth and ' (the game keeps its normal speed: framepacing.smooth)'
                or (rate == 0 and ' (above 60 FPS the game runs fast: framepacing.smooth is off)' or ' (held to 60: framepacing.smooth is off)')
        end
        print('VanaCore: max FPS ' .. (rate == 0 and 'uncapped' or fps_text(rate)) .. note .. '.')
        return
    end
    local max, cutscene = read('fps.max') or 60, read('fps.cutscene')
    print(string.format('VanaCore: max FPS %s, cutscenes %s, now %d FPS.', fps_text(max),
        cutscene ~= nil and cutscene >= 0 and fps_text(cutscene) or 'the same', M.fps or 0))
    print('  /vana fps <1-1000>|capped|uncapped   /vana fps cutscene <1-1000>|uncapped|off')
end

-- The window's own commands besides /vana, each switched off in Client > Commands ([commands] <name>=0, data.lua's
-- COMMANDS) for a player whose own addon or plugin has one of that name: left to it then
local OWN_COMMANDS = { hud = true, gamepad = true, gamepads = true, addons = true, plugins = true, pivot = true,
                       api = true, apiexplorer = true, debug = true }

vana.events.on('command', function (e)
    local words = {}
    for word in e.command:gmatch('%S+') do
        words[#words + 1] = word
    end
    local command = words[1] and words[1]:lower() or nil
    local name = command and command:gsub('^/+', '') or nil
    if name ~= nil and OWN_COMMANDS[name] then
        local value = (vana.config.get('commands', name) or ''):gsub('%s', ''):lower()
        if value == '0' or value == 'off' or value == 'false' then -- (as commands.cpp reads it)
            return false
        end
    end
    -- /addons preset <number or name> [on|off]: an addon preset switched (addonpresets.lua); /addons preset alone, the
    -- window at the Presets
    if name == 'addons' and words[2] ~= nil and (words[2]:lower() == 'preset' or words[2]:lower() == 'presets') and M.apresets ~= nil then
        if words[3] ~= nil then
            M.apresets.command(table.concat(words, ' ', 3))
            return true
        end
        M.show_presets()
        return true
    end
    -- /addons, /plugins and /pivot: the window at that page
    if name == 'addons' or name == 'plugins' or name == 'pivot' then
        local page = page_named((command:gsub('^/+', '')))
        if page ~= nil then
            st.search[1] = ''
            open(page)
            return true
        end
    end
    -- /hud: the HUD Manager (hud.lua) opened, or closed; /hud <element> opens it at that one (its name or the start of it:
    -- /hud chat, /hud party)
    if command == '//hud' or command == '/hud' then
        local want = table.concat(words, ' ', 2):lower()
        if want == 'open' then -- (opened, never closed: the game's Config > HUD Manager, configmenu.cpp)
            hud.open_manager()
        elseif (want == 'addons' or want == 'addon') and vana.layout.box ~= nil then -- in the Addon View
            vana.config.set('vana', 'hud.addons', '1')
            hud.open_manager()
        elseif want ~= '' then
            for _, sec in ipairs(hud.elements()) do
                if sec.title:lower():sub(1, #want) == want then
                    vana.config.set('vana', 'hud.addons', '0')
                    hud.open_manager()
                    M.hud_pick(sec.title)
                    return true
                end
            end
            -- an addon by its name (or the start of it), and one of its windows after it (/hud xihq character): the Addon View
            -- at that one, or at the addon's first
            if vana.layout.box ~= nil then
                for _, addon in ipairs((hud.addons())) do
                    for _, piece in ipairs(addon.pieces) do
                        local label = piece.label:lower()
                        if label:sub(1, #want) == want or (addon.name .. ' ' .. piece.title):lower():sub(1, #want) == want then
                            vana.config.set('vana', 'hud.addons', '1')
                            hud.open_manager()
                            M.hud_pick_piece(piece.window.name)
                            return true
                        end
                    end
                end
            end
            print('VanaCore: no HUD element or addon is called ' .. want .. ' (/hud opens the HUD Manager with them all).')
        elseif M.hudman.open then
            hud.close_manager()
        else
            hud.open_manager()
        end
        return true
    end
    -- /debug: the Debug window (debug.lua) opened or closed, as /vana debug does
    if command == '//debug' or command == '/debug' then
        M.debug_toggle()
        return true
    end
    -- /gamepad: the window at the Client page's Gamepads; /gamepad test the Gamepad Test window
    if command == '//gamepad' or command == '/gamepad' or command == '//gamepads' or command == '/gamepads' then
        if words[2] ~= nil and words[2]:lower() == 'test' then
            M.gamepadtest_toggle()
            return true
        elseif words[2] ~= nil and words[2]:lower() == 'record' then -- starts or stops the Gamepad Test's recording
            M.gamepadtest_record_toggle()
            return true
        end
        local page = page_named('gamepads')
        if page ~= nil then
            st.search[1] = ''
            st.sub[page.id] = 'Gamepads'
            open(page)
            return true
        end
    end
    -- /loadscreen alone: the window at Mods > Loading Screen (the loadscreen addon passes it on; /loadscreen preview is its)
    if (command == '//loadscreen' or command == '/loadscreen') and words[2] == nil then
        local page = page_named('loadscreen')
        if page ~= nil then
            st.search[1] = ''
            st.sub[page.id] = 'Loading Screen'
            open(page)
            return true
        end
    end
    -- /api (or /apiexplorer) with the API Explorer not loaded: it's loaded and shown (/api hide: nothing to hide). Once
    -- it's loaded the apiexplorer addon answers /api itself, so it's passed on (the same patterns as its own)
    local api = e.command:match('^/api%s*(%a*)%s*$') or e.command:match('^/apiexplorer%s*(%a*)%s*$')
    if (api == '' or api == 'show' or api == 'hide') and not M.apiexplorer_loaded() then
        if api ~= 'hide' then
            M.open_apiexplorer()
        end
        return true
    end
    if command ~= '//vana' and command ~= '/vana' then
        return false
    end
    local what = words[2] and words[2]:lower() or nil
    if what == nil then
        if st.open and not st.minimised then close() else open() end -- (minimized: its tile's click, opened again)
    elseif what == 'open' then -- opened, never closed (the game's Config > VanaCore, configmenu.cpp)
        if not st.open or st.minimised then open() end
    elseif what == 'close' then
        close()
    elseif what == 'minimize' or what == 'minimise' then
        if st.open and not st.minimised then minimise() end
    elseif what == 'debug' then -- /vana debug alone (VanaCore records frames for /vana debug <seconds> or stop)
        M.debug_toggle()
    elseif what == 'reload' then
        reload()
    elseif what == 'scale' then
        scale_command(words[3])
    elseif what == 'reset' then
        M.layout.reset_command(words[3])
    elseif what == 'layout' then -- the Addons page's Layout
        M.layout.page = 'layout'
        st.search[1] = ''
        open(page_named('addons'))
    elseif what == 'fps' then
        M.fps_command(words)
    elseif what == 'toggle' then -- /vana toggle <name> [on|off]: a Toggles chip from the chat, a bind or a macro
        M.layers.command(words, e.injected)
    elseif what == 'statsdump' then -- the Equipment window's stats, each step, into the log (equipstats_dump.h)
        local n = vana.gameui.stats_dump ~= nil and vana.gameui.stats_dump() or nil
        print(n == nil and 'VanaCore: statsdump needs a newer VanaCore.Core.dll.'
            or n == -2 and 'VanaCore: the equipment data is still being read: try again in a moment.'
            or n == -1 and 'VanaCore: equip_mods.json is missing: nothing to dump (see the log).'
            or string.format('VanaCore: the stats of %d equipped item%s written to the log (Stats dump:).', n, n == 1 and '' or 's'))
    elseif what == 'grass' and words[3] ~= nil then -- /vana grass alone: Mods at its Mass Grass (below)
        grass.command(words)
    elseif what == 'hud' and (words[3] or ''):lower() == 'manager' then
        -- the HUD Manager opened or closed, as /hud does (the game's Config > HUD runs this: /hud may be switched off)
        if M.hudman.open then hud.close_manager() else hud.open_manager() end
    elseif (what == 'preset' or what == 'presets') and words[3] ~= nil then -- alone: the Presets page
        presets.command(table.concat(words, ' ', 3))
    elseif (what == 'hudpreset' or what == 'hudpresets') and words[3] ~= nil then -- alone: the Presets page
        presets.command(table.concat(words, ' ', 3), presets.UI)
    elseif what == 'install' then
        -- /vana install [path]: an addon package's prompt (install.lua); alone, Windows' Open dialog asks for one
        M.install.command(e.command:match('^%S+%s+%S+%s+(.+)$'))
    elseif what == 'help' and words[3] ~= nil then
        -- /vana help <name>: the window at its page with its panel open (addons.lua)
        local row = M.help_command(words[3])
        if row ~= nil then
            if row.what == 'addon' then
                M.layout.page = 'list'
            end
            st.search[1] = ''
            open(page_named(row.what == 'addon' and 'addons' or 'plugins'))
            M.help_open(row)
        end
    elseif what == 'check' then
        -- every tab's rows built and every setting read, as the window does: what fails is listed
        local rows_n, settings_n, bad = 0, 0, {}
        for _, tab in ipairs(M.TABS) do
            local ok, rows = pcall(tab.rows)
            if not ok then
                bad[#bad + 1] = tab.name .. ': rows: ' .. tostring(rows)
            else
                for _, row in ipairs(rows) do
                    rows_n = rows_n + 1
                    if row.kind == 'toggle' or row.kind == 'choice' or row.kind == 'slider' or row.kind == 'colour' then
                        settings_n = settings_n + 1
                        local read_ok, value = pcall(M.read, row)
                        local fmt_ok, text = read_ok and pcall(M.format_value, row, value) or false, nil
                        if not read_ok or not fmt_ok then
                            bad[#bad + 1] = tab.name .. ' > ' .. tostring(row.label) .. ': ' .. tostring(read_ok and text or value)
                        end
                    elseif row.kind == 'info' or row.kind == 'status' then
                        local ok2, v = pcall(row.value)
                        if not ok2 then
                            bad[#bad + 1] = tab.name .. ' > ' .. tostring(row.label) .. ': ' .. tostring(v)
                        end
                    end
                    if row.lock_if ~= nil and not pcall(row.lock_if) then
                        bad[#bad + 1] = tab.name .. ' > ' .. tostring(row.label) .. ': lock_if failed'
                    end
                end
            end
        end
        print(string.format('VanaCore: %d rows, %d settings read, %d problem%s', rows_n, settings_n, #bad, #bad == 1 and '' or 's'))
        for i = 1, math.min(#bad, 12) do
            print('  ' .. bad[i])
        end
    else
        local asked = what == 'help' or what == '?'
        local on_presets = what == 'preset' or what == 'presets' or what == 'hudpreset' or what == 'hudpresets'
        local dlss = what == 'dlss' or what == 'fsr' -- alone: the Graphics page at its DLSS / FSR
        local page = not asked and page_named(on_presets and 'presets' or dlss and 'graphics' or what) or nil
        if not asked and not on_presets and (what or '') ~= '' and not (page ~= nil and (page.id == what or page.name:lower() == what)) then
            -- a sub-tab's name alone (/vana windows, /vana shadows, /vana game): its page at it
            st.search[1] = ''
            local found = false
            for _, candidate in ipairs(PAGES) do
                for _, sub in ipairs(subtabs_of(candidate) or {}) do
                    -- (a name of two words without the space: /vana drawdistance)
                    if not found and sub.run == nil and (sub.title:lower() == what or sub.title:lower():gsub('[%s/]+', '') == what) then
                        page, st.sub[candidate.id], found = candidate, sub.title, true
                    end
                end
            end
        end
        if page ~= nil and page.hidden then -- (the HUD page: the HUD Manager's windows now)
            hud.open_manager()
        elseif page ~= nil then
            st.search[1] = ''
            if what == 'about' or what == 'vanacore' then
                st.sub[page.id] = 'VanaCore' -- the Client page at its VanaCore (with About's banner and Info)
            elseif what == 'layers' or what == 'toggles' then
                st.sub[page.id] = 'Toggles' -- the Graphics page at its Toggles
            elseif what == 'gamepad' or what == 'gamepads' then
                st.sub[page.id] = 'Gamepads' -- the Client page at its Gamepads
            elseif what == 'discord' then
                st.sub[page.id] = 'Discord' -- the Client page at its Discord
            elseif what == 'commands' then
                st.sub[page.id] = 'Commands' -- the Client page at its Commands
            elseif what == 'boot' then
                st.sub[page.id] = 'Boot.txt' -- the Client page at its Boot.txt
            elseif dlss then
                st.sub[page.id] = 'DLSS / FSR'
            elseif on_presets then
                st.sub[page.id] = 'Presets' -- the Presets page at its Presets (not Import)
            elseif what == 'truefont' or what == 'font' or what == 'fonts' then
                st.sub[page.id] = 'True Font' -- Game Options at its True Font
            elseif what == 'inventory' or what == 'items' then
                st.sub[page.id] = 'Inventory' -- Game Options at its Inventory
            elseif what == 'equipment' or what == 'equip' then
                st.sub[page.id] = 'Equipment' -- Game Options at its Equipment
            elseif what == 'nameplates' or what == 'names' then
                st.sub[page.id] = 'Nameplates' -- Game Options at its Nameplates
            elseif what == 'zone' or what == 'zonename' then
                st.sub[page.id] = 'Zones' -- Mods at its Zones (Zone Lines, then Zone Name)
            elseif what == 'grass' then
                st.sub[page.id] = 'Mass Grass' -- Mods at its Mass Grass
            elseif what == 'snow' then
                st.sub[page.id] = 'Snow Trails' -- Mods at its Snow Trails
            elseif what == 'birds' then
                st.sub[page.id] = 'Mass Birds' -- Mods at its Mass Birds
            elseif what == 'loadscreen' then
                st.sub[page.id] = 'Loading Screen' -- Mods at its Loading Screen
            end
            open(page)
        else
            print_commands(command, not asked and words[2] or nil)
        end
    end
    return true
end)

vana.events.on('unload', function ()
    if M.daytime.mod then -- (the game's clock would stand still with nothing left to start it again)
        M.daytime.mod.off()
    end
    if M.hudman.open then
        M.hud_close()
    end
    close()
    M.release_logo()
    M.release_mod_pictures()
end)
