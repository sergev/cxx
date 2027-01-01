// Shows how many authorities the system trusts, and until when.
import core;
import io;
import time;
import x509;

int main() {
    auto roots = x509::Roots::load_system();
    if (!roots) {
        io::println("{}", roots.error());
        return 0;
    }
    core::i64 first = core::max_of<core::i64>;
    for (const auto& root : roots->certificates())
        first = core::min(first, root.valid_until());
    io::println("{} authorities are trusted; the first certificate ends at {}",
                roots->certificates().size(), time::Timestamp::from_unix_seconds(first).to_utc());
}
