-- Tests src\core\lua\compat\lua51.lua (Lua 5.1 chunks, luac's, for Windower addons) against Windower's own Lua 5.1
-- (lua51ref.exe over its LuaCore.dll). run.cmd drives it:
--
--   luarun lua51_test.lua gen <dir>                    writes <dir>\cases.lua, the program both run
--   luarun lua51_test.lua strip <in> <out>             a 5.1 chunk without its debug information, as luac -s makes it
--   luarun lua51_test.lua run <lua51.lua> <chunk>      runs a 5.1 chunk through lua51.lua, printing what it prints
--   luarun lua51_test.lua compile <lua51.lua> <dir>    makes every 5.1 chunk under <dir> (an addon) into a function
--
-- cases.lua prints only what both Luas print the same way (no table addresses, no pairs order, no error positions),
-- so Windower's output from the source and lua51.lua's from the chunk must match line for line.

local mode = arg[1]

local function read(path)
    local f = assert(io.open(path, 'rb'))
    local s = f:read('*a')
    f:close()
    return s
end

local function write(path, s)
    local f = assert(io.open(path, 'wb'))
    f:write(s)
    f:close()
end

local function translator(path)
    local chunk = assert(loadfile(path))
    return chunk()
end

-------------------------------------------------------------------------------
-- gen

local CASES = [==[
local function p(...)
    local t = {}
    for i = 1, select('#', ...) do
        local v = select(i, ...)
        t[i] = type(v) == 'number' and string.format('%.17g', v) or tostring(v)
    end
    print(table.concat(t, ' '))
end

-- arithmetic, constants, coercion
local x, y = 7, 3
p(x + y, x - y, x * y, x / y, x % y, -x % y, x % -y, x ^ 2, -x, 2 ^ 0.5, 5.5 % 2, "10" + 1, "0x10" * 1)
p(1e300 * 1e10, -1e300 * 1e10, 1 / (-0.0), 0.1 + 0.2, 2 ^ 53 + 1, 4.9406564584124654e-324, 2.2250738585072009e-308)
p(1.7976931348623157e308, -2 ^ 63, 123456789012, -0.5, 1 / 3)
local nan = 0 / 0
p(nan ~= nan, nan == nan, x == 7, x ~= 7, 'a' < 'b', 'b' <= 'a', 1 < 2, 2 <= 1)

-- strings
local s = "a\0b\1\n\"\\\200\255z"
p(#s, s:byte(1, -1))
p(('x'):rep(3), 'a' .. 1 .. 2.5 .. 'b', string.format('%5.2f|%d|%s', 3.14159, 42, 'q'))
local all = {}
for i = 0, 255 do all[#all + 1] = string.char(i) end
local bytes = table.concat(all)
local sum = 0
for i = 1, #bytes do sum = sum + bytes:byte(i) * i end
local low = "\000\001\002\003\004\005\006\007\008\009\010\011\012\013\014\015\016\017\018\019\020"
low = low .. "\021\022\023\024\025\026\027\028\029\030\031\127\128\200\254\255"
p(sum, low == bytes:sub(1, 32) .. bytes:sub(128, 129) .. bytes:sub(201, 201) .. bytes:sub(255, 256))

-- logic: and/or (TESTSET), not, comparisons in conditions
local function logic(a, b)
    return a and b, a or b, not a, a and b or 'c', (a or b) and 'yes' or 'no'
end
p(logic(1, 2))
p(logic(nil, 2))
p(logic(false, nil))
local function cmp(a, b)
    local r = {}
    if a == b then r[#r + 1] = 'eq' end
    if a ~= b then r[#r + 1] = 'ne' end
    if a < b then r[#r + 1] = 'lt' end
    if a <= b then r[#r + 1] = 'le' end
    if a > b then r[#r + 1] = 'gt' end
    if a >= b then r[#r + 1] = 'ge' end
    if type(a) == 'number' and not (a < 5) then r[#r + 1] = 'nlt5' end
    if 3 == a then r[#r + 1] = 'k3' end
    return table.concat(r, ',')
end
p(cmp(1, 2), cmp(2, 2), cmp(3, 2), cmp(6, 1), cmp('a', 'b'))

-- tables: constructors past 50 (SETLIST blocks), open results, hash and array mixed
local t = {1, 2, 3, x = 'x', [10] = 'ten', 'four'}
p(#t, t[4], t.x, t[10])
local big = {}
for i = 1, 120 do big[i] = i end
local copy = {unpack(big)}
p(#copy, copy[1], copy[51], copy[101], copy[120])
local function three() return 'a', 'b', 'c' end
local mixed = {three(), three(), n = 1, three()}
p(#mixed, mixed[1], mixed[2], mixed[3], mixed[4], mixed[5])
local paren = {(three())}
p(#paren)
local lit = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30,
    31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58,
    59, 60, three()
}
p(#lit, lit[50], lit[51], lit[60], lit[61], lit[63])

-- varargs
local function va(...)
    local n = select('#', ...)
    local a, b = ...
    local packed = {...}
    return n, a, b, #packed, (select(n > 0 and n or 1, ...))
end
p(va())
p(va(1))
p(va(1, nil, 3))
p(va(nil, nil))
local function pass(...) return ... end
p(pass(1, 2, 3), pass(4, 5))
p((pass(1, 2, 3)))
local function old(...) return arg and arg.n, arg and arg[2] end
p(old('p', 'q', 'r'))
local function mid(...) return 'first', ..., 'last' end
p(mid(1, 2, 3))

-- tail calls, recursion
local function count(n, acc)
    if n == 0 then return acc end
    return count(n - 1, acc + 1)
end
p(count(100000, 0))
local function fib(n) if n < 2 then return n end return fib(n - 1) + fib(n - 2) end
p(fib(20))

-- numeric for: steps, strings, no turns, the variable a copy
local seen = {}
for i = 1, 3 do seen[#seen + 1] = i end
for i = 3, 1, -1 do seen[#seen + 1] = i end
for i = 0, 1, 0.25 do seen[#seen + 1] = i end
for i = "1", "2" do seen[#seen + 1] = i end
for i = 5, 1 do seen[#seen + 1] = 'never' end
for i = 1, 3 do local j = i; i = i * 10; seen[#seen + 1] = i + j end
p(table.concat(seen, ' '))
p((pcall(function () for i = 1, {} do end end)))

-- generic for
local acc = {}
for i, v in ipairs({'a', 'b', 'c'}) do acc[#acc + 1] = i .. v end
local keys = {}
for k in pairs({z = 1, a = 2, m = 3}) do keys[#keys + 1] = k end
table.sort(keys)
local function iter(state, control)
    if control < state then return control + 1, control * 2, 'x' end
end
for a, b, c in iter, 3, 0 do acc[#acc + 1] = a .. b .. c end
p(table.concat(acc, ' '), table.concat(keys))

-- closures: shared upvalues, loops, break, nested levels, parameters
local function counter()
    local n = 0
    return function () n = n + 1 return n end, function () return n end
end
local inc, get = counter()
inc() inc()
p(get(), inc(), get())
local fs = {}
for i = 1, 3 do fs[#fs + 1] = function () return i end end
for _, v in ipairs({'a', 'b'}) do fs[#fs + 1] = function () return v end end
local w = 0
while w < 3 do
    w = w + 1
    local captured = w * 100
    fs[#fs + 1] = function () return captured end
end
for i = 1, 10 do
    local kept = i
    fs[#fs + 1] = function () return kept end
    if i == 2 then break end
end
local r = {}
for i = 1, #fs do r[i] = fs[i]() end
p(table.concat(r, ' '))
local function outer(a)
    local b = a * 2
    return function (c)
        local d = c + 1
        return function ()
            a = a + 1
            return a + b + c + d
        end
    end
end
local level3 = outer(1)(10)
p(level3(), level3())
local function param(v)
    local get2 = function () return v end
    v = v .. '!'
    return get2()
end
p(param('hi'))
local rs = {}
local n = 0
repeat
    local here = n
    rs[#rs + 1] = function () return here end
    n = n + 1
until here >= 2
p(rs[1](), rs[2](), rs[3]())

-- methods, metamethods
local Class = {}
Class.__index = Class
function Class.new(v) return setmetatable({v = v}, Class) end
function Class:get() return self.v end
function Class:add(o) return Class.new(self.v + o.v) end
Class.__add = function (a, b) return Class.new(a.v + b.v) end
Class.__eq = function (a, b) return a.v == b.v end
Class.__lt = function (a, b) return a.v < b.v end
Class.__le = function (a, b) return a.v <= b.v end
Class.__concat = function (a, b) return 'cat' end
Class.__unm = function (a) return Class.new(-a.v) end
Class.__call = function (self, q) return 'called ' .. q end
local c1, c2 = Class.new(1), Class.new(2)
p(c1:get(), c1:add(c2):get(), (c1 + c2).v, c1 == Class.new(1), c1 < c2, c2 <= c1, c1 .. c2, (-c2).v, c1('x'))
local logged = {}
local proxy = setmetatable({}, {__index = function (_, k) return k .. '?' end,
    __newindex = function (_, k, v) logged[#logged + 1] = k .. '=' .. tostring(v) end})
proxy.a = 1
p(proxy.zz, table.concat(logged))

-- globals and environments
GLOBAL_ONE = 'g1'
p(GLOBAL_ONE, rawget(_G, 'GLOBAL_ONE'))
local function env_test()
    local function inner() return SOMETHING end
    return SOMETHING, inner
end
setfenv(env_test, {SOMETHING = 'from env'})
local value, inner = env_test()
p(value, inner(), SOMETHING)
local loaded = loadstring('return 1 + ...')
p(loaded(41))

-- coroutines
local gen = coroutine.wrap(function (a)
    for i = 1, 3 do a = coroutine.yield(a + i) end
    return 'done'
end)
p(gen(10), gen(20), gen(30), gen(40))

-- errors
p(pcall(error, 'plain', 0))
p((pcall(error, {code = 5})))
p(select(2, pcall(error, {code = 5})).code)
p((pcall(function () local z = nil; return z.field end)))
p((pcall(function () return 1 + {} end)))

-- local nil, swap, long concat
local q1, q2, q3 = 1, 2, 3
do local a1, a2, a3 p(a1, a2, a3) end
q1, q2 = q2, q1
p(q1, q2, q3, 'a' .. 'b' .. 'c' .. 'd' .. 'e' .. 'f' .. 'g' .. 'h' .. 'i' .. 'j')
local nested = {a = {b = {c = {d = 'deep'}}}}
p(nested.a.b.c.d, #'')

-- while, nested breaks
local out = {}
local i = 0
while true do
    i = i + 1
    if i > 6 then break end
    for j = 1, 10 do
        if j > i then break end
        if (i + j) % 2 == 0 then out[#out + 1] = i .. j end
    end
end
p(table.concat(out, ','))
]==]

-- More than 255 constants, so RK takes some from registers
local function many_constants()
    local lines = {'local many = {}'}
    for i = 1, 300 do
        lines[#lines + 1] = ('many.key%d = "value%d" .. %d.5'):format(i, i, i)
    end
    lines[#lines + 1] = 'p(many.key1, many.key255, many.key256, many.key300)'
    lines[#lines + 1] = 'local function k300(o) return o.key299 == "value299299.5", o["key" .. 300] end'
    lines[#lines + 1] = 'p(k300(many))'
    return table.concat(lines, '\n')
end

-- A function with 190 locals (5.1 allows 200), some captured: past LuaJIT's 200 once made
local function many_locals()
    local names, values = {}, {}
    for i = 1, 190 do
        names[i], values[i] = 'v' .. i, tostring(i)
    end
    local lines = {'local function wide(base)'}
    for i = 1, 190, 10 do
        local group, given = {}, {}
        for j = i, i + 9 do
            group[#group + 1], given[#given + 1] = names[j], 'base + ' .. values[j]
        end
        lines[#lines + 1] = 'local ' .. table.concat(group, ', ') .. ' = ' .. table.concat(given, ', ')
    end
    lines[#lines + 1] = 'local get170 = function () return v170 end'
    lines[#lines + 1] = 'local get5 = function () return v5 end'
    lines[#lines + 1] = 'v170 = v170 + v189 v5 = v5 * 2'
    lines[#lines + 1] = 'return v1 + v100 + v190, get170(), get5()'
    lines[#lines + 1] = 'end'
    lines[#lines + 1] = 'p(wide(1000))'
    return table.concat(lines, '\n')
end

-- A table constructor past 511 blocks of 50 (SETLIST takes its C from the next word)
local function huge_constructor()
    local items = {}
    for i = 1, 25700 do items[i] = tostring(i % 97) end
    return 'local huge = {' .. table.concat(items, ',') .. '}\np(#huge, huge[1], huge[25551], huge[25700])'
end

-- A function with 60 upvalues, 5.1's and LuaJIT's most, that needs lua51.lua's helpers and holds functions that do: as
-- a local function, in a loop, with a captured parameter, with varargs and in a coroutine
local function many_upvalues()
    local lines = {'do'}
    local sum = {}
    for i = 1, 60 do sum[i] = 'u' .. i end
    for i = 1, 60, 10 do
        lines[#lines + 1] = 'local ' .. table.concat(sum, ', ', i, i + 9) .. ' = ' ..
            ('%d, %d, %d, %d, %d, %d, %d, %d, %d, %d'):format(i, i + 1, i + 2, i + 3, i + 4, i + 5, i + 6, i + 7, i + 8, i + 9)
    end
    local all = table.concat(sum, ' + ')
    lines[#lines + 1] = ([[
local function full(a, ...)
    local t = {a, a = 1, ...}
    local got = {}
    for i = 1, 3 do got[i] = function (...) u1 = u1 + i a = a + 1 return {n = select('#', ...), ...}, a end end
    local packed, now = got[2](...)
    local inner = function (...)
        local list = {...}
        for i = 1, 2 do list[#list + 1] = i end
        return #list, u60, ALL
    end
    return #t, t.a, packed.n, now, a, select('#', ...), inner(...)
end
p(full(1))
p(full(5, 'x', nil, 'z'))
p(u1, u60)
u60 = 1000
p(full(7, 8))
p(coroutine.wrap(function (...) coroutine.yield(full(...)) end)(1, 2, 3))
local function old() local function f(...) return arg.n + u2 end return f(1, 2, 3) + ALL end
p(old())
p((pcall(function () for i = 1, {} do u3 = ALL end end)))
end]]):gsub('ALL', all)
    return table.concat(lines, '\n')
end

-- Instructions that list nearly all 250 of 5.1's registers: a call, its results, a return and a concatenation, each with
-- a captured register too
local function wide_lists()
    local names, strings = {}, {}
    for i = 1, 180 do names[i], strings[i] = 'w' .. i, '"' .. i % 10 .. '"' end
    local given = table.concat(strings, ', ')
    local lines = {
        'do',
        'local function pass(...) return ... end',
        'p(pass(' .. given .. '))',
        'local function results() local ' .. table.concat(names, ', ') .. ' = pass(' .. given .. ') ' ..
            'local get = function () return w3 .. w179 end return get(), w1, w90, w180 end',
        'p(results())',
        'local function joined(a) local get = function () return a end return ' .. table.concat(strings, ' .. ') ..
            ' .. a .. get() end',
        'p(joined("end"))',
        'local function returned(a) return ' .. given .. ', a end',
        'p(select("#", returned(1)), (select(181, returned("last"))))',
        'end',
    }
    return table.concat(lines, '\n')
end

if mode == 'gen' then
    write(arg[2] .. '\\cases.lua', CASES .. '\n' .. many_constants() .. '\n' .. many_locals() .. '\n' ..
        many_upvalues() .. '\n' .. wide_lists() .. '\n' .. huge_constructor() .. '\n')
    return
end

-------------------------------------------------------------------------------
-- strip: lundump's format, rewritten with no line information, local names or upvalue names (luac -s)

if mode == 'strip' then
    local s = read(arg[2])
    local pos = 13
    local parts = {s:sub(1, 12)}
    local function take(n)
        local v = s:sub(pos, pos + n - 1)
        pos = pos + n
        return v
    end
    local function int()
        local a, b, c, d = s:byte(pos, pos + 3)
        pos = pos + 4
        return a + b * 256 + c * 65536 + d * 16777216
    end
    local ZERO = '\0\0\0\0'
    local function str() -- skips one
        local n = int()
        pos = pos + n
    end
    local function fn()
        str() -- source
        parts[#parts + 1] = ZERO
        parts[#parts + 1] = take(8 + 4) -- line defined, last line, nups, params, vararg, max stack
        local start = pos
        local n = int()
        pos = pos + n * 4
        parts[#parts + 1] = s:sub(start, pos - 1)
        start = pos
        for _ = 1, int() do
            local t = s:byte(pos)
            pos = pos + 1
            if t == 1 then pos = pos + 1 elseif t == 3 then pos = pos + 8 elseif t == 4 then str() end
        end
        parts[#parts + 1] = s:sub(start, pos - 1)
        local np = int()
        parts[#parts + 1] = s:sub(pos - 4, pos - 1)
        for _ = 1, np do fn() end
        local lines = int() -- before pos is read
        pos = pos + lines * 4
        for _ = 1, int() do str() pos = pos + 8 end
        for _ = 1, int() do str() end
        parts[#parts + 1] = ZERO .. ZERO .. ZERO
    end
    fn()
    assert(pos == #s + 1, 'strip: chunk not read to its end')
    write(arg[3], table.concat(parts))
    return
end

-------------------------------------------------------------------------------
-- run, compile

local lua51 = translator(arg[2])

if mode == 'run' then
    local f, err = lua51.load(read(arg[3]), '@' .. arg[3])
    if f == nil then
        print('lua51.lua: ' .. tostring(err))
        os.exit(1)
    end
    local ok, problem = pcall(f)
    if not ok then
        print(problem)
    end
    return
end

if mode == 'compile' then
    local made, failed = 0, 0
    local list = io.popen('dir /s /b "' .. arg[3] .. '\\*.lua"')
    for path in list:lines() do
        local bytes = read(path)
        if bytes:sub(1, 5) == '\27Lua\81' then
            local clock = os.clock()
            local f, err = lua51.load(bytes, '@' .. path)
            if f == nil then
                failed = failed + 1
                print('FAILED ' .. path .. ': ' .. tostring(err))
            else
                made = made + 1
                local took = (os.clock() - clock) * 1000
                print(('made %s (%d bytes) in %.0f ms'):format(path:match('[^\\]+$'), #bytes, took))
            end
        end
    end
    list:close()
    print(('lua51 compile: %d made, %d failed'):format(made, failed))
    os.exit(failed == 0 and made > 0 and 0 or 1)
end

print('lua51_test.lua: gen, strip, run or compile')
os.exit(2)
