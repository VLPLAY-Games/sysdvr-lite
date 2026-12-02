#include "dock_profile.hpp"
#include "applet_mitm_armfile.hpp"
#include "applet_mitm_gop.hpp"
#include "config_ini.hpp"
#include <cassert>
#include <cstring>
#include <string>
#include <filesystem>
#include <fstream>
#include <unistd.h>
using namespace sft::dock;
namespace arm=ams::mitm::applet::armfile;
int main() {
    for(unsigned game_fps:{30u,60u}) {
        assert(CaptureFps(game_fps,true)==60);
        assert(CaptureFps(game_fps,false)==game_fps);
        assert(CaptureFps(game_fps,true)==60);
        assert(CaptureFps(game_fps,false)==game_fps);
    }
    assert(CaptureFps(0,false)==30);

    for(unsigned fps:{30u,60u}) {
        CapturePacer pace(fps);
        std::uint64_t now=0;
        for(unsigned i=0;i<fps*600;i++) {
            assert(pace.Delay(now)==0);
            pace.Captured(now);
            now+=pace.Delay(now);
        }
        assert(now==600000000000ULL); // ten minutes, no rounded-period drift
        pace.Captured(now+200000000); // work was late: no catch-up burst
        assert(pace.Delay(now+200000000)>0);
        pace.Captured(now+5000000000ULL); // long pause, fresh session cadence
        assert(pace.Delay(now+5000000000ULL)>0);
    }
    auto tokens=[](const char *ini) {
        char out[2048];assert(arm::BuildReleaseArm(ini,std::strlen(ini),out,sizeof out));return std::string(out);
    };
    for(int p=0;p<3;p++) {
        const auto ini=std::string("stream_profile = ")+ProfileKeys[p]+"\nconnection=network\nnetwork=1\nusb_mode=webcam\n";
        auto s=tokens(ini.c_str());
        assert(arm::Contains(s.c_str(),s.size(),"usb"));
        assert(!arm::Contains(s.c_str(),s.size(),"net"));
        assert(!arm::Contains(s.c_str(),s.size(),"uvc"));
        assert(arm::Contains(s.c_str(),s.size(),"cap720")==Profile720(p));
        assert(arm::Number(s.c_str(),s.size(),"streamfps",0)==ProfileFps(p));
    }
    auto old=tokens("max_resolution=720\n");
    assert(arm::Contains(old.c_str(),old.size(),"cap720"));
    auto invalid=tokens("stream_profile=1080p60\n");
    assert(!arm::Contains(invalid.c_str(),invalid.size(),"cap720"));
    assert(arm::Number(invalid.c_str(),invalid.size(),"streamfps",0)==30);
    auto override=tokens("max_resolution=720\nstream_profile=1080p30\n");
    assert(!arm::Contains(override.c_str(),override.size(),"cap720"));
    using namespace ams::mitm::applet::keyframe;
    assert(Choose(true,false,60,true,240)==240);
    assert(Choose(true,false,60,false,240)==60);
    assert(Choose(true,false,0,true,240)==0);
    const auto previous=std::filesystem::current_path();
    const auto temp=std::filesystem::temp_directory_path()/("sft-profile-config-"+std::to_string(getpid()));
    std::filesystem::create_directories(temp/"sdmc:/config/switch-frame-tap");
    std::filesystem::current_path(temp);
    {
        std::ofstream config(sftini::Path);
        config<<"network=1\nconnection=network\nupdate_betas=1\naudio=0\ncustom_key=kept\n";
    }
    assert(sftini::Set("stream_profile","720p60"));
    std::string value;
    assert(sftini::Get("stream_profile",&value) && value=="720p60");
    assert(sftini::Get("max_resolution",&value) && value=="720");
    assert(!sftini::Get("network",&value) && !sftini::Get("connection",&value));
    assert(!sftini::Get("update_betas",&value));
    assert(sftini::Get("audio",&value) && value=="0");
    assert(sftini::Set("screen_off","0"));
    assert(sftini::Get("stream_profile",&value) && value=="720p60");
    assert(sftini::Get("custom_key",&value) && value=="kept");
    assert(sftini::Set("stream_profile","1080p30"));
    assert(sftini::Get("max_resolution",&value) && value=="1080");
    assert(!sftini::Set("stream_profile","1080p60"));
    std::filesystem::current_path(previous);
    std::filesystem::remove_all(temp);
}
