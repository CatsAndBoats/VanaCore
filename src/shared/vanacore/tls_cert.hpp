#pragma once

// An X.509 certificate as LuaSec's ssl.x509 shows one (src\core\lua_x509.cpp), read by the Mbed TLS built into VanaCore
// (third_party\mbedtls, the VanaCore.Tls library): a server's, from a Stream, or one an addon loads from PEM text.
// Answers come in the forms LuaSec 1.0.2 on OpenSSL 1.1.1 gives them (Windower's and Ashita's ssl.dll). Immutable once
// made; any thread.

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace vanacore::tls {

// A certificate of a checked chain that didn't check out: its depth (0: the one checked, 1: what issued it, ...) and
// OpenSSL's reasons ("certificate has expired", "unable to get local issuer certificate", ...)
struct Failure {
    int depth = 0;
    std::vector<std::string> reasons;
};

class Certificate {
public:
    // One part of a subject or issuer name, as LuaSec lists it
    struct Part {
        std::string oid;   // "2.5.4.3"
        std::string name;  // OpenSSL's long name for it, "commonName" (the oid if it has none)
        std::string value; // as stored
        int tag = 0;       // the value's ASN.1 string type (12 UTF8String, 19 PrintableString, 30 BMPString, ...)
    };

    // One of the subjectAltName extension's names LuaSec shows (the others it leaves out, as LuaSec does)
    struct AltName {
        std::string kind;  // "dNSName", "rfc822Name", "uniformResourceIdentifier", "iPAddress", or an otherName's oid
        std::string name;  // an otherName's long name ("Microsoft User Principal Name"), else empty
        std::string value; // an iPAddress as text ("1.1.1.1", "2606:4700:4700::1111")
        int tag = 22;      // the value's ASN.1 string type (IA5String but for an otherName's)
    };

    Certificate(const Certificate&) = delete;
    Certificate& operator=(const Certificate&) = delete;
    ~Certificate();

    // Null if it isn't a certificate Mbed TLS can read
    static std::shared_ptr<const Certificate> from_der(const unsigned char* der, size_t size);
    // The first "CERTIFICATE" block in `text`, as OpenSSL's PEM_read_bio_X509 takes it; null if there's none it can read
    static std::shared_ptr<const Certificate> from_pem(const std::string& text);

    const std::string& der() const { return der_; }
    std::string pem() const;
    std::vector<Part> subject() const;
    std::vector<Part> issuer() const;
    // The subjectAltName extension's names; false if the certificate has none (LuaSec's extensions() is then empty)
    bool alt_names(std::vector<AltName>& names) const;
    std::string not_before() const; // OpenSSL's way: "Nov 24 23:48:34 2026 GMT"
    std::string not_after() const;
    bool valid_at(long long unix_time) const;
    std::string serial() const; // hex, as OpenSSL's BN_bn2hex: "77288510DF7E2B1D5B1EBC349A11DB61"
    // sha1, sha256 or sha512 of the certificate, lowercase hex; false for another algorithm
    bool digest(const std::string& algorithm, std::string& hex) const;
    std::string signature_name() const; // OpenSSL's short name: "ecdsa-with-SHA256", "RSA-SHA256"
    // The public key as PEM, its type ("RSA", "EC", "DSA", "DH", "Unknown") and size in bits; false if it can't be written
    bool public_key(std::string& pem, std::string& type, int& bits) const;
    // Whether `trusted` issued this one, through `between` (in any order): empty if it did, else OpenSSL's reason. As
    // OpenSSL's X509_verify_cert: the chain has to end at a self-signed certificate, and the dates are checked.
    std::string issued_by(const Certificate& trusted, const std::vector<const Certificate*>& between) const;

private:
    struct Parsed; // Mbed TLS's
    Certificate(std::unique_ptr<Parsed> parsed, std::string der);
    std::unique_ptr<Parsed> parsed_;
    std::string der_;
};

} // namespace vanacore::tls
