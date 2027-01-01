--[[
freecam: the free camera's window. Loaded from its scripts\boot.txt line, as any addon is (taken out, it stays off).

The window opens with the free camera (/freecam) and closes with it again, unless you opened it yourself. The X in its title
turns the free camera off, and the window goes with it; the minus beside it hides the window, the free camera staying on, and
Escape shows it again (not while typing or with a game menu open). The commands:
  /freecam window       opens or closes the window
  /freecam weather <name|0-19|off>  a weather on your screen only, for photos; off puts the zone's own back
  /freecam time <hour|hh:mm|noon|dusk|...|off>  an hour of the Vana'diel day on your screen only, held still; off: the zone's

The window is drawn as /vana's windows are (it loads vana\draw.lua for the palette, fonts, icons and controls, and is sized by
[vana] scale, times [freecam] scale). Its pages are a list down the left, as /vana's are, a page's parts under its name, and it
opens on View:

  VanaCam    what VanaCam (the free camera's newer window, an addon of its own: CatsAndBoats/cexi-addons) has over this one, and a
             button that opens VanaStore on it
  View       Scene (FOV, Weather, Time, Facing, Nameplates, Far scenery, Grass follows) and Animation (any of your race's
             animations played on your character, on this screen alone: a Category, an Animation in it, a Clip of that; play or
             pause, Loop, Stop, the Frame it's at and its Speed; it ends with the free camera: freecam\anim.lua, its list
             freecam\animdata.lua)
  Effects    /vana's Depth of field (on or off, Strength, Focus, Focus distance, Sharp zone) and Colour grade (on or off,
             Saturation, Contrast, Brightness, Warmth, Hue), and Graphics (Ambient occlusion, Shadows, Sun strength, Reflections
             and Bloom, each on or off and its strength), changed for the free camera only: the user's own come back when it goes
             off (restore_fx). Each slider has a reset arrow.
  Settings   the camera's Floaty and its Lag.
  Help       the keys, as keycaps beside what they do.

The corner at the bottom right resizes the window ([freecam] width and height, at 100%, kept as it's let go). It starts 600
across, and goes down to 460 (MIN_W) and to what the page holds.

Scene has Far scenery (Scenery detail: Farther and Draw the whole zone in view together; both go back to what they
were when the free camera is turned off) and Grass follows (/vana's Mass Grass Follow free camera, [graphics] grass.freecam: the
grass grows round the free camera, not your character), Facing (your character turned on the spot, on your screen only, turned
back when the free camera goes off) and Nameplates (the names over heads on or off, put back as they were when it goes off). Depth
of field's Focus is Player (your character, wherever it is in the view), Centre (what's nearest at the middle of the view) or
Free (a distance of your own).

Weather shows any weather (rain, snow, fog, a sand storm, gloom...) on this screen alone, for photos:
freecam\weather.lua hands the game the server's weather packet as if it had come from the server, and holds the server's own back
while it's on. Nothing goes to the server. Zone's own (or /freecam weather off), the free camera going off and a zone change end
it; the first two put the zone's weather back. The game fades into each over 2.4 seconds (the zone's own changes take 10 s or more).

Time, under Weather, is a slider over the Vana'diel day: dragged, it holds the day at that hour on this screen alone, the sky,
sun, moon and light following as it moves, as a cutscene does (freecam\daytime.lua turns the game's timer off and sets its
Vana'diel clock). The time stands still till its reset arrow (or /freecam time off), the free camera going off or a zone
change, which bring the zone's own hour back at once.

It had a keyframe sequencer, which is VanaCam's now. The sequences made here are left in settings\addons\freecam\sequences.json,
where VanaCam takes them over from the first time it runs.
--]]

addon.name    = 'freecam'
addon.author  = 'Vekien'
addon.version = '1.1'
addon.desc    = 'The free camera window: view, weather, time, poses and effects for photos.'

local imgui = vana.imgui
local camera = vana.camera
if imgui == nil or camera == nil or camera.set_pose == nil then
    print('freecam needs a newer VanaCore.Core.dll (vana.camera.set_pose)')
    return
end

-------------------------------------------------------------------------------
-- The look: /vana's own drawing layer (vana\draw.lua: its palette, fonts, icons, switches and sliders), loaded into a table of
-- this addon's (every addon has a Lua state of its own), so the window is made of the same pieces as /vana's
-------------------------------------------------------------------------------

local kit = { st = { anim = {}, dt = 0, last = 0 } }
do
    local chunk, err = loadfile(vana.paths.addons .. '\\vanacore\\vana\\draw.lua')
    if chunk == nil then
        print('freecam: ' .. tostring(err))
        return
    end
    local ok, why = pcall(chunk, kit)
    if not ok then
        print('freecam: vana\\draw.lua: ' .. tostring(why))
        return
    end
end

local S, P, fonts = kit.S, kit.P, kit.fonts
local BODY, SMALL = kit.BODY, kit.SMALL

-- Weather's packets (freecam\weather.lua: a weather on this screen alone, held till it's turned off); nil if it didn't load, the
-- row then greyed
local weather
do
    local chunk, err = loadfile(vana.paths.addons .. '\\vanacore\\freecam\\weather.lua')
    local ok, got = false, err
    if chunk ~= nil then
        ok, got = pcall(chunk)
    end
    if ok and type(got) == 'table' then
        weather = got
    else
        print('freecam: weather.lua: ' .. tostring(got))
    end
end

-- Time's clock (freecam\daytime.lua: an hour of the day on this screen alone, held till it's turned off); nil if it didn't load
local daytime
do
    local chunk, err = loadfile(vana.paths.addons .. '\\vanacore\\freecam\\daytime.lua')
    local ok, got = false, err
    if chunk ~= nil then
        ok, got = pcall(chunk)
    end
    if ok and type(got) == 'table' then
        daytime = got
    else
        print('freecam: daytime.lua: ' .. tostring(got))
    end
end

-- Animation's engine (freecam\anim.lua: a clip of the race's played on your character, paused and moved by the frame) and its
-- list (freecam\animdata.lua: every race's animations by category); nil if either didn't load, the section then greyed
local anim, animdata
do
    local loaded = {}
    for _, name in ipairs({ 'anim', 'animdata' }) do
        local chunk, err = loadfile(vana.paths.addons .. '\\vanacore\\freecam\\' .. name .. '.lua')
        local ok, got = false, err
        if chunk ~= nil then
            ok, got = pcall(chunk)
        end
        if ok and type(got) == 'table' then
            loaded[name] = got
        else
            print('freecam: ' .. name .. '.lua: ' .. tostring(got))
        end
    end
    if loaded.anim ~= nil and loaded.animdata ~= nil then
        anim, animdata = loaded.anim, loaded.animdata
    end
end

-- icons this window uses that /vana's list (kit.FA) hasn't: Font Awesome's code points, by name
for name, code in pairs({
    wind = 0xF72E, loop = 0xF363, play = 0xF04B, stop = 0xF04D, clock = 0xF017, hourglass = 0xF252, locate = 0xF601, video = 0xF03D,
    film = 0xF008, cloud_sun = 0xF6C4, bullseye = 0xF140, crosshairs = 0xF05B, arrows_h = 0xF07E, droplet = 0xF043, fire = 0xF06D,
    water = 0xF773, lightbulb = 0xF0EB, pause = 0xF04C, person = 0xF183, list = 0xF03A, users = 0xF0C0,
}) do
    kit.FA[name] = code
end

-- Segoe UI as /vana has it, the two cuts this window uses (the icons are ImGui's own font). Added in the first frame the window
-- draws, used from the next: ImGui takes a new font up between frames.
function kit.load_fonts()
    local dir = ((os and os.getenv and os.getenv('WINDIR')) or 'C:\\Windows') .. '\\Fonts\\'
    fonts.icons = imgui.GetFont()
    fonts.text = imgui.AddFontFromFileTTF(dir .. 'segoeui.ttf', 18) or fonts.icons
    fonts.semi = imgui.AddFontFromFileTTF(dir .. 'seguisb.ttf', 18) or fonts.text
end

-- as big as /vana's window ([vana] scale, a percent), times [freecam] scale (a percent too, default 100)
local function user_percent()
    local vana_scale = tonumber(vana.config.get('vana', 'scale')) or 100
    local own = tonumber(vana.config.get('freecam', 'scale')) or 100
    return vana_scale * own / 100
end

-------------------------------------------------------------------------------
-- State
-------------------------------------------------------------------------------

local DEG = 180 / math.pi
local state = {
    open = false,
    reported = {},
    status = '', status_until = 0,
    lag_value = nil, fov_value = nil, -- the sliders' values while they're held
    typing = false,          -- an ImGui text box has the keyboard (Escape is its own then)
    was_on = false,          -- the free camera was on at the last frame
    auto = false,            -- the window was opened by the free camera turning on (/freecam), so it closes when it goes off
    scenery = nil,           -- { lod, full }: [graphics] lod and drawdistance.full as they were before the tree was pressed
    hidden = false,          -- the window hidden by its minus, the free camera on: still open, not drawn; Escape shows it again
    hide_told = false,       -- the chat log has said so, once a game
    shown = false,           -- the window was open at the last frame (opened, it's on View and not hidden)
    size = nil,              -- { w, h }: the window's size dragged at its resize corner, at 100% ([freecam] width, height); h 0: fit
    grab = nil,              -- { x, y }: the resize corner held, the mouse's distance from the window's corner
    page = 'view',           -- the page shown (PAGES); View each time the window opens
    sub = { view = 'scene', effects = 'dof' }, -- a page's part shown, by page
    store_until = nil,       -- the clock till which VanaStore is waited for, switched on by the VanaCam page's button
    -- Animation: the category picked (0: Basic, the race's own motions), the animation in it (0 in Basic), the clip (its
    -- three letters; '': the game's own), Loop, Speed, and whether the animation's files have loaded (asked each frame)
    anim_cat = 0, anim_entry = 0, anim_stem = '', anim_loop = true, anim_speed = 1, anim_loaded = true,
}

local function fail(where, err)
    local message = where .. ': ' .. tostring(err)
    if not state.reported[message] then
        state.reported[message] = true
        vana.log(message)
    end
end

-- a line in the window, or in the chat log if the window is shut or hidden
local function say(text)
    state.status, state.status_until = text, vana.time.clock() + 6
    if not state.open or state.hidden then
        print('Free camera: ' .. text)
    end
end

local function clamp(v, lo, hi)
    if v < lo then return lo end
    if v > hi then return hi end
    return v
end

-------------------------------------------------------------------------------
-- The user's own settings, kept while the free camera has them changed (fx_restore, below), so a game that ends with it on puts
-- them back at the next start. They're in sequences.json, beside the sequences of when this window had a sequencer: VanaCam
-- reads both from there the first time it runs. The sequences are left in it as they are.
-------------------------------------------------------------------------------

local store = vana.settings.register({ name = 'sequences', defaults = {} })
local data = store.data

local function save()
    local ok, why = store:save()
    if not ok then
        fail('saving sequences.json', why)
    end
end

-------------------------------------------------------------------------------
-- Drawing: on the window's draw list, as /vana's windows are. The window's height is needed before it's drawn, so each part
-- says how tall it is (a *_height function beside its draw one); a part that ends elsewhere than it said is logged once.
-------------------------------------------------------------------------------

local WIN_W, PAD, TITLE_H, HEAD_H, ROW_H = 600, 18, 40, 30, 30
local MIN_W = 460 -- the narrowest the resize corner takes it: the title's numbers and Weather's tags make room
local NOTE_LINE, NOTE_INSET = 18, 22  -- a line of wrapped text, and the icon's column before it
local COL_GAP = 24                    -- between Help's two columns
local NOTE_SIZE = BODY - 1
local PAGE_TOP = 6                    -- from the title's line to a page's heading
local LABEL_GAP = 28                  -- after the longest name on a page, before the controls (label_col)
local TAG_W = 84                      -- right of View's sliders: Time's ZONE while an hour is held
local VALUE_W = 52                    -- a slider's value
local GRIP = 18                       -- the resize corner, bottom right (in the window's padding)

local TIPS = {
    exit = 'Exit the free camera: turns it off, puts the game\'s camera back and closes this window.',
    close = 'Closes this window.',
    hide = 'Hide this window: the free camera stays on. Press the ESCAPE key to restore it.',
    start = 'Detaches the camera from your character and flies it about (/freecam).',
    float = 'Floaty: the camera glides to a stop when you let go of the keys, and turns with some lag, as though on a spring. Off, it moves and turns at once.',
    lag = 'How long the glide takes. Floaty only.',
    fov = 'Field of view: how wide the view is, in degrees; higher shows more.',
    fov_off = 'Field of view needs Use true zoom (/vana, Options, Camera): without it the game\'s zoom is the field of view, and the free camera\'s wheel sets its speed instead.',
    scenery = 'Far scenery: turns on Scenery detail: Farther (buildings and trees keep their detailed meshes farther out) and Draw the whole zone in view (/vana, Graphics). Both go back to what they were when the free camera is turned off. The whole zone needs Extended draw distance on and a Scenery distance above 1x.',
    grass = 'Grass follows the free camera: while it\'s on, Mass Grass grows round the camera instead of your character (/vana, Experimental, Mass Grass: Follow free camera). Off, the grass stays round your character.',
    resize = 'Drag to resize',
    dof = 'Depth of field: blurs what is nearer or farther than the focus. For the free camera only: yours comes back when it goes off.',
    grade = 'Colour grade: Saturation, Contrast, Brightness, Warmth and Hue. For the free camera only: yours comes back when it goes off.',
    fx_off = "Needs VanaCore's effects running: /vana, Graphics > Effects (Direct3D 11 or 12).",
    facing = 'Facing: turns your character on the spot, for a photo. On your screen only: it turns back when the free camera goes off.',
    nameplates = 'Nameplates: the names over heads, on or off. Put back as they were when the free camera goes off.',
    focus = 'Focus: what stays sharp.',
    focus1 = 'Player: your character stays sharp, wherever it is in the view.',
    focus2 = 'Centre: whatever is nearest at the middle of the view stays sharp. Point the camera at it.',
    focus3 = 'Free: a distance of your own from the camera, set on Focus distance.',
    focus_distance = 'Focus distance: how far from the camera stays sharp. Free focus only.',
    anim = 'Animation: plays any of your race\'s animations on your character, to pose it for a photo. On your screen only: other players see you standing. Moving your character ends it.',
    anim_off = "Animations can't be played in this client, or your character isn't there yet (vanacore.log says which).",
    anim_cat = 'The kind of animation: Basic is what your character has loaded (standing, walking, sitting...), the rest are loaded as you pick them.',
    anim_entry = 'The animation: an emote, a weapon skill, a battle stance... Its clips are listed under it once it has loaded.',
    anim_clip = "The clip to play. Game's own puts your character back as the game has it.",
    anim_frame = 'The frame shown, in thirtieths of a second. Dragging it pauses the clip there.',
    anim_speed = 'How fast the clip plays (1 is the game\'s own speed).',
    anim_play = 'Play or pause the clip.',
    anim_loop = 'Loop: the clip plays over and over. Off, it plays once and your character goes back to standing.',
    anim_stop = "Stop: your character back as the game has it.",
    dx12_only = 'Needs the Direct3D 12 renderer.',
    weather = "Weather: any weather on your screen only, for photos. Nothing goes to the server: other players see the zone's own, "
        .. "and the zone's changes wait till you pick Zone's own, turn the free camera off or change zones. The list has the "
        .. "weathers this zone's files have a look for; /freecam weather rain (a name, or 0 to 19) shows any other, which may "
        .. "look like clear skies here, or like another. The game fades into it over 2.4 seconds. "
        .. "/freecam weather off puts the zone's own back.",
    weather_now = "Now: the weather the game has. Zone: the zone's own while another is shown, put back when it ends.",
    daytime = "Time: drag to any hour of the Vana'diel day. The sky, the sun and moon and the light follow at once and stay there, "
        .. "on your screen only, as in a cutscene; nothing goes to the server. The reset arrow, turning the free camera off or "
        .. "changing zones brings the zone's own hour back at once. /freecam time 18 (an hour, hh:mm, noon, dusk...) and "
        .. '/freecam time off type it.',
    daytime_now = "Zone: the zone's own hour, while another is held.",
}

-- a note's words wrapped to a width: by size, width and text (the window measures the same ones every frame)
local wrapped, wrapped_n, wrapped_scale = {}, 0, nil

local function wrap_text(str, room, size)
    if wrapped_scale ~= kit.scale or wrapped_n > 300 then
        wrapped, wrapped_n, wrapped_scale = {}, 0, kit.scale
    end
    local key = size .. '|' .. math.floor(room) .. '|' .. str
    local lines = wrapped[key]
    if lines ~= nil then
        return lines
    end
    lines = {}
    local line = ''
    local function put(word)
        local try = line == '' and word or line .. ' ' .. word
        if line ~= '' and kit.measure(try, fonts.text, size) > room then
            lines[#lines + 1] = line
            line = word
        else
            line = try
        end
    end
    for word in str:gmatch('%S+') do
        if kit.measure(word, fonts.text, size) > room then
            -- a word too long for a line alone is broken where it runs out of room
            local piece = ''
            for letter in word:gmatch('[%z\1-\127\194-\244][\128-\191]*') do
                if piece ~= '' and kit.measure(piece .. letter, fonts.text, size) > room then
                    put(piece)
                    piece = letter
                else
                    piece = piece .. letter
                end
            end
            word = piece
        end
        put(word)
    end
    if line ~= '' then
        lines[#lines + 1] = line
    end
    if #lines == 0 then
        lines[1] = ''
    end
    wrapped[key] = lines
    wrapped_n = wrapped_n + 1
    return lines
end

local function note_height(w, str)
    return #wrap_text(str, w - S(NOTE_INSET), NOTE_SIZE) * S(NOTE_LINE) + S(10)
end

-- an icon, then the words wrapped over as many lines as it takes; returns the height
local function draw_note(dl, x, y, w, icon, str, icon_colour, text_colour)
    local lines = wrap_text(str, w - S(NOTE_INSET), NOTE_SIZE)
    local ly = y + S(5) + S(NOTE_LINE) / 2
    kit.icon_centred(dl, x + S(8), ly, icon, icon_colour or P.dim, 10)
    for _, line in ipairs(lines) do
        kit.text_mid(dl, x + S(NOTE_INSET), ly, line, text_colour or P.text2, fonts.text, NOTE_SIZE)
        ly = ly + S(NOTE_LINE)
    end
    return #lines * S(NOTE_LINE) + S(10)
end

-- A small label beside its value (the title's X Y Z YAW TILT SPEED, Weather's NOW and ZONE): its top, so its letters stand on
-- the value's baseline when the value is drawn centred on `cy` (kit.text_mid). Centred on its own, the smaller label sat on a
-- line of its own, a pixel or two off its value's. Each font's baseline is its H's bottom in its line (ImGui's baked glyph);
-- the line's lift is draw.lua's text_mid's.
local baselines, baselines_scale = {}, nil
local function baseline(font, size)
    if baselines_scale ~= kit.scale then
        baselines, baselines_scale = {}, kit.scale
    end
    local by_font = baselines[font]
    if by_font == nil then
        by_font = {}
        baselines[font] = by_font
    end
    local b = by_font[size]
    if b == nil then
        kit.push(font, size)
        local ok, y1 = pcall(function () return imgui.GetFontBaked():FindGlyph(72).Y1 end)
        kit.pop()
        b = (ok and type(y1) == 'number') and y1 or false
        by_font[size] = b
    end
    return b or nil
end

local function label_top(cy, label, label_font, label_size, value, value_font, value_size)
    local _, vh = kit.measure(value, value_font, value_size)
    local value_top = cy - vh / 2 - math.floor(vh * 0.06 + 0.5)
    local vb, lb = baseline(value_font, value_size), baseline(label_font, label_size)
    if vb == nil or lb == nil then -- (no glyphs to measure: centred, as before)
        local _, lh = kit.measure(label, label_font, label_size)
        return cy - lh / 2 - math.floor(lh * 0.06 + 0.5)
    end
    return math.floor(value_top + vb - lb + 0.5)
end

-------------------------------------------------------------------------------
-- Controls
-------------------------------------------------------------------------------

local TOOL_W, TOOL_H = 30, 26 -- a toolbar icon
local BTN_H = 28              -- the VanaCam page's button

-- an icon alone, no box, that toggles: the accent's blue while it's on, grey while it isn't (lighter under the mouse). Returns
-- whether it was pressed.
local function icon_toggle(id, x, cy, icon, on, enabled, tip)
    local w, h = S(TOOL_W), S(TOOL_H)
    local y = cy - h / 2
    local hovered, clicked = kit.hit(id, x, y, w, h)
    local dl = imgui.GetWindowDrawList()
    local alpha = enabled and 1 or 0.4
    local lit = kit.ease(id, on and 1 or 0)
    local over = kit.ease(id .. '.over', (hovered and enabled) and 1 or 0, 22)
    local grey = kit.mix(P.faint, P.text2, over)
    kit.icon_centred(dl, x + w / 2, cy, icon, kit.mix(grey, kit.mix(P.accent, P.accent2, over), lit), 14, alpha)
    if hovered and tip ~= nil then
        kit.tooltip(tip)
    end
    return clicked and enabled
end

-- an icon alone that acts when it's pressed, `colour` (`hover` under the mouse): Animation's stop. Returns whether it was pressed.
local function icon_press(id, x, cy, icon, colour, hover, tip)
    local w, h = S(TOOL_W), S(TOOL_H)
    local hovered, clicked = kit.hit(id, x, cy - h / 2, w, h)
    local over = kit.ease(id .. '.over', hovered and 1 or 0, 22)
    kit.icon_centred(imgui.GetWindowDrawList(), x + w / 2, cy, icon, kit.mix(colour, hover, over), 14)
    if hovered and tip ~= nil then
        kit.tooltip(tip)
    end
    return clicked
end

-- The names' column of the page being drawn (pixels): its icon, its longest name and LABEL_GAP, set by names_column as a page starts
local label_col = 0
-- ... and the room right of its sliders (pixels): Time's ZONE, on View's Scene; none elsewhere
local tag_room = 0
local function names_column(names)
    local widest = 0
    for _, name in ipairs(names) do
        widest = math.max(widest, kit.measure(name, fonts.text, BODY - 0.5))
    end
    label_col = S(24) + widest + S(LABEL_GAP)
end

-- a row's name: its icon (the accent's when `lit`) and its words, in the names' column (label_col), `tip` over them
local function setting_name(dl, x, cy, icon, label, lit, enabled, tip)
    local alpha = enabled and 1 or 0.45
    kit.icon_centred(dl, x + S(8), cy, icon, lit and P.accent or P.faint, 11, alpha)
    kit.text_mid(dl, x + S(24), cy, label, P.text, fonts.text, BODY - 0.5, alpha)
    if tip ~= nil and kit.over(x, cy - S(14), label_col, S(28)) then
        kit.tooltip(tip)
    end
end

-- a row's slider: from the names' column to tag_room short of the right, its reset arrow first (lit when `opts.can_reset`),
-- its value VALUE_W wide, so every slider's track starts and ends in the same place. Returns kit.slider's.
local function setting_slider(id, x, cy, w, value, min, max, step, enabled, opts)
    opts.width, opts.value_w, opts.reset = w - label_col - tag_room, S(VALUE_W), true
    return kit.slider(id, x + label_col, cy, value, min, max, step, enabled, opts)
end

-------------------------------------------------------------------------------
-- The rows: Far scenery's and the effects' settings, Weather, Time, Lag and FOV
-------------------------------------------------------------------------------

-- The tree: Scenery detail: Farther ([graphics] lod=range) and Draw the whole zone in view ([graphics] drawdistance.full), the two
-- a far view needs. What they were is kept in state.scenery the first time the tree is pressed, and put back by restore_scenery:
-- when the free camera goes off, when the window is shut with it off, and when the addon unloads.
local function config_on(value)
    value = tostring(value or ''):lower():gsub('%s', '')
    return value == '1' or value == 'on' or value == 'true' or value == 'yes'
end

local function scenery_now()
    return {
        lod = tostring(vana.config.get('graphics', 'lod') or 'game'):lower(),
        full = tostring(vana.config.get('graphics', 'drawdistance.full') or '0'),
    }
end

local function scenery_is_on(v)
    return v.lod == 'range' and config_on(v.full)
end

local function set_scenery(v)
    vana.config.set('graphics', 'lod', v.lod)
    vana.config.set('graphics', 'drawdistance.full', config_on(v.full) and '1' or '0')
end

local function toggle_scenery()
    local now = scenery_now()
    if state.scenery == nil then
        state.scenery = now
    end
    if not scenery_is_on(now) then
        set_scenery({ lod = 'range', full = '1' })
    elseif scenery_is_on(state.scenery) then
        set_scenery({ lod = 'game', full = '0' }) -- it was on before the tree was pressed: off is the game's
    else
        set_scenery(state.scenery)
    end
end

local function restore_scenery()
    local before = state.scenery
    if before ~= nil then
        state.scenery = nil
        set_scenery(before)
    end
end

-- Effects' depth of field and colour: /vana's own [graphics.effects] keys, changed for the free camera only. What each
-- was (its text, or false: not set) is kept the first time it's changed, in the sequences file (fx_restore: a game that ends
-- with the free camera on gets them back at the next start), and put back by restore_fx: when the free camera goes off, when
-- the window is shut with it off, and when the addon unloads. The renderer takes them up once a frame (fx_dirty), as /vana's
-- sliders are.
local FX = 'graphics.effects'

local function fx_text(value, step)
    if step >= 1 then
        return tostring(math.floor(value + 0.5))
    end
    return (string.format('%.4f', value):gsub('0+$', ''):gsub('%.$', ''))
end

-- a key's section and name: 'np:<key>' is [graphics] <key> (the nameplates' hide settings, View's Nameplates), the rest
-- [graphics.effects]; all are kept and put back the same way
local function fx_section(key)
    if key:sub(1, 3) == 'np:' then
        return 'graphics', key:sub(4)
    end
    return FX, key
end

local function fx_set(key, text)
    if type(data.fx_restore) ~= 'table' then
        data.fx_restore = {}
    end
    local section, name = fx_section(key)
    if data.fx_restore[key] == nil then
        local was = vana.config.get(section, name)
        if was == nil or was == '' then
            was = false -- (not set: taken out again)
        end
        data.fx_restore[key] = was
        save()
    end
    vana.config.set(section, name, text)
    state.fx_dirty = true
end

-- the user's own (/vana's) text for `key`, while the free camera has it changed; nil when it hasn't
local function fx_saved(key)
    local saved = nil
    if type(data.fx_restore) == 'table' then
        saved = data.fx_restore[key] -- (false: it wasn't set; `and ... or` would lose that)
    end
    if saved == nil then
        return nil
    end
    if saved == false then
        return ''
    end
    return saved
end

local function restore_fx()
    local saved = data.fx_restore
    if type(saved) ~= 'table' or next(saved) == nil then
        return
    end
    for key, was in pairs(saved) do
        local section, name = fx_section(key)
        vana.config.set(section, name, was ~= false and was or nil)
    end
    data.fx_restore = nil
    save()
    state.fx_dirty = false
    pcall(vana.graphics.reload)
end

-- Weather: shows `id` (0 to 19) on this screen alone, or (nil or -1) puts the zone's own back; says what it did. Returns whether
-- it did it.
-- `quiet` (the picker): nothing said when it works, Changing: 3, 2, 1 in its row instead (state.weather_changing)
local function set_weather(id, quiet)
    if weather == nil then
        say("Weather couldn't load (vanacore.log says why).")
        return false
    end
    if id == nil or id < 0 then
        if weather.off(true) then
            if quiet then
                state.weather_changing = vana.time.clock() + 3
            else
                say("Weather: the zone's own again, fading back.")
            end
        end
        return true
    end
    local ok, why = weather.set(id)
    if ok and quiet then
        state.weather_changing = vana.time.clock() + 3
    elseif ok then
        say('Weather: ' .. weather.name(id) .. ", on your screen only (it fades in over 2.4 seconds). /freecam weather off "
            .. "puts the zone's own back.")
    else
        say("The weather can't be shown: " .. tostring(why) .. '.')
    end
    return ok
end

-- on the right of a row, small and from `rx` leftwards: ZONE `zone` (when given), then NOW `now` (when given), with `tip` over them;
-- one that would run past `min_x` (the row's control, in a narrow window) is left out, and those after it
local function now_tags(dl, rx, cy, now, zone, tip, min_x)
    local over_from = rx
    local full = false
    local function tag(label, value)
        local vw, lw = kit.measure(value, fonts.text, SMALL), kit.measure(label, fonts.semi, SMALL - 1.5)
        if full or rx - vw - S(4) - lw < min_x then
            full = true
            return
        end
        kit.text_right_mid(dl, rx, cy, value, P.text2, fonts.text, SMALL)
        rx = rx - vw - S(4)
        kit.text(dl, rx - lw, label_top(cy, label, fonts.semi, SMALL - 1.5, value, fonts.text, SMALL), label, P.faint, fonts.semi,
                 SMALL - 1.5)
        rx = rx - lw - S(12)
    end
    if zone ~= nil then
        tag('ZONE', zone)
    end
    if now ~= nil then
        tag('NOW', now)
    end
    if rx < over_from and kit.over(rx, cy - S(12), over_from - rx, S(24)) then
        kit.tooltip(tip)
    end
end

-- the Weather row: its icon and name, the picker (Zone's own, then the weathers under their elements), and on the right the
-- weather the game has now (vana.game.world().weather) and, while another is shown, the zone's own
local function draw_weather(dl, x, cy, w)
    local held = weather ~= nil and weather.held() or nil
    local enabled = weather ~= nil and weather.ready() == true
    setting_name(dl, x, cy, 'cloud_sun', 'Weather', held ~= nil, enabled, nil)
    -- the list: Zone's own, then under their elements the weathers this zone's files have a look for (every one when that
    -- can't be told), and the one shown if it isn't among them (typed); made again when the zone or that changes
    local zone = weather ~= nil and weather.zone_id() or nil
    local key = tostring(zone) .. ':' .. tostring(held)
    if weather ~= nil and state.weather_for ~= key then
        local set = weather.in_zone(zone)
        local options = { { -1, "Zone's own" } }
        for _, group in ipairs(weather.GROUPS) do
            local header = false
            for i = 2, #group do
                local id = group[i][1]
                if set == nil or set[id] or id == held then
                    if not header then
                        options[#options + 1] = { header = group[1] }
                        header = true
                    end
                    options[#options + 1] = { id, group[i][2] }
                end
            end
        end
        state.weather_options, state.weather_for = options, key
    end
    local dx = x + label_col
    local picked, moved, right = kit.dropdown('##fc.weather', dx, cy, S(170), state.weather_options or { { -1, "Zone's own" } },
                                               held or -1, enabled, nil, true, true)
    if kit.over(x, cy - S(14), right - x, S(28)) then
        kit.tooltip(TIPS.weather)
    end
    if moved then
        set_weather(picked, true)
    end
    -- while the game fades into it (2.4 s): Changing: 3, 2, 1 after the picker, small, in place of a message
    local tags_from = right + S(12)
    local wait = (state.weather_changing or 0) - vana.time.clock()
    if wait > 0 then
        local text = 'Changing: ' .. math.ceil(wait)
        kit.text_mid(dl, right + S(12), cy, text, P.amber, fonts.text, SMALL)
        tags_from = right + S(12) + kit.measure(text, fonts.text, SMALL) + S(12)
    end
    if weather == nil then
        return
    end
    local now = weather.now()
    now_tags(dl, x + w, cy, now ~= nil and weather.name(now) or nil, held ~= nil and weather.name(weather.zone()) or nil,
             TIPS.weather_now, tags_from)
end

-- Time: holds the day at `minute` (0 to 1439) on this screen alone, or (nil or -1) brings the zone's own hour back; says what it
-- did. Returns whether it did it.
local function set_daytime(minute)
    if daytime == nil then
        say("Time couldn't load (vanacore.log says why).")
        return false
    end
    if minute == nil or minute < 0 then
        if daytime.off() then
            say("Time: the zone's own again.")
        end
        return true
    end
    local ok, why = daytime.set(minute)
    if ok then
        say('Time: ' .. daytime.name(minute) .. ', held on your screen only. /freecam time off brings the zone\'s own back.')
    else
        say("The time can't be held: " .. tostring(why) .. '.')
    end
    return ok
end

-- the Time row: its icon and name, a slider over the day (00:00 to 23:50 in 10 minutes, ticks at 06:00, noon and 18:00) with its
-- reset icon before it, and on the right, while an hour is held, the zone's own. The knob is at the hour the game draws: the
-- zone's own till it's dragged, which holds the day there, the sky following at once as it moves. The reset icon (lit while one
-- is held) brings the zone's own back.
local DAY_MARKS = { { 360, '' }, { 720, '' }, { 1080, '' } }
local function draw_daytime(dl, x, cy, w)
    local held = daytime ~= nil and daytime.held() or nil
    local enabled = daytime ~= nil and daytime.ready() == true
    setting_name(dl, x, cy, 'clock', 'Time', held ~= nil, enabled, TIPS.daytime)
    local shown = held or (daytime ~= nil and daytime.now()) or 720
    local value, changed, released, _, reset = setting_slider('##fc.daytime', x, cy, w, shown, 0, 1430, 10, enabled, {
        text = daytime ~= nil and daytime.name(shown) or '--:--', can_reset = held ~= nil, marks = DAY_MARKS,
    })
    if changed then
        -- (held at once, every step of the drag; said only if it can't be)
        local ok, why = daytime.set(value)
        if not ok then
            state.daytime_why = why
        end
    end
    if released and state.daytime_why ~= nil then
        say("The time can't be held: " .. tostring(state.daytime_why) .. '.')
        state.daytime_why = nil
    end
    if reset and held ~= nil then
        set_daytime(nil)
    end
    if held ~= nil then
        now_tags(dl, x + w, cy, nil, daytime.name(daytime.zone()), TIPS.daytime_now, x + w - tag_room + S(4))
    end
end

-- Lag and FOV are the camera's own value until the slider is held, then the slider's (set as it moves, saved when it's let go);
-- their reset arrows put back VanaCore's defaults (camera.cpp's: 0.35 s, and the game's 57.5 degrees). (How fast the camera
-- flies is a number in the title: the wheel sets it.)
local LAG_DEFAULT, FOV_DEFAULT = 0.35, 57.5

local function draw_lag(dl, x, cy, w, cs)
    local lag = kit.st.sliding == '##fc.lag' and state.lag_value or cs.lag
    setting_name(dl, x, cy, 'hourglass', 'Lag', cs.float, cs.float, TIPS.lag)
    local v, changed, released, _, reset = setting_slider('##fc.lag', x, cy, w, lag, 0.05, 2.0, nil, cs.float, {
        text = string.format('%.2f s', lag), can_reset = math.abs(lag - LAG_DEFAULT) > 0.004,
    })
    if reset then
        state.lag_value = nil
        camera.preview('freecam.lag', LAG_DEFAULT)
        vana.config.set('camera', 'freecam.lag', string.format('%.2f', LAG_DEFAULT))
        return
    end
    if changed then
        state.lag_value = v
        camera.preview('freecam.lag', v)
    end
    if released and state.lag_value ~= nil then
        vana.config.set('camera', 'freecam.lag', string.format('%.2f', state.lag_value))
    end
end

-- FOV: [camera] fov, which VanaCore keeps only with True Zoom (otherwise the game's zoom is the field of view); greyed without
local function draw_fov(dl, x, cy, w)
    local zoom_text = (vana.config.get('camera', 'zoom') or ''):lower()
    local true_zoom = zoom_text == '1' or zoom_text == 'on' or zoom_text == 'distance'
    local fov = kit.st.sliding == '##fc.fov' and state.fov_value or tonumber(vana.config.get('camera', 'fov')) or FOV_DEFAULT
    setting_name(dl, x, cy, 'eye', 'FOV', true_zoom, true_zoom, true_zoom and TIPS.fov or TIPS.fov_off)
    local v, moved, released, _, reset = setting_slider('##fc.fov', x, cy, w, clamp(fov, 10, 120), 10, 120, nil, true_zoom, {
        text = string.format('%.1f\194\176', fov), can_reset = math.abs(fov - FOV_DEFAULT) > 0.01,
    })
    if reset then
        state.fov_value = nil
        camera.preview('fov', FOV_DEFAULT)
        vana.config.set('camera', 'fov', string.format('%.1f', FOV_DEFAULT))
        return
    end
    if moved then
        state.fov_value = math.floor(v * 2 + 0.5) / 2
        camera.preview('fov', state.fov_value)
    end
    if released and state.fov_value ~= nil then
        vana.config.set('camera', 'fov', string.format('%.1f', state.fov_value))
    end
end

-- A group's small heading, a hairline before it unless it's the first (S(8) more above it then); returns where its rows start
local function group_heading(dl, x, y, w, title, first)
    if not first then
        y = y + S(8)
        kit.hline(dl, x, x + w, y + S(4), P.line)
    end
    kit.text_mid(dl, x, y + S(HEAD_H) / 2 + S(2), title, P.faint, fonts.semi, SMALL - 1.5)
    return y + S(HEAD_H)
end

-------------------------------------------------------------------------------
-- Effects and View: a photo mode. The view (FOV, Weather, Time), and /vana's depth of field and colour grade, changed for the
-- free camera only (fx_set; restore_fx puts the user's back when it goes off). A group's switch is in its heading's right; a
-- slider moved while its group is off turns it on. Each reset arrow puts back the user's own value, lit while it's changed.
-------------------------------------------------------------------------------

-- each: the key, its name, its icon, /vana's default, the slider's ends and step, how its value reads, its tooltip
local DOF_ROWS = {
    { key = 'dof', label = 'Strength', icon = 'bullseye', default = 0, min = 1, max = 40, step = 1,
      show = function (v) return string.format('%d px', v) end,
      tip = 'Strength: how blurred the farthest things get, in pixels.' },
    -- (what stays sharp: Player, Centre or Free, and Free's distance; drawn by ext.focus_row, below)
    { focus = 'mode', label = 'Focus', icon = 'crosshairs' },
    { focus = 'distance', label = 'Focus distance', icon = 'locate' },
    { key = 'dof_range', label = 'Sharp zone', icon = 'arrows_h', default = 0.5, min = 0, max = 3, step = 0.05,
      show = function (v) return string.format('%.2f', v) end,
      tip = 'Sharp zone: how deep the sharp part round the focus is (times the focus distance) before the blur starts.' },
}
local GRADE_ROWS = {
    { key = 'sat', label = 'Saturation', icon = 'droplet', default = 1.12, min = 0, max = 2, step = 0.02,
      show = function (v) return string.format('%.2f', v) end, tip = 'Saturation: 0 is black and white, 1 the colours as they are.' },
    { key = 'contrast', label = 'Contrast', icon = 'half', default = 0.2, min = 0, max = 1, step = 0.05,
      show = function (v) return string.format('%.2f', v) end, tip = 'Contrast: darker darks and brighter lights.' },
    { key = 'brightness', label = 'Brightness', icon = 'sun', default = 0, min = -1, max = 1, step = 0.05,
      show = function (v) return string.format('%+.2f', v) end, tip = 'Brightness: the midtones lifted or lowered (black and white stay).' },
    { key = 'warmth', label = 'Warmth', icon = 'fire', default = 0, min = -1, max = 1, step = 0.05,
      show = function (v) return string.format('%+.2f', v) end, tip = 'Warmth: bluer (cool) to more orange (warm).' },
    { key = 'hue', label = 'Hue', icon = 'palette', default = 0, min = -180, max = 180, step = 1,
      show = function (v) return string.format('%+d\194\176', math.floor(v + 0.5)) end,
      tip = 'Hue: every colour turned round the colour wheel; greys stay as they are.' },
}
-- the groups' switches: /vana's effect switch (its strength above 0, <key>.enabled not 0), and the strength it's turned on at
local DOF_SWITCH = { key = 'dof', on = 12, default = 0, label = 'Depth of field' }
local GRADE_SWITCH = { key = 'grade', on = 1, default = 1, label = 'Colour grade' }
-- Graphics: /vana's effects that most change a picture, each its own switch (its key, /vana's default, the strength it's
-- turned on at) and its strength
local GFX_ROWS = {
    { key = 'ao', label = 'Ambient occlusion', icon = 'cube', default = 1.0, on = 1.0, min = 0.05, max = 2, step = 0.05,
      tip = 'Ambient occlusion: how dark corners and creases get. Adds depth.' },
    { key = 'sun', label = 'Shadows', icon = 'half', default = 0.6, on = 0.6, min = 0.05, max = 1, step = 0.05,
      tip = "Shadows: how dark VanaCore's sun shadows are. The game's own stay off while these are on." },
    -- (/vana's Lighting > Sun strength, asked for: off by default, 1 when it's turned on, up to 3; its slider goes
    -- down to 0, which is off, as /vana's does: the others stop at 0.05)
    { key = 'day_bright', label = 'Sun strength', icon = 'sun', default = 0, on = 1, min = 0, max = 3, step = 0.05,
      tip = 'Sun strength: a stronger sun outdoors by day. What faces it is lit brighter; the shade stays as it is.' },
    { key = 'refl', label = 'Reflections', icon = 'water', default = 0, on = 1, min = 0.05, max = 2, step = 0.05, dx12 = true,
      tip = 'Reflections: how strong they are on floors and flat ground. Direct3D 12.' },
    { key = 'bloom', label = 'Bloom', icon = 'lightbulb', default = 1.5, on = 1.5, min = 0.05, max = 5, step = 0.05,
      tip = 'Bloom: how strongly bright lights glow.' },
}

local function fx_number(key, default)
    return tonumber(vana.config.get(FX, key) or '') or default
end

local function fx_switched(sw)
    return tonumber(vana.config.get(FX, sw.key .. '.enabled') or '') ~= 0 and fx_number(sw.key, sw.default) > 0
end

local function fx_turn(sw, on)
    if not on then
        fx_set(sw.key .. '.enabled', '0')
        return
    end
    if vana.config.get(FX, sw.key .. '.enabled') ~= nil then
        fx_set(sw.key .. '.enabled', nil)
    end
    if fx_number(sw.key, sw.default) <= 0 then
        fx_set(sw.key, tostring(sw.on))
    end
    if sw.turned_on ~= nil then
        sw.turned_on()
    end
end

local ext = {} -- (the helpers below: the main chunk can't hold more than 200 locals)
-- Depth of field's Focus (asked for: "Focus Player" and "Free Focus"). /vana's 0 ("You") is the nearest thing just below
-- the screen's middle, where the game's own camera keeps the character: under the free camera that isn't the character at all.
--   Player  your character, wherever it is in the view ([graphics.effects] dof_player 1: the renderer measures how far into the
--           view the character stands; a VanaCore.Core.dll from before it focuses on the middle)
--   Centre  the nearest thing at the view's middle (dof_player 0, written, to tell it from never chosen)
--   Free    a distance of your own from the camera (dof_focus), on a slider whose every step is the same share nearer or
--           farther (0.5 to 100), so a close-up can be set as finely as a landscape
-- Turned on here with no Focus chosen yet, depth of field is on Player. Free starts where Player had it (near enough: the
-- ground's plane alone), else at the last distance, else 10.
ext.FOCUS_MODES = { 'Player', 'Centre', 'Free' }
ext.FOCUS_NEAR, ext.FOCUS_FAR = 0.5, 100

function ext.focus_mode()
    if fx_number('dof_focus', 0) > 0 then
        return 3
    end
    return fx_number('dof_player', 0) ~= 0 and 1 or 2
end

function ext.player_depth()
    local party = vana.game.party()
    local me = type(party) == 'table' and type(party.members) == 'table' and party.members[1] or nil
    local entity = type(me) == 'table' and me.target_index ~= nil and vana.game.entity(me.target_index) or nil
    local x, y, z, yaw, tilt = camera.pose()
    if type(entity) ~= 'table' or entity.x == nil or entity.y == nil or entity.z == nil or x == nil or z == nil or yaw == nil then
        return nil
    end
    -- how far along the camera's forward (the world's x, up and z; the entity's z is its height, its y the world's z), to the
    -- middle of the character (a yalm up)
    tilt = tilt or 0
    local depth = (entity.x - x) * math.cos(tilt) * math.cos(yaw) + (entity.z + 1 - y) * math.sin(tilt) +
                  (entity.y - z) * math.cos(tilt) * math.sin(yaw)
    return depth > ext.FOCUS_NEAR and math.min(depth, ext.FOCUS_FAR) or nil
end

function ext.set_focus_mode(mode)
    local was, at = ext.focus_mode(), fx_number('dof_focus', 0)
    if at > 0 then
        state.dof_free = at
    end
    if mode == 3 then
        local start = (was == 1 and ext.player_depth()) or state.dof_free or ext.player_depth() or 10
        fx_set('dof_focus', fx_text(clamp(start, ext.FOCUS_NEAR, ext.FOCUS_FAR), 0.01))
        return
    end
    if vana.config.get(FX, 'dof_focus') ~= nil then
        fx_set('dof_focus', nil)
    end
    fx_set('dof_player', mode == 1 and '1' or '0')
end

function DOF_SWITCH.turned_on()
    if vana.config.get(FX, 'dof_player') == nil and fx_number('dof_focus', 0) <= 0 then
        fx_set('dof_player', '1')
    end
end

function ext.focus_row(dl, x, cy, w, row, sw, enabled, on)
    local mode = ext.focus_mode()
    local from = x + label_col + S(kit.RESET_W) -- (where the sliders' tracks start, after their reset arrows)
    if row.focus == 'mode' then
        setting_name(dl, x, cy, row.icon, row.label, enabled and on, enabled, enabled and TIPS.focus or TIPS.fx_off)
        local picked, changed, over = kit.segments('##fc.focus', from, cy, ext.FOCUS_MODES, mode, enabled, nil, on and 1 or 0.55)
        if over ~= nil then
            kit.tooltip(enabled and TIPS['focus' .. over] or TIPS.fx_off)
        end
        if changed then
            ext.set_focus_mode(picked)
            if not on then
                fx_turn(sw, true)
            end
        end
        return
    end
    local free = mode == 3
    setting_name(dl, x, cy, row.icon, row.label, enabled and on and free, enabled,
                 enabled and TIPS.focus_distance or TIPS.fx_off)
    local span = math.log(ext.FOCUS_FAR / ext.FOCUS_NEAR)
    local at = free and clamp(fx_number('dof_focus', 10), ext.FOCUS_NEAR, ext.FOCUS_FAR) or nil
    local v, changed = kit.slider('##fc.fx.dof_focus', from, cy, at ~= nil and math.log(at / ext.FOCUS_NEAR) / span or 0, 0, 1,
                                  0.005, enabled and free, {
        text = at ~= nil and string.format(at < 10 and '%.1f' or '%.0f', at) or 'Auto',
        width = w - label_col - tag_room - S(kit.RESET_W), value_w = S(VALUE_W), alpha = (on and free) and 1 or 0.55,
    })
    if changed then
        fx_set('dof_focus', fx_text(ext.FOCUS_NEAR * math.exp(v * span), 0.01))
        if not on then
            fx_turn(sw, true)
        end
    end
end

-- a group's heading with its switch on the right (`first`: no hairline above it); returns where its rows start, and whether
-- the group is on
local function fx_heading(dl, x, y, w, title, sw, enabled, tip, first)
    y = group_heading(dl, x, y, w, title, first)
    local on = fx_switched(sw)
    local sx, cy = x + w - S(kit.SW_W), y - S(HEAD_H) / 2 + S(2)
    local turned, changed = kit.switch('##fc.sw.' .. sw.key, sx, cy, on, enabled)
    if kit.over(sx - S(4), cy - S(12), S(kit.SW_W) + S(8), S(24)) then
        kit.tooltip(tip)
    end
    if changed then
        fx_turn(sw, turned)
    end
    return y, on
end

local function fx_row(dl, x, cy, w, row, sw, enabled, on)
    if row.focus ~= nil then
        return ext.focus_row(dl, x, cy, w, row, sw, enabled, on)
    end
    setting_name(dl, x, cy, row.icon, row.label, enabled and on, enabled, enabled and row.tip or TIPS.fx_off)
    local value = fx_number(row.key, row.default)
    local saved = fx_saved(row.key)
    local mine = saved ~= nil and (tonumber(saved) or row.default) or nil
    local v, changed, _, _, reset = setting_slider('##fc.fx.' .. row.key, x, cy, w, clamp(value, row.min, row.max), row.min,
                                                   row.max, row.step, enabled, {
        text = row.show(value), can_reset = mine ~= nil and math.abs(mine - value) > row.step / 4, alpha = on and 1 or 0.55,
    })
    if reset and saved ~= nil then
        fx_set(row.key, saved ~= '' and saved or nil)
    elseif changed then
        fx_set(row.key, fx_text(v, row.step))
        if not on then
            fx_turn(sw, true)
        end
    end
end

-- Animation (asked for: the race's animations by category as XI Model Viewer lists them, played, paused and moved by the
-- frame, to set up a photo). Category, then the Animation in it (an emote's, a weapon skill's or a stance's files, loaded onto
-- your character as it's picked: freecam\anim.lua), then the Clip to play from those; Frame scrubs it, in thirtieths of a
-- second as the model viewer counts them, and pauses it; Speed. In the heading: play or pause, Loop and Stop. Basic is the
-- race's own motions, which need no loading. It's all on this screen alone, and goes with the free camera (anim_off).
local ANIM_NAMES = { 'Category', 'Animation', 'Clip', 'Frame', 'Speed' }

local function anim_off()
    if anim ~= nil then
        if state.facing_was ~= nil then
            pcall(anim.facing, state.facing_was) -- (View's Facing: how it faced put back)
            state.facing_was = nil
        end
        local ok, err = pcall(anim.off)
        if not ok then
            fail('animation off', err)
        end
    end
    state.anim_cat, state.anim_entry, state.anim_stem, state.anim_clips, state.anim_clips_for = 0, 0, '', nil, nil
end

-- picks a category's animation (entry 0 in category 0: the race's own): its files loaded in place of the last one's
local function anim_pick(list, cat, entry)
    state.anim_cat, state.anim_entry, state.anim_stem, state.anim_clips_for = cat, entry, '', nil
    state.anim_loaded = false -- (asked again next frame: its clips are listed from then, however fast its files came)
    anim.pick(cat > 0 and list[cat][entry + 1] or nil)
end

-- the Clip list's options: Game's own, then the picked animation's clips; made again as its files load and every 2 s (Basic's
-- are what the character has loaded, which the game changes: a weapon drawn, an emote)
local function anim_clip_options(now)
    local key = state.anim_cat .. ':' .. state.anim_entry .. ':' .. tostring(state.anim_loaded) .. ':' .. math.floor(now / 2)
    if state.anim_clips_for ~= key or state.anim_clips == nil then
        local options = { { '', state.anim_loaded and "Game's own" or 'Loading...' } }
        local found = false
        if state.anim_loaded then
            for _, clip in ipairs(anim.clips()) do
                options[#options + 1] = { clip[1], clip[2] }
                found = found or clip[1] == state.anim_stem
            end
        end
        -- (the one playing stays in the list while it plays, whatever the list is now)
        if state.anim_stem ~= '' and not found then
            if anim.playing() then
                options[#options + 1] = { state.anim_stem, state.anim_stem }
            else
                state.anim_stem = ''
            end
        end
        state.anim_clips, state.anim_clips_for = options, key
    end
    return state.anim_clips
end

local function draw_anim(dl, x, y, w, title, now_clock)
    names_column(ANIM_NAMES)
    tag_room = 0
    local list = anim ~= nil and anim.list(animdata) or nil
    local usable = list ~= nil and anim.ready()
    local now = usable and anim.now() or nil
    y = group_heading(dl, x, y, w, title, true)

    -- the heading's right: Stop, Loop, and play or pause
    local hy = y - S(HEAD_H) / 2 + S(2)
    local bx = x + w - S(TOOL_W)
    if icon_press('##fc.an.stop', bx, hy, 'stop', usable and P.text2 or P.faint, usable and P.accent2 or P.faint, TIPS.anim_stop)
       and usable then
        anim.stop()
    end
    bx = bx - S(TOOL_W)
    if icon_toggle('##fc.an.loop', bx, hy, 'loop', state.anim_loop, usable, TIPS.anim_loop) then
        state.anim_loop = not state.anim_loop
        anim.loop(state.anim_loop)
    end
    bx = bx - S(TOOL_W)
    local running = now ~= nil and not now.paused
    if icon_toggle('##fc.an.play', bx, hy, running and 'pause' or 'play', running, usable and state.anim_stem ~= '',
                   TIPS.anim_play) then
        if now == nil then
            anim.play(state.anim_stem, state.anim_loop, state.anim_speed)
        else
            anim.pause(not now.paused)
        end
    end

    local drop_w = math.min(S(280), w - label_col)
    local dx = x + label_col
    local function row_tip(cy, right, tip)
        if kit.over(x, cy - S(14), right - x, S(28)) then
            kit.tooltip(usable and tip or TIPS.anim_off)
        end
    end

    -- Category: Basic, then the list's
    local cy = y + S(ROW_H) / 2
    setting_name(dl, x, cy, 'layers', 'Category', false, usable, nil)
    if state.anim_cats_for ~= list or state.anim_cats == nil then
        local options = { { 0, 'Basic' } }
        for i, category in ipairs(list or {}) do
            options[#options + 1] = { i, category[1] }
        end
        state.anim_cats, state.anim_cats_for, state.anim_entries_for = options, list, nil
    end
    if usable and state.anim_cat > #list then
        anim_pick(list, 0, 0)
    end
    local picked, moved, right = kit.dropdown('##fc.an.cat', dx, cy, drop_w, state.anim_cats, state.anim_cat, usable, nil,
                                               true, true)
    row_tip(cy, right, TIPS.anim_cat)
    if moved and usable then
        anim_pick(list, picked, picked > 0 and 1 or 0)
    end

    -- Animation: the category's
    cy = cy + S(ROW_H)
    setting_name(dl, x, cy, 'list', 'Animation', false, usable, nil)
    if state.anim_entries_for ~= state.anim_cat or state.anim_entries == nil then
        local options = {}
        if state.anim_cat == 0 or list == nil then
            options[1] = { 0, 'Standard' }
        else
            local category = list[state.anim_cat]
            for i = 2, #category do
                options[#options + 1] = { i - 1, category[i][1] }
            end
        end
        state.anim_entries, state.anim_entries_for = options, state.anim_cat
    end
    picked, moved, right = kit.dropdown('##fc.an.entry', dx, cy, drop_w, state.anim_entries, state.anim_entry,
                                        usable and state.anim_cat > 0, nil, true, true)
    row_tip(cy, right, TIPS.anim_entry)
    if moved and usable then
        anim_pick(list, state.anim_cat, picked)
    end

    -- Clip: picked, it plays
    cy = cy + S(ROW_H)
    setting_name(dl, x, cy, 'person', 'Clip', now ~= nil, usable, nil)
    local clips = usable and anim_clip_options(now_clock) or { { '', "Game's own" } }
    picked, moved, right = kit.dropdown('##fc.an.clip', dx, cy, drop_w, clips, now ~= nil and now.stem or state.anim_stem,
                                        usable and state.anim_loaded, nil, true, true)
    row_tip(cy, right, TIPS.anim_clip)
    if moved and usable then
        state.anim_stem, state.anim_clips_for = picked, nil
        if picked == '' then
            anim.stop()
        else
            anim.play(picked, state.anim_loop, state.anim_speed)
        end
    end

    -- Frame: thirtieths of a second into the clip (a clip's own frames are its keys, `rate` of them a thirtieth)
    cy = cy + S(ROW_H)
    local last, at = 1, 0
    if now ~= nil and now.rate > 0 then
        last = math.max(1, math.ceil(now.frames / now.rate - 0.001) - 1)
        at = math.max(0, math.min(last, math.floor(now.frame / now.rate + 0.001)))
    end
    setting_name(dl, x, cy, 'film', 'Frame', now ~= nil and now.paused, usable, usable and TIPS.anim_frame or TIPS.anim_off)
    local value, changed, _, _, reset = setting_slider('##fc.an.frame', x, cy, w, at, 0, last, 1, now ~= nil, {
        text = now ~= nil and (at .. '/' .. last) or '-', can_reset = now ~= nil and at > 0,
    })
    if now ~= nil and (changed or reset) then
        anim.frame((reset and 0 or value) * now.rate)
    end

    -- Speed
    cy = cy + S(ROW_H)
    setting_name(dl, x, cy, 'gauge', 'Speed', false, usable, usable and TIPS.anim_speed or TIPS.anim_off)
    value, changed, _, _, reset = setting_slider('##fc.an.speed', x, cy, w, state.anim_speed, 0.1, 2, 0.05, usable, {
        text = string.format('%.2fx', state.anim_speed), can_reset = math.abs(state.anim_speed - 1) > 0.01,
    })
    if reset then
        value, changed = 1, true
    end
    if changed and usable then
        state.anim_speed = value
        anim.speed(value)
    end
end

-- View's Scene
local VIEW_NAMES = { 'FOV', 'Weather', 'Time', 'Facing', 'Nameplates', 'Far scenery', 'Grass follows' }

-- the nameplates' hide settings ([graphics] nameplates.<name>): hiding every name is all eight on; kept and put back as the
-- effects are (fx_set's 'np:' keys)
ext.NAMEPLATE_HIDES = { 'hideown', 'hideparty', 'hidealliance', 'hideplayers', 'hidenpcs', 'hidemonsters', 'hidetrusts', 'hidepets' }

function ext.nameplates_shown()
    for _, name in ipairs(ext.NAMEPLATE_HIDES) do
        if not config_on(vana.config.get('graphics', 'nameplates.' .. name)) then
            return true
        end
    end
    return false
end

function ext.show_nameplates(on)
    for _, name in ipairs(ext.NAMEPLATE_HIDES) do
        local key = 'np:nameplates.' .. name
        if on then
            local saved = fx_saved(key) -- (as they were: some of them may have been hidden already)
            if saved ~= nil then
                fx_set(key, saved ~= '' and saved or nil)
            end
        else
            fx_set(key, '1')
        end
    end
end

-- a switch row: its name and icon, then the switch in the column the sliders start in
function ext.switch_row(dl, x, cy, id, icon, label, on, enabled, tip)
    setting_name(dl, x, cy, icon, label, on and enabled, enabled, tip)
    local turned, changed = kit.switch(id, x + label_col, cy, on, enabled)
    return turned, changed
end

-- Facing: your character turned on the spot (a photo's pose), in degrees; the reset arrow puts back how it faced. On this
-- screen alone: it's turned back when the free camera goes off.
function ext.draw_facing(dl, x, cy, w)
    local enabled = anim ~= nil and anim.ready()
    local now = enabled and anim.facing() or nil
    local degrees = now ~= nil and (math.deg(now) % 360) or 0
    setting_name(dl, x, cy, 'person', 'Facing', state.facing_was ~= nil, enabled, enabled and TIPS.facing or TIPS.anim_off)
    local v, changed, _, _, reset = setting_slider('##fc.facing', x, cy, w, degrees, 0, 360, 1, enabled and now ~= nil, {
        text = string.format('%d\194\176', math.floor(degrees + 0.5) % 360), can_reset = state.facing_was ~= nil,
    })
    if reset and state.facing_was ~= nil then
        anim.facing(state.facing_was)
        state.facing_was = nil
    elseif changed and now ~= nil then
        if state.facing_was == nil then
            state.facing_was = now
        end
        anim.facing(math.rad(v))
    end
end

function ext.draw_nameplates(dl, x, cy)
    local turned, changed = ext.switch_row(dl, x, cy, '##fc.v.nameplates', 'tag', 'Nameplates', ext.nameplates_shown(), true, TIPS.nameplates)
    if changed then
        ext.show_nameplates(turned)
    end
end

function ext.draw_scenery(dl, x, cy)
    local turned, changed = ext.switch_row(dl, x, cy, '##fc.v.scenery', 'tree', 'Far scenery', scenery_is_on(scenery_now()), true,
                                       TIPS.scenery)
    if changed then
        toggle_scenery()
    end
end

-- the grass grows round the free camera ([graphics] grass.freecam, on unless set), as /vana's Follow free camera
function ext.draw_grass(dl, x, cy)
    local follow = vana.config.get('graphics', 'grass.freecam')
    local follows = follow == nil or follow == '' or config_on(follow)
    local _, changed = ext.switch_row(dl, x, cy, '##fc.v.grass', 'seedling', 'Grass follows', follows, true, TIPS.grass)
    if changed then
        vana.config.set('graphics', 'grass.freecam', follows and '0' or '1')
        vana.graphics.reload() -- taken up at once, as /vana's graphics rows are
    end
end
-- a Graphics row: its name, its switch, then its strength (the reset arrow puts back the user's own); a strength moved while
-- it's off turns it on. Greyed while VanaCore's effects aren't running, or (Reflections) the renderer isn't Direct3D 12.
local function gfx_row(dl, x, cy, w, row, enabled, d3d12)
    local usable = enabled and (not row.dx12 or d3d12)
    local on = fx_switched(row)
    local tip = usable and row.tip or (enabled and TIPS.dx12_only or TIPS.fx_off)
    setting_name(dl, x, cy, row.icon, row.label, usable and on, usable, tip)
    local sx = x + label_col
    local turned, switched = kit.switch('##fc.gsw.' .. row.key, sx, cy, on, usable)
    if switched then
        fx_turn(row, turned)
    end
    local value = fx_number(row.key, row.default)
    local saved = fx_saved(row.key)
    local mine = saved ~= nil and (tonumber(saved) or row.default) or nil
    local slider_x = sx + S(kit.SW_W) + S(12)
    local v, changed, _, _, reset = kit.slider('##fc.fx.' .. row.key, slider_x, cy, clamp(value, row.min, row.max), row.min,
                                               row.max, row.step, usable, {
        text = string.format('%.2f', value), width = math.max(S(80), x + w - slider_x - tag_room), value_w = S(VALUE_W),
        reset = true, can_reset = mine ~= nil and math.abs(mine - value) > row.step / 4, alpha = on and 1 or 0.55,
    })
    if reset and saved ~= nil then
        fx_set(row.key, saved ~= '' and saved or nil)
    elseif changed then
        fx_set(row.key, fx_text(v, row.step))
        -- (a strength dragged to 0 is off: turning it on there would put it at the strength it's turned on at)
        if not on and v > 0 then
            fx_turn(row, true)
        end
    end
end

-- Settings: Floaty (the camera glides) and its Lag
local SETTING_NAMES = { 'Floaty', 'Lag' }

function ext.draw_floaty(dl, x, cy, w, cs)
    local turned, changed = ext.switch_row(dl, x, cy, '##fc.s.float', 'wind', 'Floaty', cs.float == true, true, TIPS.float)
    if changed then
        camera.float(turned)
    end
end

-------------------------------------------------------------------------------
-- VanaCam: the free camera's newer window, an addon of its own (CatsAndBoats/cexi-addons), and a button that gets it: VanaStore
-- open on it (/store search), VanaStore switched on first when it's here but not loaded; without VanaStore, its page on the
-- site VanaStore reads. Where VanaCam is installed already the button opens it (/photo on: VanaCore loads it, and it takes this
-- window's place).
-------------------------------------------------------------------------------

local VANACAM_URL = 'https://ffxiprivateservers.com/addons/vanacam'
local VANACAM_LEAD = 'The new version of Free camera: a studio for photos and video. It opens with /freecam in place of this window.'
local VANACAM_POINTS = {
    { 'film', 'Camera paths: fly the camera along a timeline of keys' },
    { 'clock', 'Weather, time, zoom and animations that change along the path' },
    { 'users', 'NPCs you record stay in view wherever the camera flies' },
    { 'palette', 'Looks, framing guides, saved spots and a clean screenshot button' },
}
local VANACAM_KEPT = { 'save', 'The sequences you made here move over to it' }

local function addon_here(name)
    return vana.fs.exists(vana.paths.addons .. '\\vanacore\\' .. name .. '\\' .. name .. '.lua') == true
end

local function store_loaded()
    local ok, list = pcall(vana.addons.loaded)
    for _, a in ipairs(ok and type(list) == 'table' and list or {}) do
        if tostring(a.name):lower() == 'vanastore' then
            return true
        end
    end
    return false
end

-- how VanaCam is had here, looked at once a second: 'installed', 'store' (VanaStore, loaded or not) or 'site'
local function vanacam_route(now)
    if state.route == nil or now >= state.route_at then
        state.route_at = now + 1
        state.route = addon_here('vanacam') and 'installed' or (store_loaded() or addon_here('vanastore')) and 'store' or 'site'
    end
    return state.route
end

local function open_vanacam_page()
    if not vana.system.open_url(VANACAM_URL) then
        say('VanaCam is at ' .. VANACAM_URL)
    end
end

local function get_vanacam(route, now)
    if route == 'installed' then
        vana.chat.run('/photo on')
    elseif route == 'site' then
        open_vanacam_page()
    elseif store_loaded() then
        vana.chat.run('/store search VanaCam')
    else
        vana.chat.run('/addon load vanastore vanacore')
        state.store_until = now + 5 -- (searched once it has loaded: wait_for_store)
    end
end

-- each frame: VanaStore, switched on by the button, has loaded (or hasn't in 5 seconds: the site then)
local function wait_for_store(now)
    if state.store_until == nil then
        return
    end
    if store_loaded() then
        state.store_until = nil
        vana.chat.run('/store search VanaCam')
    elseif now >= state.store_until then
        state.store_until = nil
        open_vanacam_page()
    end
end

-- what the page lists: the points, and the sequences made here when there are any
local function vanacam_points()
    if state.points == nil then
        state.points = {}
        for i, point in ipairs(VANACAM_POINTS) do
            state.points[i] = point
        end
        for _, seq in ipairs(type(data.sequences) == 'table' and data.sequences or {}) do
            if type(seq) == 'table' and type(seq.keys) == 'table' and #seq.keys > 0 then
                state.points[#state.points + 1] = VANACAM_KEPT
                break
            end
        end
    end
    return state.points
end

local function vanacam_height(ctx, w)
    local h = S(HEAD_H) + #wrap_text(VANACAM_LEAD, w, BODY - 0.5) * S(NOTE_LINE) + S(8)
    for _, point in ipairs(vanacam_points()) do
        h = h + note_height(w, point[2])
    end
    return h + S(8) + S(BTN_H) + S(4)
end

local VANACAM_BUTTON = {
    installed = { 'Open VanaCam', 'video', 'Installed' },
    store = { 'Get VanaCam', 'download', 'Free, in VanaStore' },
    site = { 'Get VanaCam', 'download', 'Free, opens in your browser' },
}

local function draw_vanacam(dl, x, y, w, ctx)
    y = group_heading(dl, x, y, w, 'VANACAM', true)
    for _, line in ipairs(wrap_text(VANACAM_LEAD, w, BODY - 0.5)) do
        kit.text_mid(dl, x, y + S(NOTE_LINE) / 2, line, P.text, fonts.text, BODY - 0.5)
        y = y + S(NOTE_LINE)
    end
    y = y + S(8)
    for _, point in ipairs(vanacam_points()) do
        y = y + draw_note(dl, x, y, w, point[1], point[2], P.accent)
    end
    y = y + S(8)
    local route = vanacam_route(ctx.now)
    local button = VANACAM_BUTTON[route]
    local cy = y + S(BTN_H) / 2
    local clicked, bw = kit.button('##fc.vanacam', x, cy, button[1], button[2], 'accent', state.store_until == nil, nil, BTN_H)
    kit.text_mid(dl, x + bw + S(12), cy, button[3], P.dim, fonts.text, SMALL)
    if clicked then
        get_vanacam(route, ctx.now)
    end
    return y + S(BTN_H) + S(4)
end

-------------------------------------------------------------------------------
-- Help: the keys, as keycaps with what they do, wrapped to their column.
-------------------------------------------------------------------------------

-- the window's own keys
local WINDOW_KEYS = {
    { caps = { 'Esc' }, text = 'Restores this window once its minus has hidden it' },
    { caps = { 'F11' }, text = 'Hides the interface, this window too, and shows it again' },
}
local WINDOW_NOTE = 'The X at the top right exits the free camera and closes this window. The minus beside it only hides '
    .. 'the window: the free camera stays on.'

local FLY = {
    { caps = { 'W', 'A', 'S', 'D' }, text = 'Fly forward, left, back and right' },
    { caps = { 'E', 'Space' }, text = 'Up' },
    { caps = { 'Q', 'C' }, text = 'Down' },
    { caps = { 'Shift' }, text = 'Four times as fast' },
    { caps = { 'Drag' }, text = 'Look, with either mouse button; the wheel sets the speed' },
    { caps = { 'Alt', 'Q', 'E' }, text = 'Alt with Q rolls it left, with E right; it stops at level' },
    { caps = { 'V' }, text = 'First person, the game\'s own view: it hides your character' },
}

local function cap_width(label)
    return kit.measure(label, fonts.semi, SMALL - 0.5) + S(10)
end

local function caps_width(item)
    local total = 0
    for i, label in ipairs(item.caps) do
        total = total + cap_width(label) + (i > 1 and S(3) or 0)
    end
    return total
end

local function item_lines(item, column_w)
    return wrap_text(item.text, column_w - caps_width(item) - S(10), NOTE_SIZE)
end

local function item_height(item, column_w)
    return math.max(S(24), #item_lines(item, column_w) * S(NOTE_LINE) + S(6))
end

local SUB_H = 22 -- a column's small title

local function column_height(items, column_w)
    local h = S(SUB_H)
    for _, item in ipairs(items) do
        h = h + item_height(item, column_w)
    end
    return h
end

-- FLYING and WINDOW (with its note under it) side by side, or one under the other in a narrow window
local HELP_GROUPS = { { 'FLYING', FLY }, { 'WINDOW', WINDOW_KEYS, WINDOW_NOTE } }

-- the columns' count and width
local function help_columns(w)
    if w >= S(400) then
        return 2, (w - S(COL_GAP)) / 2
    end
    return 1, w
end

local function group_height(group, column_w)
    return column_height(group[2], column_w) + (group[3] ~= nil and S(4) + note_height(column_w, group[3]) or 0)
end

local function help_height(ctx, w)
    local columns, column_w = help_columns(w)
    local h = 0
    for i, group in ipairs(HELP_GROUPS) do
        local tall = group_height(group, column_w)
        h = columns == 2 and math.max(h, tall) or h + (i > 1 and S(8) or 0) + tall
    end
    return S(PAGE_TOP) + h + S(4)
end

local function draw_column(dl, x, y, column_w, title, items)
    kit.text_mid(dl, x, y + S(SUB_H) / 2, title, P.dim, fonts.semi, SMALL - 1.5)
    y = y + S(SUB_H)
    for _, item in ipairs(items) do
        local ih = item_height(item, column_w)
        local cy = y + S(12)
        local cx = x
        for i, label in ipairs(item.caps) do
            if i > 1 then
                cx = cx + S(3)
            end
            cx = cx + kit.keycap(dl, cx, cy, label)
        end
        local ty = cy
        for _, line in ipairs(item_lines(item, column_w)) do
            kit.text_mid(dl, x + caps_width(item) + S(10), ty, line, P.text2, fonts.text, NOTE_SIZE)
            ty = ty + S(NOTE_LINE)
        end
        y = y + ih
    end
end

local function draw_help(dl, x, y, w, ctx)
    local columns, column_w = help_columns(w)
    y = y + S(PAGE_TOP)
    local bottom = y
    for i, group in ipairs(HELP_GROUPS) do
        local gx, gy = x + (i - 1) * (column_w + S(COL_GAP)), y
        if columns == 1 then
            gx, gy = x, bottom + (i > 1 and S(8) or 0)
        end
        draw_column(dl, gx, gy, column_w, group[1], group[2])
        if group[3] ~= nil then
            draw_note(dl, gx, gy + column_height(group[2], column_w) + S(4), column_w, 'info', group[3])
        end
        bottom = math.max(bottom, gy + group_height(group, column_w))
    end
    return bottom + S(4)
end

-------------------------------------------------------------------------------
-- The pages: a list down the window's left, as /vana's list of pages is, each page's parts under its name (in the accent's
-- cyan, the one shown), and the one picked beside it. A part has a dot while its effect is on (Animation: while a clip of its is
-- playing or held). The window is as tall as its tallest page but Help, so picking another doesn't resize it.
-------------------------------------------------------------------------------

local function rows_height(rows)
    return S(HEAD_H) + S(ROW_H) * rows + S(4)
end

-- rows drawn one under another from `y`: each { fn }, given the row's middle
local function draw_rows(dl, x, y, w, rows, arg)
    for _, draw_row in ipairs(rows) do
        draw_row(dl, x, y + S(ROW_H) / 2, w, arg)
        y = y + S(ROW_H)
    end
    return y
end

local function list_names(list)
    local names = {}
    for i, row in ipairs(list) do
        names[i] = row.label
    end
    names_column(names)
    tag_room = 0
end

local function draw_scene(dl, x, y, w, ctx)
    names_column(VIEW_NAMES)
    -- Time's ZONE beside its slider while there's room for both (its slider kept at 220 or more)
    tag_room = math.min(S(TAG_W), math.max(0, w - label_col - S(220)))
    y = group_heading(dl, x, y, w, 'SCENE', true)
    y = draw_rows(dl, x, y, w, { draw_fov, draw_weather, draw_daytime, ext.draw_facing, ext.draw_nameplates, ext.draw_scenery,
                                 ext.draw_grass })
    tag_room = 0
    return y + S(4)
end

-- depth of field's and the colour grade's: a heading with the effect's switch, and its rows
local function draw_effect(dl, x, y, w, ctx, part)
    list_names(part.list)
    local on
    y, on = fx_heading(dl, x, y, w, part.title, part.switch, ctx.effects, ctx.effects and TIPS[part.tip] or TIPS.fx_off, true)
    for _, row in ipairs(part.list) do
        fx_row(dl, x, y + S(ROW_H) / 2, w, row, part.switch, ctx.effects, on)
        y = y + S(ROW_H)
    end
    return y + S(4)
end

local function draw_graphics(dl, x, y, w, ctx, part)
    list_names(part.list)
    y = group_heading(dl, x, y, w, part.title, true)
    for _, row in ipairs(part.list) do
        gfx_row(dl, x, y + S(ROW_H) / 2, w, row, ctx.effects, ctx.d3d12)
        y = y + S(ROW_H)
    end
    return y + S(4)
end

local function draw_animation(dl, x, y, w, ctx, part)
    draw_anim(dl, x, y, w, part.title, ctx.now)
end

local function draw_settings(dl, x, y, w, ctx)
    names_column(SETTING_NAMES)
    y = group_heading(dl, x, y, w, 'CAMERA', true)
    return draw_rows(dl, x, y, w, { ext.draw_floaty, draw_lag }, ctx.cs) + S(4)
end

-- each page: its name and icon in the list, and what's on it (draw, and its height or its count of rows), or its parts
local PAGES = {
    { id = 'vanacam', label = 'VanaCam', icon = 'star', draw = draw_vanacam, height = vanacam_height, line = true },
    { id = 'view', label = 'View', icon = 'eye', parts = {
        { id = 'scene', label = 'Scene', draw = draw_scene, rows = #VIEW_NAMES },
        { id = 'anim', label = 'Animation', title = 'ANIMATION', draw = draw_animation, rows = #ANIM_NAMES,
          lit = function () return anim ~= nil and anim.playing() end },
    } },
    { id = 'effects', label = 'Effects', icon = 'wand', parts = {
        { id = 'dof', label = 'Depth of field', title = 'DEPTH OF FIELD', draw = draw_effect, rows = #DOF_ROWS, list = DOF_ROWS,
          switch = DOF_SWITCH, tip = 'dof' },
        { id = 'grade', label = 'Colour', title = 'COLOUR', draw = draw_effect, rows = #GRADE_ROWS, list = GRADE_ROWS,
          switch = GRADE_SWITCH, tip = 'grade' },
        { id = 'graphics', label = 'Graphics', title = 'GRAPHICS', draw = draw_graphics, rows = #GFX_ROWS, list = GFX_ROWS },
    } },
    { id = 'settings', label = 'Settings', icon = 'gear', draw = draw_settings, rows = #SETTING_NAMES },
    { id = 'help', label = 'Help', icon = 'question', draw = draw_help, height = help_height },
}
local NAV_PAD, NAV_TOP, NAV_ROW, NAV_SUB, NAV_LINE = 12, 8, 27, 22, 11 -- the list's sides and top, a page, a part, a line's room

-- the page shown, and its part (the page itself when it has none)
local function shown_part()
    for _, page in ipairs(PAGES) do
        if page.id == state.page then
            for _, part in ipairs(page.parts or {}) do
                if part.id == state.sub[page.id] then
                    return page, part
                end
            end
            return page, page.parts ~= nil and page.parts[1] or page
        end
    end
    return PAGES[2], PAGES[2].parts[1]
end

local function part_height(part, ctx, w)
    return S(PAGE_TOP) + (part.height ~= nil and part.height(ctx, w) or rows_height(part.rows))
end

-- the list's width: its longest name, and room for the dot
local function nav_width()
    local widest = 0
    for _, page in ipairs(PAGES) do
        widest = math.max(widest, kit.measure(page.label, fonts.text, BODY + 0.5))
        for _, part in ipairs(page.parts or {}) do
            widest = math.max(widest, kit.measure(part.label, fonts.text, BODY - 0.5) + S(16))
        end
    end
    return math.floor(S(NAV_PAD) + S(20) + widest + S(NAV_PAD))
end

local function nav_height()
    local h = S(NAV_TOP) * 2
    for _, page in ipairs(PAGES) do
        h = h + S(NAV_ROW) + (page.line and S(NAV_LINE) or 0) + (page.parts ~= nil and S(NAV_SUB) * #page.parts + S(4) or 0)
    end
    return h
end

local function draw_nav(dl, x, y, w, h, ctx)
    local radius = S(6)
    -- shaded left to right, darker to lighter, its bottom left corner the window's
    kit.fill(dl, x, y, radius * 2, h, P.side_l, radius, 64)
    local l, r = kit.u32(P.side_l), kit.u32(P.side)
    dl:AddRectFilledMultiColor({ x + radius, y }, { x + w, y + h }, l, r, r, l)
    kit.vline(dl, x + w, y, y + h, '#000000')

    local shown, shown_sub = shown_part()
    local pad = S(NAV_PAD)
    local ix = x + pad + S(5) -- the icons' middle
    local ny = y + S(NAV_TOP)
    for _, page in ipairs(PAGES) do
        local ih = S(NAV_ROW)
        local hovered, clicked = kit.hit('##fc.nav.' .. page.id, x, ny, w, ih)
        if clicked then
            state.page = page.id
        end
        local active = page == shown
        if active and page.parts == nil then
            kit.fill(dl, x, ny, w, ih, P.accent_bg, 0, 0, 0.9)
            kit.fill(dl, x, ny, S(2), ih, P.accent)
        elseif hovered and not active then
            kit.fill(dl, x, ny, w, ih, P.hover, 0, 0, 0.7)
        end
        kit.icon_centred(dl, ix, ny + ih / 2, page.icon, (active or page.line) and P.accent or P.faint, 10.5)
        kit.text_mid(dl, x + pad + S(20), ny + ih / 2, page.label, P.white, fonts.text, BODY + 0.5)
        ny = ny + ih
        if page.parts ~= nil then
            local sh = S(NAV_SUB)
            kit.vline(dl, ix, ny, ny + #page.parts * sh, P.line)
            for _, part in ipairs(page.parts) do
                local on = active and part == shown_sub
                local over, pressed = kit.hit('##fc.nav.' .. page.id .. '.' .. part.id, x, ny, w, sh)
                if pressed then
                    state.page, state.sub[page.id] = page.id, part.id
                end
                if on then
                    kit.fill(dl, ix - S(1), ny + S(4), S(3), sh - S(8), P.cyan, S(1.5))
                elseif over then
                    kit.fill(dl, x, ny, w, sh, P.hover, 0, 0, 0.7)
                end
                kit.text_mid(dl, x + pad + S(20), ny + sh / 2, part.label, on and P.cyan or (over and P.text or P.dim), fonts.text,
                             BODY - 0.5)
                if (part.switch ~= nil and ctx.effects and fx_switched(part.switch)) or (part.lit ~= nil and part.lit()) then
                    kit.circle(dl, x + w - S(11), ny + sh / 2, S(2.5), P.accent)
                end
                ny = ny + sh
            end
            ny = ny + S(4)
        end
        if page.line then
            kit.hline(dl, x + pad, x + w - pad, ny + S(5), P.border, 0.8)
            ny = ny + S(NAV_LINE)
        end
    end
end

-------------------------------------------------------------------------------
-- The window
-------------------------------------------------------------------------------

local function status_height(ctx, w)
    if ctx.now >= state.status_until or state.status == '' then
        return 0
    end
    return #wrap_text(state.status, w - S(NOTE_INSET) - S(16), NOTE_SIZE) * S(NOTE_LINE) + S(16)
end

local function draw_status(dl, x, y, w, h)
    local colour = P.amber
    kit.fill(dl, x, y, w, h, colour, S(6), 0, 0.09)
    kit.outline(dl, x, y, w, h, colour, S(6), 0, 1, 0.28)
    kit.fill(dl, x, y, S(3), h, colour, S(6), kit.CORNERS.left)
    local lines = wrap_text(state.status, w - S(NOTE_INSET) - S(16), NOTE_SIZE)
    local ly = y + S(8) + S(NOTE_LINE) / 2
    kit.icon_centred(dl, x + S(16), ly, 'info', colour, 10)
    for _, line in ipairs(lines) do
        kit.text_mid(dl, x + S(NOTE_INSET) + S(8), ly, line, P.text, fonts.text, NOTE_SIZE)
        ly = ly + S(NOTE_LINE)
    end
end

-- each part's height, once a frame (a press in the frame that changes what a part holds is for the next one to show), and the
-- page's: as tall as the list and every page but Help, or as Help when it's shown
local function measure_parts(ctx, pw)
    ctx.nav_w = nav_width()
    ctx.w = pw - ctx.nav_w - S(PAD) * 2
    ctx.page, ctx.part = shown_part()
    ctx.part_h = part_height(ctx.part, ctx, ctx.w)
    local h = math.max(nav_height(), ctx.part_h + S(PAD) - S(4))
    for _, page in ipairs(PAGES) do
        for _, part in ipairs(page.parts or { page }) do
            if part.id ~= 'help' then
                h = math.max(h, part_height(part, ctx, ctx.w) + S(PAD) - S(4))
            end
        end
    end
    ctx.body_h, ctx.status_h = h, status_height(ctx, ctx.w)
end

local function window_height(ctx)
    return S(TITLE_H) + ctx.body_h + (ctx.status_h > 0 and ctx.status_h + S(PAD) or 0)
end

-- where the camera is, small, in the title's right: X Y Z, where it looks, and how fast it flies (a number: the wheel sets it)
local function draw_pose(dl, right, cy, pose, speed, left)
    local names = { 'X', 'Y', 'Z', 'YAW', 'TILT', 'SPEED' }
    local values = {
        string.format('%.1f', pose[1]), string.format('%.1f', pose[2]), string.format('%.1f', pose[3]),
        string.format('%.1f\194\176', pose[4] * DEG), string.format('%.1f\194\176', pose[5] * DEG), string.format('%.1f', speed),
    }
    local name_size, value_size = SMALL - 1.5, SMALL
    local gap, inner = S(12), S(4)
    -- the gaps close up (to 4 pixels) before the numbers run into the title; then the last ones are left out (SPEED, TILT,
    -- YAW...), in a narrow window
    local total
    while true do
        total = 0
        for i = 1, #names do
            total = total + kit.measure(names[i], fonts.semi, name_size) + inner + kit.measure(values[i], fonts.text, value_size)
        end
        if #names == 0 or total + S(4) * (#names - 1) <= right - left then
            break
        end
        names[#names], values[#values] = nil, nil
    end
    if #names == 0 then
        return
    end
    gap = #names > 1 and math.max(S(4), math.min(gap, (right - left - total) / (#names - 1))) or 0
    total = total + gap * (#names - 1)
    local x = right - total
    for i = 1, #names do
        kit.text(dl, x, label_top(cy, names[i], fonts.semi, name_size, values[i], fonts.text, value_size), names[i], P.faint,
                 fonts.semi, name_size)
        x = x + kit.measure(names[i], fonts.semi, name_size) + inner
        kit.text_mid(dl, x, cy, values[i], P.text2, fonts.text, value_size)
        x = x + kit.measure(values[i], fonts.text, value_size) + gap
    end
end

-- the title's X: out of the free camera (the game's camera back), the window shut with it. With the camera off (the window
-- opened by /freecam window), the window alone
local function exit_freecam(ctx)
    state.open, state.auto, state.hidden = false, false, false
    if ctx.cs.on then
        camera.free(false)
    end
end

-- the title's minus, there while the free camera is on: the window is left open and not drawn till Escape (the key event
-- below), /freecam window or the free camera going off. The chat log says how to get it back, once a game
local function hide_window()
    state.hidden = true
    if not state.hide_told then
        state.hide_told = true
        print('Press ESCAPE key to restore the freecam window')
    end
end

local function start_freecam()
    local ok, why = camera.free(true)
    if not ok then
        say("The free camera couldn't turn on: " .. tostring(why))
    end
end

local function draw_title(dl, x, y, pw, ctx)
    local cy = y + S(TITLE_H) / 2
    local lx = x + S(PAD)
    kit.icon_centred(dl, lx + S(5), cy, 'video', P.accent, 11)
    local title = 'Free camera'
    kit.text_mid(dl, lx + S(18), cy, title, P.white, fonts.semi, BODY + 2)
    local on = ctx.cs.on
    if ctx.pose[1] ~= nil then
        local left = lx + S(18) + kit.measure(title, fonts.semi, BODY + 2) + S(16)
        draw_pose(dl, x + pw - S(PAD) - S(46), cy + S(1), ctx.pose, ctx.cs.speed, left)
    end
    -- the minus hides the window (Escape shows it again: the free camera's own key, so only while it's on); with the camera off
    -- (the window opened by /freecam window) a power icon in its place turns it on; the X exits
    local bx = x + pw - S(PAD) - S(22)
    local pressed, over_left
    if on then
        pressed, over_left = kit.icon_button('##fc.hide', bx, cy, 'minus', 11, P.accent)
    else
        pressed, over_left = kit.icon_button('##fc.start', bx, cy, 'power', 11, P.accent2, P.accent)
    end
    local exit, over_exit = kit.icon_button('##fc.close', x + pw - S(PAD), cy, 'close', 11, P.rose)
    if over_left then
        kit.tooltip(on and TIPS.hide or TIPS.start)
    elseif over_exit then
        kit.tooltip(on and TIPS.exit or TIPS.close)
    end
    if exit then
        exit_freecam(ctx)
    elseif pressed and on then
        hide_window()
    elseif pressed then
        start_freecam()
    end
    kit.hline(dl, x, x + pw, y + S(TITLE_H), P.line)
end

local function draw_contents(dl, x, y, pw, ph, ctx)
    draw_title(dl, x, y, pw, ctx)
    local top = y + S(TITLE_H)
    draw_nav(dl, x, top + 1, ctx.nav_w, y + ph - top - 1, ctx)

    -- a part returns where it ended: one that draws more or less than it said it would is logged (once)
    local px, py = x + ctx.nav_w + S(PAD), top + S(PAGE_TOP)
    local ended = ctx.part.draw(dl, px, py, ctx.w, ctx, ctx.part)
    if ended ~= nil and math.abs(ended - (top + ctx.part_h)) > 1 then
        fail('layout', string.format('%s ended %.1f pixels from where it said', ctx.part.id, ended - (top + ctx.part_h)))
    end
    if ctx.status_h > 0 then
        draw_status(dl, px, top + ctx.body_h, ctx.w, ctx.status_h)
    end
end

-- the window's size at 100%: [freecam] width and height (no height, or one under what the page holds: as tall as that), read once
local function saved_size()
    if state.size == nil then
        local w = tonumber(vana.config.get('freecam', 'width') or '') or WIN_W
        local h = tonumber(vana.config.get('freecam', 'height') or '') or 0
        state.size = { math.max(MIN_W, w), math.max(0, h) }
    end
    return state.size
end

-- The resize corner, bottom right in the window's padding, as /vana's and API Explorer's: three short lines across it, lit under
-- the mouse; dragged, the window's corner follows the mouse (taken at the next frame: no narrower than MIN_W, no shorter than
-- the page holds), kept as it's let go
local function resize_corner(dl, x, y, pw, ph, screen_w, screen_h)
    local g = S(GRIP)
    local hovered, _, active = kit.hit('##fc.resize', x + pw - g, y + ph - g, g, g)
    if active then
        local mx, my = imgui.GetMousePos()
        state.grab = state.grab or { x + pw - mx, y + ph - my }
        local w = (mx + state.grab[1] - x) / kit.scale
        local h = (my + state.grab[2] - y) / kit.scale
        state.size = { math.floor(clamp(w, MIN_W, math.max(MIN_W, screen_w / kit.scale)) + 0.5),
                       math.floor(clamp(h, 0, screen_h / kit.scale) + 0.5) }
    elseif state.grab ~= nil then
        state.grab = nil
        vana.config.set('freecam', 'width', tostring(state.size[1]))
        vana.config.set('freecam', 'height', tostring(state.size[2]))
    end
    if hovered or active then
        imgui.SetMouseCursor(6) -- ImGuiMouseCursor_ResizeNWSE
    end
    local colour = kit.u32((hovered or active) and P.accent or P.dim)
    local right, bottom = x + pw - S(5), y + ph - S(5)
    for _, k in ipairs({ 4, 8, 12 }) do
        dl:AddLine({ right - S(k), bottom }, { right, bottom - S(k) }, colour, math.max(1, S(1.25)))
    end
    if hovered and not active then
        kit.tooltip(TIPS.resize)
    end
end

local function draw(now)
    local screen_w, screen_h = vana.ui.screen()
    screen_w, screen_h = (screen_w and screen_w > 0) and screen_w or 1920, (screen_h and screen_h > 0) and screen_h or 1080
    -- the animations' clock and the size, kept here (the /vana window isn't what runs them)
    local st = kit.st
    st.dt = math.max(0, math.min(0.1, now - st.last))
    st.last = now
    kit.compute_scale(now, screen_h, user_percent())
    if not fonts.ready then
        fonts.ready = true
        pcall(kit.load_fonts)
        return
    end
    -- (depth of field, the grade and Graphics are VanaCore's effects: greyed while they aren't running, /vana's Effects off, or
    -- the game's own renderer)
    local ok, info = pcall(vana.graphics.info)
    info = ok and type(info) == 'table' and info or {}
    local ctx = { now = now, cs = camera.state(), pose = { camera.pose() }, effects = info.effects == true,
                  d3d12 = info.running == 'd3d12' }
    local size = saved_size()
    local pw = S(size[1])
    measure_parts(ctx, pw)
    local ph = math.max(window_height(ctx), S(size[2])) -- (dragged taller than the page holds: the list reaches the bottom)

    local dw, dh, k = kit.display(screen_w, screen_h) -- ImGui's pixels, where it's drawn k times its size
    imgui.SetNextWindowPos({ dw - (pw + S(40)) * k, S(120) * k }, kit.FIRST_USE_EVER)
    imgui.SetNextWindowSize({ pw, ph }, 0)
    imgui.PushStyleVar(kit.VAR.WindowPadding, { 0, 0 })
    imgui.PushStyleVar(kit.VAR.WindowRounding, 0)
    imgui.PushStyleVar(kit.VAR.WindowBorderSize, 0)
    imgui.PushStyleVar(kit.VAR.ItemSpacing, { 0, 0 })
    if imgui.Begin('Free camera###vana_freecam', nil, kit.WINDOW_FLAGS) then
        local x, y = imgui.GetWindowPos()
        -- kept on the screen, as the /vana window is
        local cx = math.max(0, math.min(x, dw - pw * k))
        local cy = math.max(0, math.min(y, dh - ph * k))
        local clipped = false
        if cx ~= x or cy ~= y then
            imgui.SetWindowPos({ cx, cy }, 0)
            x, y = imgui.GetWindowPos()
            imgui.PushClipRect({ 0, 0 }, { dw, dh }, false)
            clipped = true
        end
        local dl = imgui.GetWindowDrawList()
        local radius = S(6)
        kit.fill(dl, x - 1, y, pw + 2, ph + 2, '#000000', radius + 1, 0, 0.35)
        kit.fill(dl, x, y, pw, ph, P.bg, radius)
        kit.outline(dl, x, y, pw, ph, P.border, radius)
        local fine, err = pcall(draw_contents, dl, x, y, pw, ph, ctx)
        if not fine then
            fail('drawing the window', err)
        end
        fine, err = pcall(resize_corner, dl, x, y, pw, ph, screen_w, screen_h)
        if not fine then
            fail('the resize corner', err)
        end
        if clipped then
            imgui.PopClipRect()
        end
    end
    imgui.End()
    imgui.PopStyleVar(4)
end

-------------------------------------------------------------------------------
-- Events and /freecam's words for the window, the weather and the time
-------------------------------------------------------------------------------

vana.events.on('present', function ()
    local now = vana.time.clock()
    local ok, err = pcall(function ()
        local on = camera.state().on
        if on ~= state.was_on then
            state.was_on = on
            -- /freecam shows the window with the camera, and takes it away with it
            if on and not state.open then
                state.open, state.auto = true, true
            elseif not on and state.auto then
                state.open, state.auto = false, false
            end
            if not on then
                state.hidden = false -- (Escape shows a hidden window only with the camera on: one of the player's own comes back)
                restore_scenery() -- the tree's far scenery goes with the free camera
                restore_fx()      -- and Effects' changes, the user's own put back
                anim_off()        -- and its Animation: the game's own motion back, the files it added taken off
                if weather ~= nil and weather.held() ~= nil then
                    set_weather(nil) -- and so does Weather's, the zone's own put back
                end
                if daytime ~= nil and daytime.held() ~= nil then
                    set_daytime(nil) -- and Time's, the zone's own hour back
                end
            end
        end
        -- the window opens shown, not hidden; shut with the camera off, it takes the tree's far scenery and Effects'
        -- changes with it (and at the start, those a game that ended with the free camera on left in vanacore.ini)
        if state.open and not state.shown then
            state.hidden = false
            state.page = 'view' -- (it opens on View, whichever page it was shut on)
        elseif not state.open and not on then
            restore_scenery()
            restore_fx()
            if anim ~= nil and (anim.active() or state.facing_was ~= nil) then
                anim_off()
            end
        end
        state.shown = state.open
        -- Animation's files as they finish loading, and off again after Stop (each frame while anything of its is on the
        -- character, the window shown or not)
        state.anim_loaded = anim == nil or not anim.active() or anim.loaded()
        wait_for_store(now)
    end)
    if not ok then
        fail('present', err)
    end
    if state.open and not state.hidden then
        ok, err = pcall(draw, now)
        if not ok then
            fail('drawing', err)
        end
    end
    -- Effects' changes this frame, taken up by the renderer at once (as /vana's sliders are, once a frame)
    if state.fx_dirty then
        state.fx_dirty = false
        pcall(vana.graphics.reload)
    end
    local got, io = pcall(imgui.GetIO)
    state.typing = got and io ~= nil and io.WantTextInput == true
end)

-- Escape with the free camera on and its window hidden (its minus) or shut (/freecam close): the window again (one that was
-- shut goes with the camera then, as /freecam's). Not while typing (the chat line, an
-- ImGui box) or with a game menu open: Escape is the game's then, to shut it. Taken, so the game doesn't also have it.
vana.events.on('key', function (wparam, lparam, blocked)
    if wparam ~= 0x1B or blocked or bit.band(lparam, 0xC0000000) ~= 0 then -- (a release, or a held key's repeat)
        return false
    end
    if (state.open and not state.hidden) or state.typing or not camera.state().on then
        return false
    end
    local world, target = vana.game.world(), vana.game.target()
    if (world ~= nil and world.chat_open) or (target ~= nil and target.menu_open) then
        return false
    end
    if not state.open then
        state.open, state.auto = true, true
    end
    state.hidden = false
    return true
end)

vana.events.on('command', function (e)
    local words = {}
    for word in e.command:gmatch('%S+') do
        words[#words + 1] = word
    end
    local command = words[1] and words[1]:lower() or nil
    -- (VanaCore's own /freecam, on or off, comes first and leaves these words to this addon)
    if command ~= '//freecam' and command ~= '/freecam' then
        return false
    end
    local what = words[2] and words[2]:lower() or nil
    if what == nil then
        return false
    end
    if what == 'window' or what == 'open' or what == 'close' then
        state.auto = false -- the player's own: the free camera going off doesn't take it away
    end
    if what == 'window' then
        if state.open and state.hidden then
            state.hidden = false -- hidden, the window shows rather than shuts
        else
            state.open = not state.open
        end
    elseif what == 'close' then
        state.open = false
    elseif what == 'open' then
        state.open = true
        state.hidden = false
    elseif what == 'weather' then
        -- /freecam weather <name|0-19|off>: a weather on this screen alone; alone, which it is and the names
        local wanted = table.concat(words, ' ', 3)
        local word = wanted:lower()
        if weather == nil then
            print("Free camera: Weather couldn't load (vanacore.log says why).")
        elseif wanted == '' then
            local held, now = weather.held(), weather.now()
            print('Free camera: the weather is ' .. (now ~= nil and weather.name(now) or 'not known yet')
                  .. (held ~= nil and (" on your screen (the zone's own is " .. weather.name(weather.zone()) .. ')') or " (the zone's own)")
                  .. '. /freecam weather <name or 0 to 19> shows another on your screen only, /freecam weather off puts the '
                  .. "zone's own back. Weathers: " .. weather.list() .. '.')
        elseif word == 'off' or word == 'zone' or word == 'real' or word == 'reset' then
            if weather.held() == nil then
                print("Free camera: the weather is already the zone's own.")
            end
            set_weather(nil)
        else
            local id, why = weather.find(wanted)
            if id == nil then
                print('Free camera: ' .. why .. '. Weathers: ' .. weather.list() .. ' (or 0 to 19), or off.')
            elseif set_weather(id) then
                local set = weather.in_zone(weather.zone_id())
                if set ~= nil and not set[id] then
                    print("Free camera: this zone's files have no look for " .. weather.name(id) .. ': it may look like clear '
                          .. 'skies here, or like another weather.')
                end
            end
        end
    elseif what == 'time' then
        -- /freecam time <hour|hh:mm|word|off>: an hour of the day on this screen alone, held; alone, which it is
        local wanted = table.concat(words, ' ', 3)
        local word = wanted:lower()
        if daytime == nil then
            print("Free camera: Time couldn't load (vanacore.log says why).")
        elseif wanted == '' then
            local held, now = daytime.held(), daytime.now()
            print('Free camera: the time is ' .. daytime.name(now)
                  .. (held ~= nil and (", held on your screen (the zone's own is " .. daytime.name(daytime.zone()) .. ')') or " (the zone's own)")
                  .. '. /freecam time <' .. daytime.words() .. '> holds another on your screen only, /freecam time off brings '
                  .. "the zone's own back.")
        elseif word == 'off' or word == 'zone' or word == 'real' or word == 'reset' then
            if daytime.held() == nil then
                print("Free camera: the time is already the zone's own.")
            end
            set_daytime(nil)
        else
            local minute, why = daytime.find(wanted)
            if minute == nil then
                print('Free camera: ' .. why .. '. Times: ' .. daytime.words() .. ', or off.')
            else
                set_daytime(minute)
            end
        end
    else
        return false
    end
    return true
end)

vana.events.on('unload', function ()
    restore_scenery()
    restore_fx()
    anim_off()
    if weather ~= nil then
        weather.off(true)
    end
    if daytime ~= nil then
        daytime.off()
    end
end)
