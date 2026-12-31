--[[
vana\rumble.lua: Custom Rumble (Client > Gamepads): the events the player added rumble the controller, each at its own
strength. Kept in vanacore.ini as [input] gamepad.rumble, "hit=40|aggro=80". Loaded by vana.lua with the shared table M:
M.rumble_rows(off) is its rows of the Gamepads section (`off`: gamepads are disabled). Nothing is listened for but what the
events added need, and nothing at all with none.
--]]

local M = ...

if vana.gamepad == nil or vana.gamepad.rumble == nil then
    return
end

local bit = require('bit')

local SECTION, KEY = 'input', 'gamepad.rumble'
local START = 60 -- an event's strength as it's added, in percent
local LOW_HP = 25
local AGGRO_RANGE = 30 -- yalms

-- The events: the name kept, the one shown, how long it rumbles (seconds)
local EVENTS = {
    { 'hit', 'Being hit', 0.2 },
    { 'aggro', 'Enemy aggro', 0.5 },
    { 'lowhp', 'Low HP', 0.6 },
    { 'ko', 'Knocked out', 1.0 },
    { 'tp', '1000 TP', 0.3 },
    { 'fish', 'Fish bites', 0.4 },
    { 'levelup', 'Level up', 0.8 },
    { 'job', 'Job change', 0.3 },
    { 'zone', 'Zone change', 0.3 },
    { 'tell', 'Tell received', 0.3 },
    { 'invite', 'Party invite', 0.4 },
}
local BY_NAME = {}
for _, event in ipairs(EVENTS) do
    BY_NAME[event[1]] = event
end

local on = {} -- an added event's name -> its strength, 0 to 1

-- the events added, in their order: { name, percent }
local function list()
    local out, seen = {}, {}
    for name, percent in (vana.config.get(SECTION, KEY) or ''):lower():gmatch('(%a+)%s*=%s*(%d+)') do
        if BY_NAME[name] ~= nil and not seen[name] then
            seen[name] = true
            out[#out + 1] = { name, math.max(5, math.min(100, tonumber(percent))) }
        end
    end
    return out
end

local function play(name)
    if on[name] ~= nil then
        vana.gamepad.rumble(on[name], BY_NAME[name][3])
    end
end

-- ---- What the server sends --------------------------------------------------------------------------------------------

local function u16(data, at) -- (`at` from 0, as the packets' fields are told)
    local a, b = data:byte(at + 1, at + 2)
    return (a or 0) + (b or 0) * 256
end
local function u32(data, at)
    return u16(data, at) + u16(data, at + 2) * 65536
end
local function f32(data, at)
    local word = u32(data, at)
    local exponent = math.floor(word / 0x800000) % 256
    if exponent == 0 or exponent == 255 then
        return 0
    end
    local value = (1 + (word % 0x800000) / 0x800000) * 2 ^ (exponent - 127)
    return word >= 0x80000000 and -value or value
end
-- `count` bits (32 at most) from bit `at` of a packed packet
local function bits(data, at, count)
    local value, scale = 0, 1
    while count > 0 do
        local shift = at % 8
        local take = math.min(8 - shift, count)
        local part = bit.band(bit.rshift(data:byte(math.floor(at / 8) + 1) or 0, shift), 2 ^ take - 1)
        value = value + part * scale
        scale = scale * 2 ^ take
        at, count = at + take, count - take
    end
    return value
end

-- The action packet's messages that say its target took damage: a hit, a critical, ranged, a weapon skill or a monster's
-- skill, a spell, a magic burst, an ability, a drain, and an area one's further targets
local DAMAGE = {}
for _, message in ipairs({ 1, 2, 67, 77, 110, 185, 187, 197, 227, 252, 264, 265, 274, 281, 317, 352, 353, 522, 576, 577, 648, 650, 802 }) do
    DAMAGE[message] = true
end

local my_id = 0
local fighting = {} -- an enemy's index -> 'mine' (I started it), 'told' (it has rumbled) or when it began to fight (undecided)
local index_of = {} -- an enemy's server id -> its index, from its updates

local function start_over()
    fighting, index_of = {}, {}
end

local function aggro(index)
    if fighting[index] ~= 'mine' and fighting[index] ~= 'told' then
        fighting[index] = 'told'
        play('aggro')
    end
end

-- An action (0x028): whether it damages me, who acts on me, and whom I act on
local function on_action(data)
    local actor = u32(data, 5)
    local mine = actor == my_id
    local at, hit, at_me = 150, false, false
    for _ = 1, bits(data, 72, 6) do
        if at + 36 > #data * 8 then
            break
        end
        local target = bits(data, at, 32)
        local actions = bits(data, at + 32, 4)
        at = at + 36
        if mine and target ~= my_id then
            local index = index_of[target]
            if index ~= nil and fighting[index] ~= 'told' then
                fighting[index] = 'mine'
            end
        end
        for _ = 1, actions do
            if target == my_id and not mine then
                at_me = true
                if DAMAGE[bits(data, at + 44, 10)] and bits(data, at + 27, 17) > 0 then
                    hit = true
                end
            end
            at = at + 85
            at = at + 1 + (bits(data, at, 1) == 1 and 37 or 0) -- its added effect
            at = at + 1 + (bits(data, at, 1) == 1 and 34 or 0) -- its spikes
        end
    end
    if hit then
        play('hit')
    end
    -- an enemy that acts on me and that I didn't start on (one it's known to fight: a party member's spell isn't it)
    local index = at_me and index_of[actor] or nil
    if index ~= nil and fighting[index] ~= nil then
        aggro(index)
    end
end

-- My own entity, or nil
local function me()
    local party = vana.game.party()
    local member = party ~= nil and party.members ~= nil and party.members[1] or nil
    return member ~= nil and member.target_index ~= 0 and vana.game.entity(member.target_index) or nil
end

-- An NPC's or enemy's update (0x00E). One that starts to fight, unclaimed or claimed by me, and turns to face me within 3
-- seconds is on me; the server doesn't say whom it's after until it acts.
local function on_npc(data)
    local id, index, mask = u32(data, 0x04), u16(data, 0x08), data:byte(0x0A + 1) or 0
    if bit.band(mask, 0x20) ~= 0 then -- gone
        fighting[index], index_of[id] = nil, nil
        return
    end
    if bit.band(mask, 0x04) ~= 0 then
        if data:byte(0x1F + 1) ~= 1 then
            fighting[index] = nil
            index_of[id] = index
            return
        end
        index_of[id] = index
        if fighting[index] == nil then
            fighting[index] = vana.time.clock()
        end
    end
    local since = fighting[index]
    if type(since) ~= 'number' or bit.band(mask, 0x01) == 0 or vana.time.clock() - since > 3 then
        return
    end
    local enemy, self = vana.game.entity(index), me()
    if enemy == nil or self == nil or not enemy.is_monster then
        return
    end
    if self.status == 1 and select(8, vana.game.self()) == index then -- the one I'm attacking
        fighting[index] = 'mine'
        return
    end
    if enemy.claim_id ~= 0 and enemy.claim_id ~= my_id % 65536 then
        return
    end
    local dx, dy = self.x - f32(data, 0x0C), self.y - f32(data, 0x14)
    if dx * dx + dy * dy > AGGRO_RANGE * AGGRO_RANGE then
        return
    end
    -- its rotation: 256 to a turn, clockwise from +x
    local off = ((data:byte(0x0B + 1) or 0) + math.atan2(dy, dx) * 128 / math.pi) % 256
    if math.min(off, 256 - off) <= 10 then
        aggro(index)
    end
end

local function on_packet(e)
    if e.injected then
        return
    end
    local id = e.id
    if id == 0x028 then
        if on.hit or on.aggro then
            on_action(e.data)
        end
    elseif id == 0x00E then
        if on.aggro then
            on_npc(e.data)
        end
    elseif id == 0x00A then
        my_id = u32(e.data, 0x04)
        start_over()
    elseif id == 0x115 then
        play('fish')
    elseif id == 0x017 then
        if e.data:byte(0x04 + 1) == 3 then
            play('tell')
        end
    elseif id == 0x0DC then
        play('invite')
    elseif id == 0x029 or id == 0x02D then
        -- "... attains level ...!", mine
        if on.levelup and u16(e.data, 0x18) == 9 and u32(e.data, 0x04) == my_id then
            play('levelup')
        end
    end
end

-- ---- What the game shows of me ----------------------------------------------------------------------------------------

local last_hpp, last_tp, next_look = nil, nil, 0

local function on_present()
    local now = vana.time.clock()
    if now < next_look then
        return
    end
    next_look = now + 0.1
    local id, _, _, _, _, _, _, _, _, _, tp, hpp = vana.game.self()
    if id == nil or vana.game.zoning() then
        last_hpp, last_tp = nil, nil -- (a zone-in's first numbers aren't a change)
        return
    end
    my_id = id
    if last_hpp ~= nil then
        if hpp == 0 and last_hpp > 0 then
            play('ko')
        elseif hpp > 0 and hpp <= LOW_HP and last_hpp > LOW_HP then
            play('lowhp')
        end
        if tp >= 1000 and last_tp < 1000 then
            play('tp')
        end
    end
    last_hpp, last_tp = hpp, tp
end

-- ---- What's listened for ----------------------------------------------------------------------------------------------

local LISTEN = {
    { 'packet_in', on_packet, { 'hit', 'aggro', 'fish', 'levelup', 'tell', 'invite' } },
    { 'present', on_present, { 'lowhp', 'ko', 'tp' } },
    { 'job_change', function () play('job') end, { 'job' } },
    { 'zone_change', function () play('zone') end, { 'zone' } },
}

local function apply()
    on = {}
    for _, event in ipairs(list()) do
        on[event[1]] = event[2] / 100
    end
    for _, each in ipairs(LISTEN) do
        local wanted = false
        for _, name in ipairs(each[3]) do
            wanted = wanted or on[name] ~= nil
        end
        if wanted then
            vana.on(each[1], each[2], 'rumble')
        else
            vana.off(each[1], 'rumble')
        end
    end
    -- (added after the zone-in that says it)
    my_id = vana.game.self() or my_id
end

local function save(events)
    local parts = {}
    for _, event in ipairs(events) do
        parts[#parts + 1] = ('%s=%d'):format(event[1], event[2])
    end
    vana.config.set(SECTION, KEY, #parts > 0 and table.concat(parts, '|') or nil)
    apply()
end

apply()

-- ---- Its rows ---------------------------------------------------------------------------------------------------------

function M.rumble_rows(off)
    local rows = { { kind = 'subheader', text = 'Custom Rumble' } }
    local events, added = list(), {}
    for _, event in ipairs(events) do
        local name = event[1]
        added[name] = true
        local row = M.rows.slider(BY_NAME[name][2], nil, KEY .. '.' .. name, START, 5, 100, 5, '%d%%')
        row.no_reset = true
        row.lock_if = off
        row.get = function ()
            for _, now in ipairs(list()) do
                if now[1] == name then
                    return now[2]
                end
            end
            return START
        end
        row.set = function (value)
            local all = list()
            for _, now in ipairs(all) do
                if now[1] == name then
                    now[2] = math.floor(value + 0.5)
                end
            end
            save(all)
        end
        row.changed = function () play(name) end -- (let go: felt at its new strength)
        row.delete = { tip = 'Remove this event', run = function ()
            local all = list()
            for i = #all, 1, -1 do
                if all[i][1] == name then
                    table.remove(all, i)
                end
            end
            save(all)
        end }
        rows[#rows + 1] = row
    end
    local options = { { '', 'Pick an event' } }
    for _, event in ipairs(EVENTS) do
        if not added[event[1]] then
            options[#options + 1] = { event[1], event[2] }
        end
    end
    if #options > 1 then
        local add = M.rows.choice('Add Event', nil, KEY .. '.add', '', options)
        add.dropdown, add.rebuild, add.lock_if = true, true, off
        add.tip = 'Rumbles the controller when this happens. Set how strong on its own line.\nA PlayStation controller needs its USB cable.'
        add.get = function () return '' end
        add.set = function (name)
            if BY_NAME[name] ~= nil then
                local all = list()
                all[#all + 1] = { name, START }
                save(all)
                play(name)
            end
        end
        rows[#rows + 1] = add
    end
    return rows
end
