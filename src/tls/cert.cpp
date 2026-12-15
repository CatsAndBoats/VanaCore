// Certificates as LuaSec shows them (tls_cert.hpp) and the certificate checks (verify.hpp), through the built-in Mbed TLS

#include <vanacore/tls_cert.hpp>

#include "library.hpp"
#include "verify.hpp"

#include <mbedtls/asn1.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>

namespace vanacore::tls {

struct Certificate::Parsed {
    mbedtls_x509_crt crt{};
    Parsed() { mbedtls_x509_crt_init(&crt); }
    ~Parsed() { mbedtls_x509_crt_free(&crt); }
    Parsed(const Parsed&) = delete;
    Parsed& operator=(const Parsed&) = delete;
};

namespace {

struct Named {
    const char* oid;
    const char* name;
};

// OpenSSL's long names (what LuaSec's subject(), issuer() and extensions() say) for what certificates carry
constexpr Named kLongNames[] = {
    {"2.5.4.3", "commonName"},
    {"2.5.4.4", "surname"},
    {"2.5.4.5", "serialNumber"},
    {"2.5.4.6", "countryName"},
    {"2.5.4.7", "localityName"},
    {"2.5.4.8", "stateOrProvinceName"},
    {"2.5.4.9", "streetAddress"},
    {"2.5.4.10", "organizationName"},
    {"2.5.4.11", "organizationalUnitName"},
    {"2.5.4.12", "title"},
    {"2.5.4.13", "description"},
    {"2.5.4.15", "businessCategory"},
    {"2.5.4.17", "postalCode"},
    {"2.5.4.41", "name"},
    {"2.5.4.42", "givenName"},
    {"2.5.4.43", "initials"},
    {"2.5.4.44", "generationQualifier"},
    {"2.5.4.45", "x500UniqueIdentifier"},
    {"2.5.4.46", "dnQualifier"},
    {"2.5.4.65", "pseudonym"},
    {"2.5.4.97", "organizationIdentifier"},
    {"1.2.840.113549.1.9.1", "emailAddress"},
    {"0.9.2342.19200300.100.1.1", "userId"},
    {"0.9.2342.19200300.100.1.25", "domainComponent"},
    {"1.3.6.1.4.1.311.60.2.1.1", "jurisdictionLocalityName"},
    {"1.3.6.1.4.1.311.60.2.1.2", "jurisdictionStateOrProvinceName"},
    {"1.3.6.1.4.1.311.60.2.1.3", "jurisdictionCountryName"},
    {"1.3.6.1.4.1.311.20.2.3", "Microsoft User Principal Name"},
    {"1.3.6.1.5.5.7.8.3", "Permanent Identifier"},
};

// OpenSSL's short names for signature algorithms (getsignaturename)
constexpr Named kSignatures[] = {
    {"1.2.840.113549.1.1.4", "RSA-MD5"},
    {"1.2.840.113549.1.1.5", "RSA-SHA1"},
    {"1.2.840.113549.1.1.10", "RSASSA-PSS"},
    {"1.2.840.113549.1.1.11", "RSA-SHA256"},
    {"1.2.840.113549.1.1.12", "RSA-SHA384"},
    {"1.2.840.113549.1.1.13", "RSA-SHA512"},
    {"1.2.840.113549.1.1.14", "RSA-SHA224"},
    {"1.2.840.10045.4.1", "ecdsa-with-SHA1"},
    {"1.2.840.10045.4.3.1", "ecdsa-with-SHA224"},
    {"1.2.840.10045.4.3.2", "ecdsa-with-SHA256"},
    {"1.2.840.10045.4.3.3", "ecdsa-with-SHA384"},
    {"1.2.840.10045.4.3.4", "ecdsa-with-SHA512"},
    {"1.2.840.10040.4.3", "DSA-SHA1"},
    {"2.16.840.1.101.3.4.3.1", "dsa_with_SHA224"},
    {"2.16.840.1.101.3.4.3.2", "dsa_with_SHA256"},
    {"1.3.101.112", "ED25519"},
    {"1.3.101.113", "ED448"},
};

// A public key's algorithm as LuaSec's pubkey() names it
constexpr Named kKeyTypes[] = {
    {"1.2.840.113549.1.1.1", "RSA"},
    {"1.2.840.10045.2.1", "EC"},
    {"1.2.840.10040.4.1", "DSA"},
    {"1.2.840.113549.1.3.1", "DH"},
};

template <size_t N>
const char* lookup(const Named (&table)[N], const std::string& oid)
{
    for (const Named& entry : table)
        if (oid == entry.oid)
            return entry.name;
    return nullptr;
}

// An OID's DER content as text: "2.5.4.3"
std::string dotted(const unsigned char* p, size_t size)
{
    std::string text;
    unsigned long long value = 0;
    for (size_t i = 0; i < size; ++i) {
        value = (value << 7) | (p[i] & 0x7Fu);
        if ((p[i] & 0x80u) != 0)
            continue;
        if (text.empty()) {
            const unsigned long long first = value < 40 ? 0 : value < 80 ? 1 : 2;
            text = std::to_string(first) + "." + std::to_string(value - first * 40);
        } else {
            text += "." + std::to_string(value);
        }
        value = 0;
    }
    return text;
}

std::string long_name(const std::string& oid)
{
    const char* name = lookup(kLongNames, oid);
    return name != nullptr ? name : oid;
}

std::string bytes(const mbedtls_x509_buf& buf)
{
    return buf.p != nullptr ? std::string(reinterpret_cast<const char*>(buf.p), buf.len) : std::string();
}

bool same(const mbedtls_x509_buf& a, const mbedtls_x509_buf& b)
{
    return a.len == b.len && (a.len == 0 || std::memcmp(a.p, b.p, a.len) == 0);
}

bool self_signed(const mbedtls_x509_crt& crt)
{
    return crt.subject_raw.len != 0 && same(crt.subject_raw, crt.issuer_raw);
}

constexpr char kBase64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

// PEM as OpenSSL writes it: 64 characters a line
std::string pem_block(const char* label, const unsigned char* data, size_t size)
{
    std::string text = std::string("-----BEGIN ") + label + "-----\n";
    size_t column = 0;
    for (size_t i = 0; i < size; i += 3) {
        const unsigned long chunk = (static_cast<unsigned long>(data[i]) << 16) |
                                    (i + 1 < size ? static_cast<unsigned long>(data[i + 1]) << 8 : 0) |
                                    (i + 2 < size ? static_cast<unsigned long>(data[i + 2]) : 0);
        const char out[4] = {kBase64[(chunk >> 18) & 63], kBase64[(chunk >> 12) & 63],
                             i + 1 < size ? kBase64[(chunk >> 6) & 63] : '=', i + 2 < size ? kBase64[chunk & 63] : '='};
        for (const char c : out) {
            text += c;
            if (++column == 64) {
                text += '\n';
                column = 0;
            }
        }
    }
    if (column != 0)
        text += '\n';
    return text + "-----END " + label + "-----\n";
}

// Base64 between `begin` and `end` (white space skipped, '=' ends it); false if something else is in it
bool unbase64(const char* begin, const char* end, std::string& out)
{
    unsigned long chunk = 0;
    int bits = 0;
    for (const char* p = begin; p < end; ++p) {
        const char c = *p;
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
            continue;
        if (c == '=')
            break;
        const char* at = std::strchr(kBase64, c);
        if (c == '\0' || at == nullptr)
            return false;
        chunk = (chunk << 6) | static_cast<unsigned long>(at - kBase64);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out += static_cast<char>((chunk >> bits) & 0xFF);
        }
    }
    return !out.empty();
}

// A certificate's date as OpenSSL's ASN1_TIME_print writes it
std::string time_text(const mbedtls_x509_time& t)
{
    static constexpr const char* kMonths[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                              "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    char text[48];
    std::snprintf(text, sizeof(text), "%s %2d %02d:%02d:%02d %d GMT", kMonths[std::clamp(t.mon, 1, 12) - 1], t.day,
                  t.hour, t.min, t.sec, t.year);
    return text;
}

// Seconds since 1970 (UTC) of a certificate's date
long long unix_time(const mbedtls_x509_time& t)
{
    const int year = t.year - (t.mon <= 2 ? 1 : 0);
    const long long era = (year >= 0 ? year : year - 399) / 400;
    const long long of_era = year - era * 400;
    const long long day_of_year = (153 * (t.mon + (t.mon > 2 ? -3 : 9)) + 2) / 5 + t.day - 1;
    const long long day_of_era = of_era * 365 + of_era / 4 - of_era / 100 + day_of_year;
    const long long days = era * 146097 + day_of_era - 719468;
    return days * 86400 + t.hour * 3600LL + t.min * 60LL + t.sec;
}

// An iPAddress as getnameinfo writes it: "1.1.1.1", "2606:4700:4700::1111"; empty for another length
std::string ip_text(const unsigned char* p, size_t size)
{
    char text[48];
    if (size == 4) {
        std::snprintf(text, sizeof(text), "%u.%u.%u.%u", p[0], p[1], p[2], p[3]);
        return text;
    }
    if (size != 16)
        return {};
    unsigned groups[8];
    for (int i = 0; i < 8; ++i)
        groups[i] = (static_cast<unsigned>(p[2 * i]) << 8) | p[2 * i + 1];
    int zeros_at = -1, zeros = 0; // the longest run of zero groups, written "::" (two at least)
    for (int i = 0; i < 8;) {
        int j = i;
        while (j < 8 && groups[j] == 0)
            ++j;
        if (j - i > zeros) {
            zeros_at = i;
            zeros = j - i;
        }
        i = j > i ? j : i + 1;
    }
    if (zeros < 2)
        zeros_at = -1;
    std::string out;
    for (int i = 0; i < 8; ++i) {
        if (i == zeros_at) {
            out += "::";
            i += zeros - 1;
            continue;
        }
        if (!out.empty() && out.back() != ':')
            out += ':';
        std::snprintf(text, sizeof(text), "%x", groups[i]);
        out += text;
    }
    return out;
}

std::vector<Certificate::Part> parts(const mbedtls_x509_name* name)
{
    std::vector<Certificate::Part> list;
    for (; name != nullptr; name = name->next) {
        if (name->oid.p == nullptr)
            continue;
        Certificate::Part part;
        part.oid = dotted(name->oid.p, name->oid.len);
        part.name = long_name(part.oid);
        part.value = bytes(name->val);
        part.tag = name->val.tag;
        list.push_back(std::move(part));
    }
    return list;
}

// An otherName's content: its type's OID, then [0] holding the value
bool other_name(const mbedtls_x509_buf& buf, Certificate::AltName& name)
{
    unsigned char* p = buf.p;
    const unsigned char* end = buf.p + buf.len;
    size_t size = 0;
    if (mbedtls_asn1_get_tag(&p, end, &size, MBEDTLS_ASN1_OID) != 0)
        return false;
    name.kind = dotted(p, size);
    name.name = long_name(name.kind);
    p += size;
    if (mbedtls_asn1_get_tag(&p, end, &size, MBEDTLS_ASN1_CONTEXT_SPECIFIC | MBEDTLS_ASN1_CONSTRUCTED) != 0 || p >= end)
        return false;
    name.tag = *p++;
    if (mbedtls_asn1_get_len(&p, end, &size) != 0)
        return false;
    name.value.assign(reinterpret_cast<const char*>(p), size);
    return true;
}

} // namespace

// --- the checks (verify.hpp) ---

namespace verify {
namespace {

constexpr const char* kNoLocalIssuer = "unable to get local issuer certificate";
constexpr const char* kNoIssuer = "unable to get issuer certificate";
constexpr const char* kSelfSigned = "self signed certificate";
constexpr const char* kSelfSignedInChain = "self signed certificate in certificate chain";
constexpr const char* kPurpose = "unsupported certificate purpose";
constexpr const char* kRevoked = "certificate revoked";
constexpr const char* kNotYetValid = "certificate is not yet valid";
constexpr const char* kExpired = "certificate has expired";

// What OpenSSL 1.1.1 lets through at its default level (LuaSec's): SHA-1 signatures and 1024-bit RSA still pass
const mbedtls_x509_crt_profile kProfile = {
    MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA1) | MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA224) |
        MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA256) | MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA384) |
        MBEDTLS_X509_ID_FLAG(MBEDTLS_MD_SHA512),
    0xFFFFFFF, // any key algorithm
    0xFFFFFFF, // any curve
    1024,
};

constexpr char kServerAuth[] = {0x2B, 0x06, 0x01, 0x05, 0x05, 0x07, 0x03, 0x01}; // 1.3.6.1.5.5.7.3.1

constexpr uint32_t kPurposeFlags =
    MBEDTLS_X509_BADCERT_KEY_USAGE | MBEDTLS_X509_BADCERT_EXT_KEY_USAGE | MBEDTLS_X509_BADCERT_NS_CERT_TYPE;

struct Collect {
    Failures* failures = nullptr;
    bool server = false;
    bool ignore_purpose = false;
    int offset = 0;         // added to each depth: where the chain checked sits in the whole one
    bool skip_first = false; // the certificate checked was checked already, as the top of the chain before
    const mbedtls_x509_crt* top = nullptr; // the chain's top, as Mbed TLS built it
    int top_depth = 0;
    bool top_trusted = false; // ... and it's one of the CA certificates given
};

// Mbed TLS's flags for one certificate as OpenSSL's reasons, in the order OpenSSL meets them
std::vector<std::string> reasons(const mbedtls_x509_crt& crt, int depth, uint32_t flags)
{
    std::vector<std::string> list;
    if ((flags & MBEDTLS_X509_BADCERT_NOT_TRUSTED) != 0)
        list.emplace_back(!self_signed(crt) ? kNoLocalIssuer : depth == 0 ? kSelfSigned : kSelfSignedInChain);
    if ((flags & kPurposeFlags) != 0)
        list.emplace_back(kPurpose);
    if ((flags & MBEDTLS_X509_BADCERT_BAD_KEY) != 0)
        list.emplace_back(depth == 0 ? "EE certificate key too weak" : "CA certificate key too weak");
    if ((flags & MBEDTLS_X509_BADCERT_BAD_MD) != 0)
        list.emplace_back("CA signature digest algorithm too weak");
    if ((flags & MBEDTLS_X509_BADCERT_BAD_PK) != 0)
        list.emplace_back("certificate signature failure");
    if ((flags & MBEDTLS_X509_BADCERT_REVOKED) != 0)
        list.emplace_back(kRevoked);
    if ((flags & MBEDTLS_X509_BADCERT_FUTURE) != 0)
        list.emplace_back(kNotYetValid);
    if ((flags & MBEDTLS_X509_BADCERT_EXPIRED) != 0)
        list.emplace_back(kExpired);
    if ((flags & MBEDTLS_X509_BADCERT_MISSING) != 0)
        list.emplace_back("unable to verify the first certificate");
    if ((flags & MBEDTLS_X509_BADCERT_OTHER) != 0)
        list.emplace_back("certificate rejected");
    if (list.empty())
        list.emplace_back("unspecified certificate verification error");
    return list;
}

// Mbed TLS calls this for each certificate of the chain it checked, the top first
int on_certificate(void* context, mbedtls_x509_crt* crt, int depth, uint32_t* flags)
{
    auto* collect = static_cast<Collect*>(context);
    if (collect->top == nullptr) {
        collect->top = crt;
        collect->top_depth = depth;
        collect->top_trusted = (*flags & MBEDTLS_X509_BADCERT_NOT_TRUSTED) == 0;
    }
    if (collect->skip_first && depth == 0) {
        *flags = 0;
        return 0;
    }
    uint32_t mine = *flags & ~(MBEDTLS_X509_BADCERT_CN_MISMATCH | MBEDTLS_X509_BADCERT_SKIP_VERIFY);
    if (depth == 0 && collect->server &&
        mbedtls_x509_crt_check_extended_key_usage(crt, kServerAuth, sizeof(kServerAuth)) != 0)
        mine |= MBEDTLS_X509_BADCERT_EXT_KEY_USAGE;
    if (collect->ignore_purpose)
        mine &= ~kPurposeFlags;
    *flags = mine;
    if (mine != 0)
        collect->failures->push_back({collect->offset + depth, reasons(*crt, collect->offset + depth, mine)});
    return 0;
}

// Which of OpenSSL's checks gives the reason: the chain, purpose, keys, revocation, dates
int rank(const std::string& reason)
{
    if (reason == kNoLocalIssuer || reason == kNoIssuer || reason == kSelfSigned || reason == kSelfSignedInChain)
        return 0;
    if (reason == kPurpose)
        return 1;
    if (reason == kRevoked)
        return 3;
    if (reason == kNotYetValid || reason == kExpired)
        return 4;
    return 2;
}

} // namespace

Failures check(mbedtls_x509_crt& chain, mbedtls_x509_crt* anchors, bool server, bool ignore_purpose)
{
    Failures failures;
    Collect collect{&failures, server, ignore_purpose};
    uint32_t flags = 0;
    const int result = mbedtls_x509_crt_verify_with_profile(&chain, anchors, nullptr, &kProfile, nullptr, &flags,
                                                            &on_certificate, &collect);
    if (result != 0 && result != MBEDTLS_ERR_X509_CERT_VERIFY_FAILED && failures.empty())
        failures.push_back({0, {"unspecified certificate verification error"}});
    // Mbed TLS ends the chain at the first CA certificate given it meets; OpenSSL only at a self-signed one, looking on
    // among those given alone from one that isn't (a CA file's intermediate), and fails where none issued it
    const mbedtls_x509_crt* top = collect.top;
    int depth = collect.top_depth;
    for (int round = 0; anchors != nullptr && top != nullptr && collect.top_trusted && !self_signed(*top); ++round) {
        mbedtls_x509_crt alone;
        mbedtls_x509_crt_init(&alone);
        Collect on{&failures, false, ignore_purpose, depth, true};
        if (round < 8 && mbedtls_x509_crt_parse_der(&alone, top->raw.p, top->raw.len) == 0)
            mbedtls_x509_crt_verify_with_profile(&alone, anchors, nullptr, &kProfile, nullptr, &flags, &on_certificate,
                                                 &on);
        const bool found = on.top != nullptr && on.top_depth > 0 && on.top_trusted;
        mbedtls_x509_crt_free(&alone);
        if (!found) {
            failures.push_back({depth, {kNoIssuer}});
            break;
        }
        top = on.top; // one of `anchors`
        depth += on.top_depth;
    }
    return failures;
}

std::string first_reason(const Failures& failures)
{
    const std::string* first = nullptr;
    int first_rank = 0, first_depth = 0;
    for (const Failure& failure : failures) {
        for (const std::string& reason : failure.reasons) {
            const int r = rank(reason);
            // OpenSSL checks the dates from the top of the chain down, the rest from the certificate up
            const bool deeper_first = r == 4;
            if (first == nullptr || r < first_rank ||
                (r == first_rank && (deeper_first ? failure.depth > first_depth : failure.depth < first_depth))) {
                first = &reason;
                first_rank = r;
                first_depth = failure.depth;
            }
        }
    }
    return first != nullptr ? *first : std::string();
}

int count(const mbedtls_x509_crt& chain)
{
    int n = 0;
    for (const mbedtls_x509_crt* crt = &chain; crt != nullptr; crt = crt->next)
        n += crt->version != 0 ? 1 : 0;
    return n;
}

int add_certificates(mbedtls_x509_crt& chain, const std::string& text)
{
    const int before = count(chain);
    std::string copy = text;
    copy.push_back('\0'); // Mbed TLS takes PEM with its ending zero counted
    const bool pem = text.find("-----BEGIN ") != std::string::npos;
    mbedtls_x509_crt_parse(&chain, reinterpret_cast<const unsigned char*>(copy.data()), pem ? copy.size() : text.size());
    return count(chain) - before;
}

} // namespace verify

// --- Certificate ---

Certificate::Certificate(std::unique_ptr<Parsed> parsed, std::string der)
    : parsed_(std::move(parsed)), der_(std::move(der))
{
}

Certificate::~Certificate()
{
    const std::lock_guard<std::mutex> hold(library::lock());
    parsed_.reset();
}

std::shared_ptr<const Certificate> Certificate::from_der(const unsigned char* der, size_t size)
{
    auto parsed = std::make_unique<Parsed>();
    {
        const std::lock_guard<std::mutex> hold(library::lock());
        if (library::start() != PSA_SUCCESS || mbedtls_x509_crt_parse_der(&parsed->crt, der, size) != 0) {
            parsed.reset();
            return nullptr;
        }
    }
    std::string copy = bytes(parsed->crt.raw);
    return std::shared_ptr<const Certificate>(new Certificate(std::move(parsed), std::move(copy)));
}

std::shared_ptr<const Certificate> Certificate::from_pem(const std::string& text)
{
    // the first block that's a certificate (OpenSSL's PEM reader passes others by), by either of its names
    size_t first = std::string::npos;
    std::string label;
    for (const char* name : {"CERTIFICATE", "X509 CERTIFICATE"}) {
        const size_t at = text.find(std::string("-----BEGIN ") + name + "-----");
        if (at < first) {
            first = at;
            label = name;
        }
    }
    if (first == std::string::npos)
        return nullptr;
    const size_t body = text.find('\n', first);
    const size_t end = text.find("-----END " + label + "-----", first);
    std::string der;
    if (body == std::string::npos || end == std::string::npos || end < body ||
        !unbase64(text.data() + body, text.data() + end, der))
        return nullptr;
    return from_der(reinterpret_cast<const unsigned char*>(der.data()), der.size());
}

std::string Certificate::pem() const
{
    return pem_block("CERTIFICATE", reinterpret_cast<const unsigned char*>(der_.data()), der_.size());
}

std::vector<Certificate::Part> Certificate::subject() const
{
    return parts(&parsed_->crt.subject);
}

std::vector<Certificate::Part> Certificate::issuer() const
{
    return parts(&parsed_->crt.issuer);
}

bool Certificate::alt_names(std::vector<AltName>& names) const
{
    const mbedtls_x509_crt& crt = parsed_->crt;
    if (!mbedtls_x509_crt_has_ext_type(&crt, MBEDTLS_X509_EXT_SUBJECT_ALT_NAME))
        return false;
    for (const mbedtls_x509_sequence* entry = &crt.subject_alt_names; entry != nullptr; entry = entry->next) {
        const mbedtls_x509_buf& buf = entry->buf;
        if (buf.p == nullptr)
            continue;
        AltName name;
        switch (buf.tag & MBEDTLS_ASN1_TAG_VALUE_MASK) {
        case MBEDTLS_X509_SAN_OTHER_NAME:
            if (!other_name(buf, name))
                continue;
            break;
        case MBEDTLS_X509_SAN_RFC822_NAME:
            name.kind = "rfc822Name";
            name.value = bytes(buf);
            break;
        case MBEDTLS_X509_SAN_DNS_NAME:
            name.kind = "dNSName";
            name.value = bytes(buf);
            break;
        case MBEDTLS_X509_SAN_UNIFORM_RESOURCE_IDENTIFIER:
            name.kind = "uniformResourceIdentifier";
            name.value = bytes(buf);
            break;
        case MBEDTLS_X509_SAN_IP_ADDRESS:
            name.kind = "iPAddress";
            name.value = ip_text(buf.p, buf.len);
            if (name.value.empty())
                continue;
            break;
        default: // x400Address, directoryName, ediPartyName, registeredID: LuaSec leaves them out
            continue;
        }
        names.push_back(std::move(name));
    }
    return true;
}

std::string Certificate::not_before() const
{
    return time_text(parsed_->crt.valid_from);
}

std::string Certificate::not_after() const
{
    return time_text(parsed_->crt.valid_to);
}

bool Certificate::valid_at(long long when) const
{
    return unix_time(parsed_->crt.valid_from) <= when && when <= unix_time(parsed_->crt.valid_to);
}

std::string Certificate::serial() const
{
    const mbedtls_x509_buf& serial = parsed_->crt.serial;
    const bool negative = serial.p != nullptr && serial.len != 0 && (serial.p[0] & 0x80) != 0;
    std::vector<unsigned char> magnitude(serial.p, serial.p + serial.len);
    if (negative) { // two's complement: each bit flipped, then one added
        unsigned carry = 1;
        for (auto it = magnitude.rbegin(); it != magnitude.rend(); ++it) {
            const unsigned sum = static_cast<unsigned char>(~*it) + carry;
            *it = static_cast<unsigned char>(sum);
            carry = sum >> 8;
        }
    }
    auto first = std::find_if(magnitude.begin(), magnitude.end(), [](unsigned char b) { return b != 0; });
    if (first == magnitude.end())
        return "0";
    std::string text = negative ? "-" : "";
    char hex[3];
    for (auto it = first; it != magnitude.end(); ++it) {
        std::snprintf(hex, sizeof(hex), "%02X", *it);
        text += hex;
    }
    return text;
}

bool Certificate::digest(const std::string& algorithm, std::string& hex) const
{
    psa_algorithm_t alg = 0;
    if (algorithm == "sha1")
        alg = PSA_ALG_SHA_1;
    else if (algorithm == "sha256")
        alg = PSA_ALG_SHA_256;
    else if (algorithm == "sha512")
        alg = PSA_ALG_SHA_512;
    else
        return false;
    unsigned char hash[PSA_HASH_MAX_SIZE];
    size_t size = 0;
    {
        const std::lock_guard<std::mutex> hold(library::lock());
        if (library::start() != PSA_SUCCESS ||
            psa_hash_compute(alg, reinterpret_cast<const uint8_t*>(der_.data()), der_.size(), hash, sizeof(hash),
                             &size) != PSA_SUCCESS)
            return false;
    }
    hex.clear();
    char two[3];
    for (size_t i = 0; i < size; ++i) {
        std::snprintf(two, sizeof(two), "%02x", hash[i]);
        hex += two;
    }
    return true;
}

std::string Certificate::signature_name() const
{
    const char* name = lookup(kSignatures, dotted(parsed_->crt.sig_oid.p, parsed_->crt.sig_oid.len));
    return name != nullptr ? name : "UNDEF"; // OpenSSL's name for one it doesn't know
}

bool Certificate::public_key(std::string& pem, std::string& type, int& bits) const
{
    const mbedtls_x509_buf& info = parsed_->crt.pk_raw; // SubjectPublicKeyInfo, as the certificate has it
    if (info.p == nullptr || info.len == 0)
        return false;
    unsigned char* p = info.p;
    const unsigned char* end = info.p + info.len;
    size_t size = 0;
    std::string algorithm;
    if (mbedtls_asn1_get_tag(&p, end, &size, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE) == 0 &&
        mbedtls_asn1_get_tag(&p, end, &size, MBEDTLS_ASN1_CONSTRUCTED | MBEDTLS_ASN1_SEQUENCE) == 0 &&
        mbedtls_asn1_get_tag(&p, end, &size, MBEDTLS_ASN1_OID) == 0)
        algorithm = dotted(p, size);
    const char* name = lookup(kKeyTypes, algorithm);
    type = name != nullptr ? name : "Unknown";
    {
        const std::lock_guard<std::mutex> hold(library::lock());
        bits = static_cast<int>(mbedtls_pk_get_bitlen(&parsed_->crt.pk));
    }
    pem = pem_block("PUBLIC KEY", info.p, info.len);
    return true;
}

std::string Certificate::issued_by(const Certificate& trusted, const std::vector<const Certificate*>& between) const
{
    // OpenSSL finds each one's issuer among all it's given, Mbed TLS only among those after it: put them in order
    std::vector<const Certificate*> rest(between), order;
    const mbedtls_x509_crt* at = &parsed_->crt;
    for (;;) {
        auto next = std::find_if(rest.begin(), rest.end(), [at](const Certificate* c) {
            return same(c->parsed_->crt.subject_raw, at->issuer_raw) && !same(c->parsed_->crt.raw, at->raw);
        });
        if (next == rest.end())
            break;
        at = &(*next)->parsed_->crt;
        order.push_back(*next);
        rest.erase(next);
    }
    order.insert(order.end(), rest.begin(), rest.end());

    const std::lock_guard<std::mutex> hold(library::lock());
    Parsed chain;
    Parsed anchor;
    mbedtls_x509_crt* chain_crt = &chain.crt;
    mbedtls_x509_crt* anchor_crt = &anchor.crt;
    if (mbedtls_x509_crt_parse_der(chain_crt, parsed_->crt.raw.p, parsed_->crt.raw.len) != 0 ||
        mbedtls_x509_crt_parse_der(anchor_crt, trusted.parsed_->crt.raw.p, trusted.parsed_->crt.raw.len) != 0)
        return "X509_STORE_add_cert() error";
    for (const Certificate* c : order)
        mbedtls_x509_crt_parse_der(chain_crt, c->parsed_->crt.raw.p, c->parsed_->crt.raw.len);
    return verify::first_reason(verify::check(*chain_crt, anchor_crt, false, false));
}

} // namespace vanacore::tls
