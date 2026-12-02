#include "dock_volume.hpp"
#include "applet_mitm_armfile.hpp"
#include <cassert>
#include <cstring>
int main() {
    using namespace sft::volume;
    assert(Parse("0")==0 && Parse("100")==100 && Parse("55")==55);
    assert(Parse("-5")==100 && Parse("9999999999999")==100 && Parse("bad")==100);
    unsigned char original[]={0,128,255,127,0,0,255,255,1,0};
    unsigned char pcm[sizeof original];
    std::memcpy(pcm,original,sizeof pcm);Apply(pcm,sizeof pcm,100);assert(!std::memcmp(pcm,original,sizeof pcm));
    Apply(pcm,sizeof pcm,50);assert(pcm[0]==0 && pcm[1]==192 && pcm[2]==255 && pcm[3]==63);
    Apply(pcm,sizeof pcm,0);for(auto b:pcm)assert(b==0);
    char arm[1024];
    using namespace ams::mitm::applet::armfile;
    const char ini[]="audio = 1\nstream_volume = 35\n";
    auto n=BuildReleaseArm(ini,sizeof(ini)-1,arm,sizeof arm);
    assert(n && Number(arm,n,"streamvol",100)==35);
    const char missing[]="audio = 1\n";
    n=BuildReleaseArm(missing,sizeof(missing)-1,arm,sizeof arm);
    assert(n && Number(arm,n,"streamvol",0)==100);
}
