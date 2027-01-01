// A small table of sines and cosines.
import core;
import io;
import math;

int main() {
    io::println("{:>7} {:>9} {:>9}", "degrees", "sin", "cos");
    for (int degrees = 0; degrees <= 90; degrees += 15) {
        core::f64 angle = degrees * math::pi<core::f64> / 180;
        io::println("{:7} {:9.6} {:9.6}", degrees, math::sin(angle), math::cos(angle));
    }
}
