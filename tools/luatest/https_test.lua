-- LuaSec's ssl.https over WinHTTP (src\core\lua\compat\https.lua), with Ashita's LuaSocket or Windower's: drives the
-- connection object the way socket.http does (send the request, read the status line, the headers, the body) against a
-- real https server, then https.request itself as addons call it, and checks a failed connection says so. Needs a
-- network. run.cmd builds luarun.exe and runs this once for each:
--   luarun https_test.lua <https.lua> <libs folder>      (addons\vanacore\libs\ashita, ...\libs\windower\libs)
package.path = arg[2] .. '\\?.lua'
assert(loadfile(arg[1]))()

local failures, checks = 0, 0
local function check(ok, what)
    checks = checks + 1
    if not ok then
        failures = failures + 1
        print('FAIL ' .. what)
    end
end

-- Windower's tables.lua replaces table.concat for the addon (with one that goes by pairs): a request doesn't use it
local concat = table.concat
table.concat = function () error('the addon\'s table.concat was used') end

-- LTN12's global is there once an addon has asked for ssl.https, as with LuaSec (Pricer uses it and requires only these)
require('socket')
check(ltn12 == nil, 'socket alone makes no ltn12 global')
local https = require('socket.ssl.https')
check(type(ltn12) == 'table' and type(ltn12.sink.table) == 'function', 'ssl.https makes the ltn12 global')
check(type(https.tcp) == 'function' and type(https.request) == 'function', 'the module has tcp and request')
check(require('ssl.https') == https, 'ssl.https is the same module')

-- LuaSec itself is VanaCore's: its ssl.dll must never load (trustme requires 'socket.ssl' as it loads). Its ssl.wrap is
-- wrap_test.lua's.
local ssl = require('socket.ssl')
check(require('ssl') == ssl, 'ssl is the same module as socket.ssl')
check(type(ssl.wrap) == 'function' and type(ssl.newcontext) == 'function', 'ssl has wrap and newcontext')
check(not pcall(require, 'ssl.core'), "ssl.core (ssl.dll's) doesn't load")

-- what socket.http does, step by step
local function get(host, path)
    local c = https.tcp({})()
    c:settimeout(15)
    check(c:connect(host, 443) == 1, 'connect')
    c:send('GET ' .. path .. ' HTTP/1.1\r\nhost: ' .. host .. '\r\nuser-agent: test\r\nconnection: close\r\n\r\n')
    local status = c:receive(5)
    check(status == 'HTTP/', 'first five bytes are HTTP/: ' .. tostring(status))
    local line = c:receive('*l', status)
    local code = tonumber(line:match('^HTTP/%d%.%d (%d+)'))
    local headers = {}
    while true do
        local header = c:receive('*l')
        if header == nil or header == '' then break end
        local name, value = header:match('^([^:]+):%s*(.*)$')
        headers[name:lower()] = value
    end
    local body = c:receive('*a')
    return code, headers, body, c
end

local code, headers, body, c = get('example.com', '/')
check(code == 200, 'example.com answers 200: ' .. tostring(code))
check(tonumber(headers['content-length']) == #body, 'Content-Length is the body\'s: ' .. tostring(headers['content-length']) .. ' vs ' .. #body)
check(headers['transfer-encoding'] == nil, 'no Transfer-Encoding left')
check(body:find('Example Domain', 1, true) ~= nil, 'the page is there')
local more, why = c:receive('*a')
check(more == nil and why == 'closed', 'a read past the end says closed')

-- a redirect isn't followed (socket.http does that): the status and Location come back
local code2, headers2 = get('www.github.com', '/')
check(code2 == 301 or code2 == 302 or code2 == 200, 'github answers: ' .. tostring(code2))

-- a host that isn't there
local bad = https.tcp({})()
bad:connect('this-host-does-not-exist.invalid', 443)
bad:send('GET / HTTP/1.1\r\nhost: this-host-does-not-exist.invalid\r\n\r\n')
local got, err = bad:receive(5)
check(got == nil and err == 'host or service not provided, or not known', 'an unknown host says so: ' .. tostring(err))

-- a certificate that isn't the host's is refused (WinHTTP checks them)
local wrong = https.tcp({})()
wrong:connect('wrong.host.badssl.com', 443)
wrong:send('GET / HTTP/1.1\r\nhost: wrong.host.badssl.com\r\n\r\n')
local got3, err3 = wrong:receive(5)
check(got3 == nil and err3 == 'certificate verify failed', 'a wrong certificate is refused: ' .. tostring(err3))

-- a request nobody can parse
local junk = https.tcp({})()
junk:connect('example.com', 443)
junk:send('not a request')
local got2, err2 = junk:receive('*l')
check(got2 == nil and err2 == 'malformed request', 'junk is refused: ' .. tostring(err2))

-- https.request, with a URL and with a table
local text, code3, headers3 = https.request('https://example.com/')
check(code3 == 200 and type(text) == 'string' and text:find('Example Domain', 1, true) ~= nil, 'request(url) gives the page: ' .. tostring(code3))
check(type(headers3) == 'table' and headers3['content-type'] ~= nil, 'and its headers')
local page = {}
local target = { url = 'https://example.com/', sink = ltn12.sink.table(page), headers = { cookie = 'sid=28' } }
local ok, code4 = https.request(target)
check(ok == 1 and code4 == 200 and concat(page):find('Example Domain', 1, true) ~= nil, 'request{...} fills the sink: ' .. tostring(code4))
local again, why2 = https.request(target)
check(again == nil and why2 == 'create function not permitted', 'the same table again is refused, as LuaSec does')

-- ssl.https's own TIMEOUT holds, not socket.http's 60 (Trust sets 0.075), to WinHTTP's next 4 seconds; 0 isn't no limit
for _, seconds in ipairs({ 0.075, 0 }) do
    https.TIMEOUT = seconds
    local started = os.time()
    local res, why3 = https.request{ url = 'https://10.255.255.1/', sink = ltn12.sink.null() } -- nobody's address
    check(res == nil and type(why3) == 'string', ('TIMEOUT %g gives up: %s'):format(seconds, tostring(why3)))
    check(os.time() - started < 10, ('TIMEOUT %g gives up in time'):format(seconds))
end
https.TIMEOUT = 60
table.concat = concat

-- Ashita's socket.http takes an https URL itself (Windower's doesn't)
if pcall(require, 'socket.ltn12') then
    local page5, code5 = require('socket.http').request('https://example.com/')
    check(code5 == 200 and page5:find('Example Domain', 1, true) ~= nil, 'http.request takes an https URL: ' .. tostring(code5))
end

print(('%d checks, %d failed'):format(checks, failures))
os.exit(failures == 0 and 0 or 1)
