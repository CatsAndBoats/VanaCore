# 19. Sorting the game's lists

`vana.sort`: the order the game's own lists are in, set by an addon. Five of them: the bags, the Magic lists (Trusts are
spells to the game, so they're in there), the Abilities lists, and the main menu's and Action Menu's buttons, which can be
hidden too.

```lua
-- crystals first, then everything else as the game has it
local order = {}
for id = 4096, 4103 do order[id] = 1 end
local ok, why = vana.sort.items(order)   -- true, or false and 'held by <addon>'

vana.sort.items(nil)                      -- let go: the player's own order again
```

Only how a list is shown changes. Nothing is sent to the server, no item moves from its slot, and the order the player
made with the game's Rearrange stays as it is, for when the addon lets go.

## The same for all four

- **When it shows.** A list takes the order when it's next opened. One that's open stays as it is, since the player may be
  about to use what's under the cursor: `vana.sort.now()` sorts it there and then.
- **One addon at a time.** The first to ask holds the list. Another gets `false, 'held by <addon>'`; its order is kept and
  is in force from when the first lets go. Each list is held on its own.
- **Letting go.** `nil`, or unloading.
- **Cost.** The table is copied whole at each call. Call it when the order changes, not every frame.

For items, magic and abilities the order is `{ [id] = rank }`, ranks 1 to 65535, the lower first. What has the same rank
is together; what has none goes after all that have one. An id that isn't 0 to 65535, or a rank that isn't 1 to 65535, is
an error and the order before it stays.

## `vana.sort.items(order[, options])`

The Inventory, the Mog House's and storages' lists, and the other lists the Items window's Sort option sorts, by item id.

| Option | Default | Meaning |
|---|---|---|
| `within` | `'game'` | How items of the same rank are ordered: `'game'`, by kind and then item id, or `'az'`, by name in the client's language |

So a whole A to Z order is every item at rank 1 with `within = 'az'`, and "by type, then by level" is a rank for each pair
of type and level. A list also takes a new order by its Sort option. While an addon holds the order, `[client] items.sort`
waits and bags are sorted as they open even with `items.autosort=0`.

## `vana.sort.magic(order)`

The Magic lists, by spell id ([`vana.gamedata.spells`](04-game-data.md#static-game-data-vanagamedata)): White Magic, Black
Magic, Songs and the rest, and Trusts. Spells of the same rank are in the player's own order, so an A to Z order is a rank
for each name.

```lua
local names, order = {}, {}
for id, spell in pairs(vana.gamedata.spells) do names[#names + 1] = { id = id, name = spell.name } end
table.sort(names, function (a, b) return a.name < b.name end)
for rank, spell in ipairs(names) do order[spell.id] = rank end
vana.sort.magic(order)
```

Rearrange while an order is held moves the spell in the player's own order, which shows once the addon lets go.

## `vana.sort.abilities(order)`

The Abilities lists, by the game's one numbering of them all:

| What | Its id |
|---|---|
| Weapon skills | `vana.gamedata.weapon_skills`' id |
| Job abilities and pet commands | `vana.gamedata.abilities`' id + 512 |
| Job traits | `vana.gamedata.traits`' id + 1536 |

These are the bits of [`vana.game.abilities()`](04-game-data.md#abilities-spells-and-key-items) too. Otherwise as `magic`.

## `vana.sort.menu(order[, options])`

The main menu's buttons, top to bottom, by name. Those not named go after, in the game's order.

```lua
vana.sort.menu({ 'magic', 'abilities', 'items' }, { hide = { 'help_desk', 'log_out' } })
```

| Option | Default | Meaning |
|---|---|---|
| `hide` | none | The buttons left out. One at least has to stay, or it's an error |

While an addon holds it the main menu is one list, its second page (Missions ... Log Out) with its first, as
`[client] singlemenu=1` has it, whatever that setting is.

The buttons added to the main menu (an addon's, with `vana.gameui.add('main_menu', ...)`; the player's own, `[client]
mainmenu.add`) can be placed among them too: `'addon:<name>'` is that addon's button, `'button:<label>'` the player's,
case aside. One that isn't there is passed over, and one that is there but isn't named goes last. Up to
`vana.sort.menu_extras` of them (8); a VanaCore without that field takes only the game's names, and the added buttons go
last.

```lua
vana.gameui.add('main_menu', 'VanaSort', open_window)
vana.sort.menu({ 'addon:vanasort', 'items', 'magic' }) -- VanaSort's button first
```

VanaCore's Addons button (VanaStore) can't be named: it stays under Config wherever Config goes, and after the game's
buttons when Config is hidden.

## `vana.sort.menu_items()`

The 24 buttons' names, in the game's order: `status`, `equipment`, `magic`, `items`, `synthesis`, `abilities`, `party`,
`trade`, `search`, `linkshell`, `region_info`, `map`, `missions`, `quests`, `key_items`, `view_house`, `set_bazaar`,
`macro_palette`, `config`, `help_desk`, `current_time`, `communication`, `shut_down`, `log_out`. A second list is the
buttons added to the menu now, each `{ id = 'button:<label>' or 'addon:<name>', name = <its label> }`, as
`vana.sort.action_items()` has.

## `vana.sort.action(order[, options])`

The Action Menu's commands, top to bottom, by name, as `vana.sort.menu`: those not named go after, in the game's order,
and `hide` leaves some out. The menu only ever shows the commands that apply to what you target (Attack on a monster,
Trade and Invite on a player, Dig on a chocobo), so the order is the order those come in, whichever they are. If what's
hidden would leave none of the game's on a target, that target's menu is the game's as it is.

```lua
vana.sort.action({ 'check', 'attack', 'magic', 'abilities' }, { hide = { 'treasure_pool' } })
```

The buttons added to the Action Menu (an addon's, `vana.gameui.add('action_menu', ...)`; the player's, `[client]
action.add`) are placed with `'addon:<name>'` and `'button:<label>'`, as the main menu's. The menu holds 13 rows: what's
left after them on a target isn't shown there. It takes a new order at once, even while it's open.

## `vana.sort.action_items()`

The 22 commands' names, in the game's order: `attack`, `chat`, `talk` (a fellow), `dig`, `magic`, `abilities`, `trust`,
`items`, `disengage`, `call_for_help`, `trade`, `invite`, `dismiss` (a fellow), `treasure_pool`, `fish`, `search`, `rook`,
`release` (a trust), `dismount`, `sprint`, `join_party`, `check`. A second list is the buttons added to the menu now, each
`{ id = 'button:<label>' or 'addon:<name>', name = <its label> }`, for a window that lets the player place them.

## `vana.sort.now()`

Puts the bag, Magic or Abilities list that's open in its order there and then: one just given, or the same again after
items came in. `true` when one was open. In a Magic or Abilities list the cursor stays on what it was on; in a bag it stays
on its row. The main menu takes a new order by itself, once it's closed.

## `vana.sort.held(list)`

The name of the addon whose order the list is in, or `nil`. `list` is `'items'`, `'magic'`, `'abilities'`, `'menu'` or
`'action'`.

`vana.sort` is `nil` in a VanaCore without it: check for it before you use it.
