-- Ashita's string.pack, string.unpack and string.packsize, as src\core\lua\compat\ashita.lua has them, against what
-- Ashita 4's own (Addons.dll: Lua 5.3's lstrlib with a 32-bit Lua Integer) does: sizes, the cut to 32 bits, the
-- overflow checks only under 4 bytes, and 4-byte unsigned values coming back signed. run.cmd builds luarun.exe and
-- runs this:
--   luarun ashita_pack_test.lua <ashita.lua>
local source_path = arg[1]

local source = io.open(source_path, 'rb'):read('*a')
local first = source:find('-- string.pack, string.unpack and string.packsize:', 1, true)
local last = source:find('-- AshitaCore:', first or 1, true)
assert(first and last, 'no string.pack section in ' .. source_path)
local section = source:sub(first, last - 1) -- the section and the comment rule after it
local chunk = assert(loadstring("local ffi = require('ffi'); local getinfo = debug.getinfo\n" .. section, '@pack'))
local saved = { string.pack, string.unpack, string.packsize }
string.pack, string.unpack, string.packsize = nil, nil, nil
chunk()
local pack, unpack, packsize = string.pack, string.unpack, string.packsize
string.pack, string.unpack, string.packsize = saved[1], saved[2], saved[3]

local failures, checks = 0, 0
local function check(ok, what)
    checks = checks + 1
    if not ok then
        failures = failures + 1
        print('FAIL ' .. what)
    end
end
local function hex(s)
    return (s:gsub('.', function (c) return ('%02X '):format(c:byte()) end))
end
local function show(v)
    return type(v) == 'string' and hex(v) or tostring(v)
end
local function same(got, want, what)
    check(got == want, ('%s: %s, want %s'):format(what, show(got), show(want)))
end
local function fails(want, what, f, ...)
    local ok, err = pcall(f, ...)
    check(not ok and tostring(err):find(want, 1, true) ~= nil,
        ('%s: %s, want an error with "%s"'):format(what, ok and 'no error' or tostring(err), want))
end

-- sizes: Ashita's Lua Integer and size_t are 4 bytes
same(packsize('j'), 4, 'packsize j')
same(packsize('J'), 4, 'packsize J')
same(packsize('T'), 4, 'packsize T')
same(packsize('l'), 4, 'packsize l')
same(packsize('i'), 4, 'packsize i')
same(packsize('n'), 8, 'packsize n')
same(#pack('s', 'ab'), 6, 's has a 4-byte length')

-- a float read as 32 bits with bit.bor (signed), packed I4 and read back as f, as Captain's packet parser does
local bits = bit.bor(bit.lshift(0xBF, 24), bit.lshift(0xC0, 16))
same(bits < 0, true, 'bit.bor gives a negative number')
same(unpack('f', pack('I4', bits)), -1.5, 'I4 of a signed float pattern, back as f')
same(pack('I4', -1), '\255\255\255\255', 'I4 -1')
same(pack('J', -2), '\254\255\255\255', 'J -2')
same(pack('I', -1), '\255\255\255\255', 'I -1')

-- cut to 32 bits as the C cast is: toward zero, and out of range is -2^31
same(pack('i4', 1.9), '\1\0\0\0', 'i4 1.9')
same(pack('i4', -1.9), '\255\255\255\255', 'i4 -1.9')
same(pack('I4', 2147483647), '\255\255\255\127', 'I4 2^31-1')
same(pack('I4', 3221225472), '\0\0\0\128', 'I4 past 2^31 (out of range)')
same(pack('i4', -2147483648), '\0\0\0\128', 'i4 -2^31')
same(pack('i4', 1 / 0), '\0\0\0\128', 'i4 inf')
same(pack('i4', 0 / 0), '\0\0\0\128', 'i4 nan')
same(pack('i4', '7'), '\7\0\0\0', 'i4 from a string')
fails('number expected, got table', 'i4 a table', pack, 'i4', {})

-- under 4 bytes, the overflow checks
fails('unsigned overflow', 'I2 -1', pack, 'I2', -1)
fails('unsigned overflow', 'I2 65536', pack, 'I2', 65536)
fails('unsigned overflow', 'B 256', pack, 'B', 256)
same(pack('B', 255), '\255', 'B 255')
same(pack('I3', 16777215), '\255\255\255', 'I3 max')
fails('integer overflow', 'i2 32768', pack, 'i2', 32768)
fails('integer overflow', 'b -129', pack, 'b', -129)
same(pack('h', -32768), '\0\128', 'h min')
same(pack('>h', -2), '\255\254', '>h -2')

-- past 4 bytes: the sign extends for signed options, 0 for unsigned
same(pack('i8', -1), ('\255'):rep(8), 'i8 -1')
same(pack('I8', -1), '\255\255\255\255\0\0\0\0', 'I8 -1')
same(pack('i8', 5), '\5' .. ('\0'):rep(7), 'i8 5')
same(pack('>i8', -2), ('\255'):rep(7) .. '\254', '>i8 -2')
same(pack('i16', -1), ('\255'):rep(16), 'i16 -1')

-- unpack: 32-bit signed results
same(unpack('I4', '\255\255\255\255'), -1, 'unpack I4 FFFFFFFF')
same(unpack('I4', '\0\0\0\128'), -2147483648, 'unpack I4 80000000')
same(unpack('I4', '\255\255\255\127'), 2147483647, 'unpack I4 7FFFFFFF')
same(unpack('J', '\255\255\255\255'), -1, 'unpack J')
same(unpack('i4', '\254\255\255\255'), -2, 'unpack i4 -2')
same(unpack('I2', '\255\255'), 65535, 'unpack I2')
same(unpack('i2', '\255\255'), -1, 'unpack i2')
same(unpack('I3', '\255\255\255'), 16777215, 'unpack I3')
same(unpack('i3', '\255\255\255'), -1, 'unpack i3')
same(unpack('B', '\200'), 200, 'unpack B')
same(unpack('b', '\200'), -56, 'unpack b')
same(unpack('>I2', '\18\52'), 0x1234, 'unpack >I2')
same(unpack('i8', ('\255'):rep(8)), -1, 'unpack i8 -1')
same(unpack('I8', '\255\255\255\255\0\0\0\0'), -1, 'unpack I8 FFFFFFFF')
same(unpack('i8', '\5' .. ('\0'):rep(7)), 5, 'unpack i8 5')
fails('8-byte integer does not fit into Lua Integer', 'unpack i8 2^31', unpack, 'i8', '\0\0\0\128\0\0\0\0')
fails('8-byte integer does not fit into Lua Integer', 'unpack I8 2^32', unpack, 'I8', '\0\0\0\0\1\0\0\0')
same(select(2, unpack('I4', '\1\0\0\0')), 5, 'unpack position after I4')
same(unpack('H', '\1\0\2\0', 3.7), 2, 'unpack from 3.7 (cut to 3)')
same(unpack('s', pack('s', 'hello')), 'hello', 's both ways')
fails('data string too short', 'unpack s with length FFFFFFFF', unpack, 's', '\255\255\255\255ab')

-- floats
same(unpack('f', pack('f', 1.5)), 1.5, 'f 1.5')
same(unpack('d', pack('d', 0.1)), 0.1, 'd 0.1')
same(unpack('>n', pack('>n', -123.25)), -123.25, '>n')

print(('ashita_pack_test: %d checks, %d failed'):format(checks, failures))
if failures > 0 then
    os.exit(1)
end
