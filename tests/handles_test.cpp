// g++ -std=c++20 -I.. -I<PengVIn>/crates/pengvin-mod/include -I<PengVIn>/mods/sdk/include handles_test.cpp -o /tmp/handles-test && /tmp/handles-test
#include "handles.hpp"

#include <cstdio>
#include <map>

static std::map<uintptr_t, uint8_t> bytes;
template <class T> static void put(uintptr_t at, T v) {
    for (size_t i = 0; i < sizeof v; ++i)
        bytes[at + i] = reinterpret_cast<uint8_t *>(&v)[i];
}
static int bad = 0;
static void check(bool ok, const char *what) { printf("  %s %s\n", ok ? "ok  " : "FAIL", what), bad += !ok; }

int main(int n, char **) {
    static pengvin_host_api_t h{};
    h.title_base = 0x140000000;
    h.memory.read = [](uintptr_t at, uint8_t *to, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            const auto b = bytes.find(at + i);
            if (b == bytes.end())
                return false;
            to[i] = b->second;
        }
        return true;
    };
    pengvin::host = &h;
    if (n < 2)
        for (int i = 0; const uint8_t b : {0x48, 0x8B, 0x0D, 0x67, 0xC9, 0xBB, 0x08})
            put(h.title_base + 0xD3BB32 + uintptr_t(i++), b);
    check(!handles::room().known && handles::enough() && !handles::enough(false), "the list is not made yet: small searches only");
    constexpr uintptr_t list = 0x50000000;
    put(h.title_base + 0x98F84A0, uint64_t(list)), put(list, uint64_t(1)), put(list + 8, 0x20u), put(list + 12, 8192u), put(list + 16, 5000u);
    if (n > 1) {
        check(!handles::room().known, "another version of the game");
        return bad != 0;
    }
    check(handles::room().known && handles::room().size == 8192 && handles::room().used == 5000 && handles::enough(), "room enough");
    put(list + 16, 7300u), check(!handles::enough(), "nearly full");
    put(list + 16, 8192u), check(!handles::enough(), "full");
    put(list + 16, 9000u), check(!handles::room().known, "more taken than there are: not what we think it is");
    put(list + 16, 0u), put(list + 8, 0x40u), check(!handles::room().known, "records of another size");
    printf("%d failed\n", bad);
    return bad != 0;
}
