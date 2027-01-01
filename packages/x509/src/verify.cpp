// The checks are those of x509_crt_verify_chain and x509_crt_verify_name of Mbed TLS. Unlike there,
// the search goes on if a chain leads to nothing, because authorities often have several
// certificates for the same key.
module x509;

import core;
import sys;
import text;
import time;

namespace x509 {

static constexpr usize most_intermediates = 8;
static constexpr int most_signatures = 100;  // somebody could send certificates that fit together in
                                             // very many ways

static Span<const u8> address_bytes(const sys::SocketAddress& address) {
    return {address.ip, usize(address.is_ipv6 ? 16 : 4)};
}

// A name as in "www.example.com." means the same without the last point.
static Str without_last_point(Str host) {
    return text::ends_with(host, ".") ? host.slice(0, host.size() - 1) : host;
}

static bool is_valid_host(Str host) {
    bool was_point = true;
    for (char c : host) {
        if (c == '.' && was_point)
            return false;
        was_point = c == '.';
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '-' || c == '_' || c == '.'))
            return false;
    }
    return !was_point;
}

// RFC 9525: a `*` can only be the whole first part of the name, and stands for exactly one part.
// Something like "*.com" is not accepted either.
static bool is_matching(Span<const u8> pattern, Str host) {
    const auto bytes = core::bytes_of(host);
    if (is_same_ignoring_case(pattern, bytes))
        return true;
    if (pattern.size() < 3 || pattern[0] != '*' || pattern[1] != '.')
        return false;
    const auto suffix = pattern.slice_from(1);  // with the point
    const auto point = text::position_of(host, ".");
    bool has_second_point = false;
    for (u8 c : suffix.slice_from(1))
        has_second_point |= c == '.';
    return point && *point > 0 && has_second_point &&
           is_same_ignoring_case(suffix, bytes.slice_from(*point));
}

bool is_for_host(const Certificate& certificate, Str host) {
    bool result = false;
    if (auto address = sys::parse_address(host)) {
        certificate.for_each_name([&](u8 tag, Span<const u8> name) {
            result |= tag == tag::ip_address && name == address_bytes(*address);
        });
        return result;
    }
    host = without_last_point(host);
    if (!is_valid_host(host))
        return false;
    certificate.for_each_name([&](u8 tag, Span<const u8> name) {
        result |= tag == tag::dns_name && is_matching(name, host);
    });
    return result;
}

// RFC 5280, section 4.2.1.10. "example.com" stands for itself and everything that ends with
// ".example.com"; ".example.com" only for the latter; and the empty name for everything.
static bool is_dns_below(Span<const u8> name, Span<const u8> base) {
    if (base.is_empty())
        return true;
    if (name.size() < base.size() ||
        !is_same_ignoring_case(name.slice_from(name.size() - base.size()), base))
        return false;
    return base[0] == '.' ? name.size() > base.size()
                          : name.size() == base.size() || name[name.size() - base.size() - 1] == '.';
}

static bool is_address_below(Span<const u8> address, Span<const u8> base) {
    if (base.size() != 2 * address.size())
        return false;
    for (usize i = 0; i < address.size(); i++)
        if ((address[i] ^ base[i]) & base[address.size() + i])
            return false;
    return true;
}

// Whether an authority with these constraints can sign for a name of a server. Other kinds of names
// are never used here, so it does not matter who signs them.
static bool is_allowed(const NameConstraints& constraints, u8 tag, Span<const u8> name) {
    struct Found {
        bool has_kind = false, has_name = false;
    };
    auto find = [&](const Option<Span<const u8>>& list) {
        Found found;
        if (!list)
            return found;
        DerReader reader(*list);
        while (auto subtree = reader.take(tag::sequence)) {
            auto base = DerReader(*subtree).take();
            if (!base || base->tag != tag)
                continue;
            found.has_kind = true;
            found.has_name |= tag == tag::dns_name ? is_dns_below(name, base->content)
                                              : is_address_below(name, base->content);
        }
        return found;
    };
    const Found permitted = find(constraints.permitted);
    return !find(constraints.excluded).has_name && (!permitted.has_kind || permitted.has_name);
}

namespace {

class Search {
public:
    Search(Span<const Certificate> chain, const Roots& roots, Str host, i64 now)
        : chain_(chain), roots_(roots), host_(host), now_(now) {}

    Result<void> run() {
        path_[0] = &chain_[0];
        return extend(1, 0);
    }

private:
    Option<Error> check_time(const Certificate& certificate) const {
        if (now_ < certificate.valid_from())
            return Error(ErrorKind::not_yet_valid);
        if (now_ > certificate.valid_until())
            return Error(ErrorKind::expired);
        return core::none;
    }

    // Whether all certificates of the path have names that this authority can sign for.
    bool allows_names(const Certificate& authority, usize size) const {
        const NameConstraints& constraints = authority.constraints();
        if (!constraints.permitted && !constraints.excluded)
            return true;
        // The name that matters can be hidden behind a `*`.
        bool result;
        if (auto address = sys::parse_address(host_))
            result = is_allowed(constraints, tag::ip_address, address_bytes(*address));
        else
            result = is_allowed(constraints, tag::dns_name,
                                core::bytes_of(without_last_point(host_)));
        for (usize i = 0; i < size; i++)
            path_[i]->for_each_name([&](u8 tag, Span<const u8> name) {
                if (tag == tag::dns_name || tag == tag::ip_address)
                    result &= is_allowed(constraints, tag, name);
            });
        return result;
    }

    // Whether the authority can have signed the last certificate of the path, without looking at the
    // signature. `intermediates` counts those of the path, except the ones that authorities have
    // made for themselves, which do not count for the limit.
    Option<Error> check_authority(const Certificate& authority, bool is_root, usize size,
                                  usize intermediates) const {
        // Roots can be older than the rules for authorities.
        if (!(is_root && authority.version() < 3) &&
            (!authority.is_authority() || !authority.can_sign_certificates()))
            return Error(ErrorKind::unknown_issuer);
        if (authority.path_limit() && *authority.path_limit() < intermediates)
            return Error(ErrorKind::unknown_issuer);
        if (auto error = check_time(authority))
            return error;
        // What limits an authority also limits those below it. Some roots are only for persons.
        if (!authority.is_for_servers())
            return Error(ErrorKind::wrong_purpose);
        if (!allows_names(authority, size))
            return Error(ErrorKind::forbidden_name);
        return core::none;
    }

    bool is_signed(const Certificate& certificate, const Certificate& authority) {
        signatures_++;
        return certificate.is_signed_by(authority.key());
    }

    // Tries all ways from a path of this size to a root. Returns the reason for the failure that got
    // closest to the end.
    Result<void> extend(usize size, usize intermediates) {
        const Certificate& last = *path_[size - 1];
        Error problem = ErrorKind::unknown_issuer;
        auto note = [&](Error error) {
            if (problem == ErrorKind::unknown_issuer)
                problem = error;
        };
        // Mbed TLS also trusts a server's own certificate if it is among the roots.
        if (size == 1 && is_same_name(last.subject(), last.issuer()))
            for (const Certificate& root : roots_.certificates())
                if (root.bytes() == last.bytes())
                    return {};
        if (!last.has_known_signature())
            return Error(ErrorKind::weak);

        for (int is_root = 1; is_root >= 0; is_root--) {
            for (const Certificate& authority : is_root ? roots_.certificates() : chain_) {
                if (!is_same_name(last.issuer(), authority.subject()) || is_in_path(authority, size))
                    continue;
                if (auto error = check_authority(authority, is_root, size, intermediates)) {
                    note(*error);
                    continue;
                }
                if (!is_root && size > most_intermediates) {
                    note(ErrorKind::too_complex);
                    continue;
                }
                if (signatures_ >= most_signatures)
                    return Error(ErrorKind::too_complex);
                if (!is_signed(last, authority)) {
                    note(authority.key().kind == KeyKind::unsupported ? ErrorKind::weak
                                                                      : ErrorKind::bad_signature);
                    continue;
                }
                if (is_root)
                    return {};
                path_[size] = &authority;
                const bool is_own = is_same_name(authority.subject(), authority.issuer());
                auto result = extend(size + 1, intermediates + !is_own);
                if (result)
                    return result;
                note(result.error());
            }
        }
        return problem;
    }

    bool is_in_path(const Certificate& certificate, usize size) const {
        for (usize i = 0; i < size; i++)
            if (path_[i]->bytes() == certificate.bytes())
                return true;
        return false;
    }

    Span<const Certificate> chain_;
    const Roots& roots_;
    Str host_;
    i64 now_;
    const Certificate* path_[most_intermediates + 2];
    int signatures_ = 0;

public:
    Option<Error> check_server() const {
        const Certificate& server = chain_[0];
        if (auto error = check_time(server))
            return error;
        if (server.key().kind == KeyKind::unsupported)
            return Error(ErrorKind::weak);
        if (!server.is_for_servers() || !server.can_sign_messages())
            return Error(ErrorKind::wrong_purpose);
        if (!is_for_host(server, host_))
            return Error(ErrorKind::wrong_name);
        return core::none;
    }
};

}  // namespace

Result<void> verify_server(Span<const Certificate> chain, const Roots& roots, Str host,
                           time::Timestamp now) {
    core::check(!chain.is_empty(), "there is no certificate");
    Search search(chain, roots, host, now.to_unix_seconds());
    // Who has signed it comes first: the other problems mean nothing in a false certificate.
    if (auto result = search.run(); !result)
        return result;
    if (auto error = search.check_server())
        return *error;
    return {};
}

}  // namespace x509
