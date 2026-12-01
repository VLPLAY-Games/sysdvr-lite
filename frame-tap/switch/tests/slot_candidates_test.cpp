#include "dock_slot_candidates.hpp"
#include "applet_mitm_slotmatch.hpp"
#include <cassert>
using namespace ams::mitm::applet;
int main() {
    constexpr uint64_t bytes=0x3c0000, first=0x0d471d0000, alias=0x0d471da000, second=0x0d46c10000;
    static_assert(sft::dock::OverlappingBuffers(first,alias,bytes));
    static_assert(sft::dock::OverlappingBuffers(alias,first,bytes));
    static_assert(!sft::dock::OverlappingBuffers(first,first+bytes,bytes));
    static_assert(!sft::dock::OverlappingBuffers(first,second,bytes));
    // Observed failure: an interior 40 KiB offset has the same change cadence
    // as the real buffer. It must not defeat the independent-slot margin.
    slotmatch::Matcher ambiguous,distinct;
    ambiguous.Reset(2,3);distinct.Reset(2,2);
    uint32_t sig[3]={1,2,3};
    for(uint32_t count=1;count<=80;++count) {
        uint32_t slot=count%2;
        ++sig[slot];if(slot==0)++sig[2];
        ambiguous.AddSpan(count,1u<<slot,sig);
        distinct.AddSpan(count,1u<<slot,sig);
    }
    uint8_t result[8]={};int32_t score=0;
    assert(!ambiguous.Match(result,&score));
    assert(distinct.Match(result,&score));
    assert(result[0]==0 && result[1]==1 && score==1000);
}
