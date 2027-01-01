// Deciding whether to trust a certificate.
export module x509:verify;

import core;
import time;
import :certificate;
import :error;
import :roots;

export namespace x509 {

// Checks that the first certificate belongs to a server, and that somebody who is trusted says so.
// The others, in any order, can be needed to get from there to a root; they need not be good.
//
// The host is a name such as "example.com", or an IP address without brackets. Panics if there is
// no certificate.
Result<void> verify_server(Span<const Certificate> chain, const Roots& roots, Str host,
                           time::Timestamp now);

// Whether a certificate is for this server. A part of `verify_server`.
bool is_for_host(const Certificate& certificate, Str host);

}  // namespace x509
