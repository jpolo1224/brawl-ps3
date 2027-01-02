// The library's own std::random_device starts from the same number in every program on this console, so each start drew the
// same fighters and every console made the same ids. These take the place of the library's: the console's random numbers,
// mixed with the clock and the time since power on, which still differ if the console should refuse.
#include "ps3_runtime.h"
#include <atomic>
#include <random>
#include <sys/time.h>
#include <lv2/system.h>
namespace {
uint32_t draw() {
    static std::atomic<uint32_t> s_count{0};
    uint64_t own = 0; if (sysGetRandomNumber(&own, sizeof own)) own = 0;
    timeval now{}; gettimeofday(&now, nullptr);
    uint64_t x = own ^ ticks() ^ (uint64_t(now.tv_sec) * 1000000u + uint64_t(now.tv_usec)) * 0x9E3779B97F4A7C15ull ^ uint64_t(++s_count) << 40;
    x = (x ^ x >> 30) * 0xBF58476D1CE4E5B9ull; x = (x ^ x >> 27) * 0x94D049BB133111EBull;
    return uint32_t((x ^ x >> 31) >> 16);
}
}
namespace std {
void random_device::_M_init(const char*, size_t) {}
void random_device::_M_init(const string&) {}
void random_device::_M_init_pretr1(const string&) {}
void random_device::_M_fini() {}
random_device::result_type random_device::_M_getval() { return draw(); }
random_device::result_type random_device::_M_getval_pretr1() { return draw(); }
double random_device::_M_getentropy() const noexcept { return 32.0; }
}
