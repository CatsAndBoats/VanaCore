--[[
vana\windows.lua: the Arrange windows window (its button is in Graphics > Display): the monitors as Windows lays them out and
every running game's window on them, by its character. A window dragged on the map goes there when it's let go; its corner
sizes it. A full screen one goes from monitor to monitor, a maximized one comes back to its own size under the mouse. It
snaps to the monitors' edges and the other windows' (not with Alt held). Under it, buttons that arrange every window on the
picked one's monitor, clear of the taskbar (ARRANGE), each shown on the map while the mouse is on it; then the window picked (a click on the map, or
the list): four arrows that nudge it a pixel at a time (10 with Shift, on while held), as the keyboard's arrow keys do while this
window was the last one clicked (the game doesn't get them then), and its X, Y, width and height to type. Each game keeps the place for its character (vana.clients.place, window_places.h: [window] position=last).

Loaded by vana.lua with `local M = ...`, which draws it each frame it's open, with the /vana window open or not.
--]]

local M = ...
local bit, ffi = require('bit'), require('ffi')
local imgui = vana.imgui
local S, P, fonts = M.S, M.P, M.fonts
local BODY, SMALL = M.BODY, M.SMALL
local st = M.st

local WIN_W, PAD, TITLE_H = 640, 18, 40
local ARRANGE_H = 38 -- the arrange buttons' line
local MAP_H, LINE_H = 320, 34 -- the map, and each of the two lines under it
local windows = { open = false, keys = false } -- keys: the arrow keys are this window's (it was clicked last, and nothing is typed)

local LOOK_EVERY = 0.25  -- seconds between looks at the games' windows
local SETTLE = 1.0       -- seconds a window let go is shown where it was put, while its game moves it
local SNAP = 7           -- how near an edge snaps, on the map
local GRIP = 13          -- the corner that sizes
local MIN_W, MIN_H = 480, 320 -- the smallest window the map makes
local LINE = 15          -- between two names at the same place

local seen = { at = -10, games = {}, monitors = {} }
local drag = nil -- { pid, size = by its corner, mx, my = where the mouse took it, from, to = rects }
local put = {}   -- pid -> { rect, at }: let go there
local picked = nil -- the pid of the window the lines under the map are for (nil: this game's)
local preview = nil -- the arrange button the mouse is on, its places drawn on the map
local hold = nil   -- { name, next }: a nudge arrow held
local form = { key = nil, was = {}, x = { '' }, y = { '' }, w = { '' }, h = { '' } } -- the boxes; `was` what they were filled with
local FIELDS = { 'x', 'y', 'w', 'h' }

local function rect_of(g)
    return { x = g.x, y = g.y, w = g.width, h = g.height }
end

-- the monitors, and the games with a window, the largest first (so the small ones are drawn over them)
local function look()
    local now = vana.time.clock()
    if now - seen.at < LOOK_EVERY then
        return
    end
    seen.at = now
    local info = vana.window.info()
    seen.monitors = info ~= nil and info.monitors or {}
    local games, there = {}, {}
    for _, c in ipairs(vana.clients.list()) do
        local place = vana.clients.place(c.pid)
        if place ~= nil then
            there[c.pid] = true
            games[#games + 1] = { pid = c.pid, name = c.name, self = c.self, rect = rect_of(place), minimized = place.minimized,
                                  covering = place.covering, sizable = place.sizable,
                                  restored = place.restored and rect_of(place.restored) or nil }
            if put[c.pid] ~= nil and now - put[c.pid].at > SETTLE then
                put[c.pid] = nil
            end
        end
    end
    table.sort(games, function (a, b)
        local aa, bb = a.rect.w * a.rect.h, b.rect.w * b.rect.h
        if aa ~= bb then
            return aa > bb
        end
        return a.pid < b.pid
    end)
    seen.games = games
    if drag ~= nil and not there[drag.pid] then
        drag = nil
    end
end

local function shown_rect(g)
    if drag ~= nil and drag.pid == g.pid then
        return drag.to
    end
    return put[g.pid] ~= nil and put[g.pid].rect or g.rect
end

-- the monitors' bounds
local function bounds()
    local x1, y1, x2, y2
    for _, m in ipairs(seen.monitors) do
        x1, y1 = math.min(x1 or m.x, m.x), math.min(y1 or m.y, m.y)
        x2, y2 = math.max(x2 or m.x + m.width, m.x + m.width), math.max(y2 or m.y + m.height, m.y + m.height)
    end
    return x1, y1, x2, y2
end

-- the monitor at a point, else the nearest
local function monitor_at(x, y)
    local best, far
    for _, m in ipairs(seen.monitors) do
        local dx = math.max(m.x - x, 0, x - (m.x + m.width - 1))
        local dy = math.max(m.y - y, 0, y - (m.y + m.height - 1))
        local d = dx * dx + dy * dy
        if far == nil or d < far then
            best, far = m, d
        end
    end
    return best
end

-- the edges a window snaps to, left to right and top to bottom
local function edges(pid)
    local xs, ys = {}, {}
    local function add(x, y, w, h)
        xs[#xs + 1], xs[#xs + 2] = x, x + w
        ys[#ys + 1], ys[#ys + 2] = y, y + h
    end
    for _, m in ipairs(seen.monitors) do
        add(m.x, m.y, m.width, m.height)
        add(m.x, m.y, m.width / 2, m.height / 2) -- (its middle)
        if m.work ~= nil then -- (the taskbar's edge)
            add(m.x, m.y, m.work.x + m.work.width - m.x, m.work.y + m.work.height - m.y)
            add(m.work.x, m.work.y, m.work.width, m.work.height)
        end
    end
    for _, g in ipairs(seen.games) do
        if g.pid ~= pid and not g.minimized then
            local r = shown_rect(g)
            add(r.x, r.y, r.w, r.h)
        end
    end
    return xs, ys
end

-- how far to the nearest of `lines` from any of `at`, 0 when none is within `reach`
local function pull(lines, at, reach)
    local best
    for _, line in ipairs(lines) do
        for _, a in ipairs(at) do
            local d = line - a
            if math.abs(d) <= reach and (best == nil or math.abs(d) < math.abs(best)) then
                best = d
            end
        end
    end
    return best or 0
end

-- full screen fills its monitor, and a minimized one has no place to see
local function can_place(g)
    return not g.covering and not g.minimized
end

-- a maximized window's own place and size, which it comes back to when it's moved; any other's as it's shown
local function base_rect(g)
    return put[g.pid] == nil and g.restored or shown_rect(g)
end

-- where the window held goes with the mouse at (mx, my) on the map
local function follow(g, mx, my, scale)
    local from = drag.from
    drag.moved = drag.moved or math.abs(mx - drag.mx) + math.abs(my - drag.my) >= S(3)
    if not drag.moved then -- (a click: not snapped anywhere)
        return from
    end
    if g.restored ~= nil and not drag.restored and not drag.size then -- (maximized: its own size, held by the same part of it)
        local r = g.restored
        local px, py = from.x + (drag.mx - drag.bx) / scale, from.y + (drag.my - drag.by) / scale
        from = { x = px - r.w * (px - from.x) / from.w, y = py - r.h * (py - from.y) / from.h, w = r.w, h = r.h }
        drag.from, drag.restored = from, true
    end
    local dx, dy = (mx - drag.mx) / scale, (my - drag.my) / scale
    if g.covering then
        local m = monitor_at(from.x + from.w / 2 + dx, from.y + from.h / 2 + dy)
        return { x = m.x, y = m.y, w = m.width, h = m.height }
    end
    local ok, io = pcall(imgui.GetIO)
    local reach = ok and io ~= nil and io.KeyAlt and 0 or S(SNAP) / scale
    local xs, ys = edges(g.pid)
    local x1, y1, x2, y2 = bounds()
    local to = { x = from.x, y = from.y, w = from.w, h = from.h }
    if drag.size then
        to.w, to.h = from.w + dx, from.h + dy
        to.w = to.w + (reach > 0 and pull(xs, { to.x + to.w }, reach) or 0)
        to.h = to.h + (reach > 0 and pull(ys, { to.y + to.h }, reach) or 0)
        to.w = math.max(MIN_W, math.min(to.w, x2 - to.x))
        to.h = math.max(MIN_H, math.min(to.h, y2 - to.y))
    else
        to.x, to.y = from.x + dx, from.y + dy
        if reach > 0 then
            to.x = to.x + pull(xs, { to.x, to.x + to.w }, reach)
            to.y = to.y + pull(ys, { to.y, to.y + to.h }, reach)
        end
        to.x = math.max(x1, math.min(to.x, x2 - to.w)) -- (one larger than the monitors: its top-left on them)
        to.y = math.max(y1, math.min(to.y, y2 - to.h))
        to.x, to.y = math.max(x1, to.x), math.max(y1, to.y)
    end
    for k, v in pairs(to) do
        to[k] = math.floor(v + 0.5)
    end
    return to
end

-- asks the game to put its window at `to` (`sized`: its width and height too), shown there till it has
local function send(pid, to, sized)
    if vana.clients.place(pid, to.x, to.y, sized and to.w or 0, sized and to.h or 0) then
        put[pid] = { rect = to, at = vana.time.clock() }
        seen.at = -10
    end
    form.key = nil -- (the boxes filled again)
end

local function let_go()
    local to, from = drag.to, drag.from
    local moved = drag.moved and drag.restored or to.x ~= from.x or to.y ~= from.y or to.w ~= from.w or to.h ~= from.h
    if moved then
        send(drag.pid, to, drag.size)
    end
    drag = nil
end

-- A layout's places for `n` windows as parts of the monitor, { x1, y1, x2, y2 } from 0 to 1, the picked window's first. `wide`
-- and `tall`: the most that fit across and down it, a game's window being 320 x 240 at the least (window_places.h)
local function split(cols, rows)
    local cells = {}
    for row = 1, rows do
        for col = 1, cols do
            cells[#cells + 1] = { (col - 1) / cols, (row - 1) / rows, col / cols, row / rows }
        end
    end
    return cells
end

local ARRANGE = {
    { label = 'Left / Right', tip = 'Side by side.', cells = function (n, wide)
        local cols = math.min(math.max(2, n), wide)
        return split(cols, math.ceil(n / cols))
    end },
    { label = 'Top / Bottom', tip = 'One above the other.', cells = function (n, _, tall)
        local rows = math.min(math.max(2, n), tall)
        return split(math.ceil(n / rows), rows)
    end },
    { label = '2 x 2', tip = 'A quarter each. More than four windows get a larger grid.', cells = function (n)
        local cols = math.max(2, math.ceil(math.sqrt(n)))
        return split(cols, math.max(2, math.ceil(n / cols)))
    end },
    { label = 'Main + side', tip = 'The picked window large, the rest down the side.', cells = function (n, _, tall)
        local rows = math.min(math.max(1, n - 1), tall)
        local cells = split(math.ceil(math.max(1, n - 1) / rows), rows)
        for _, c in ipairs(cells) do
            c[1], c[3] = 0.75 + c[1] / 4, 0.75 + c[3] / 4
        end
        table.insert(cells, 1, { 0, 0, 0.75, 1 })
        return cells
    end },
}

-- where a layout puts the windows that can be put somewhere: { { pid, rect }, ... }, the picked one first, then as they
-- were started, on the picked one's monitor
local function arranged(layout)
    local games, first = {}, nil
    for _, g in ipairs(seen.games) do
        if can_place(g) then
            games[#games + 1] = g
            first = g.pid == picked and g or first
        end
    end
    table.sort(games, function (a, b)
        if (a == first) ~= (b == first) then
            return a == first
        end
        return a.pid < b.pid
    end)
    if #games == 0 then
        return {}
    end
    local r = shown_rect(games[1])
    local m = monitor_at(r.x + r.w / 2, r.y + r.h / 2)
    local area = m.work or m
    local out = {}
    for i, c in ipairs(layout.cells(#games, math.max(1, math.floor(area.width / 320)), math.max(1, math.floor(area.height / 240)))) do
        if games[i] ~= nil then
            local x1, y1 = math.floor(area.x + area.width * c[1] + 0.5), math.floor(area.y + area.height * c[2] + 0.5)
            local x2, y2 = math.floor(area.x + area.width * c[3] + 0.5), math.floor(area.y + area.height * c[4] + 0.5)
            out[i] = { pid = games[i].pid, name = games[i].name, sized = games[i].sizable, rect = { x = x1, y = y1, w = x2 - x1, h = y2 - y1 } }
        end
    end
    return out
end

local function draw_arrange(id, lx, right, cy)
    local dl = imgui.GetWindowDrawList()
    local gap, h = S(8), S(28)
    local w = math.floor((right - lx - gap * (#ARRANGE - 1)) / #ARRANGE)
    preview = nil
    for i, layout in ipairs(ARRANGE) do
        local x, y = lx + (i - 1) * (w + gap), cy - h / 2
        local places = arranged(layout)
        local free = #places > 0
        local hovered, clicked = M.hit(id .. '.arrange' .. i, x, y, w, h)
        local lit = hovered and free
        local alpha = free and 1 or 0.4
        M.fill(dl, x, y, w, h, lit and P.accent_bg or P.seg, S(4), 0, alpha)
        M.outline(dl, x, y, w, h, lit and P.accent or P.well_edge, S(4), 0, 1, alpha)
        -- the layout as a little picture, then its name
        local pw, ph = S(24), S(16)
        local tw = M.measure(layout.label, fonts.text, SMALL)
        local px, py = math.floor(x + (w - pw - S(8) - tw) / 2), math.floor(cy - ph / 2)
        for k, c in ipairs(layout.cells(layout.label == 'Main + side' and 4 or 2, 9, 9)) do
            M.fill(dl, px + pw * c[1], py + ph * c[2], pw * (c[3] - c[1]) - 1, ph * (c[4] - c[2]) - 1, k == 1 and P.accent or P.dim, S(1), 0, alpha)
        end
        M.text_mid(dl, px + pw + S(8), cy, layout.label, lit and P.text or P.text2, fonts.text, SMALL, alpha)
        if hovered then
            preview = free and places or nil
            M.tooltip(free and layout.tip .. '\nThe picked window goes first, on the monitor it\'s on.'
                      or 'No window to arrange: full screen and minimized ones are left as they are.')
        end
        if clicked and free then
            for _, place in ipairs(places) do
                send(place.pid, place.rect, place.sized)
            end
        end
    end
end

local function draw_map(id, lx, right, y, alpha)
    local dl = imgui.GetWindowDrawList()
    local w, h = right - lx, S(MAP_H)
    M.fill(dl, lx, y, w, h, P.well, S(5), 0, alpha)
    M.outline(dl, lx, y, w, h, P.line, S(5), 0, 1, alpha)
    local x1, y1, x2, y2 = bounds()
    if x1 == nil then
        return
    end
    local pad = S(12)
    local scale = math.min((w - pad * 2) / (x2 - x1), (h - pad * 2) / (y2 - y1))
    local ox = lx + (w - (x2 - x1) * scale) / 2 - x1 * scale
    local oy = y + (h - (y2 - y1) * scale) / 2 - y1 * scale

    -- (its own hover: M.over is false in the frame of the press, once the button has the mouse)
    local hovered, clicked, active = M.hit(id .. '.map', lx, y, w, h)
    local mx, my = imgui.GetMousePos()
    if drag ~= nil then
        for _, g in ipairs(seen.games) do
            if g.pid == drag.pid then
                drag.to = follow(g, mx, my, scale)
            end
        end
        if not active then
            let_go()
        end
    end

    for i, m in ipairs(seen.monitors) do
        local px, py, pw, ph = ox + m.x * scale, oy + m.y * scale, m.width * scale, m.height * scale
        M.outline(dl, px, py, pw, ph, P.faint, S(3), 0, 1, alpha)
        M.text_right_mid(dl, px + pw - S(6), py + ph - S(10), tostring(i), P.faint, fonts.text, SMALL, alpha)
    end

    -- each window's box on the map; names at the same place go one under the other, so windows over each other all show theirs
    local boxes = {}
    for i, g in ipairs(seen.games) do
        local r = shown_rect(g)
        local box = { g = g, x = ox + r.x * scale, y = oy + r.y * scale, w = r.w * scale, h = r.h * scale, r = r, line = 0 }
        for k = 1, i - 1 do
            local b = boxes[k]
            if math.abs(b.x - box.x) < S(40) and math.abs(b.y - box.y) < S(LINE) then
                box.line = math.max(box.line, b.line + 1)
            end
        end
        boxes[i] = box
    end
    local under = nil -- the window under the mouse: the one whose name it's on, else the top one
    if hovered and drag == nil then
        for _, b in ipairs(boxes) do
            if mx >= b.x and mx < b.x + b.w and my >= b.y and my < b.y + b.h then
                under = b
            end
        end
        for _, b in ipairs(boxes) do
            local ty = b.y + S(4) + b.line * S(LINE)
            if b.line < 8 and mx >= b.x and mx < b.x + math.min(b.w, S(90)) and my >= ty and my < ty + S(LINE) then
                under = b
            end
        end
    end
    local corner = under ~= nil and under.g.sizable and under.g.restored == nil and not under.g.minimized and mx >= under.x + under.w - S(GRIP)
                   and my >= under.y + under.h - S(GRIP)
    if under ~= nil and clicked then
        picked = under.g.pid
        drag = { pid = under.g.pid, size = corner, mx = mx, my = my, bx = under.x, by = under.y, from = under.r, to = under.r }
    end

    for _, b in ipairs(boxes) do
        local held = drag ~= nil and drag.pid == b.g.pid
        local lit = held or under == b
        local a = alpha * (b.g.minimized and 0.45 or 1)
        M.fill(dl, b.x, b.y, b.w, b.h, lit and P.accent_bg or P.seg, S(3), 0, a * 0.82)
        M.outline(dl, b.x, b.y, b.w, b.h, (lit or b.g.pid == picked) and P.accent or P.dim, S(3), 0, 1, a)
        if b.g.sizable and b.g.restored == nil and not b.g.minimized then
            M.fill(dl, b.x + b.w - S(7), b.y + b.h - S(7), S(5), S(5), lit and P.accent or P.dim, S(1), 0, a)
        end
    end
    for _, b in ipairs(boxes) do
        local name = b.g.name ~= '' and b.g.name or 'Not logged in'
        local ty = b.y + S(4) + b.line * S(LINE) + S(LINE) / 2
        M.text_mid(dl, b.x + S(6), ty, M.fit(name, b.w - S(10), fonts.text, SMALL), b.g.self and P.mine or P.text, fonts.text, SMALL,
                   alpha * (b.g.minimized and 0.6 or 1))
    end

    for _, place in ipairs(drag == nil and preview or {}) do -- (the arrange button under the mouse)
        local r = place.rect
        local px, py, pw, ph = ox + r.x * scale, oy + r.y * scale, r.w * scale, r.h * scale
        M.fill(dl, px + 1, py + 1, pw - 2, ph - 2, P.accent, S(3), 0, 0.22)
        M.outline(dl, px + 1, py + 1, pw - 2, ph - 2, P.accent, S(3), 0, 1, alpha)
    end

    if corner or (drag ~= nil and drag.size) then
        imgui.SetMouseCursor(6) -- ImGuiMouseCursor_ResizeNWSE
    end
    if drag == nil and under ~= nil then
        local g, r = under.g, under.r
        M.tooltip(string.format('%s: %d x %d%s\n%s', g.name ~= '' and g.name or 'Not logged in', r.w, r.h,
                                g.minimized and ' (minimized)' or g.covering and ' (full screen)' or g.restored and ' (maximized)' or '',
                                g.covering and 'Drag it to another monitor.' or g.sizable and g.restored == nil and 'Drag to move, or its corner to resize. Alt: no snapping.'
                                or 'Drag to move. Alt: no snapping.'))
    end
end

-- part of it on a monitor
local function on_screen(r)
    for _, m in ipairs(seen.monitors) do
        if r.x < m.x + m.width and r.x + r.w > m.x and r.y < m.y + m.height and r.y + r.h > m.y then
            return true
        end
    end
    return false
end

-- the window moved a pixel (10 with Shift)
local function nudge(g, dx, dy)
    local ok, io = pcall(imgui.GetIO)
    local by = ok and io ~= nil and io.KeyShift and 10 or 1
    local r = base_rect(g)
    local to = { x = r.x + dx * by, y = r.y + dy * by, w = r.w, h = r.h }
    if on_screen(to) then
        send(g.pid, to, false)
    end
end

-- The keyboard's arrow keys, theirs and not the numpad's: from the key messages, whose repeats go on while one's held. The
-- game reads its keyboard itself too, and may before the message comes, so they're kept out of those reads as well.
local KEYS = { [0x25] = { -1, 0 }, [0x26] = { 0, -1 }, [0x27] = { 1, 0 }, [0x28] = { 0, 1 } } -- by virtual key
local DIKS = { [0xCB] = true, [0xC8] = true, [0xCD] = true, [0xD0] = true }                    -- DirectInput's codes
local HANDLER = 'arrange_windows'

local function on_key(wparam, lparam, blocked)
    local way = KEYS[wparam]
    if way == nil or not windows.keys or blocked or bit.band(lparam, 0x80000000) ~= 0 or bit.band(lparam, 0x1000000) == 0 then
        return false
    end
    for _, g in ipairs(seen.games) do
        if g.pid == picked and can_place(g) and drag == nil then
            nudge(g, way[1], way[2])
        end
    end
    return true
end

local function on_key_data(e)
    return windows.keys and e.down and DIKS[e.key] == true
end

local function on_key_state(e)
    if windows.keys then
        local keys = ffi.cast('uint8_t*', e.data_raw)
        for key in pairs(DIKS) do
            keys[key] = 0
        end
    end
end

local function listen(on)
    for name, fn in pairs({ key = on_key, key_data = on_key_data, key_state = on_key_state }) do
        if on then
            vana.events.on(name, fn, HANDLER)
        else
            vana.events.off(name, HANDLER)
        end
    end
end

-- the window picked, and its nudge arrows
local function draw_pick(id, g, lx, right, cy, free, alpha)
    local options = {}
    for _, other in ipairs(seen.games) do
        options[#options + 1] = { other.pid, other.name ~= '' and other.name or 'Not logged in' }
    end
    table.sort(options, function (a, b) return a[1] < b[1] end)
    local step_w = S(24)
    local x = right - step_w * 4
    local pid, moved = M.dropdown(id .. '.pick', lx, cy, x - S(12) - lx, options, g.pid, true, alpha, true, true)
    if moved then
        picked, form.key = pid, nil
        return
    end
    local now = vana.time.clock()
    local held = false
    for i, way in ipairs({ { 'left', -1, 0 }, { 'up', 0, -1 }, { 'down', 0, 1 }, { 'right', 1, 0 } }) do
        local clicked, hovered = M.icon_button(id .. '.' .. way[1], x + step_w * (i - 0.5), cy, way[1], 10, P.text, windows.keys and P.text2 or P.dim, free)
        local active = imgui.IsItemActive()
        if hovered then
            M.tooltip(free and 'Nudge 1 pixel, or 10 with Shift.\nThe arrow keys do it too, after a click in this window.' or g.minimized and 'It\'s minimized' or 'Full screen fills its monitor. For an exact place, set that game\'s Mode to Windowed or Borderless windowed.')
        end
        local step = clicked
        if clicked then
            hold = { name = way[1], next = now + 0.4 }
        elseif active and free and hold ~= nil and hold.name == way[1] and now >= hold.next then
            hold.next, step = now + 0.06, true
        end
        held = held or active
        if step then
            nudge(g, way[2], way[3])
        end
    end
    if not held then
        hold = nil
    end
end

-- its X, Y, width and height, typed
local function draw_form(id, g, lx, right, cy, free, alpha)
    local dl = imgui.GetWindowDrawList()
    local r = base_rect(g)
    local dirty = false
    for _, f in ipairs(FIELDS) do
        dirty = dirty or form[f][1] ~= form.was[f]
    end
    local key = table.concat({ g.pid, r.x, r.y, r.w, r.h }, '|')
    if form.key == nil or (not dirty and form.key ~= key) then
        form.key, dirty = key, false
        for _, f in ipairs(FIELDS) do
            form.was[f] = string.format('%d', r[f])
            form[f][1] = form.was[f]
        end
    end
    local apply_w = M.button_width('Apply', nil) + S(4)
    local label_w, gap = S(14), S(8)
    local box_w = math.floor((right - lx - apply_w - gap * 4) / 4) - label_w
    local fade = (free and 1 or 0.4) * (alpha or 1)
    local entered, escaped = false, false
    for i, f in ipairs(FIELDS) do
        local x = lx + (i - 1) * (label_w + box_w + gap)
        local can = free and (i < 3 or g.sizable)
        M.text_mid(dl, x, cy, f:upper(), P.dim, fonts.text, SMALL, can and fade or 0.4 * (alpha or 1))
        local enter, esc = M.typed_box(id .. '.' .. f, x + label_w, cy, box_w, form[f], '', false, can, can and fade or 0.4 * (alpha or 1))
        entered, escaped = entered or enter, escaped or esc
        if i >= 3 and M.over(x, cy - S(12), label_w + box_w, S(24)) then
            M.tooltip((i == 3 and 'Width' or 'Height') .. ' of the whole window, its title bar included')
        end
    end
    if escaped then
        form.key = nil
        return
    end
    local to = { x = tonumber(form.x[1]), y = tonumber(form.y[1]), w = tonumber(form.w[1]), h = tonumber(form.h[1]) }
    local why = nil
    if to.x == nil or to.y == nil or to.w == nil or to.h == nil then
        why = 'Type a number in each box'
    else
        for k, v in pairs(to) do
            to[k] = math.floor(v + 0.5)
        end
        if (to.w ~= r.w or to.h ~= r.h) and (to.w < MIN_W or to.h < MIN_H or to.w > 16384 or to.h > 16384) then
            why = string.format('From %d x %d to 16384 x 16384', MIN_W, MIN_H)
        elseif not on_screen(to) then
            why = 'That\'s off every monitor'
        end
    end
    local apply = M.button(id .. '.apply', right - apply_w, cy, 'Apply', nil, 'success', free and dirty and why == nil, alpha, 24, apply_w)
    if free and dirty and why ~= nil and M.over(right - apply_w, cy - S(12), apply_w, S(24)) then
        M.tooltip(why)
    end
    if free and dirty and why == nil and (apply or entered) then
        send(g.pid, to, to.w ~= r.w or to.h ~= r.h)
    end
end

function M.windows_toggle()
    windows.open, windows.keys = not windows.open, false
    listen(windows.open)
    drag, hold, preview, form.key = nil, nil, nil, nil
end

-- the map, and the window picked under it
local function draw_content(lx, right, y)
    local id = '##arrange'
    look()
    local g = nil
    for _, other in ipairs(seen.games) do
        if other.pid == picked or (g == nil and other.self) then
            g = other
        end
    end
    g = g or seen.games[1]
    picked = g ~= nil and g.pid or nil
    draw_map(id, lx, right, y, 1)
    if g == nil or g.pid ~= picked then -- (another picked on the map just now: its lines from the next frame)
        return
    end
    draw_arrange(id, lx, right, y + S(MAP_H) + S(8) + S(ARRANGE_H) / 2)
    local free = can_place(g)
    local cy = y + S(MAP_H) + S(8) + S(ARRANGE_H) + S(LINE_H) / 2
    draw_pick(id, g, lx, right, cy, free, 1)
    if g.pid == picked then
        draw_form(id, g, lx, right, cy + S(LINE_H), free, 1)
    end
end

function M.draw_windows(now)
    if not fonts.ready then
        fonts.ready = true
        pcall(M.load_fonts)
        return
    end
    local screen_w, screen_h = vana.ui.screen()
    screen_w, screen_h = (screen_w and screen_w > 0) and screen_w or 1920, (screen_h and screen_h > 0) and screen_h or 1080
    -- with the /vana, Debug and Gamepad Test windows shut their frames don't run: the scale and the animations' clock kept here
    if not st.open and not M.debug.open and not M.gptest.open then
        st.dt = math.max(0, math.min(0.1, now - st.last))
        st.last = now
        M.compute_scale(now, screen_h, M.user_scale() * 100)
    end
    local pw, ph = S(WIN_W), S(TITLE_H) + S(14) + S(MAP_H) + S(8) + S(ARRANGE_H) + S(LINE_H) * 2 + S(12)
    local dw, dh, k = M.display(screen_w, screen_h) -- ImGui's pixels, where it's drawn k times its size
    imgui.SetNextWindowPos({ (dw - pw * k) / 2, (dh - ph * k) / 2 }, M.FIRST_USE_EVER)
    imgui.SetNextWindowSize({ pw, ph }, 0)
    local VAR = M.VAR
    imgui.PushStyleVar(VAR.WindowPadding, { 0, 0 })
    imgui.PushStyleVar(VAR.WindowBorderSize, 0)
    imgui.PushStyleVar(VAR.ItemSpacing, { 0, 0 })
    local ok, err = true, nil
    if imgui.Begin('Arrange windows###vana_windows', nil, M.WINDOW_FLAGS) then
        local x, y = imgui.GetWindowPos()
        local dl = imgui.GetWindowDrawList()
        local radius = S(6)
        M.fill(dl, x - 1, y, pw + 2, ph + 2, '#000000', radius + 1, 0, 0.35)
        M.fill(dl, x, y, pw, ph, P.bg, radius)
        M.outline(dl, x, y, pw, ph, P.border, radius)
        local lx, cy = x + S(PAD), y + S(TITLE_H) / 2
        M.icon_centred(dl, lx + S(5), cy, 'display', P.accent, 11)
        M.text_mid(dl, lx + S(18), cy, 'Arrange windows', P.white, fonts.semi, BODY + 2)
        if M.icon_button('##arrange.close', x + pw - S(PAD), cy, 'close', 11, P.rose) then
            M.windows_toggle()
        end
        M.hline(dl, x, x + pw, y + S(TITLE_H), P.line)
        -- (a click on the game, or another window, lets the keys go; so do a box being typed in and the open chat line)
        local io, world = imgui.GetIO(), vana.game.world()
        windows.keys = windows.open and imgui.IsWindowFocused(1) and not io.WantTextInput and not (world ~= nil and world.chat_open)
        ok, err = pcall(draw_content, lx, x + pw - S(PAD), y + S(TITLE_H) + S(14))
    end
    imgui.End()
    imgui.PopStyleVar(3)
    if not ok then
        error(err, 0)
    end
end

M.windows = windows
return windows
