# 18. Widgets: boxes in the game's 3D space

A `vana.ui` box (text, rectangle or picture) normally sits at a fixed place on the screen, drawn over everything. A **widget**
is the same box placed in the game's 3D space instead: at a character's nameplate, or at a point in the world. VanaCore draws
it in the pass that draws the names over heads, at a depth the world's own depth tests, so **walls hide it as they hide a
name**, and the effects, DLSS and frame generation treat it as they treat a name. That is what an addon cannot do alone: the
world's depth is in VanaCore's own renderer, out of reach of an addon's draws.

There are two levels. The simple one puts a box where a name would be (`vana.world.attach`). The advanced one puts it at any
point of the world (`vana.world.place`), over or under the interface, behind walls or not. Both go through `vana.world`.

`vana.world` also has what an addon marking things in the world needs beside its boxes: [rings of light and
waymarks](#rings-of-light-on-the-ground-vanaworldmarks) drawn on the ground by the scene effects (`vana.world.marks`), [the
ground under a pixel](#where-is-a-point-vanaworldto_screen-vanaworldvisible-and-vanaworldpick) for putting one down with the
mouse (`vana.world.pick`), [where a name is](#where-a-name-is-vanaworldname_at) on the screen (`vana.world.name_at`),
[lights of your own](#lights-of-your-own-vanaworldlights) lighting the world round them (`vana.world.lights`), and [a glow on
a character's weapons and armour](#a-glow-on-weapons-and-armour-vanaworldglow) (`vana.world.glow`), [a character in a window of yours](#a-character-in-a-window-vanaworldportrait) (`vana.world.portrait`), [weapon trails](#weapon-trails-vanaworldtrail), [light sabers](#light-sabers-vanaworldsaber), [elements](#elements-vanaworldelement) and [sparks](#sparks-vanaworldsparks).

```lua
local star = vana.ui.text({ text = '*', size = 18, color = '#FFD040', background = '#00000000' })
vana.world.attach(star, vana.game.target().index, { side = 'above' })   -- over the target's name
vana.world.detach(star)                                                  -- back to the screen at star.x, star.y
```

A placed box is not drawn at its `x` and `y` any more. `box.visible`, `box.opacity`, `box:set{...}` and `box:destroy()` work as
they always do (destroying it ends its placement). One box has one placement: placing it again changes it.

**Needs** the renderer `d3d11` or `d3d12` for the world's camera (`vana.world.place`, `to_screen`, `visible`, `pick`,
`name_at`), and its scene effects for `marks`. `attach` works with any renderer that VanaCore's name hooks find.
`name_at` and `marks` need **VanaCore 0.8.218 or later**; `pick` and the marks' `shape`, `height` and `glyph` 0.8.219 or
later (`vana.world.pick` is `nil` before, and an older VanaCore draws a waymark as a plain ring). Hide the game's own names with
[`vana.gameui.hide('nameplates')`](07-game-interface.md#nameplates) when the widgets replace them.

The API Explorer (`/addon load apiexplorer`, `/api`) has a **Widgets (vana.world)** group: run each entry to see a box at a
nameplate, in front of you, or over the interface, a beam of light standing on the floor (an RPG marker made of boxes,
its column laid in the world so it stands up from every side), waymarks on the ground, a ring following the mouse over the ground, or where the target's name is, and edit the code to try
the options.

## At a nameplate: `vana.world.attach`

```lua
vana.world.attach(box, index [, options])
```

`index` is the character's target index (`0` to `4095`, as `vana.game.entity(index)` takes). The box is drawn after that
character's name, positioned from the name's edges. It is drawn **only for characters the game gives a name** (its own name
display setting, and the distance it stops drawing names at). While the name is hidden (the player's `[graphics]
nameplates.hide*` settings, or `vana.gameui.hide('nameplates')`) the name is still laid out for its place and the widget is
drawn there; only the letters are left out.

| Option | Default | |
|--------|---------|---|
| `side` | `'above'` | Which edge of the name the box sits on: `'above'`, `'below'`, `'left'`, `'right'`, or `'over'` (centred on it) |
| `x`, `y` | 0 | Pixels from there, right and down (the scene's pixels: those of `vana.ui`) |
| `scale` | 1 | The box's size times this |
| `distance` | `false` | `true`: the box grows and shrinks with the name, as the name does with its distance |
| `walls` | `true` | `false`: not hidden by walls (drawn over the world, under the interface) |

## At a point in the world: `vana.world.place`

```lua
vana.world.place(box, x, y, z [, options])
```

`x`, `y`, `z` are a position as `vana.game.entity` has it: `x` and `y` across the ground, `z` the height, the game's way
round: **up is a smaller `z`** (2 yalms over the point is `z - 2`; the `up` option does this for you).

| Option | Default | |
|--------|---------|---|
| `up` | 0 | Yalms above the point |
| `pivot` | `'bottom'` | Which part of the box sits on the point: `'bottom'` (a marker standing on it), `'center'`, `'top'`, `'left'`, `'right'` |
| `x`, `y` | 0 | Pixels from there, right and down |
| `scale` | 1 | The box's size times this |
| `distance` | 0 | Above 0: the box is its own size at this many yalms from the camera, bigger nearer and smaller farther (a quarter to four times) |
| `range` | 0 | Above 0: not drawn farther than this many yalms from the camera |
| `over_ui` | `false` | `true`: drawn over the game's windows and your ImGui windows, not under them |
| `walls` | `true` | Whether walls hide it |
| `facing` | `'camera'` | `'camera'`: a picture facing the screen. `'upright'`, `'ground'` or `'wall'`: laid in the world ([below](#laid-in-the-world-facing)) |
| `heading` | 0 | Laid on the `'ground'` or a `'wall'`: which way it's turned, radians as `vana.game.entity`'s `heading` |
| `width`, `height` | 0 | Laid in the world: its size in yalms. One of them: the other follows the picture's shape; neither: 1 yalm across |
| `toward` | 0 | Yalms toward the camera (negative: away). Facing the camera, on the ground or a wall: it only counts as that much nearer for the walls (the same pixels). `'upright'`: it stands out from its line, level, toward the camera: a column's front, or with a negative value its back |

**Under the interface (`over_ui = false`)** the box is drawn into the world in the names' pass, just before the names (a name
goes over a box). `walls = true` hides it per pixel by the world's depth (the part of it behind a pillar is cut off, as a
name's would be); `walls = false` draws it over the world, always.

**Over the interface (`over_ui = true`)** the box is drawn after the game's windows, the ImGui windows and every `vana.ui` box
(whatever its `layer`). It has no depth
of its own there, so `walls = true` hides the whole box when the zone's collision (walls, floors, doors) is between the camera
and the point (`vana.world.visible`), and shows it where that isn't known. It follows the interface being hidden (F11).

### Laid in the world: `facing`

A box facing the camera is a picture over the point: it looks the same from every side, so a tall one (a column of light)
stands up the screen however the camera looks at it, and from above it seems to lie across the floor. With `facing`, the
box is laid in the world instead, a flat card with a size in yalms, its four corners points of the world: it has the world's
perspective, and walls hide the part of it behind them.

```lua
local beam = vana.ui.rect({ width = 32, height = 192, radius = 16, color = '#40C8FF60' })
vana.world.place(beam, e.x, e.y, e.z, { facing = 'upright', width = 1, height = 6 })        -- a column 6 yalms tall
local pool = vana.ui.rect({ width = 32, height = 32, radius = 16, color = '#40C8FF40' })
vana.world.place(pool, e.x, e.y, e.z, { facing = 'ground', width = 2.5, pivot = 'center', up = 0.05 })   -- a disc on the floor
local sign = vana.ui.text({ text = 'This way' })
vana.world.place(sign, e.x, e.y, e.z, { facing = 'wall', heading = e.heading, height = 0.5, up = 2 })   -- facing your way
```

- `'upright'`: stands on the point and turns round its upright line to face the camera, as a beam or a post would be drawn.
  From the side it stands up; from above it is seen end on, short (a glow on the ground under it reads as its foot). A
  column round someone standing in it is two cards: `toward = -r` behind them and `toward = r` in front (r its radius), so
  they are inside it, not cut by one card through their middle.
- `'ground'`: lies flat, its top toward `heading` (0: east).
- `'wall'`: stands on the point facing `heading`, like a sign; from behind it is seen mirrored, as a pane of glass is.

`pivot` is the part of the card on the point (`'bottom'`: standing on it; `'center'` for one centred on it), `up` lifts the
point, `scale` multiplies the size, and `range` and `walls` work as for any box. The size is in yalms, so `distance`, `x`
and `y` (pixels) don't apply, and a laid box is always drawn in the world, under the interface (`over_ui` doesn't apply).
The picture's pixels are only its shape and how sharp it is: a 32 by 192 rect laid 1 by 6 yalms is a column. For the
walls, a laid box counts as a little nearer the camera than it is (0.08 yalms and 1.5% of its distance; it covers the same
pixels), so the ground or wall it lies on doesn't cut through it or flicker over it as the camera moves (uneven ground, frame
generation's made frames); what stands on it still hides it. A card whose
corner is behind the camera isn't drawn. `vana.world.update` changes `facing`, `heading`, `width` and `height` like the other
options, so a card can turn or grow every frame.

## Where is a point: `vana.world.to_screen`, `vana.world.visible` and `vana.world.pick`

```lua
local sx, sy, distance = vana.world.to_screen(x, y, z)   -- the interface's pixels, or nil
local clear = vana.world.visible(x, y, z)                -- true, false, or nil
local gx, gy, gz = vana.world.pick(mouse_x, mouse_y)     -- the ground under a pixel, or nil
```

`to_screen` gives the point in the pixels `vana.ui` uses and how far in front of the camera it is; `nil` behind the camera, past
its planes, far off the screen, or before the world has a camera. `visible` asks the game's collision whether a line from the
camera to the point meets the zone; `nil` where that isn't known (no camera yet, the zone's collision isn't loaded). It is the
zone's collision, not what is drawn: a tree or a prop without collision doesn't block it. `pick` goes the other way: the point
of the zone under a pixel, where the camera's line through it first meets the zone's collision (the ground, a floor, a wall), as
`vana.game.entity` has positions (`z` the height), for putting something down where the pointer is; `nil` when nothing is met
within 150 yalms, or the collision isn't there. The same collision: a pick through a tree without it lands on the ground under
it, and a monster or a player isn't met (they aren't in it).

## Changing a widget every frame: `vana.world.update`

```lua
vana.world.update(box, { y = -20, walls = false })    -- only what is given changes
local now = vana.world.placement(box)                 -- how it is placed: the options, and `index` or `at`; nil if not
```

`placement` gives `x`, `y`, `scale`, `walls`, then for a box at a name `side`, `distance` (a boolean) and `index`, and for
a box at a point `up`, `distance`, `range`, `over_ui`, `facing`, `heading`, `width`, `height`, `toward` and `at` (`{ x, y, z }`).
`pivot` isn't read back. (A VanaCore from before `facing` gives no `facing`: an addon can tell from that.)

Placing a box (`attach`, `place`) once and then changing it is the cheap way to keep a plate in step with the game.

- **What shows** (a text box's text, a rectangle's `width`, `height` and `color`, a picture's `file`) is changed on the box with
  `box:set{...}` or `box.text = ...`. The picture is remade only when that changed, so a bar whose width follows HP costs a
  little only on the frames HP moves.
- **How it is placed** is changed with `update`: the options of the box's own kind, so a box moves without being placed
  again. A box at a name takes `x`, `y`, `scale`, `walls`, `side`, `distance` and `index` (another character's name); a
  box at a point `x`, `y`, `scale`, `walls`, `up`, `pivot`, `distance`, `range`, `over_ui`, `facing`, `heading`, `width`,
  `height`, `toward` and `at` (`{ x = ..., y = ..., z = ... }`, another point). The other kind's options are ignored (`update` doesn't turn one kind into the other), and
  updating a box that isn't placed is an error. `walls` can be changed at any time: `false` for the target's plate
  so it stays visible through walls, `true` for the rest.
- **A stack of boxes** at one name is one `attach` per box, each with its own `y` from the name's edge; boxes are drawn in the
  order they were placed, so the one placed last is on top.
- **Every placed box**, at a name or at a point, is drawn in the order it was **first** placed: placing it again keeps
  its turn, and its `layer` doesn't count. `detach` it (or make it again) to put it on top.
- Calling `attach` or `place` again on a placed box **replaces** its placement: the options you give, and every other option at
  its default. To change some options and keep the rest, use `update`.

A full example, with a bar, a tag and a marker, is [plates](examples/plates.md): `/addon load example-plates`.

## Putting a box back

```lua
vana.world.detach(box)
```

The box is drawn at its `x` and `y` again.

## Things to know

- **A frame behind, a pixel off.** The widgets are placed from the camera of the frame being drawn, so they stay on their
  point while the camera moves. With frame generation the frames between are moved as a name's are.
- **Pictures are made as the box changes.** A box whose text changes every frame is remade every frame; change it when it
  changes.
- **The Ashita `Nameplate` plugin** is held off while any widget is placed (it rewrites the same code); it loads again when
  the last one is gone.
- **Positions are the game's.** `z` is the height as the game stores it, and `up` lifts a point; put a marker over an NPC at
  `entity.x, entity.y, entity.z` with `up` of its height.

## Where a name is: `vana.world.name_at`

```lua
local x, top, bottom = vana.world.name_at(index)   -- nil when its name wasn't drawn in the last moments
```

For an addon that draws by a name with its own drawing (ImGui, `vana.ui` boxes placed by hand) rather than attaching a
box: the target's place across the screen (its name is centred on it) and the letters' top and bottom, in the interface's
pixels (`vana.ui.screen`'s), as the game drew the name over target `index` within the last 300 ms. A mark drawn just over `top` sits where the game puts the name,
which is the right height for any model; the top of a model's bounding box isn't (a dragon's raised wings are far over its
head). `nil` while the name isn't drawn: too far, hidden by the nameplates settings, or the names aren't VanaCore's to see.
`vana.game.entity(index)` has the same three as `name_x`, `name_top` and `name_bottom` (VanaCore 0.8.224 or later).

## Rings of light on the ground: `vana.world.marks`

```lua
vana.world.marks({
    { x = e.x, y = e.y, z = e.z, radius = 1.2, color = '#FFD040' },
    { x = f.x, y = f.y, z = f.z, radius = 0.8, color = '#5BE0FF', strength = 0.6 },
    { x = 10, y = -20, z = 0.5, radius = 1.5, color = '#FF4F6A', shape = 'square', height = 6, glyph = '1' },  -- a waymark
})
vana.world.marks()   -- off
```

A ring of light on the ground under something, in a colour of yours: a bright line with a glow round it and a faint pool
inside, breathing, and a ripple going out from it now and then. With a `height`, a column of light rises from the ring to
that height, in streaks drifting upward and thinning to nothing at the top: a waymark, telling people where to stand. The
list is your addon's whole set each time (so a mark that has gone is left out of the next call); `nil` or an empty list
takes them all off, and unloading does too. Each ring:

- `x`, `y`, `z`: its centre as the game has positions (`entity.x`, `entity.y`, `entity.z`; `z` the height), the ground
  under the thing's feet.
- `radius`: in world units, 0.1 to 50 (1); a monster's `hitbox_size` is a fair start.
- `color`: `'#RRGGBB'` (white).
- `strength`: how strongly it's drawn, 0 to 4 (1); 0 isn't drawn.
- `shape`: `'round'` (the default), or `'square'`, a square of that half-width.
- `height`: the column of light over it, in world units, 0 to 30 (0: none). Six to ten reads well on a character.
- `glyph`: a sign over the column's top (over the ring, with no column): `'A'`, `'B'`, `'C'`, `'D'`, `'1'`, `'2'`, `'3'` or
  `'4'` (`'a'` is `'A'`), as FFXIV's waymarks have them, drawn as strokes facing the camera in the ring's colour;
  `glyph_size` half its height in world units, 0.1 to 10 (0.8); `glyph_height` how high over the ring its centre floats,
  world units, 0 to 30 (0, the default: just over the column's top, or a little over the ring without one; FFXIV's hang
  about 5 up).

Numbers past their ends are held to them. A `shape` other than `'round'` or `'square'`, a `glyph` that isn't one of the
eight, a `color` that isn't `'#RRGGBB'` or an entry that isn't a table is an error naming the entry, and none of the list
is taken (the marks drawn before stay).

Unlike a box, a ring isn't a picture: the scene effects draw it from the scene's own depth, onto whatever ground the
scene has there. So it lies on a slope, and what stands in front of it (the monster it's under, a character between it
and the camera) hides that part of it, as a decal would. The column is light in the air, cut the same way: someone
standing in it is lit in front of it and hides what's behind them, and it shows against the sky. The glyph is cut by the
depth too: whatever stands between the camera and it hides it, where a sign drawn over the screen would sit over them.
A name or anything else over the column is yours to draw (project the top, `z - height` as the game has heights). The first 16 rings of every addon's together are drawn, those
within 70 units of the camera, fading out past 50. On the game's own Direct3D 8 (no scene effects) nothing is drawn:
`vana.graphics.info().active` is false there, and an addon can draw its own over the screen instead.

## Lights of your own: `vana.world.lights`

```lua
local me = vana.game.entity(vana.game.party().members[1].target_index)
vana.world.lights({
    { x = me.x, y = me.y, z = me.z - 2, radius = 8, color = '#FFB060' },                  -- a lantern over you, with shadows
    { x = 10, y = -20, z = -1, radius = 5, color = '#60A0FF', intensity = 2, shadows = false }, -- a glow, no shadows
    { x = 0, y = 0, copy = true, shadows = false },  -- a copy of the lamp nearest (0, 0), at its height
})
vana.world.lights()   -- off
```

Point lights placed in the world, lit exactly as the zone's own lights are (the same point lights as every other light
VanaCore adds: [docs/reference.md](../reference.md), Graphics > Point lights). The list is your addon's whole set each time;
`nil` or an empty list takes them all off, and unloading does too. Each light:

- `x`, `y`, `z`: where it is, as the game has positions (`z` the height, up smaller: 2 over someone's feet is `z - 2`).
- `radius`: how far its light reaches, world units, 0.5 to 60 (10). It fades smoothly to nothing there.
- `color`: `'#RRGGBB'` (white).
- `intensity`: 0 to 10 (1): 1 is as bright as one of the zone's own lights of that colour. Lamp Light (`elight_lamp`) scales it
  as it scales those.
- `shadows`: off by default. `true` uses Graphics > Shadows' Strength, `false` disables shadows, or give a fixed strength from 0 to 1.
  On a `flame` entry, omitting `shadows` leaves the place's lamp setting in effect.
- `source_radius`: the light's disc, world units, 0 to 3: how soft its shadows' edges are (as Graphics > Shadows' Softness).
- `character_reach`: how far from it the characters' shadows reach, world units (5).
- `copy`: `true` takes the colour, brightness and reach of the zone's own light nearest it across the ground, within 12
  units (none that near: no light), and its height when `z` is left out. It lights while that one does: a street lamp's
  copy goes out by day. `color`, `radius` and `intensity` given change the copy.
- `dim`: with `copy`, how bright the zone's own light it copies is itself from then on, times this, 0 to 10 (1).
- `flame`: `true` adds no light: the flame VanaCore lights by (a fireplace's, a brazier's) within 3 units of `x`, `y` is
  `intensity` times as bright and tinted by `color` (left out: its own colour).

A `color` that isn't `'#RRGGBB'`, a light with no `x` and `y` (or no `z`, unless it's a copy or a flame), an entry that isn't a table or
more than 64 lights is an error naming the entry, and none of the list is taken (the lights set before stay).

Your lights, VanaCore's own (`addons\vanacore\vana\data\lights.json`) and every other addon's share the zone's own lights'
24 places, the nearest the camera lit. They need the renderer `d3d12` with the lamps on (/vana > Graphics > Lighting, Indoor &
Dungeon Lighting); elsewhere nothing is lit. **VanaCore 0.9.48 or later** (`vana.world.lights` is `nil` before).

## A glow on weapons and armour: `vana.world.glow`

```lua
local me = vana.game.party().members[1].target_index
vana.world.glow(me, { slots = { 'main', 'sub' }, color = '#FF6A20', strength = 1.5 })
vana.world.glow(me)   -- off that character
vana.world.glow()     -- off everyone this addon has glowing
```

A glow in a colour of yours round a character's weapons, or any piece of what they wear, following its own shape as it moves. Only
the player's own game shows it. `index` is the character's target index: the player's own, or anyone else's.

- `slots`: which pieces, a list of `'main'`, `'sub'` (the other hand's weapon), `'shield'`, `'ranged'`, `'head'`, `'body'`, `'hands'`,
  `'legs'`, `'feet'` and `'face'` (the face with its hair). Left out: main and sub. A slot with nothing in it, or whose weapon the
  game isn't showing, has no glow.
- `color`: `'#RRGGBB'` (white).
- `match`: `true` for each part in its own texture's colours in place of `color`.
- `strength`: 0 to 4 (1). 0 shows nothing.
- `size`: how far it reaches, 0.25 to 3 times the usual (1). Up to four sizes show at once; any more go with the nearest of them.
- `start`, `finish`: the part of a weapon in either hand that glows, from 0, the end by the hand, to 1, its tip (0 and 1: all of it).
  At least 0.05 apart. Other pieces glow whole. Newer than the rest: there when `vana.world.weapon_parts` is `true`.
- `resolution`: how finely the glow is drawn, 1 to 4 (2). Finer keeps closer to the shape and costs the graphics card more. It's
  one for the whole screen: the finest asked for.
- `pieces`: a look for each piece in place of `slots`, by its name:

```lua
vana.world.glow(me, { resolution = 3, pieces = {
    main = { color = '#FF6A20', strength = 1.5 },
    body = { match = true, strength = 0.6, size = 0.8 },
} })
```

It returns `true` when that character is there, else `false`, and nothing is kept for one who isn't. Each call replaces this addon's
glow on that character. It costs next to nothing to call every frame, so breathing and flares are a new `strength` each time:

```lua
vana.on('present', function()
    local party = vana.game.party()
    local me = party and party.members[1]
    if me == nil then return end
    local breath = 1.2 + 0.5 * math.sin(vana.time.clock() * 2)
    vana.world.glow(me.target_index, { color = '#FF6A20', strength = breath })
end, 'weapon_glow')
```

A character who goes out of range or a zone change ends the glow: ask again when they're back (calling it each frame does). Unloading
the addon takes all of its glows off. Where two addons have the same weapon glowing, the stronger one shows.

What hides a weapon hides its glow. The look is VanaCore's own and doesn't follow the player's trust and avatar glow
settings. An option that's wrong (a slot not in the list above, a `color` that isn't `'#RRGGBB'`) is an error, and the glow set before
stays. It needs the renderer `d3d12` or `d3d11`; with any other nothing shows. **VanaCore 0.9.90 or later**
(`vana.world.glow` is `nil` before). `match`, `size`, `resolution`, `pieces` and the armour's slots are newer: they're there when
`vana.world.trail` is.

## A character in a window: `vana.world.portrait`

```lua
local imgui = vana.imgui
vana.on('present', function()
    local party = vana.game.party()
    local me = party and party.members[1]
    if me == nil or not me.active then return end
    if imgui.Begin('Character portrait') then
        local picture = vana.world.portrait(me.target_index, 300, 460, { pose = 'idle', angle = 20 })
        local x, y = imgui.GetCursorScreenPos()
        if picture then
            imgui.GetWindowDrawList():AddImage(picture, { x, y }, { x + 300, y + 460 })
        end
        imgui.Dummy({ 300, 460 })
    end
    imgui.End()
end, 'portrait')
```

A picture of one character alone, with what they wear and hold, as a texture for ImGui's `AddImage`. It's the character as the game
draws them, so a change of gear shows at once. What's round them is see-through: draw your own background first. The light is the
same day and night. `index` is the character's target index: the player's own, or anyone else's in range.

- `width`, `height`: the size you draw it at, in pixels, 16 to 1024. The texture is finer than that where there's room.
- `view`: `'body'` (all of them) or `'head'`. The camera frames either by itself, for any race.
- `angle`: how far round them it's seen from, in degrees: 0 from the front, 90 from their right, 180 from behind.
- `pitch`: how far from above, in degrees, -60 to 60 (0).
- `zoom`: 0.25 to 8 (1). `light`: how bright, 0 to 3 (1).
- `pose`: `'live'` follows everything they do; the camera stays on them, and is far enough back for a run or a swing to fit.
  `'idle'` shows them standing idle, breathing, whatever they're doing: running, fighting, riding, casting or sitting, with no weapon
  drawn and no mount. It's a drawing of its own, in what they wear at that moment. A monster or an NPC that isn't a player's race shows as it is
  until it has been seen standing idle once.

Call it every frame you show it, and use what it returns in that frame only. Without a picture it returns `nil` and why: not drawn yet
(the first frame or two), nobody there, the renderer isn't `d3d12` or `d3d11`, or too many at once. An addon can have 4 pictures, and all
of them 8; one character has a picture for each `view` and `pose`. One not asked for is let go after a few seconds, and all of an
addon's when it unloads. Each costs about what drawing that character once more does, and an idle one about twice that. In an addon for older versions too, look for
`vana.world.portrait` first: it's `nil` there.

## Weapon trails: `vana.world.trail`

```lua
vana.world.trail(me, { color = '#FFB060', color2 = '#FF3A10', time = 0.3 })
vana.world.trail(me, { pieces = { main = { style = 'lightning', color = '#B8A8FF' }, sub = { style = 'flame', color = '#FFB040' } } })
vana.world.trail(me)   -- off that character
vana.world.trail()     -- off everyone this addon has one on
```

A trail of light after a character's weapon as it swings; one that's carried, or held still, leaves none. It starts at the hand
and goes to the tip of the weapon, as long as the one that's held is.

- `slots`: `'main'`, `'sub'` or both (both).
- `color`, `color2`: as it starts, and as it fades (`color`). `'#RRGGBB'`.
- `start`, `finish`: the part of the weapon that leaves it, from 0, the end by the hand, to 1, its tip. Without `start` it's from the hand
  itself, which on an axe or a polearm is some way up the shaft; without `finish` it's to the tip. At least 0.05 apart. On a light saber
  they're parts of its blade.
- `length`: how far from the hand the tip is taken to be, 0.1 to 5 yalms, in place of the weapon's own. On a light saber it's the saber's.
- `start`, `finish` and the weapon's own length are there when `vana.world.weapon_parts` is `true`. A VanaCore from before takes every
  weapon to be 1.1 yalms long without `length`.
- `time`: seconds until it's gone, 0.05 to 2 (0.3).
- `strength`: 0 to 4 (1).
- `style`: what it looks like (`'soft'`):
  - `'soft'`: a sheet of light, faint by the hand and bright at the tip.
  - `'edge'`: a clear sheet with a thin bright edge where the tip went.
  - `'flame'`: solid at the blade, torn behind it like a flame.
  - `'brush'`: the strokes of a dry brush, one of them past the tip.
  - `'stars'`: points of light that stay where the blade left them and drift down as they fade.
  - `'mirror'`: the scene turned round, as in a polished blade, with a bright edge. The colours only tint it.
  - One to go with each [element](#elements-vanaworldelement): `'ice'` cracks and breaks away, `'wind'` is streaks, `'stone'` is stones
    and dust that fall, `'lightning'` is bolts, `'water'` bends what's behind it and has foam at its edge, `'light'` is rays and stars,
    and `'shadow'` is dark smoke with a glowing edge. Fire's is `'flame'`.
- `follow`: `true` for the colour the weapon glows in, as it is each frame, in place of `color` and `color2`: that of
  `vana.world.glow`, whichever addon's shows, or of the light saber in that hand. For a glow with `match` it's the weapon's textures'
  own colour. A weapon that doesn't glow keeps `color` and `color2`. (false)
- `pieces`: another trail for each hand, in place of `slots` and the options above: `main` and `sub`, each a table with any of the
  rest. A hand it doesn't name has none. It came later: a VanaCore of 0.9.103 or before doesn't know it.

Like a glow it's kept until it's taken off, the character leaves or the addon unloads, and it returns whether they're there.

## Light sabers: `vana.world.saber`

```lua
vana.world.saber(me, { color = '#2F80FF', color2 = '#FF2020', lit = fighting })
```

A light saber in place of a character's weapon, which isn't drawn while it's on. Called and kept as a trail is.

- `slots`: `'main'`, `'sub'` or both (both). A hand with no weapon in it has none.
- `color`, `color2`: the main hand's (blue), and the other hand's (`color`).
- `length`: the blade's, 0.2 to 5 yalms (1.1). `width`: 0.25 to 4 times the usual (1).
- `strength`: how strongly it glows, 0 to 4 (1.5). `resolution`: as the glow's.
- `hilt`: which hilt (`'classic'`), or `false` for the blade alone. `hilt2`: the other hand's (`hilt`). Before 0.9.104 there was one
  plain hilt, and `hilt` was only `true` or `false`.
  - `'classic'`: a steel tube with rubber strips, a control box and a flared mouth cut at a slant.
  - `'curved'`: slim, bent at the grip, chrome and black.
  - `'necked'`: a thin copper neck behind a wide mouth, and a ribbed grip.
  - `'dark'`: black and gunmetal, with fins and long teeth round the blade.
  - `'ancient'`: brass, the grip wound with leather.
  - `'cross'`: rough steel with a short blade to each side.
- `shape`: another weapon made of light in place of the plain blade (`'default'`): `'dagger'`, `'sword'`, `'greatsword'`, `'axe'`,
  `'greataxe'`, `'scythe'`, `'polearm'`, `'katana'`, `'greatkatana'`, `'club'`, `'staff'` (a blade out of each end) or `'claws'`. It's
  the same whatever is equipped. `shape2`: the other hand's (`shape`). At a `length` of 1.1 each is about as big as the game's own; more
  or less makes all of it bigger or smaller. Those on a shaft keep the hilt where it's held, claws have none, and with `hilt` `false`
  the shaft is of light too. It came with the hilts, in 0.9.104.
- `lit`: `false` draws the blade in, and `true` out again; its hilt stays (`true`).
- `length2`, `width2`, `strength2`, `lit2`: the other hand's (those of the main hand). Newer than the rest: a VanaCore from before
  them gives both hands the main hand's.

## Elements: `vana.world.element`

```lua
vana.world.element(index, { slots = { 'main' }, element = 'fire' })
vana.world.element(index, { pieces = {
    main = { element = 'lightning' }, sub = { element = 'fire' }, body = { element = 'water', amount = 0.5 },
} })
vana.world.element(index)   -- off again
vana.world.element()        -- every one of this addon's off
```

Fire, ice or another element on the character's weapons or armour at target index `index`, all the time and not only in a swing. It's
born on the piece's own triangles as they stand that frame, so it fits any weapon, and it's left behind a little as the piece moves. A
[light saber](#light-sabers-vanaworldsaber) in the weapon's place has it on its blade.

- `slots`: a list of `'main'`, `'sub'`, `'shield'`, `'ranged'`, `'face'`, `'head'`, `'body'`, `'hands'`, `'legs'` and `'feet'`
  (`{ 'main', 'sub' }`).
- `element`:
  - `'fire'`: flames and embers.
  - `'ice'`: cold mist that rolls down off it, crystals grown on it and snowflakes.
  - `'wind'`: ribbons of wind and leaves going round it.
  - `'earth'`: stones on it and round it, and dust and grit that fall from it.
  - `'lightning'`: a crackling light all over it, bolts from place to place, and sparks.
  - `'water'`: water that runs down it, ribbons of it going round, and drops that hang and fall.
  - `'light'`: rays that rise from it, and stars.
  - `'dark'`: black smoke and violet flames.
- `color`: `'#RRGGBB'` for a colour in place of the element's own.
- `amount`: how much of it there is, 0.25 to 3 (1). `size`: how large its flames, crystals and drops are, 0.5 to 2.5 (1).
- `strength`: how bright its light is, 0 to 2 (1). What isn't light (ice, stones, drops, leaves, smoke) stays as it is.
- `speed`: how fast it burns, falls and goes round, 0.1 to 3 (1).
- `start`, `finish`: the part of a weapon in either hand, or of a light saber's blade, that has it: from 0, the end by the hand, to 1,
  its tip (0 and 1: all of it). `start = 0.25` leaves the handle of most swords bare. At least 0.05 of it has it. A shield, a ranged
  weapon and armour always have it all over.
- `pieces`: another element for each piece, in place of `slots` and the options above: a table by slot name, each with `element` and
  any of the rest. A piece it doesn't name has none.

It stays until it's taken off, the addon unloads or the character is gone, and returns whether the character is there. It needs the
renderer `d3d12` or `d3d11`, as the glow does, and a **VanaCore newer than 0.9.103** (`nil` before).

## Footprints: `vana.world.footprints`

```lua
vana.world.footprints(index, { shape = 'paws', color = '#40C0FF', effect = 'fire' })
vana.world.footprints(index, { picture = addon.path .. '\\cat.png', color = '#FFFFFF' })
vana.world.footprints(index)   -- no more of them; those there are fade
vana.world.footprints()        -- every one of this addon's off
```

A footprint each time a foot of the character at target index `index` lands: in a walk, a run, a side step or a dance. When it lands is
read from the model itself as the game draws it, so the print is where the foot is and points as it does. It's cut to the zone's own
ground, so it lies along slopes and stairs.

- `shape`: `'boots'`, `'feet'`, `'paws'`, `'chocobo'`, `'claws'`, `'hooves'`, `'hearts'`, `'stars'`, `'flowers'`, `'skulls'`,
  `'snowflakes'`, `'notes'`, `'crystals'`, `'moons'` (`'boots'`).
- `picture`: a `.png` of yours in place of a shape, its whole path, 2048 pixels or less each way. Its top is where the toes point, and it's
  seen the same way round for each foot. Eight are kept at a time, everyone's together. One that can't be read is an error.
- `color`: `'#RRGGBB'`. A picture's own colours are multiplied by it: `'#FFFFFF'` leaves them alone. `rainbow`: `true` has each step in
  the next colour of the rainbow.
- `paint`: `true` for paint on the ground, lit as the ground is, and not light.
- `effect`: what rises from each step, one of `'none'`, `'fire'`, `'ice'`, `'lightning'`, `'water'`,
  `'flowers'`, `'stars'`, `'smoke'` (`'none'`). Flowers and stars are in the print's colour, the rest in their own.
- `size`: 0.25 to 4 (1: as large as the foot). `strength`: 0 to 3 (1). `life`: how many seconds each stays, 1 to 60 (8), the last third
  of it fading.

There are none on a mount, on a boat or an airship, or of a character who isn't being drawn. 160 are kept for each character, 900 in
all, the oldest gone first. Those on the ground go when the zone changes.

It stays on until it's taken off, the addon unloads or the character is gone, and returns whether the character is there. It needs the
renderer `d3d12` or `d3d11`, as the glow does, and a **VanaCore newer than 0.9.103** (`nil` before).

## Sparks: `vana.world.sparks`

```lua
vana.world.sparks(target, { from = me, blow = 1, color = '#FFC060', amount = 28 })
```

Sparks where a blow lands on the character or monster at target index `target`, once for each call. The server says a blow has hit
before its swing is seen, so they wait for the weapon in `hand` of the attacker, `from`. Its line is traced against the target's model as
it swings, every triangle of it as it stands that frame, and the sparks fly from where it touches. Many swings of the game's stop short
of the monster, so the line goes on 2.5 yalms past the tip. When it touches nothing, they fly at the moment the attack's motion says its
blow lands, when the game shows the damage and the target flinches.

- `from`: the attacker's target index.
- `blow`: which result of the server's action (packet `0x028`) it is, from 1, counted on through all its targets, the misses too. It
  tells the blows of a double or triple attack apart, and which moment is whose. Call once for each that landed. Without it there's no
  such moment to go by, only `wait`.
- `hand`: `'main'` (the default), `'sub'` or `'ranged'`, which waits for no weapon: a shot, a kick, a throw.
- `wait`: without `blow`, seconds after which they fly anyway, 0 to 3 (0.6).
- `color`: `'#RRGGBB'` (a warm yellow). `amount`: 1 to 160 (28). `size`: 0.25 to 4 times the usual (1).

It returns whether the target is there. Trails, light sabers and sparks need the renderer `d3d12` or `d3d11`, as the glow does, and a
**VanaCore newer than 0.9.102** (each is `nil` before).
