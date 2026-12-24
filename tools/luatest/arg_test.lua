-- Lua 5.1's `arg` in functions that take `...` (with_arg in src\core\lua\compat\windower.lua), against Windower's own Lua:
--   luarun arg_test.lua gen <cases.lua>                  writes the program
--   luarun arg_test.lua run <windower.lua> <cases.lua>   runs it as VanaCore runs a Windower addon's source
-- lua51ref runs the same file with Windower's Lua (run.cmd), and both must print the same.
local mode, first, second = arg[1], arg[2], arg[3]
arg = nil

local CASES = [==[
local function try(name, f, ...)
    local r = { pcall(f, ...) }
    for i = 2, table.maxn(r) do
        r[i] = type(r[i]) == 'table' and 'table' or tostring(r[i]):gsub('^.-:(%d+:)', '%1')
    end
    print(name, unpack(r, 1, table.maxn(r)))
end
try('no arguments', function (...) return arg.n, arg[1] end)
try('a nil at the end', function (...) return arg.n, arg[1], arg[2] end, 'a', nil)
try('uses ... too', function (...) local t = {...} return type(arg), t[1] end, 'a')
try('uses ... after', function (...) local x = arg[1] return x, ... end, 'a')
try('read by one inside', function (...) return (function () return arg[1] end)() end, 'a')
try('one of its own inside', function (...) local n = arg[1] return (function (...) return arg[1], n end)('b') end, 'a')
try('... only inside', function (...) return arg[1], (function (...) return ... end)('b') end, 'a')
try('named parameters', function (p, ...) return p, arg.n, arg[1] end, 'p', 'x')
try('no ...', function (p) return type(arg) end, 'p')
try('a parameter named arg', function (arg, ...) return type(arg), arg.n end, 'p', 'q')
try('set', function (...) arg = 5 return arg end, 'p')
try('a field', function (...) local t = { arg = 1 } return t.arg end, 'p')
try('written to', function (...) arg[2] = arg[2]:lower() return table.concat(arg, ' ', 2) end, 'a', 'B', 'c')
try('no spaces', function(...)return arg[1]end, 'a')
try('a call first', function (...)
    (print)('called', arg[1])
end, 'a')
try('the line of an error', function (...)
    local s = "a \"quoted\" ) ... arg" .. 'it\'s' .. [[ ... end ]] .. [=[ ]] function (...) ]=]
    -- end ... function (...)
    --[[ end
    ... ]]
    for i = 1, 2 do if i == 1 then while false do end elseif i == 3 then else repeat until true end end
    return arg.missing.field
end, 'a')
local t = {}
function t.a(...) return arg[1] end
function t:b(...) return self == t, arg[1] end
try('t.a', t.a, 'x')
try('t:b', t.b, t, 'x')
print('the chunk', arg)
print('loadstring', loadstring('return type(arg)')('x'), loadstring('return function (...) return arg.n end')()(1, 2, 3))
print('a syntax error', (select(2, loadstring('local function f(...) return arg[1] end end', '=x'))))
local env = {}
local f = setfenv(loadstring('return function (...) return arg.n, print end'), env)()
print('its own environment', f(1, 2))
]==]

if mode == 'gen' then
    local f = assert(io.open(first, 'wb'))
    f:write(CASES)
    f:close()
    return
end

local function read(path)
    local f = assert(io.open(path, 'rb'))
    local text = f:read('*a')
    f:close()
    return (text:gsub('\r\n', '\n'))
end

-- windower.lua's part from `local with_arg` to where the files' loaders begin, with its loadstring
local source = read(first)
local from = assert(source:find('local with_arg, make_arg\n', 1, true), 'no with_arg in ' .. first)
local to = assert(source:find('\n    -- load(reader)', from, true), 'no load in ' .. first)
local load_source = assert(loadstring('local native_lua51 = ...\n' .. source:sub(from, to) ..
                                      '    end_of_part = load_source\nend\nreturn end_of_part', '=windower.lua'))()
end_of_part = nil
assert(load_source(read(second), '@cases.lua'))()
