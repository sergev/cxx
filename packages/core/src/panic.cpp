module core;

namespace core {

static PanicHandler current_handler;
static bool panicking;

PanicHandler set_panic_handler(PanicHandler handler) {
    // A handler that is installed after a panic, by a test, starts afresh.
    panicking = false;
    return exchange(current_handler, handler);
}

void panic(Str message, Location at) {
    // A panic inside the handler would otherwise never end.
    if (current_handler && !panicking) {
        panicking = true;
        current_handler(message, at);
    }
    __builtin_trap();
}

// A short text on the stack, since there is no heap and no formatting here.
struct Message {
    char text[96];
    usize size = 0;

    void add(Str part) {
        for (char c : part)
            text[size++] = c;
    }
    void add(usize number) {
        char digits[20];
        usize count = 0;
        do
            digits[count++] = static_cast<char>('0' + number % 10);
        while (number /= 10);
        while (count > 0)
            text[size++] = digits[--count];
    }
};

void panic_index(usize index, usize size, Location at) {
    Message message;
    message.add("index ");
    message.add(index);
    message.add(" is out of range for size ");
    message.add(size);
    panic({message.text, message.size}, at);
}

}  // namespace core
