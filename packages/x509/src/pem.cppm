// PEM (RFC 7468): certificates in text files.
//
//     -----BEGIN CERTIFICATE-----
//     MIIB...
//     -----END CERTIFICATE-----
export module x509:pem;

import core;
import collections;
import :error;

export namespace x509 {

using collections::Vec;

// The contents of all parts with this label, such as "CERTIFICATE". Everything between them is
// ignored. Fails if a part has no end or is not in base64.
Result<Vec<Vec<u8>>> decode_pem(Span<const u8> file, Str label);

}  // namespace x509

namespace x509 {

// The same, but leaves out the parts that are not in base64.
Result<Vec<Vec<u8>>> decode_good_pem(Span<const u8> file, Str label);

}  // namespace x509
