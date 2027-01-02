// Prints the calendar of this month.
import io;
import time;

int main() {
    time::Date today = time::Timestamp::now().to_local().date();
    time::Date first = *time::Date::make(today.year(), today.month(), 1);
    io::println("{}-{:02}\nMo Tu We Th Fr Sa Su", today.year(), today.month());
    int column = int(first.weekday());
    for (int i = 0; i < column; i++)
        io::print("   ");
    for (int day = 1; day <= time::days_in_month(today.year(), today.month()); day++) {
        io::print("{:2}{}", day, column == 6 ? '\n' : ' ');
        column = (column + 1) % 7;
    }
    io::println();
}
