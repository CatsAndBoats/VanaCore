-- Lua 5.1 precompiled chunks for Windower addons. Windower's Lua is PUC Lua 5.1, which runs a chunk its string.dump made
-- as it runs source, so an addon can ship its files compiled (Sage does, all of them). VanaCore's Lua is LuaJIT, which
-- takes only its own bytecode ("cannot load incompatible bytecode"), so a 5.1 chunk is made into Lua source that does
-- the same, instruction for instruction, and LuaJIT compiles that. tools\luatest\lua51_test.lua checks it against
-- Windower's own Lua.
--
-- Each 5.1 function becomes a function whose registers are locals and whose jumps are gotos. A register that a closure
-- captures (the MOVE after a CLOSURE) is a one-slot table instead, which the closure keeps: CLOSE gives the register a
-- new table holding the same value, as 5.1 closes its open upvalues there, so the closure keeps the old value and the
-- register goes on alone. A function may have 60 upvalues in both Luas, and the helpers below would be one more, so in
-- a chunk with such a function every box holds them too, and that function takes them from its first. Results that run
-- to the top of the stack (CALL with C = 0, VARARG with B = 0) go straight into the instruction after that takes them
-- (CALL, TAILCALL, RETURN or SETLIST with B = 0), as luac always places them; anything else gets them through a table.
-- Functions are made inside the function that makes them, so a closure's environment is its maker's, as in 5.1. A chunk
-- without line information (luac -s) is loaded without its own, as LuaJIT's stripped bytecode, so its errors carry no
-- made-up line numbers, as in Windower.
--
-- Returns { load = function (bytes, chunkname) -> function | nil, error } (compat\windower.lua's load_chunk calls it).

local byte, sub, fmt, gsub, find = string.byte, string.sub, string.format, string.gsub, string.find
local concat, floor, ldexp, huge, max, min = table.concat, math.floor, math.ldexp, math.huge, math.max, math.min
local select, unpack, tonumber, error, pcall = select, unpack, tonumber, error, pcall
local loadstring, getfenv, dump, tostring, ipairs = loadstring, getfenv, string.dump, tostring, ipairs

-- 5.1, the official format, little endian, 4-byte int, size_t and instruction, lua_Number a double: Windower's
local HEADER = '\27Lua\81\0\1\4\4\4\8\0'

-- The opcodes, as Windower's Lua numbers them: PUC 5.1's (lopcodes.h) up to POW, and from UNM on one higher than
-- PUC's. Its compiler makes no 18, and its loader refuses one ("bad code"). Chunks are made by Windower's own Lua
-- (string.dump), so a stock luac's wouldn't run there.
local MOVE, LOADK, LOADBOOL, LOADNIL, GETUPVAL, GETGLOBAL, GETTABLE, SETGLOBAL, SETUPVAL, SETTABLE, NEWTABLE, SELF,
    ADD, SUB, MUL, DIV, MOD, POW = 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17
local UNM, NOT, LEN, CONCAT, JMP, EQ, LT, LE, TEST, TESTSET, CALL, TAILCALL, RETURN, FORLOOP, FORPREP, TFORLOOP,
    SETLIST, CLOSE, CLOSURE, VARARG = 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38
local ARITH = { [ADD] = '+', [SUB] = '-', [MUL] = '*', [DIV] = '/', [MOD] = '%', [POW] = '^' }
local COMPARE = { [EQ] = '==', [LT] = '<', [LE] = '<=' }
local FIELDS_PER_FLUSH = 50 -- LFIELDS_PER_FLUSH
local MAX_UPVALUES = 60 -- LUAI_MAXUPVALUES, and LuaJIT's LJ_MAX_UPVAL

local KEYWORDS = {}
for word in ('and break do else elseif end false for function goto if in local nil not or repeat return then true ' ..
    'until while'):gmatch('%a+') do
    KEYWORDS[word] = true
end

-- A table with room for so many array and hash items (LuaJIT's table.new)
local has_new, new_table = pcall(require, 'table.new')
if not has_new then
    new_table = function ()
        return {}
    end
end
local next = next

-- What the made functions call, as one upvalue
local helpers = {
    select = select,
    getfenv = getfenv,
    unpack = unpack,
    pack = function (...)
        return { n = select('#', ...), ... }
    end,
    -- NEWTABLE: a table with 5.1's array and hash sizes, so # finds the border 5.1 finds ({1, nil, 3} is 3 long:
    -- LuaJIT's # and 5.1's search an array part the same way)
    new = new_table,
    -- SETLIST with B = 0 ({x, ...}): t[base + 1], t[base + 2], ... = ..., and 5.1 grows the array part to the last
    -- of them. LuaJIT can't grow one, so the table is made again that size: nothing else holds it yet (a
    -- constructor's), and the made table is the one the register gets.
    setlist = function (t, base, narray, nhash, ...)
        local n, values = select('#', ...), { ... }
        local last = base + n
        local made = new_table(last > narray and last or narray, nhash)
        for key, value in next, t do
            made[key] = value
        end
        for i = 1, n do
            made[base + i] = values[i]
        end
        return made
    end,
    -- FORPREP: the three numbers, strings made numbers, with 5.1's errors
    forprep = function (init, limit, step)
        init, limit, step = tonumber(init), tonumber(limit), tonumber(step)
        if init == nil then
            error("'for' initial value must be a number", 2)
        elseif limit == nil then
            error("'for' limit must be a number", 2)
        elseif step == nil then
            error("'for' step must be a number", 2)
        end
        return init - step, limit, step
    end,
}

-------------------------------------------------------------------------------
-- Reading a chunk (lundump.c)

local function reader(s)
    local pos = #HEADER + 1
    local r = {}
    local function need(n)
        if pos + n - 1 > #s then
            error('unexpected end', 0)
        end
    end
    function r.byte()
        need(1)
        pos = pos + 1
        return byte(s, pos - 1)
    end
    function r.int()
        need(4)
        local a, b, c, d = byte(s, pos, pos + 3)
        pos = pos + 4
        return a + b * 256 + c * 65536 + d * 16777216
    end
    function r.number()
        need(8)
        local b1, b2, b3, b4, b5, b6, b7, b8 = byte(s, pos, pos + 7)
        pos = pos + 8
        local sign = b8 >= 128 and -1 or 1
        local exponent = (b8 % 128) * 16 + floor(b7 / 16)
        local mantissa = (((((b7 % 16) * 256 + b6) * 256 + b5) * 256 + b4) * 256 + b3) * 65536 + b2 * 256 + b1
        if exponent == 0 then
            return sign * ldexp(mantissa, -1074)
        elseif exponent == 2047 then
            return mantissa == 0 and sign * huge or 0 / 0
        end
        return sign * ldexp(mantissa + 2 ^ 52, exponent - 1075)
    end
    function r.string() -- nil for none
        local n = r.int()
        if n == 0 then
            return nil
        end
        need(n)
        pos = pos + n
        return sub(s, pos - n, pos - 2) -- without its zero byte
    end
    function r.skip(n)
        need(n)
        pos = pos + n
    end
    function r.left()
        return #s - pos + 1
    end
    return r
end

local function number_literal(x)
    if x ~= x then
        return '(0/0)'
    elseif x == huge then
        return '(1/0)'
    elseif x == -huge then
        return '(-1/0)'
    elseif x == 0 then
        return 1 / x < 0 and '(-0)' or '0'
    end
    local text = (x == floor(x) and x > -2 ^ 53 and x < 2 ^ 53) and fmt('%.0f', x) or fmt('%.17g', x)
    return x < 0 and '(' .. text .. ')' or text
end

local function string_literal(s)
    return '"' .. gsub(s, '[%c"\\\128-\255]', function (c)
        return fmt('\\%03d', byte(c))
    end) .. '"'
end

-- seen: what the chunk has: its globals' names, and full, whether a function has all the upvalues LuaJIT allows
local function read_function(r, seen)
    local f = { k = {}, name = {}, p = {} }
    r.string() -- source
    r.int() -- linedefined
    r.int() -- lastlinedefined
    f.nups, f.numparams, f.is_vararg, f.maxstack = r.byte(), r.byte(), r.byte(), r.byte()
    seen.full = seen.full or f.nups >= MAX_UPVALUES
    local n = r.int()
    if n * 4 > r.left() then
        error('unexpected end', 0)
    end
    local code = {}
    for pc = 1, n do
        code[pc] = r.int()
    end
    f.code = code
    for i = 0, r.int() - 1 do
        local t = r.byte()
        if t == 0 then
            f.k[i] = 'nil'
        elseif t == 1 then
            f.k[i] = r.byte() ~= 0 and 'true' or 'false'
        elseif t == 3 then
            f.k[i] = number_literal(r.number())
        elseif t == 4 then
            local s = r.string() or ''
            f.k[i], f.name[i] = string_literal(s), s
        else
            error('bad constant', 0)
        end
    end
    for i = 0, r.int() - 1 do
        f.p[i] = read_function(r, seen)
    end
    n = r.int() -- line info
    f.lines = n > 0
    r.skip(n * 4)
    for _ = 1, r.int() do -- local names
        r.string()
        r.int()
        r.int()
    end
    for _ = 1, r.int() do -- upvalue names
        r.string()
    end
    -- the globals it names, so the made names can't be one of them
    for pc = 1, #code do
        local op = code[pc] % 64
        if op == GETGLOBAL or op == SETGLOBAL then
            local name = f.name[floor(code[pc] / 16384)]
            if name ~= nil then
                seen[#seen + 1] = name
            end
        end
    end
    return f
end

-------------------------------------------------------------------------------
-- Writing a function (lvm.c's luaV_execute, one instruction at a time)

-- 5.1's "floating point byte" (luaO_fb2int): NEWTABLE's sizes
local function fb2int(x)
    local e = floor(x / 8) % 32
    if e == 0 then
        return x
    end
    return (x % 8 + 8) * 2 ^ (e - 1)
end

local function decode(i)
    -- op: 6 bits, A: 8, C: 9, B: 9; Bx: B and C, sBx: Bx less 131071
    local bx = floor(i / 16384)
    return i % 64, floor(i / 64) % 256, floor(i / 8388608), bx % 512, bx, bx - 131071
end

local write_function

-- P: the prefix of every made name (no global starts with it). full: every box holds the helpers as its second item
write_function = function (f, P, full)
    local code, k = f.code, f.k
    local n = #code
    local H = P .. 'H'
    local function box(value) -- a new box holding it ('' for nil)
        if full then
            return '{' .. (value ~= '' and value or 'nil') .. ', ' .. H .. '}'
        end
        return '{' .. value .. '}'
    end

    -- Which words are data (the upvalue words after CLOSURE, the C word after SETLIST), where jumps land and which
    -- registers a closure captures
    local data, target, boxed = {}, {}, {}
    local open_results = false
    local widest = 0 -- the most registers one instruction lists: each takes another slot in LuaJIT
    local pc = 1
    while pc <= n do
        local op, a, b, c, bx, sbx = decode(code[pc])
        if op == JMP or op == FORLOOP or op == FORPREP then
            target[pc + 1 + sbx] = true
        elseif op == LOADBOOL then
            if c ~= 0 then
                target[pc + 2] = true
            end
        elseif COMPARE[op] or op == TEST or op == TESTSET or op == TFORLOOP then
            target[pc + 2] = true
        elseif op == SETLIST and c == 0 then
            data[pc + 1] = true
            pc = pc + 1
        elseif op == CLOSURE then
            local child = f.p[bx]
            if child == nil then
                error('bad code', 0)
            end
            for j = 1, child.nups do
                local word = code[pc + j]
                if word == nil then
                    error('unexpected end', 0)
                end
                local wop, _, wb = decode(word)
                if wop == MOVE then
                    boxed[wb] = true
                elseif wop ~= GETUPVAL then
                    error('bad code', 0)
                end
                data[pc + j] = true
            end
            pc = pc + child.nups
        elseif (op == CALL and c == 0) or (op == VARARG and b == 0) then
            open_results = true
        end
        if op == CONCAT then
            widest = max(widest, c - b + 1)
        elseif op == CALL or op == TAILCALL or op == RETURN then
            widest = max(widest, b, op == CALL and c or 0)
        end
        pc = pc + 1
    end

    -- Register r's variable: a local, or a field of one table past 150 registers, or past as many as leave room for
    -- the widest instruction (LuaJIT allows 200 locals and 250 slots); a captured one holds its box
    local np = f.numparams
    local room = max(np, min(150, 235 - widest))
    local spill = f.maxstack > room and room or 256
    if np > spill then
        error('too many parameters', 0)
    end
    local function slot(r)
        if r >= spill then
            return P .. 'x[' .. r .. ']'
        end
        return P .. (boxed[r] and 'b' or 'r') .. r
    end
    local function R(r)
        return boxed[r] and slot(r) .. '[1]' or slot(r)
    end
    local function RK(x)
        if x >= 256 then
            local constant = k[x - 256]
            if constant == nil then
                error('bad code', 0)
            end
            return constant
        end
        return R(x)
    end
    local function label(at)
        return P .. 'l' .. at
    end
    local function global(bx)
        local name = f.name[bx]
        if name == nil then
            error('bad code', 0)
        end
        if find(name, '^[%a_][%w_]*$') and not KEYWORDS[name] then
            return name
        end
        return H .. '.getfenv(1)[' .. k[bx] .. ']' -- a name LuaJIT can't spell (goto)
    end

    local out = {}
    local function put(line)
        out[#out + 1] = line
    end

    -- The header and the locals: every register, a captured parameter's box, the table past 150, the open results
    local params = {}
    for r = 0, np - 1 do
        params[#params + 1] = P .. 'r' .. r
    end
    local vararg = f.is_vararg % 4 >= 2 -- VARARG_ISVARARG
    if vararg then
        params[#params + 1] = '...'
    end
    put('function(' .. concat(params, ', ') .. ')')
    if f.nups >= MAX_UPVALUES then
        put('local ' .. H .. ' = ' .. P .. 'u0[2]') -- for the functions in it too
    end
    local names, values = {}, {}
    local function declare(name, value)
        names[#names + 1], values[#values + 1] = name, value
    end
    for r = 0, (f.maxstack < spill and f.maxstack or spill) - 1 do
        local value = 'nil'
        if r == np and vararg and f.is_vararg % 8 >= 4 then -- VARARG_NEEDSARG: 5.1's arg table
            value = '{n = ' .. H .. '.select("#", ...), ...}'
        end
        if boxed[r] then
            declare(slot(r), box(r < np and P .. 'r' .. r or value ~= 'nil' and value or ''))
        elseif r >= np then
            declare(slot(r), value)
        end
    end
    if f.maxstack > spill then
        declare(P .. 'x', '{}')
    end
    if open_results then
        declare(P .. 'm', 'nil')
    end
    if #names > 0 then
        put('local ' .. concat(names, ', ') .. ' = ' .. concat(values, ', '))
    end
    for r = spill, f.maxstack - 1 do
        if boxed[r] then
            put(slot(r) .. ' = ' .. box(''))
        end
    end

    -- Results that run to the top: the producer's first register and either its expression (taken by the next
    -- instruction) or nothing (packed into P..'m')
    local open
    local function args(from, to, at) -- registers from..to, and the open results when to is nil
        local parts = {}
        local last = to
        if last == nil then
            if open == nil then
                error('bad code', 0)
            end
            last = open.reg - 1
        end
        for r = from, last do
            parts[#parts + 1] = R(r)
        end
        if to == nil then
            parts[#parts + 1] = open.expr or H .. '.unpack(' .. P .. 'm, 1, ' .. P .. 'm.n)'
            open = nil
        end
        return concat(parts, ', ')
    end
    local function takes_open(at) -- the instruction at `at` takes open results, and nothing jumps to it
        if at > n or target[at] or data[at] then
            return false
        end
        local op, _, b = decode(code[at])
        return b == 0 and (op == CALL or op == TAILCALL or op == RETURN or op == SETLIST)
    end
    local function produce(a, expr, at)
        if takes_open(at + 1) then
            open = { reg = a, expr = expr }
        else
            put(P .. 'm = ' .. H .. '.pack(' .. expr .. ')')
            open = { reg = a }
        end
    end
    local function targets(a, count) -- R(a), ..., R(a + count - 1)
        local parts = {}
        for r = a, a + count - 1 do
            parts[#parts + 1] = R(r)
        end
        return concat(parts, ', ')
    end
    local function call(a, b)
        return R(a) .. '(' .. args(a + 1, b ~= 0 and a + b - 1 or nil) .. ')'
    end

    local after_tail
    local sizes = {} -- each register's last NEWTABLE sizes, for its SETLIST
    pc = 1
    while pc <= n do
        if target[pc] then
            put('::' .. label(pc) .. '::')
        end
        if not data[pc] then
            local op, a, b, c, bx, sbx = decode(code[pc])
            if op == MOVE then
                put(R(a) .. ' = ' .. R(b))
            elseif op == LOADK then
                put(R(a) .. ' = ' .. (k[bx] or error('bad code', 0)))
            elseif op == LOADBOOL then
                put(R(a) .. ' = ' .. (b ~= 0 and 'true' or 'false'))
                if c ~= 0 then
                    put('goto ' .. label(pc + 2))
                end
            elseif op == LOADNIL then
                for r = a, b do
                    put(R(r) .. ' = nil')
                end
            elseif op == GETUPVAL then
                put(R(a) .. ' = ' .. P .. 'u' .. b .. '[1]')
            elseif op == GETGLOBAL then
                put(R(a) .. ' = ' .. global(bx))
            elseif op == GETTABLE then
                put(R(a) .. ' = ' .. R(b) .. '[' .. RK(c) .. ']')
            elseif op == SETGLOBAL then
                put(global(bx) .. ' = ' .. R(a))
            elseif op == SETUPVAL then
                put(P .. 'u' .. b .. '[1] = ' .. R(a))
            elseif op == SETTABLE then
                put(R(a) .. '[' .. RK(b) .. '] = ' .. RK(c))
            elseif op == NEWTABLE then
                local narray, nhash = fb2int(b), fb2int(c)
                sizes[a] = narray .. ', ' .. nhash
                put(R(a) .. ' = ' .. ((narray > 0 or nhash > 0) and H .. '.new(' .. sizes[a] .. ')' or '{}'))
            elseif op == SELF then
                put(R(a + 1) .. ' = ' .. R(b))
                put(R(a) .. ' = ' .. R(a + 1) .. '[' .. RK(c) .. ']')
            elseif ARITH[op] then
                put(R(a) .. ' = ' .. RK(b) .. ' ' .. ARITH[op] .. ' ' .. RK(c))
            elseif op == UNM then
                put(R(a) .. ' = -' .. R(b))
            elseif op == NOT then
                put(R(a) .. ' = not ' .. R(b))
            elseif op == LEN then
                put(R(a) .. ' = #' .. R(b))
            elseif op == CONCAT then
                local parts = {}
                for r = b, c do
                    parts[#parts + 1] = R(r)
                end
                put(R(a) .. ' = ' .. concat(parts, ' .. '))
            elseif op == JMP then
                put('goto ' .. label(pc + 1 + sbx))
            elseif COMPARE[op] then
                -- the next instruction (a JMP) runs when the comparison is A, else it's skipped
                local test = RK(b) .. ' ' .. COMPARE[op] .. ' ' .. RK(c)
                put('if ' .. (a ~= 0 and 'not (' .. test .. ')' or test) .. ' then goto ' .. label(pc + 2) .. ' end')
            elseif op == TEST then
                put('if ' .. (c ~= 0 and 'not ' or '') .. R(a) .. ' then goto ' .. label(pc + 2) .. ' end')
            elseif op == TESTSET then
                put('if ' .. (c ~= 0 and 'not ' or '') .. R(b) .. ' then goto ' .. label(pc + 2) .. ' end')
                put(R(a) .. ' = ' .. R(b))
            elseif op == CALL then
                if c == 0 then
                    produce(a, call(a, b), pc)
                elseif c == 1 then
                    put(call(a, b))
                else
                    put(targets(a, c - 1) .. ' = ' .. call(a, b))
                end
            elseif op == TAILCALL then
                put('do return ' .. call(a, b) .. ' end')
                after_tail = pc + 1
            elseif op == RETURN then
                if b == 0 and open == nil and after_tail == pc then
                    -- the RETURN luac puts after a TAILCALL: never reached
                elseif b == 1 then
                    put('do return end')
                else
                    put('do return ' .. args(a, b ~= 0 and a + b - 2 or nil) .. ' end')
                end
            elseif op == FORLOOP then
                local index, limit, step, var = R(a), R(a + 1), R(a + 2), R(a + 3)
                put(index .. ' = ' .. index .. ' + ' .. step)
                put('if 0 < ' .. step .. ' then if ' .. index .. ' <= ' .. limit .. ' then ' .. var .. ' = ' ..
                    index .. '; goto ' .. label(pc + 1 + sbx) .. ' end elseif ' .. limit .. ' <= ' .. index ..
                    ' then ' .. var .. ' = ' .. index .. '; goto ' .. label(pc + 1 + sbx) .. ' end')
            elseif op == FORPREP then
                put(targets(a, 3) .. ' = ' .. H .. '.forprep(' .. targets(a, 3) .. ')')
                put('goto ' .. label(pc + 1 + sbx))
            elseif op == TFORLOOP then
                put(targets(a + 3, c) .. ' = ' .. R(a) .. '(' .. R(a + 1) .. ', ' .. R(a + 2) .. ')')
                put('if ' .. R(a + 3) .. ' == nil then goto ' .. label(pc + 2) .. ' end')
                put(R(a + 2) .. ' = ' .. R(a + 3))
            elseif op == SETLIST then
                if c == 0 then
                    c = code[pc + 1]
                    if c == nil then
                        error('unexpected end', 0)
                    end
                end
                local base = (c - 1) * FIELDS_PER_FLUSH
                if b == 0 then
                    put(R(a) .. ' = ' .. H .. '.setlist(' .. R(a) .. ', ' .. base .. ', ' .. (sizes[a] or '0, 0') ..
                        ', ' .. args(a + 1, nil) .. ')')
                else
                    for j = 1, b do
                        put(R(a) .. '[' .. (base + j) .. '] = ' .. R(a + j))
                    end
                end
            elseif op == CLOSE then
                for r = a, f.maxstack - 1 do
                    if boxed[r] then
                        put(slot(r) .. ' = ' .. box(slot(r) .. '[1]'))
                    end
                end
            elseif op == CLOSURE then
                local child = f.p[bx]
                local text = write_function(child, P, full)
                if child.nups == 0 then
                    put(R(a) .. ' = ' .. text)
                else
                    local ups, given = {}, {}
                    for j = 1, child.nups do
                        local wop, _, wb = decode(code[pc + j])
                        ups[j] = P .. 'u' .. (j - 1)
                        given[j] = wop == MOVE and slot(wb) or P .. 'u' .. wb
                    end
                    put(R(a) .. ' = (function(' .. concat(ups, ', ') .. ') return ' .. text .. ' end)(' ..
                        concat(given, ', ') .. ')')
                end
            elseif op == VARARG then
                if b == 0 then
                    produce(a, '...', pc)
                elseif b > 1 then
                    put(targets(a, b - 1) .. ' = ...')
                end
            else
                error('bad code', 0)
            end
        end
        pc = pc + 1
    end
    put('end')
    return concat(out, '\n')
end

-------------------------------------------------------------------------------

-- The prefix for made names: one no global name starts with
local function prefix(globals)
    local letters = 'abcdefghijklmnopqrstuvwxyz'
    for i = 0, 26 do
        local p = '_L51' .. sub(letters, i, i) .. '_'
        local taken = false
        for _, name in ipairs(globals) do
            if sub(name, 1, #p) == p then
                taken = true
                break
            end
        end
        if not taken then
            return p
        end
    end
    error('no free names', 0)
end

local function translate(bytes)
    if sub(bytes, 1, #HEADER) ~= HEADER then
        error('bad header', 0)
    end
    local seen = { full = false }
    local main = read_function(reader(bytes), seen)
    local P = prefix(seen)
    return 'local ' .. P .. 'H = ...\nreturn ' .. write_function(main, P, seen.full), not main.lines
end

local M = {}

-- The function a 5.1 chunk is, or nil and what's wrong, as 5.1's undump says it ("x.lua: bad header in precompiled
-- chunk")
function M.load(bytes, chunkname)
    chunkname = chunkname or '=?'
    local ok, source, stripped = pcall(translate, bytes)
    if not ok then
        local name = chunkname
        if find(name, '^[@=]') then
            name = sub(name, 2)
        elseif sub(name, 1, 1) == '\27' then
            name = 'binary string'
        end
        return nil, fmt('%s: %s in precompiled chunk', name, tostring(source))
    end
    local made, problem = loadstring(source, chunkname)
    if made == nil then
        return nil, problem
    end
    if stripped then
        made = loadstring(dump(made, true), chunkname) or made
    end
    return made(helpers)
end

return M
