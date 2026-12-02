#include "dock_audout.hpp"
#include "dock_audio_mix.hpp"
#include <cassert>
#include <array>
#include <cstdint>
int main() {
    // Actual rejected Witcher allocations: offset/next are not part of the
    // sample range, even UINT64_MAX in those fields must not reject PCM.
    using namespace sft::audout;
    assert(ValidBuffer(0x5148479000ULL,4096,4096));
    assert(ValidBuffer(0x515419c000ULL,12288,12288));
    assert(!ValidBuffer(0,4096,4096));
    assert(!ValidBuffer(0x1000,4096,4097));
    assert(!ValidBuffer(UINT64_MAX-3,4096,4));
    assert(!ValidBuffer(0x1000,0x80000,0x80000));
    assert(!ValidBuffer(0x1000,4096,0));
}
