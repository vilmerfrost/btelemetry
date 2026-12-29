#include <stdint.h>
#include <sys/resource.h>

uint64_t btelemetry_peak_rss_kb(void) {
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0 || ru.ru_maxrss <= 0)
        return 0;
#ifdef __APPLE__
    return (uint64_t)ru.ru_maxrss / 1024;
#elif defined(__linux__)
    return (uint64_t)ru.ru_maxrss;
#else
#error "Unsupported peak RSS units"
#endif
}
