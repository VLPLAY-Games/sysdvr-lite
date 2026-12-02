#include "dock_audout.hpp"
#include <cassert>
#include <cstdint>
#include <vector>
#include <limits>
int main() {
    using namespace sft::audout;
    assert(Supported(48000,6,2));
    assert(!Supported(44100,6,2) && !Supported(48000,6,5));
    assert(!Supported(48000,0,2) && !Supported(48000,9,2));
    assert(ReadBytes(12000,4096,6)==4092);
    assert(ReadBytes(12000,4096,2)==4096);
    assert(ReadBytes(11,4096,6)==0);
    for(unsigned channels=1;channels<=8;++channels) {
        // Every sample identifies its frame and channel. Extract first L/R
        // across several debug reads; channel rotation must never occur.
        const std::size_t frames=1800, frame=channels*2;
        std::vector<std::uint16_t> input(frames*channels);
        for(std::size_t i=0;i<frames;++i)
            for(unsigned c=0;c<channels;++c)input[i*channels+c]=static_cast<std::uint16_t>(i*10+c);
        std::size_t offset=0,seen=0;
        while(offset<input.size()*2) {
            auto n=ReadBytes(input.size()*2-offset,4096,channels);
            assert(n && n<=4096 && offset%frame==0 && n%frame==0);
            for(std::size_t j=0;j<n;j+=frame) {
                auto first=(offset+j)/2;
                assert(input[first]==seen*10);
                assert(input[first+(channels==1?0:1)]==seen*10+(channels==1?0:1));
                ++seen;
            }
            offset+=n;
        }
        assert(seen==frames);
    }
    assert(ValidRange(0x1000,0x3000,0x100,0x1000));
    assert(!ValidRange(0x1000,4096,4000,128));
    assert(!ValidRange(0x1000,4096,4097,1));
    assert(!ValidRange(UINT64_MAX-3,4096,4,4));
    assert(!ValidRange(UINT64_MAX-3,4096,0,4));
}
