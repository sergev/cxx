// Prints the time here and in other places, and when the clocks change:
//
//   clock [<zone>...]
import core;
import env;
import io;
import time;

static void show(core::Str name, const time::Zone& zone, time::Timestamp now) {
    io::println("{:20} {} {}", name, zone.at(now), zone.offset_at(now).abbreviation);
    if (auto change = zone.next_change(now))
        io::println("{:20} {} the clocks change", "", zone.at(*change));
}

int main() {
    const auto now = time::Timestamp::now();
    if (auto zone = time::Zone::local())
        show("here", *zone, now);
    for (auto name : env::arguments()) {
        auto zone = time::Zone::find(name);
        if (zone)
            show(name, *zone, now);
        else
            io::eprintln("{}: {}", name, zone.error());
    }
}
