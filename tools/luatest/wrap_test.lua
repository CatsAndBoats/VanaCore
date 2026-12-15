-- LuaSec's ssl.wrap (src\core\lua\compat\https.lua, its TLS in src\core\lua_tls.cpp): TLS on the addon's own LuaSocket
-- socket, blocking and not (as AutoPricer drives it), against a real https server. Needs a network. run.cmd builds
-- luarun.exe and runs this once for each kind's LuaSocket:
--   luarun wrap_test.lua <https.lua> <libs folder>      (addons\vanacore\libs\ashita, ...\libs\windower\libs)
-- With '-' for https.lua it checks LuaSec itself instead (in a Lua 5.1 that loads Windower's ssl.dll, its LuaCore.dll, with
-- Windower's addons\libs as the folder): what's checked there is what LuaSec does, but for VanaCore's refusals.
-- Certificates: checked against the CA file LUARUN_CA names (run.cmd writes Windows' root certificates there, as XIHDUI
-- does), and VanaCore's log line for one that fails goes to the file LUARUN_LOG names (luarun_tls.cpp).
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

part('certificates')
-- The server's certificates (LuaSec's objects) and how they're checked against the CA files given
local function handshake(params)
    local conn = assert(ssl.wrap(connected(), params))
    conn:sni(HOST)
    conn:settimeout(10)
    return conn, conn:dohandshake()
end
local function cn(name)
    for _, part in ipairs(name) do
        if part.name == 'commonName' then return part.value end
    end
end
local function same_name(a, b)
    if #a ~= #b then return false end
    for i = 1, #a do
        if a[i].oid ~= b[i].oid or a[i].value ~= b[i].value then return false end
    end
    return true
end
local x509 = require('ssl.x509')
local chain
do
    local conn, done = handshake(CFG)
    check(done == true, 'handshake for the certificates')
    local cert = conn:getpeercertificate()
    chain = conn:getpeerchain()
    check(tostring(cert):find('^X509 certificate: ') ~= nil, 'tostring: ' .. tostring(cert))
    check(type(chain) == 'table' and #chain >= 2 and chain[1] ~= cert, 'getpeerchain: the chain, new objects: ' .. tostring(chain and #chain))
    check(conn:getpeercertificate(#chain):pem() == chain[#chain]:pem() and conn:getpeercertificate(#chain + 1) == nil, 'getpeercertificate(n)')
    local none, nwhy = conn:getpeercertificate(0)
    check(none == nil and nwhy == 'invalid certificate index', 'getpeercertificate(0): ' .. tostring(nwhy))
    local subject = cert:subject()
    check(subject[1] and subject[1].oid and subject[1].name and subject[1].value, 'subject: { oid, name, value } each')
    local names = cert:extensions()['2.5.29.17']
    check(names and names.name == 'X509v3 Subject Alternative Name', 'extensions: the alternative names')
    local listed = false
    for _, name in ipairs(names and names.dNSName or {}) do listed = listed or name == HOST end
    check(listed, 'its dNSName names list ' .. HOST)
    for i = 1, #chain - 1 do
        check(same_name(chain[i]:issuer(), chain[i + 1]:subject()), 'certificate ' .. i .. ' was issued by the next')
    end
    check(#cert:digest() == 40 and cert:digest() == cert:digest('sha1') and #cert:digest('sha256') == 64 and #cert:digest('sha512') == 128, 'digest: sha1, sha256, sha512 in hex')
    local md5, mwhy = cert:digest('md5')
    check(md5 == nil and mwhy == 'digest algorithm not supported (md5)', 'digest md5: ' .. tostring(mwhy))
    check(cert:notbefore():find('^%u%l%l [ %d]%d %d%d:%d%d:%d%d %d%d%d%d GMT$') ~= nil, 'notbefore: ' .. cert:notbefore())
    check(cert:notafter():find('^%u%l%l [ %d]%d %d%d:%d%d:%d%d %d%d%d%d GMT$') ~= nil, 'notafter: ' .. cert:notafter())
    check(cert:validat(os.time()) == true and cert:validat(0) == false, 'validat')
    check(cert:serial():find('^%x+$') ~= nil and cert:serial() == cert:serial():upper(), 'serial: ' .. cert:serial())
    check(type(cert:getsignaturename()) == 'string' and cert:getsignaturename() ~= 'UNDEF', 'getsignaturename: ' .. tostring(cert:getsignaturename()))
    local key, kind, bits = cert:pubkey()
    check(key:find('^%-%-%-%-%-BEGIN PUBLIC KEY%-%-%-%-%-\n') ~= nil and (kind == 'EC' or kind == 'RSA') and bits >= 256, 'pubkey: ' .. tostring(kind) .. ' ' .. tostring(bits))
    check(cert:setencode('utf8') == true and cert:setencode('ai5') == true and cert:setencode('bogus') == false, 'setencode')
    local loaded = x509.load(cert:pem())
    check(loaded and loaded:digest('sha256') == cert:digest('sha256'), 'x509.load of its pem is the same certificate')
    check(x509.load('not a certificate') == nil and require('ssl').loadcertificate == x509.load, 'x509.load of nothing: nil')
    check(conn:getpeerverification() == false, 'verify none, no CA file: it doesn\'t check out')
    conn:close()
    check(cn(cert:subject()) ~= nil or cert:subject()[1] ~= nil, 'a certificate outlives its connection')
    local after, awhy = conn:getpeercertificate()
    check(after == nil and awhy == 'closed', 'getpeercertificate after close: ' .. tostring(awhy))
    local verified, vwhy = conn:getpeerverification()
    check(verified == false and vwhy == 'closed', 'getpeerverification after close: ' .. tostring(vwhy))
end
do -- issued: a CA certificate that isn't self-signed ends no chain, as OpenSSL has it
    local ok, why = chain[2]:issued(chain[1])
    check(ok == nil and why == 'unable to get issuer certificate', 'an intermediate:issued(its certificate): ' .. tostring(why))
    ok, why = chain[1]:issued(chain[1])
    check(ok == nil and why == 'unable to get local issuer certificate', 'a certificate:issued(itself): ' .. tostring(why))
    check(not pcall(chain[2].issued, chain[2], chain[1], 'x'), 'issued with a string: an error')
end
local temp = (os.getenv('TEMP') or '.') .. '\\wrap_test_ca.pem'
do -- a CA file holding the server's intermediate alone: OpenSSL looks on for its issuer, in the CA file only
    local file = assert(io.open(temp, 'wb'))
    file:write(chain[2]:pem())
    file:close()
    local conn, done = handshake({ mode = 'client', protocol = 'any', verify = 'peer', cafile = temp, verifyext = 'lsec_continue' })
    local verified, reasons = conn:getpeerverification()
    check(done == true and verified == false and type(reasons) == 'table' and reasons[2] and reasons[2][1] == 'unable to get issuer certificate', 'lsec_continue: the reasons by depth')
    conn:close()
    conn = handshake({ mode = 'client', protocol = 'any', verify = 'none', cafile = temp })
    verified, reasons = conn:getpeerverification()
    check(verified == false and reasons == 'unable to get issuer certificate', 'verify none: the reason: ' .. tostring(reasons))
    conn:close()
    os.remove(temp)
end
local roots = os.getenv('LUARUN_CA')
if roots then -- Windows' root certificates, as XIHDUI gives them
    local conn, done = handshake({ mode = 'client', protocol = 'any', verify = { 'peer', 'fail_if_no_peer_cert' }, cafile = roots, options = 'all' })
    local verified, why = conn:getpeerverification()
    if verified == false and why == 'unable to get local issuer certificate' then
        io.write('-- skipped: Windows hasn\'t the root certificate ', HOST, '\'s chain needs\n')
    else
        check(done == true and verified == true, 'checked against the root certificates: ' .. tostring(why))
    end
    conn:close()
end
do -- verify peer and a certificate that doesn't check out: LuaSec refuses the connection, VanaCore carries on and logs
    local log = os.getenv('LUARUN_LOG')
    if log then os.remove(log) end
    local conn, done, why = handshake({ mode = 'client', protocol = 'any', verify = 'peer' })
    if vanacore then
        check(done == true, 'verify peer, no CA file: the connection carries on: ' .. tostring(why))
        local verified, vwhy = conn:getpeerverification()
        check(verified == false and vwhy == 'unable to get local issuer certificate', 'and says why: ' .. tostring(vwhy))
        local file = log and io.open(log, 'rb')
        local text = file and file:read('*a') or ''
        if file then file:close() end
        check(log == nil or text:find(HOST .. '\'s certificate didn\'t check out (unable to get local issuer certificate)', 1, true) ~= nil, 'the log has a line: ' .. text)
    else
        check(done == false and why == 'certificate verify failed', 'verify peer, no CA file: refused: ' .. tostring(why))
    end
    conn:close()
end

part('refusals')
-- What VanaCore refuses, and LuaSec's own C modules
if vanacore then
    local tcp = connected()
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
