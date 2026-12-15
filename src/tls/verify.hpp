#pragma once

// How the VanaCore.Tls library checks certificates (stream.cpp, cert.cpp) and says what it found: in OpenSSL 1.1.1's
// words, as LuaSec shows them to addons. Not for outside the library; every call under library::lock().

#include <vanacore/tls_cert.hpp>

#include <mbedtls/x509_crt.h>

#include <string>
#include <vector>

namespace vanacore::tls::verify {

using Failures = std::vector<Failure>;

// Checks `chain` (the certificate, then those that may have issued it) against `anchors` (null for none) and the dates.
// `server`: the certificate is a TLS server's, so its extendedKeyUsage has to allow that (unless `ignore_purpose`).
// Names aren't checked against a host (LuaSec leaves that to the addon). Empty: it checked out.
Failures check(mbedtls_x509_crt& chain, mbedtls_x509_crt* anchors, bool server, bool ignore_purpose);

// The one reason OpenSSL's verify result gives (what it meets first)
std::string first_reason(const Failures& failures);

// Adds `text`'s certificates (PEM, or one in DER) to `chain`; how many it read
int add_certificates(mbedtls_x509_crt& chain, const std::string& text);

// How many certificates `chain` holds
int count(const mbedtls_x509_crt& chain);

} // namespace vanacore::tls::verify
