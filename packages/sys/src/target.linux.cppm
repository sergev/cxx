// The system that the program is compiled for.
export module sys:target;

export namespace sys {

enum class System : unsigned char { macos, linux };
inline constexpr System system = System::linux;

enum class Processor : unsigned char { arm64, x86_64 };
#if defined(__aarch64__)
inline constexpr Processor processor = Processor::arm64;
#elif defined(__x86_64__)
inline constexpr Processor processor = Processor::x86_64;
#endif

}  // namespace sys
