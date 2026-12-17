// A server's website sign-in (signin.h)
#include "signin.h"

#include <windows.h>

#include <shellapi.h>
#include <winhttp.h>

#include <chrono>
#include <cwctype>
#include <thread>

#include "../exe/json.h"
#include "net.h"
#include "version.h"

namespace vcapp::signin {
namespace {

constexpr std::size_t kMost = 64 * 1024; // a reply's most

// What the website answered: its status (0: no answer), its body
struct Reply {
    DWORD status = 0;
    std::string body;
};

// POST <site>/api/launcher/session/<action> with `body` (JSON), the key as its Bearer when there's one; never redirected.
// False when there was no answer.
bool post(const std::wstring& site, const wchar_t* action, const std::string& key, const std::string& body, Reply& reply)
{
    reply = {};
    const std::wstring url = site + L"/api/launcher/session/" + action;
    wchar_t host[256] = {}, path[1024] = {};
    URL_COMPONENTS uc{sizeof uc};
    uc.lpszHostName = host, uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path, uc.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS)
        return false;
    net::Handle session(WinHttpOpen(L"VanaCoreApp/" VCAPP_DLL_VERSION_STR, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                    WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session)
        session.h = WinHttpOpen(L"VanaCoreApp/" VCAPP_DLL_VERSION_STR, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                                WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session)
        return false;
    WinHttpSetTimeouts(session.h, 5000, 6000, 6000, 12000);
    DWORD tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | 0x00002000; // 1.2 and 1.3
    if (!WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls)) {
        tls = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
        WinHttpSetOption(session.h, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls);
    }
    net::Handle connect(WinHttpConnect(session.h, host, uc.nPort, 0));
    net::Handle request(connect ? WinHttpOpenRequest(connect.h, L"POST", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                                     WINHTTP_FLAG_SECURE)
                                : nullptr);
    if (!request)
        return false;
    DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER; // (the key goes to this website only)
    WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof never);
    std::wstring headers = L"Content-Type: application/json\r\nAccept: application/json\r\n";
    if (!key.empty())
        headers += L"Authorization: Bearer " + net::wide(key) + L"\r\n";
    const BOOL sent = WinHttpSendRequest(request.h, headers.c_str(), static_cast<DWORD>(-1L), const_cast<char*>(body.data()),
                                         static_cast<DWORD>(body.size()), static_cast<DWORD>(body.size()), 0) &&
                      WinHttpReceiveResponse(request.h, nullptr);
    SecureZeroMemory(headers.data(), headers.size() * sizeof(wchar_t));
    if (!sent)
        return false;
    DWORD size = sizeof reply.status;
    WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &reply.status, &size,
                        WINHTTP_NO_HEADER_INDEX);
    char buffer[8192];
    for (DWORD read = 0; WinHttpReadData(request.h, buffer, sizeof buffer, &read) && read > 0;) {
        reply.body.append(buffer, read);
        if (reply.body.size() > kMost)
            return false;
    }
    return true;
}

// The website's own message in a reply ({"error": "..."}), else `fallback`
std::wstring said(const Reply& reply, const wchar_t* fallback)
{
    json::Value v;
    if (json::parse(reply.body, v) && v["error"].type == json::Value::Type::String && !v["error"].str().empty() &&
        v["error"].str().size() < 300)
        return net::wide(v["error"].str());
    return fallback;
}

// A device code or request id as their launcher takes them: 43 of A-Z a-z 0-9 _ -
bool code_like(const std::string& s)
{
    if (s.size() != 43)
        return false;
    for (const char c : s)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '-')
            return false;
    return true;
}

// The sign-in page the website gave: on the website itself, /auth/launcher?request=<code>[&method=...], nothing else
bool page_fine(const std::wstring& site, const std::wstring& page)
{
    const std::wstring start = site + L"/auth/launcher?request=";
    if (page.size() <= start.size() || _wcsnicmp(page.c_str(), start.c_str(), start.size()) != 0)
        return false;
    for (std::size_t i = start.size(); i < page.size(); ++i) {
        const wchar_t c = page[i];
        if (!(std::iswalnum(c) || c == L'_' || c == L'-' || c == L'&' || c == L'=')) // (no #, no other host, no path)
            return false;
    }
    return true;
}

std::wstring unreachable(const std::wstring& site)
{
    return L"Couldn't reach " + site + L". Check your internet connection and try again.";
}

} // namespace

std::wstring origin_of(const std::wstring& url)
{
    wchar_t host[256] = {};
    URL_COMPONENTS uc{sizeof uc};
    uc.lpszHostName = host, uc.dwHostNameLength = 256;
    uc.dwUrlPathLength = 1, uc.dwExtraInfoLength = 1, uc.dwUserNameLength = 1;
    if (url.empty() || !WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS || host[0] == 0 || uc.dwUserNameLength != 0)
        return {};
    std::wstring origin = L"https://" + std::wstring(host);
    for (wchar_t& c : origin)
        c = static_cast<wchar_t>(std::towlower(c));
    if (uc.nPort != INTERNET_DEFAULT_HTTPS_PORT)
        origin += L":" + std::to_wstring(uc.nPort);
    return origin;
}

bool sign_in(const std::wstring& site, const std::atomic<bool>& stop, Session& out, std::wstring& error)
{
    out = {};
    Reply reply;
    if (!post(site, L"start", {}, "{}", reply)) {
        error = unreachable(site);
        return false;
    }
    json::Value device;
    if (reply.status != 200 || !json::parse(reply.body, device)) {
        error = said(reply, L"The website couldn't start the sign-in.");
        return false;
    }
    const std::wstring page = net::wide(device["browser_url"].str());
    const std::string code = device["device_code"].str();
    const double interval = device["interval"].number, expires = device["expires_in"].number;
    if (!page_fine(site, page) || !code_like(code) || interval < 2 || interval > 60 || expires < 15 || expires > 600) {
        error = L"The website's sign-in answer wasn't one VanaCore knows. It may have changed: try their own launcher.";
        return false;
    }
    ShellExecuteW(nullptr, L"open", page.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(static_cast<int>(expires));
    while (std::chrono::steady_clock::now() < deadline) {
        for (int tenth = 0; tenth < static_cast<int>(interval * 10); ++tenth) {
            if (stop)
                return error = L"Sign-in stopped.", false;
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        if (!post(site, L"status", code, "{}", reply))
            continue; // (a dropped poll: try the next)
        json::Value status;
        if (reply.status != 200 || !json::parse(reply.body, status)) {
            error = said(reply, L"The website stopped the sign-in.");
            return false;
        }
        const std::string state = status["status"].str();
        if (state == "signed_in") {
            out.key = code;
            const std::string& name = status["profile"]["name"].str();
            out.name = name.empty() || name.size() > 100 ? L"Signed in" : net::wide(name);
            return true;
        }
        if (state != "pending")
            break;
    }
    error = L"The sign-in ran out or was declined. Press Sign In to start again.";
    return false;
}

bool play(const std::wstring& site, const std::string& key, std::string& user, std::string& token, bool& expired, std::wstring& error)
{
    expired = false;
    Reply reply;
    if (!post(site, L"play", key, "{}", reply)) {
        error = unreachable(site);
        return false;
    }
    if (reply.status == 401) {
        expired = true;
        error = L"The website signed you out. Sign in again.";
        return false;
    }
    json::Value login;
    if (reply.status != 200 || !json::parse(reply.body, login)) {
        error = said(reply, L"The website couldn't give a game login.");
        return false;
    }
    user = login["username"].str();
    token = login["login_token"].str();
    bool fine = !user.empty() && user.size() <= 16 && token.size() == 64;
    for (const char c : user)
        fine = fine && (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.' || c == '-');
    for (const char c : token)
        fine = fine && std::isxdigit(static_cast<unsigned char>(c)) && !std::isupper(static_cast<unsigned char>(c));
    SecureZeroMemory(reply.body.data(), reply.body.size());
    if (!fine) {
        SecureZeroMemory(token.data(), token.size());
        token.clear();
        error = L"The website's game login wasn't one VanaCore knows. It may have changed: try their own launcher.";
        return false;
    }
    return true;
}

void sign_out(const std::wstring& site, const std::string& key)
{
    Reply reply;
    post(site, L"logout", key, "{}", reply);
}

} // namespace vcapp::signin
