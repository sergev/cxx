// Makes a password.
import core;
import io;
import random;
import text;

int main() {
    constexpr core::Str characters = "abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    random::Secure secure;
    text::String password;
    for (int i = 0; i < 16; i++)
        password.push(characters[secure.below(characters.size())]);
    io::println("{}", password);
}
