// Finds the longest chain of the Collatz rule: halve an even number; triple an odd one and add 1.
// A pool does the work in pieces, and a channel brings the results to this thread.
import core;
import io;
import sync;
import thread;

using core::u64, core::usize;

struct Chain {
    u64 start = 0, length = 0;
};

static Chain longest_chain(u64 first, u64 last) {
    Chain longest;
    for (u64 start = first; start < last; start++) {
        u64 length = 1;
        for (u64 n = start; n != 1; length++)
            n = n % 2 == 0 ? n / 2 : 3 * n + 1;
        if (length > longest.length)
            longest = {start, length};
    }
    return longest;
}

static constexpr u64 end = 1'000'000, piece = 10'000;

int main() {
    sync::Channel<Chain> results;
    thread::Pool pool;
    for (u64 first = 1; first < end; first += piece)
        pool.add([&results, first] {
            u64 rest = end - first;
            results.send(longest_chain(first, first + core::min(rest, piece)));
        });

    Chain longest;
    for (u64 first = 1; first < end; first += piece) {
        Chain chain = *results.receive();
        // The results come in any order, so the smaller number wins if two are equally long.
        if (chain.length > longest.length ||
            (chain.length == longest.length && chain.start < longest.start))
            longest = chain;
    }
    io::println("{} has a chain of {} numbers", longest.start, longest.length);
}
