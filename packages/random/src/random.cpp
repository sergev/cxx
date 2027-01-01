module random;

import core;
import sys;

namespace random {

Generator Generator::create() {
    Generator result(0);
    sys::random_bytes({reinterpret_cast<u8*>(result.state_), sizeof result.state_});
    result.state_[0] |= 1;  // all zeros would stay so forever
    return result;
}

Generator::Generator(u64 seed) {
    // Similar seeds must not give similar numbers, so mix the bits. This is splitmix64.
    for (u64& word : state_) {
        seed += 0x9e3779b97f4a7c15;
        u64 mixed = (seed ^ seed >> 30) * 0xbf58476d1ce4e5b9;
        mixed = (mixed ^ mixed >> 27) * 0x94d049bb133111eb;
        word = mixed ^ mixed >> 31;
    }
}

}  // namespace random
