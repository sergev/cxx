// Sorts people by their score, and prints the best three.
import algo;
import collections;
import io;
import text;

struct Player {
    text::Str name;
    int score;
};

int main() {
    collections::Vec<Player> players{{"Ann", 12}, {"Bob", 31}, {"Cid", 7}, {"Dora", 25}};
    algo::sort(players, [](const Player& a, const Player& b) { return a.score > b.score; });
    for (auto [i, player] : algo::enumerate(algo::take(players, 3)))
        io::println("{}. {:6} {}", i + 1, player.name, player.score);
    int total = algo::sum(algo::map(players, [](const Player& p) { return p.score; }));
    io::println("total: {}", total);
}
