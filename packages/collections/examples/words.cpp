// Counts how often each word occurs.
import collections;
import io;
import text;

int main() {
    collections::Map<text::Str, int> counts;
    for (auto word : text::split("the cat and the dog and the bird", " "))
        counts.find_or_insert(word)++;
    for (auto [word, count] : counts)
        io::println("{:6} {}", word, count);
}
