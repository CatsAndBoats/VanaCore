-- LuaSec's ssl.wrap (src\core\lua\compat\https.lua, its TLS in src\core\lua_tls.cpp): TLS on the addon's own LuaSocket
-- socket, blocking and not (as AutoPricer drives it), against a real https server. Needs a network. run.cmd builds
-- luarun.exe and runs this once for each kind's LuaSocket:
--   luarun wrap_test.lua <https.lua> <libs folder>      (addons\vanacore\libs\ashita, ...\libs\windower\libs)
-- With '-' for https.lua it checks LuaSec itself instead (in a Lua 5.1 that loads Windower's ssl.dll, its LuaCore.dll, with
-- Windower's addons\libs as the folder): what's checked there is what LuaSec does, but for VanaCore's refusals.
local vanacore = arg[1] ~= '-'
package.path = arg[2] .. '\\?.lua'
if vanacore then
    assert(loadfile(arg[1]))()
else
    package.cpath = arg[2] .. '\\..\\..\\plugins\\libs\\?.dll'
end

local failures, checks = 0, 0
local verbose = arg[3] == '-v' -- each part's name as it starts
local function part(name)
    if verbose then
        io.write('-- ', name, '\n')
        io.flush()
    end
end
local function check(ok, what)
    checks = checks + 1
    if not ok then
        failures = failures + 1
        io.write('FAIL ', what, '\n')
        io.flush()
    end
end

local socket = require('socket')
local ssl = require('ssl')
local HOST = 'example.com'
local CFG = { mode = 'client', protocol = 'any', options = { 'all', 'no_sslv2', 'no_sslv3' }, verify = 'none' }
local REQUEST = 'GET / HTTP/1.0\r\nHost: ' .. HOST .. '\r\n\r\n' -- the answer: its headers, then the page until the server closes

local function connected(port)
    local tcp = socket.tcp()
    tcp:settimeout(10)
    local ok, why = tcp:connect(HOST, port or 443)
    check(ok == 1, 'connect: ' .. tostring(why))
    return tcp
end

part('blocking')
-- Blocking, with a timeout: the handshake, a request, the answer by line, by count and to the close, then closed
do
    local tcp = connected()
    local conn, why = ssl.wrap(tcp, CFG)
    check(conn ~= nil, 'wrap: ' .. tostring(why))
    check(tostring(conn):find('^SSL connection: ') ~= nil, 'tostring: ' .. tostring(conn))
    check(tcp:getfd() ~= conn:getfd(), 'the connection has the socket, the LuaSocket socket hasn\'t')
    conn:sni(HOST)
    check(conn:settimeout(10) == 1, 'settimeout')
    local done, herr = conn:dohandshake()
    check(done == true, 'handshake: ' .. tostring(herr))
    check(conn:dohandshake() == true, 'a second handshake is done already')
    local info = conn:info()
    check(type(info) == 'table' and (info.protocol == 'TLSv1.3' or info.protocol == 'TLSv1.2'), 'info().protocol: ' .. tostring(info and info.protocol))
    check(type(info.cipher) == 'string' and info.cipher ~= '' and type(info.bits) == 'number', 'info() cipher and bits')
    check(conn:info('protocol') == info.protocol, 'info(field)')
    check(conn:want() == 'nothing', 'want: ' .. tostring(conn:want()))
    local verified = conn:getpeerverification()
    check(type(verified) == 'boolean', 'getpeerverification answers')
    local sent, serr = conn:send(REQUEST)
    check(sent == #REQUEST, 'send returns the last byte sent: ' .. tostring(sent) .. ' ' .. tostring(serr))
    check(conn:send('x', 2) == 1, 'send of nothing (i past j) returns i - 1')
    local status = conn:receive('*l')
    check(status == 'HTTP/1.1 200 OK', 'status line: ' .. tostring(status))
    repeat
        local line = conn:receive('*l', '>')
        check(line ~= nil and line:sub(1, 1) == '>', 'receive keeps the prefix')
    until line == nil or line == '>'
    local part = conn:receive(100)
    check(part ~= nil and #part == 100, 'receive by count')
    local rest = conn:receive('*a')
    check(rest ~= nil and (part .. rest):find('Example Domain', 1, true) ~= nil, 'the rest of the page, to the close')
    check(conn:dirty() == false, 'nothing left to read: dirty is false')
    local more, merr, partial = conn:receive('*a')
    check(more == nil and merr == 'closed' and partial == '', 'past the end: nil, closed: ' .. tostring(merr))
    local received, sentb = conn:getstats()
    check(received > 100 and sentb == #REQUEST, 'getstats: ' .. tostring(received) .. ' ' .. tostring(sentb))
    conn:close()
    check(tostring(conn):find('%(closed%)$') ~= nil, 'tostring says closed')
    local after, aerr = conn:receive('*l')
    check(after == nil and aerr == 'closed', 'a read after close says closed: ' .. tostring(aerr))
    if vanacore then -- LuaSec's own hangs: it hands OpenSSL the connection it freed
        local done2, herr2 = conn:dohandshake()
        check(done2 == false and herr2 == 'closed', 'a handshake after close says closed: ' .. tostring(herr2))
    end
    tcp:close()
end

part('non-blocking')
-- Not blocking, as AutoPricer does it: wantread and wantwrite until done, select on the connection, receive in pieces
do
    local tcp = socket.tcp()
    tcp:settimeout(0)
    tcp:connect(HOST, 443)
    local _, writable = socket.select(nil, { tcp }, 10)
    check(writable and writable[1] == tcp, 'non-blocking connect completes')
    local conn = ssl.wrap(tcp, CFG)
    conn:sni(HOST)
    conn:settimeout(0)
    local waits, done, herr = 0, nil, nil
    for _ = 1, 500 do
        done, herr = conn:dohandshake()
        if done then break end
        check(herr == 'wantread' or herr == 'wantwrite', 'a handshake not done yet waits: ' .. tostring(herr))
        if herr ~= 'wantread' and herr ~= 'wantwrite' then break end
        check(conn:want() == (herr == 'wantread' and 'read' or 'write'), 'want follows: ' .. tostring(conn:want()))
        waits = waits + 1
        socket.select(herr == 'wantread' and { conn } or nil, herr == 'wantwrite' and { conn } or nil, 1)
    end
    check(done == true and waits > 0, 'the handshake waited and finished: ' .. tostring(herr) .. ', ' .. waits .. ' waits')
    local quiet, qerr, qpart = conn:receive(16384)
    check(quiet == nil and qerr == 'wantread' and qpart == '', 'nothing to read yet: nil, wantread: ' .. tostring(qerr))
    local i = 1
    while i <= #REQUEST do
        local last, serr, partial_last = conn:send(REQUEST, i)
        if last then
            i = last + 1
        else
            check(serr == 'wantread' or serr == 'wantwrite', 'send waits: ' .. tostring(serr))
            i = (partial_last or i - 1) + 1
            socket.select(nil, { conn }, 1)
        end
    end
    local chunks, rounds = {}, 0
    while rounds < 2000 do
        rounds = rounds + 1
        local data, rerr, part = conn:receive(16384)
        chunks[#chunks + 1] = data or part
        if rerr == 'closed' then break end
        if not data then
            check(rerr == 'wantread' or rerr == 'wantwrite', 'receive waits: ' .. tostring(rerr))
            if rerr ~= 'wantread' and rerr ~= 'wantwrite' then break end
            socket.select({ conn }, nil, 1)
        end
    end
    local answer = table.concat(chunks)
    check(answer:find('^HTTP/1.1 200 OK') ~= nil and answer:find('Example Domain', 1, true) ~= nil, 'the whole answer, in pieces')
    conn:close()
end

part('timeout')
-- A timeout runs out on a read the server won't answer: wantread, as LuaSec says
do
    local conn = ssl.wrap(connected(), CFG)
    conn:sni(HOST)
    conn:settimeout(10)
    conn:dohandshake()
    conn:settimeout(0.3)
    local started = socket.gettime()
    local line, lerr = conn:receive('*l')
    local took = socket.gettime() - started
    check(line == nil and lerr == 'wantread', 'a read past its timeout: nil, wantread: ' .. tostring(lerr))
    check(took >= 0.25 and took < 3, ('it waited its timeout: %.2f s'):format(took))
    conn:close()
end

part('protocols')
-- The protocol asked for, ALPN, and a context made first
for _, case in ipairs({ { 'tlsv1_2', 'TLSv1.2' }, { 'tlsv1_3', 'TLSv1.3' } }) do
    local conn = ssl.wrap(connected(), { mode = 'client', protocol = case[1], verify = 'none' })
    conn:sni(HOST)
    conn:settimeout(10)
    local done, herr = conn:dohandshake()
    check(done == true and conn:info().protocol == case[2], case[1] .. ' gives ' .. case[2] .. ': ' .. tostring(herr or conn:info().protocol))
    conn:close()
end
do
    local ctx = assert(ssl.newcontext({ mode = 'client', protocol = 'any', verify = 'none', alpn = { 'http/1.1' } }))
    local conn = ssl.wrap(connected(), ctx)
    conn:sni(HOST)
    conn:settimeout(10)
    local done, herr = conn:dohandshake()
    check(done == true, 'wrap with a context: ' .. tostring(herr))
    check(conn:getalpn() == 'http/1.1', 'the ALPN the server chose: ' .. tostring(conn:getalpn()))
    conn:close()
end

part('port 80')
-- A server that doesn't speak TLS: the handshake fails, and says why
do
    local conn = ssl.wrap(connected(80), CFG)
    conn:sni(HOST)
    conn:settimeout(10)
    local done, herr = conn:dohandshake()
    check(done == false and type(herr) == 'string' and herr ~= 'wantread' and herr ~= 'wantwrite', 'TLS to port 80 fails: ' .. tostring(herr))
    conn:close()
end

part('contexts')
check(ssl.newcontext({ mode = 'client', protocol = 'bogus' }) == nil, 'an unknown protocol is refused')
local made, ctx = pcall(ssl.newcontext, { protocol = 'any' })
check(not made or ctx == nil, 'no mode is refused (LuaSec raises an error)')

part('refusals')
-- What VanaCore refuses, and LuaSec's own C modules
if vanacore then
    local tcp = connected()
    local none, why = ssl.wrap(tcp, { mode = 'client', protocol = 'any', verify = { 'peer', 'fail_if_no_peer_cert' }, cafile = 'x' })
    check(none == nil and why:find('verify \'peer\'', 1, true) ~= nil, 'verify peer is refused, saying so: ' .. tostring(why))
    check(tcp:getfd() >= 0, 'a refused wrap leaves the socket the addon\'s')
    local server, swhy = ssl.wrap(tcp, { mode = 'server', protocol = 'any' })
    check(server == nil and swhy:find('server', 1, true) ~= nil, 'server mode is refused: ' .. tostring(swhy))
    check(ssl.wrap(tcp, { mode = 'client', protocol = 'any', key = 'k.pem', certificate = 'c.pem' }) == nil, 'a client certificate is refused')
    tcp:close()
    local closed, cwhy = ssl.wrap(tcp, CFG)
    check(closed == nil and cwhy == 'closed', 'a closed socket: nil, closed: ' .. tostring(cwhy))
    check(not pcall(require, 'ssl.core'), "ssl.core (ssl.dll's) doesn't load")
    check(require('ssl.config').capabilities.alpn == true, 'ssl.config')
    check(require('socket.ssl') == ssl, 'socket.ssl is ssl')
end

io.write(('%d checks, %d failed\n'):format(checks, failures))
io.flush()
os.exit(failures == 0 and 0 or 1)
