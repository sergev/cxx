// Clocks.
export module sys:time;

import core;

export namespace sys {

// Nanoseconds since 1970-01-01 in UTC. Jumps when someone sets the clock.
core::i64 wall_clock();
// Nanoseconds since some moment in the past. Never goes back, so it is the one for
// measuring how long something takes.
core::i64 steady_clock();

// Lets the current thread wait. Returns at once if the number is not positive.
void sleep(core::i64 nanoseconds);

}  // namespace sys
