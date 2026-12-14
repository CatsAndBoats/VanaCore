-- vana.gamedata (its block in src\core\lua\vana.lua) over the data VanaCore ships, as CatsEyeXI and as retail: every
-- table loads with the rows its manifest says, and retail's changes go over CatsEyeXI's. run.cmd runs this:
--   luarun gamedata_test.lua <vana.lua> <addons\vanacore\libs\gamedata>
local vana_path, data = arg[1], arg[2]

local failures, checks = 0, 0
local function check(what, got, want)
    checks = checks + 1
    if got ~= want then
        failures = failures + 1
        print(('FAIL %s: %s, not %s'):format(what, tostring(got), tostring(want)))
    end
end

local file = assert(io.open(vana_path, 'rb'))
local source = file:read('*a'):gsub('\r\n', '\n')
file:close()
local last = '    vana.gamedata = gamedata\nend\n'
local from = assert(source:find("do\n    local folder = vana.paths.addons .. '\\\\vanacore\\\\libs\\\\gamedata", 1, true), 'no vana.gamedata in vana.lua')
local to = assert(source:find(last, from, true), 'no end to vana.gamedata in vana.lua')
local block = source:sub(from, to + #last - 1)

local function load_as(retail)
    local vana = {
        paths = { addons = '' },
        log = function (line) check('nothing logged', line, nil) end,
        game = { server = function () return { retail = retail } end },
    }
    local chunk = assert(loadstring(block, '@vana.lua gamedata'))
    setfenv(chunk, setmetatable({
        vana = vana,
        loadfile = function (path)
            return loadfile(data .. '/' .. path:gsub('^\\vanacore\\libs\\gamedata\\', ''):gsub('\\', '/'))
        end,
    }, { __index = _G }))
    chunk()
    return vana.gamedata
end

local function count(rows)
    local n = 0
    for _ in pairs(rows or {}) do n = n + 1 end
    return n
end

local here, retail = load_as(false), load_as(true)
for which, gamedata in pairs({ catseyexi = here, retail = retail }) do
    for name, meta in pairs(gamedata.tables()) do
        check(which .. "'s " .. name .. ', whose', meta.data, which)
        check(which .. "'s " .. name .. ', rows', count(gamedata.all(name)), meta.rows)
        for id, row in pairs(gamedata[name]) do
            if row._without ~= nil then check(which .. "'s " .. name .. ' ' .. id .. ', left over', '_without', nil) end
        end
        for part, rows in pairs(meta.parts or {}) do
            check(which .. "'s " .. name .. ' part ' .. part, count(gamedata.part(name, part)), rows)
        end
    end
end

-- an item each has alone, one both have with other names, and one with other levels
check("CatsEyeXI hasn't Telopanos Grip", here.items[18800], nil)
check('retail has', (retail.items[18800] or {}).name, 'Telopanos Grip')
check("retail hasn't Inferno Mail", retail.items[39130], nil)
check('CatsEyeXI has', (here.items[39130] or {}).name, 'Inferno Mail')
check('20597 on CatsEyeXI', here.items[20597].name, 'Terrapin Traitor')
check('20597 on retail', retail.items[20597].name, 'Enchufla')
check('found by name on retail', retail.find('items', 'telopanos grip'), 18800)
check('and not on CatsEyeXI', here.find('items', 'telopanos grip'), nil)
check('no such part', here.part('items', 999), nil)
check('no such table', here.no_such_table, nil)

print(('gamedata: %d checks, %d failed'):format(checks, failures))
if failures > 0 then os.exit(1) end
