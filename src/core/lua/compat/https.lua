--[[
https for LuaSocket: LuaSec's modules ('ssl.https', 'ssl', 'ssl.x509'), which Ashita and Windower both carry: ssl.https
over Windows' WinHTTP, and ssl.wrap (TLS on an addon's own socket) over the Mbed TLS built into VanaCore (at the end).

LuaSec's ssl.dll is built for the Lua each of them has, and can't run in VanaCore's LuaJIT (ventures failed to load on
'ssl.core' not found; trustme crashed the game). So the connection object LuaSocket's socket.http drives is made here, and
the request goes through WinHTTP, which does the TLS and checks the certificates (LuaSec, as both carry it, doesn't).
socket.http writes its request to the connection and reads the answer back, so the connection keeps what's sent until the
first read, makes the request then, and reads the answer from what WinHTTP gave back (as an HTTP/1.1 response with a
Content-Length). Redirects are left to socket.http. A request blocks the game's thread, as LuaSec's own do: vana.http
(lua\net.lua) is the one that doesn't.

Run for every addon before its kind's compatibility layer, not only for Ashita's and Windower's: an addon of VanaCore's
own may run compat\ashita.lua by itself (YunaUI). Nothing is made until an addon asks for one of the modules.
--]]

-- Kept before the addon runs: an addon's libraries may replace them (Windower's tables.lua has its own table.concat).
local require, pcall, error, type, tonumber, tostring = require, pcall, error, type, tonumber, tostring
local setmetatable, getmetatable, ipairs = setmetatable, getmetatable, ipairs
local io = io -- the table: io.open is looked up when used, so the compatibility layer's folder mapping applies
local find, match, gmatch, gsub, sub, byte, lower, char, format =
    string.find, string.match, string.gmatch, string.gsub, string.sub, string.byte, string.lower, string.char, string.format
local concat, floor, min, max = table.concat, math.floor, math.min, math.max
local preload = package.preload

-- Over WinHTTP: perform(method, host, port, uri, headers, body, seconds) -> the answer's raw headers and its body, or nil
-- and why. Its functions are declared under names of their own, so an addon's WinHTTP declarations don't meet these.
local function winhttp_requests()
    local ffi = require('ffi')
    ffi.cdef [[
        typedef void* vc_hinternet;
        vc_hinternet vc_WinHttpOpen(const wchar_t* agent, uint32_t access, const wchar_t* proxy, const wchar_t* bypass,
            uint32_t flags) __asm__("WinHttpOpen");
        vc_hinternet vc_WinHttpConnect(vc_hinternet session, const wchar_t* server, uint16_t port, uint32_t reserved)
            __asm__("WinHttpConnect");
        vc_hinternet vc_WinHttpOpenRequest(vc_hinternet connection, const wchar_t* verb, const wchar_t* object,
            const wchar_t* version, const wchar_t* referrer, const wchar_t** accept, uint32_t flags) __asm__("WinHttpOpenRequest");
        int vc_WinHttpSetTimeouts(vc_hinternet handle, int resolve, int connect, int send, int receive) __asm__("WinHttpSetTimeouts");
        int vc_WinHttpSetOption(vc_hinternet handle, uint32_t option, void* buffer, uint32_t length) __asm__("WinHttpSetOption");
        int vc_WinHttpSendRequest(vc_hinternet request, const wchar_t* headers, uint32_t headers_length, const void* optional,
            uint32_t optional_length, uint32_t total_length, uintptr_t context) __asm__("WinHttpSendRequest");
        int vc_WinHttpReceiveResponse(vc_hinternet request, void* reserved) __asm__("WinHttpReceiveResponse");
        int vc_WinHttpQueryHeaders(vc_hinternet request, uint32_t info, const wchar_t* name, void* buffer, uint32_t* length,
            uint32_t* index) __asm__("WinHttpQueryHeaders");
        int vc_WinHttpReadData(vc_hinternet request, void* buffer, uint32_t to_read, uint32_t* read) __asm__("WinHttpReadData");
        int vc_WinHttpCloseHandle(vc_hinternet handle) __asm__("WinHttpCloseHandle");
        uint32_t vc_GetLastError(void) __asm__("GetLastError");
    ]]
    local winhttp, kernel = ffi.load('winhttp'), ffi.load('kernel32')

    -- nil and why the call just made failed: the words an addon knows from LuaSocket for the usual ones
    local REASONS = { [12002] = 'timeout', [12007] = 'host or service not provided, or not known', [12029] = 'connection refused',
        [12030] = 'closed', [12175] = 'certificate verify failed' }
    local function failure(what)
        local code = kernel.vc_GetLastError()
        return nil, REASONS[code] or format('%s (Windows error %d)', what, code)
    end

    -- The text as UTF-16 (header and URL text is ASCII; any other byte goes through as the character of that number)
    local function wide(text)
        local out = ffi.new('wchar_t[?]', #text + 1)
        for i = 1, #text do
            out[i - 1] = byte(text, i)
        end
        return out
    end

    -- A response's header lines (the status line first, no blank line after), as text
    local function raw_headers(request)
        local size = ffi.new('uint32_t[1]', 0)
        winhttp.vc_WinHttpQueryHeaders(request, 22, nil, nil, size, nil) -- WINHTTP_QUERY_RAW_HEADERS_CRLF: asks how long
        if size[0] == 0 then
            return nil
        end
        local buffer = ffi.new('wchar_t[?]', size[0] / 2 + 1)
        if winhttp.vc_WinHttpQueryHeaders(request, 22, nil, buffer, size, nil) == 0 then
            return nil
        end
        local chars = {}
        for i = 0, size[0] / 2 - 1 do
            chars[#chars + 1] = char(buffer[i] % 256)
        end
        return (gsub(concat(chars), '[\r\n]+$', ''))
    end

    return function (method, host, port, uri, headers, body, seconds)
        local ms = max(floor(min(seconds or 15, 20) * 1000), 1) -- 0 would be no limit at all
        local session = winhttp.vc_WinHttpOpen(wide('VanaCore'), 0, nil, nil, 0)
        if session == nil then
            return nil, 'WinHTTP failed to open'
        end
        local connection, request
        local function finish(...)
            if request ~= nil then winhttp.vc_WinHttpCloseHandle(request) end
            if connection ~= nil then winhttp.vc_WinHttpCloseHandle(connection) end
            winhttp.vc_WinHttpCloseHandle(session)
            return ...
        end
        connection = winhttp.vc_WinHttpConnect(session, wide(host), port, 0)
        if connection == nil then
            return finish(nil, 'connection failed')
        end
        request = winhttp.vc_WinHttpOpenRequest(connection, wide(method), wide(uri), nil, nil, nil, 0x00800000) -- _FLAG_SECURE
        if request == nil then
            return finish(nil, 'request failed')
        end
        winhttp.vc_WinHttpSetTimeouts(request, ms, ms, ms, ms)
        winhttp.vc_WinHttpSetOption(request, 88, ffi.new('uint32_t[1]', 0), 4) -- REDIRECT_POLICY: NEVER (socket.http follows them)
        local sent = winhttp.vc_WinHttpSendRequest(request, #headers > 0 and wide(headers) or nil, #headers > 0 and 0xFFFFFFFF or 0,
            #body > 0 and body or nil, #body, #body, 0)
        if sent == 0 then
            return finish(failure('send failed'))
        end
        if winhttp.vc_WinHttpReceiveResponse(request, nil) == 0 then
            return finish(failure('no response'))
        end
        local raw = raw_headers(request)
        if raw == nil then
            return finish(nil, 'no response headers')
        end
        local chunks, buffer, read = {}, ffi.new('uint8_t[?]', 16384), ffi.new('uint32_t[1]')
        while true do
            if winhttp.vc_WinHttpReadData(request, buffer, 16384, read) == 0 then
                return finish(failure('read failed'))
            end
            if read[0] == 0 then
                break
            end
            chunks[#chunks + 1] = ffi.string(buffer, read[0])
        end
        return finish(raw, concat(chunks))
    end
end

-- A chunked body (what socket.http sends when it has no length for the body) as it was before the chunk sizes
local function unchunk(data)
    local out, at = {}, 1
    while true do
        local line_end = find(data, '\r\n', at, true)
        local size = line_end and tonumber(match(sub(data, at, line_end - 1), '^%x+') or '', 16)
        if not size or size == 0 then
            break
        end
        out[#out + 1] = sub(data, line_end + 2, line_end + 1 + size)
        at = line_end + 2 + size + 2
    end
    return concat(out)
end

-- The request socket.http wrote: its method, uri, the headers WinHTTP doesn't make itself, and the body
local function parse_request(text)
    local head, body = match(text, '^(.-)\r\n\r\n(.*)$')
    local method, uri = match(head or '', '^(%S+) (%S+) HTTP/')
    if not method then
        return nil
    end
    local kept, chunked = {}, false
    for line in gmatch(head, '[^\r\n]+') do
        local name, value = match(line, '^([^:]+):%s*(.*)$')
        if name then
            local key = lower(name)
            if key == 'transfer-encoding' and find(lower(value), 'chunked', 1, true) then
                chunked = true
            end
            if key ~= 'host' and key ~= 'content-length' and key ~= 'transfer-encoding' and key ~= 'connection' then
                kept[#kept + 1] = name .. ': ' .. value
            end
        end
    end
    return method, uri, #kept > 0 and concat(kept, '\r\n') .. '\r\n' or '', chunked and unchunk(body) or body
end

-- What socket.http reads: WinHTTP's answer as an HTTP/1.1 response that ends with its body
local function response(raw, body)
    local status, rest = match(raw, '^([^\r\n]*)\r?\n?(.*)$')
    local kept = {}
    for line in gmatch(rest, '[^\r\n]+') do
        local name = match(line, '^([^:]+):')
        if name then
            local key = lower(name)
            if key ~= 'transfer-encoding' and key ~= 'content-length' and key ~= 'connection' then
                kept[#kept + 1] = line
            end
        end
    end
    kept[#kept + 1] = 'Content-Length: ' .. #body
    kept[#kept + 1] = 'Connection: close'
    return status .. '\r\n' .. concat(kept, '\r\n') .. '\r\n\r\n' .. body
end

-- LuaSec's ssl.https
local function make_https()
    -- What LuaSec's requires as it loads: LTN12 makes its global then, and an addon that asked for LuaSocket and this alone
    -- may use it (Pricer's ltn12.sink.table). Ashita's LuaSocket has LTN12 in its own folder, Windower's beside it.
    require('socket')
    local in_socket, ltn12 = pcall(require, 'socket.ltn12')
    if not in_socket then
        ltn12 = require('ltn12')
    end
    local http, parser = require('socket.http'), require('socket.url')

    local perform = winhttp_requests()
    local https = { _VERSION = '1.0.2', _COPYRIGHT = 'LuaSec 1.0.2 - Copyright (C) 2009-2021 PUC-Rio (WinHTTP in VanaCore)', PORT = 443, TIMEOUT = 60 }

    -- The connection object socket.http uses (LuaSocket's tcp object's methods that it calls)
    local Connection = {}
    Connection.__index = Connection

    -- What socket.http asks (its own TIMEOUT) or ssl.https's TIMEOUT, the shorter: LuaSec goes by its own, and an addon sets
    -- it so a request can't hold the game up for long (Trust's check for a new version: 0.075). WinHTTP looks at its
    -- timeouts every 4 seconds, so a server that says nothing is given up on at the next of those, not to the second.
    function Connection:settimeout(seconds)
        self.seconds = min(tonumber(seconds) or self.seconds, tonumber(https.TIMEOUT) or 60)
        return 1
    end

    function Connection:connect(host, port)
        self.host, self.port = host, tonumber(port) or https.PORT
        return 1
    end

    function Connection:send(data, first, last)
        self.sent[#self.sent + 1] = sub(data, first or 1, last or -1)
        return last or #data
    end

    function Connection:getfd() return -1 end
    function Connection:dirty() return false end
    function Connection:setoption() return 1 end
    function Connection:shutdown() return 1 end
    function Connection:close() return 1 end

    -- Makes the request, once; nil, or why it failed
    function Connection:ask()
        local method, uri, headers, body = parse_request(concat(self.sent))
        if not method then
            return 'malformed request'
        end
        local raw, answer = perform(method, self.host, self.port, uri, headers, body, self.seconds)
        if raw == nil then
            return answer
        end
        self.answer, self.at = response(raw, answer), 1
    end

    -- LuaSocket's receive: a line ('*l'), the rest ('*a') or a number of bytes, with `prefix` put in front of what's returned
    function Connection:receive(pattern, prefix)
        if self.answer == nil then
            local failed = self:ask()
            if failed then
                return nil, failed
            end
        end
        local answer, at = self.answer, self.at
        prefix = prefix or ''
        pattern = pattern or '*l'
        if type(pattern) == 'number' then
            local data = sub(answer, at, at + pattern - 1)
            self.at = at + #data
            if #data < pattern then
                return nil, 'closed', prefix .. data
            end
            return prefix .. data
        end
        pattern = gsub(pattern, '^%*', '')
        if pattern == 'a' then
            local data = sub(answer, at)
            self.at = #answer + 1
            if #data == 0 then
                return nil, 'closed', prefix
            end
            return prefix .. data
        end
        local newline = find(answer, '\n', at, true)
        if newline then
            local line = gsub(sub(answer, at, newline - 1), '\r$', '')
            self.at = newline + 1
            return prefix .. line
        end
        local data = sub(answer, at)
        self.at = #answer + 1
        return nil, 'closed', prefix .. data
    end

    -- LuaSec's: the 'create' function socket.http calls to make its connection
    function https.tcp(params)
        return function ()
            return setmetatable({ sent = {}, seconds = tonumber(https.TIMEOUT) or 60 }, Connection)
        end
    end

    -- LuaSec's request(url [, body]): socket.http's, over https
    function https.request(url, body)
        local result, text = {}, type(url) == 'string'
        if text then
            local target = {
                url = parser.build(parser.parse(url, { port = https.PORT })),
                method = body and 'POST' or 'GET',
                sink = ltn12.sink.table(result),
            }
            if body then
                target.source = ltn12.source.string(body)
                target.headers = { ['content-length'] = #body, ['content-type'] = 'application/x-www-form-urlencoded' }
            end
            url = target
        else
            url.url = parser.build(parser.parse(url.url, { port = https.PORT }))
        end
        if http.PROXY or url.proxy then
            return nil, 'proxy not supported'
        elseif url.redirect then
            return nil, 'redirect not supported'
        elseif url.create then
            return nil, 'create function not permitted'
        end
        url.create = https.tcp(url)
        local ok, code, headers, status = http.request(url)
        if ok and text then
            return concat(result), code, headers, status
        end
        return ok, code, headers, status
    end

    return https
end

-- 'ssl.https' is Windower's name for it and 'socket.ssl.https' Ashita's (its socket.http asks for that one when a URL is
-- https): the same module by either
local https
local function load_https()
    https = https or make_https()
    return https
end
preload['ssl.https'] = load_https
preload['socket.ssl.https'] = load_https

-- LuaSec itself ('ssl', Ashita's 'socket.ssl'): ssl.wrap puts TLS 1.2 or 1.3 on an addon's own LuaSocket socket, through
-- the Mbed TLS built into VanaCore ('vanacore.tls', src\core\lua_tls.cpp), and gives back LuaSec 1.0.2's connection
-- (dohandshake, send, receive, settimeout, sni, getpeercertificate, getpeerverification, ...), and 'ssl.x509' its
-- certificates. A client only: a context with a key or certificate of the addon's own, or for server mode, is refused
-- with the reason, as LuaSec refuses one it can't make. The server's certificate is checked against the addon's cafile
-- and capath as LuaSec's is, but a failing one doesn't stop the connection, as it does in LuaSec with verify 'peer'
-- (lsec_continue's way, always): getpeerverification says what failed, and VanaCore's log has a line. LuaSec's C modules
-- aren't here: its own ssl.lua, required by path, is told so.
do
    local config = {
        protocols = { tlsv1_2 = true, tlsv1_3 = true },
        algorithms = { ec = true },
        capabilities = { alpn = true },
        options = {},
    }
    -- protocol -> the oldest and newest TLS offered (12: 1.2, 13: 1.3). Nothing older than 1.2 is here, and a server
    -- that takes 1.0 takes 1.2 now, so the older names offer what 'any' does.
    local PROTOCOLS = { any = { 12, 13 }, sslv23 = { 12, 13 }, tlsv1 = { 12, 13 }, tlsv1_1 = { 12, 13 },
        tlsv1_2 = { 12, 12 }, tlsv1_3 = { 13, 13 } }
    local VERIFY = { none = true, peer = true, client_once = true, fail_if_no_peer_cert = true }
    local VERIFYEXT = { lsec_continue = true, lsec_ignore_purpose = true, crl_check = true, crl_check_chain = true }
    local context_meta = { __tostring = function () return 'SSL context' end }
    local settings = setmetatable({}, { __mode = 'k' }) -- each context's, out of the addon's sight as in LuaSec's

    -- An option LuaSec takes as one string or a list of them
    local function list(value)
        if value == nil then return {} end
        return type(value) == 'table' and value or { value }
    end

    -- The CA certificates in the addon's cafile (PEM), or nil and why not. Read through io.open, as the addon's own files
    -- are, so its path finds the file wherever VanaCore keeps the addon.
    local function read_ca(path)
        local file = io.open(path, 'rb')
        local text = file and file:read('*a')
        if file then file:close() end
        if not text or text == '' then return nil, 'the CA file ' .. tostring(path) .. ' couldn\'t be read' end
        return text
    end

    local function newcontext(cfg)
        -- as LuaSec's: the protocol, then the mode (each an error if it isn't a string, as its C functions raise)
        if type(cfg.protocol) ~= 'string' then
            error(format('bad argument #1 to \'create\' (string expected, got %s)', type(cfg.protocol)), 2)
        end
        local versions = PROTOCOLS[cfg.protocol]
        if not versions then return nil, format('invalid protocol (%s)', cfg.protocol) end
        if type(cfg.mode) ~= 'string' then
            error(format('bad argument #2 to \'setmode\' (string expected, got %s)', type(cfg.mode)), 2)
        end
        if cfg.mode ~= 'client' then
            return nil, cfg.mode == 'server' and 'server mode isn\'t available in VanaCore (ssl.wrap is a client\'s)'
                or 'invalid mode'
        end
        if cfg.key or cfg.certificate or cfg.certificates then
            return nil, 'a key or certificate of the addon\'s own isn\'t available in VanaCore'
        end
        local ctx = { min = versions[1], max = versions[2] }
        -- as LuaSec's order: the CA certificates (a cafile that can't be read doesn't stop it here: its servers just
        -- don't check out), the checks asked for, then ALPN
        if cfg.cafile then ctx.ca, ctx.ca_problem = read_ca(cfg.cafile) end
        if cfg.capath then ctx.capath = tostring(cfg.capath) end
        for _, name in ipairs(list(cfg.verify)) do
            if not VERIFY[name] then return nil, format('invalid verify option (%s)', tostring(name)) end
            if name == 'peer' then ctx.verify = true end
        end
        for _, name in ipairs(list(cfg.verifyext)) do
            if not VERIFYEXT[name] then return nil, format('invalid verify option (%s)', tostring(name)) end
            if name == 'lsec_continue' then ctx.keep_going, ctx.list_reasons = true, true end
            if name == 'lsec_ignore_purpose' then ctx.ignore_purpose, ctx.list_reasons = true, true end
        end
        if cfg.alpn ~= nil then -- a client's: one name, or a list of them
            if type(cfg.alpn) ~= 'string' and type(cfg.alpn) ~= 'table' then return nil, 'invalid ALPN parameter' end
            ctx.alpn = list(cfg.alpn)
        end
        local context = setmetatable({}, context_meta)
        settings[context] = ctx
        return context
    end

    local core
    local function wrap(sock, cfg)
        local ctx, msg = cfg, nil
        if getmetatable(cfg) ~= context_meta then
            ctx, msg = newcontext(cfg)
            if not ctx then return nil, msg end
        end
        core = core or require('vanacore.tls')
        local s, why = core.create(settings[ctx], sock:getfd())
        if not s then return nil, why end
        sock:setfd(core.SOCKET_INVALID)
        return s
    end

    -- ssl.x509: load(pem), as LuaSec's (ssl.loadcertificate is the same function)
    local x509
    local function load_x509()
        core = core or require('vanacore.tls')
        x509 = x509 or { load = core.x509_load }
        return x509
    end

    local ssl = { _VERSION = '1.0.2', _COPYRIGHT = 'LuaSec 1.0.2 as VanaCore has it (TLS through Mbed TLS)', config = config,
        newcontext = newcontext, wrap = wrap }
    local function load_ssl()
        ssl.loadcertificate = load_x509().load
        return ssl
    end
    preload['ssl'] = load_ssl
    preload['socket.ssl'] = load_ssl
    preload['ssl.config'] = function () return config end
    preload['ssl.x509'] = load_x509
    local reason = 'LuaSec\'s own C modules aren\'t in VanaCore: require \'ssl\' (ssl.wrap works)'
    local function refuse() error(reason, 2) end
    preload['ssl.core'], preload['ssl.context'] = refuse, refuse
end
