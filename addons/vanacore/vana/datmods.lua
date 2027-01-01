--[[
vana\datmods.lua: Mods > DAT Mods: a card that opens VanaStore at its DAT mods, then Downloaded Mods, the ones on this PC, each a
card with its picture, name, author and switch. VanaStore puts them in VanaCore's datmods\<id>\ (mod.json has the name, author,
version and picture) and switches each on as it's installed; VanaCore's file overlays use the ones switched on before any other
([datmods] <id>=1: src\core\pivot_mods.h), with Direct3D 11 or 12 alone. Loaded by vana.lua with the shared table M:
M.dat_mod_rows() is the panel, for the Mods page to put among its others, and M.mod_cards draws its rows.
--]]

local M = ...
local P, S = M.P, M.S
local imgui = vana.imgui

local function folder() return vana.paths.install .. '\\datmods' end

-- what a mod's mod.json says of it, or its folder's name
local function about(id)
    local ok, doc = pcall(function ()
        local file = assert(io.open(folder() .. '\\' .. id .. '\\mod.json', 'rb'))
        local text = file:read(256 * 1024)
        file:close()
        return vana.json.decode(text)
    end)
    doc = ok and type(doc) == 'table' and doc or {}
    local function text(v) return type(v) == 'string' and v or '' end
    local name, picture = text(doc.name), text(doc.picture)
    return { id = id:lower(), name = name ~= '' and name or id, version = text(doc.version), author = text(doc.author), updated = text(doc.updated),
             picture = picture:match('^[%w_%-]+%.%a+$') and folder() .. '\\' .. id .. '\\' .. picture or nil }
end

-- the folders in datmods with a game folder in them, by the name of each
local function installed()
    local found = {}
    for _, id in ipairs(vana.fs.list(folder(), '^[A-Za-z0-9_-]+$', 'folders') or {}) do
        local inside = vana.fs.list(folder() .. '\\' .. id, '^(rom[0-9]*|sound[0-9]*)$', 'folders')
        if inside ~= nil and #inside > 0 then
            found[#found + 1] = about(id)
        end
    end
    table.sort(found, function (a, b) return a.name:lower() < b.name:lower() end)
    return found
end

local function store_loaded()
    for _, a in ipairs(vana.addons.loaded() or {}) do
        if tostring(a.name):lower() == 'vanastore' then return true end
    end
    return false
end

-- what the panel was last built from, and when the folder was last looked at for a change
local shown, looked_at = '', -1

local function listed(mods)
    local out = {}
    for _, mod in ipairs(mods) do
        out[#out + 1] = table.concat({ mod.id, mod.name, mod.version, mod.author, mod.updated, mod.picture or '' }, '\0')
    end
    return table.concat(out, '\n')
end

-- A mod installed or removed since the panel was built: asked each frame the Mods page is up (vana.lua present), looked at
-- once a second
function M.dat_mods_changed()
    local now = vana.time.clock()
    if vana.graphics.dat_mods == nil or now - looked_at < 1 then return false end
    looked_at = now
    return listed(installed()) ~= shown
end

-------------------------------------------------------------------------------
-- The pictures: each made once, at the size it's shown, as its card is first drawn (one a frame)
-------------------------------------------------------------------------------

local PICTURE_W = 256 -- a picture's texture, across (a card shows it 92 across at 100%)
local pictures, made_at = {}, -1 -- path and date -> { holder, w, h }, or false for one that can't be made

local function make_picture(path)
    local ffi = require('ffi')
    pcall(ffi.cdef, [[
        long __stdcall D3DXGetImageInfoFromFileA(const char* file, void* info);
        long __stdcall D3DXCreateTextureFromFileExA(void* device, const char* file, uint32_t width, uint32_t height, uint32_t levels, uint32_t usage,
            uint32_t format, uint32_t pool, uint32_t filter, uint32_t mip_filter, uint32_t colour_key, void* info, void* palette, void** texture);
    ]])
    local device = vana.ashita.object('device')
    local info, holder = ffi.new('uint32_t[16]'), ffi.new('void*[1]') -- (D3DXIMAGE_INFO: the width and height first)
    if device == nil or ffi.C.D3DXGetImageInfoFromFileA(path, info) ~= 0 or info[0] == 0 or info[1] == 0 then return false end
    local w = math.min(PICTURE_W, info[0])
    local h = math.max(1, math.floor(info[1] * w / info[0] + 0.5))
    if ffi.C.D3DXCreateTextureFromFileExA(ffi.cast('void*', device), path, w, h, 1, 0, 0, 1, 0xFFFFFFFF, 0xFFFFFFFF, 0, nil, nil, holder) ~= 0
        or holder[0] == nil then return false end
    return { holder = holder, w = w, h = h }
end

local function picture_of(mod)
    if mod.picture == nil then return nil end
    local key = mod.picture .. '|' .. mod.updated
    if pictures[key] == nil then
        local frame = imgui.GetFrameCount()
        if made_at == frame then return nil end
        made_at = frame
        local ok, made = pcall(make_picture, mod.picture)
        pictures[key] = ok and made or false
    end
    return pictures[key] or nil
end

function M.release_mod_pictures()
    for _, made in pairs(pictures) do
        if made then
            pcall(function () -- IUnknown::Release, the vtable's third slot
                local ffi = require('ffi')
                local vtable = ffi.cast('void**', made.holder[0])[0]
                ffi.cast('long(__stdcall**)(void*)', vtable)[2](made.holder[0])
            end)
        end
    end
    pictures = {}
end

-------------------------------------------------------------------------------
-- The cards
-------------------------------------------------------------------------------

M.mod_cards = { STORE_H = 64, H = 68, GAP = 8 } -- (unscaled; GAP: the room under each)

-- a row's card: `store_card`, or the mod a switch's row is for (row.mod)
function M.mod_cards.is(row) return row.kind == 'store_card' or row.mod ~= nil end
function M.mod_cards.height(row)
    return S(row.kind == 'store_card' and M.mod_cards.STORE_H or M.mod_cards.H) + S(M.mod_cards.GAP)
end

-- VanaStore's card, as the store's own header: its theme's colours, its icon and its name in its own letters
local STORE = vana.paths.install .. '\\addons\\vanacore\\vanastore\\fonts\\Rajdhani-Bold.ttf'
local LOOK = vana.paths.install .. '\\settings\\addons\\vanastore\\look.json' -- (the theme picked there: its look.lua writes it)
local look = { glass = '#12151F', line = '#262C3F', accent = '#7C8CFF', accent2 = '#B07CFF', cyan = '#5BE0FF', text = '#F1F3F9', dim = '#8F97AD', ink = '#0B0D14' }
local look_at, letters = -1e9, nil

local function store_look()
    local now = vana.time.clock()
    if now - look_at < 1 then return look end
    look_at = now
    local file = io.open(LOOK, 'rb')
    if file ~= nil then
        local body = file:read(4096)
        file:close()
        local ok, doc = pcall(vana.json.decode, body)
        for name in pairs(ok and type(doc) == 'table' and look or {}) do
            local hex = doc[name]
            if type(hex) == 'string' and hex:match('^#%x%x%x%x%x%x$') then look[name] = hex end
        end
    end
    return look
end

-- its background: the glass, and the header's two colours fading down it, drifting as they do there
local function store_ground(dl, x, y, w, h, r, t, c)
    M.fill(dl, x, y, w, h, c.glass, r)
    local left = M.mix(c.accent, c.cyan, 0.5 + 0.5 * math.sin(t * 0.6))
    local right = M.mix(c.accent2, c.accent, 0.5 + 0.5 * math.sin(t * 0.9 + 2))
    local function band(a, b, inset)
        local f0, f1 = (a - y) / h, (b - y) / h
        local function shade(colour, f, k) return M.u32(M.mix(colour, c.glass, f), k * (1 - f)) end
        dl:AddRectFilledMultiColor({ x + inset, a }, { x + w - inset, b }, shade(left, f0, 0.42), shade(right, f0, 0.26), shade(right, f1, 0.26), shade(left, f1, 0.42))
    end
    for k = 0, r - 1 do -- (round its corners a pixel line at a time)
        local inset = r - math.sqrt(r * r - (r - k - 0.5) ^ 2)
        band(y + k, y + k + 1, inset)
        band(y + h - k - 1, y + h - k, inset)
    end
    band(y + r, y + h - r, 0)
    M.outline(dl, x, y, w, h, M.mix(c.line, c.accent, 0.35), r)
end

local function draw_store(id, lx, right, y)
    local dl, fonts, c, t = imgui.GetWindowDrawList(), M.fonts, store_look(), vana.time.clock()
    lx, right, y = math.floor(lx), math.floor(right), math.floor(y)
    local w, h = right - lx, S(M.mod_cards.STORE_H)
    local cy = y + h / 2
    store_ground(dl, lx, y, w, h, math.floor(S(10)), t, c)
    M.icon_centred(dl, lx + S(32), cy, 'store', M.mix(c.accent, c.cyan, 0.5 + 0.5 * math.sin(t * 1.3)), 22)
    -- its button, as the store's are
    local label = 'Browse mods'
    local bw, bh = M.measure(label, fonts.semi, M.SMALL + 0.5) + S(28), S(30)
    local bx = right - S(14) - bw
    local hovered, clicked = M.hit(id .. '.open', bx, cy - bh / 2, bw, bh)
    M.fill(dl, bx, cy - bh / 2, bw, bh, hovered and M.mix(c.accent, '#FFFFFF', 0.18) or c.accent, S(8))
    M.text_centred(dl, bx, cy - bh / 2, bw, bh, label, c.ink, fonts.semi, M.SMALL + 0.5)
    if clicked then vana.chat.run('/store mods') end
    -- its name, a letter at a time from white into the accent, and a line under it
    if letters == nil then letters = vana.fs.exists(STORE) and STORE or false end
    local font, size, name = letters and M.face(letters) or fonts.semi, 24, 'VanaStore'
    local tx, before = lx + S(56), 0
    for i = 1, #name do
        M.text_mid(dl, tx + before, cy - S(9), name:sub(i, i), M.mix(c.text, M.mix(c.accent, c.text, 0.35), (i - 0.5) / #name), font, size)
        before = M.measure(name:sub(1, i), font, size)
    end
    M.text_mid(dl, tx, cy + S(13), M.fit('Find and download more mods', bx - S(12) - tx, fonts.text, M.SMALL), c.dim, fonts.text, M.SMALL)
end

-- Draws a card at y; `flip(on)` writes its switch, `pill(x, cy)` draws the renderer it needs (vana.lua's) and returns its width
function M.mod_cards.draw(row, id, lx, right, y, alpha, enabled, flip, pill)
    if row.kind == 'store_card' then return draw_store(id, lx, right, y) end
    local dl, fonts, mod = imgui.GetWindowDrawList(), M.fonts, row.mod
    local w, h, r = right - lx, S(M.mod_cards.H), S(8)
    local cy, pad = y + h / 2, S(8)
    local over = M.over(lx, y, w, h)
    local on = M.read(row) == true
    M.fill(dl, lx, y, w, h, over and P.hover or P.well, r)
    M.outline(dl, lx, y, w, h, on and P.accent_lo or P.well_edge, r)
    -- its picture, 16:9, cut to fit
    local ph = h - pad * 2
    local pw = math.floor(ph * 16 / 9 + 0.5)
    local px, py = lx + pad, y + pad
    local made = picture_of(mod)
    local fade = alpha * (on and 1 or 0.55)
    if made ~= nil then
        local u, v, wide = 0, 0, (made.w / made.h) / (pw / ph)
        if wide > 1 then u = (1 - 1 / wide) / 2 else v = (1 - wide) / 2 end
        dl:AddImageRounded(made.holder[0], { px, py }, { px + pw, py + ph }, { u, v }, { 1 - u, 1 - v }, M.u32(P.white, fade), S(5))
    else
        M.fill(dl, px, py, pw, ph, P.hover, S(5), 0, alpha)
        M.icon_centred(dl, px + pw / 2, cy, 'image', P.faint, 18, alpha)
    end
    -- its switch, its name, and who made it
    local sx = right - S(14) - S(M.SW_W)
    local now, flipped = M.switch(id, sx, cy, on, enabled, alpha)
    if flipped then flip(now) end
    local tx = px + pw + S(14)
    local room = sx - S(12) - tx
    local name = M.fit(mod.name, room, fonts.semi, M.BODY + 5)
    M.text_mid(dl, tx, cy - S(10), name, on and P.white or P.text2, fonts.semi, M.BODY + 5, alpha)
    pill(tx + M.measure(name, fonts.semi, M.BODY + 5) + S(8), cy - S(10))
    local line = mod.author ~= '' and 'by ' .. mod.author or ''
    if mod.version ~= '' then line = line .. (line ~= '' and '  ·  ' or '') .. 'v' .. mod.version end
    M.text_mid(dl, tx, cy + S(13), M.fit(line, room, fonts.text, M.SMALL), P.dim, fonts.text, M.SMALL, alpha)
    if over and not M.over(sx, cy - S(12), S(M.SW_W), S(24)) then M.tooltip(row.tip) end
end

-- The panel. (Looked at afresh each time the page is built: M.dat_mods_changed has it built again.)
function M.dat_mod_rows()
    if vana.graphics.dat_mods == nil then return {} end -- (a VanaCore from before them)
    local mods = installed()
    shown = listed(mods)
    if #mods == 0 then return {} end
    local rows = { { kind = 'header', text = 'DAT Mods', needs_dx = true } }
    if store_loaded() then
        rows[#rows + 1] = { kind = 'store_card', text = 'VanaStore' }
    end
    if vana.graphics.dat_mods() == 'restart' then
        rows[#rows + 1] = { kind = 'callout', title = 'Restart needed', text = 'Restart the game to use your mods.', tone = 'warning' }
    end
    rows[#rows + 1] = { kind = 'subheader', text = 'Downloaded Mods' }
    for _, mod in ipairs(mods) do
        rows[#rows + 1] = { kind = 'toggle', mod = mod, label = mod.name, section = 'datmods', key = mod.id, default = false, needs_dx = true,
                            keep = true, tip = 'You see a change the next time you enter the area.' }
    end
    return rows
end
