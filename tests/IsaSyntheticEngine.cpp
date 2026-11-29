// SYNTHETIC test fixture, not a DOSBox or Creative replacement.
#include "AWE64_DOSBOX_ABI.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <thread>
#include <array>
#define EXPORT extern "C" __declspec(dllexport)
static std::atomic<bool> stop{false},ready{false};
static AWE64_PullMidiFn midi=nullptr;
static AWE64_PcmFn pcm=nullptr;
static void *mc=nullptr,*pc=nullptr;
EXPORT void AWE64_CALL AWE64_HostRegisterMidi(void* c,AWE64_PullMidiFn f){mc=c;midi=f;}
EXPORT void AWE64_CALL AWE64_HostRegisterPCM(void* c,AWE64_PcmFn f){pc=c;pcm=f;}
EXPORT void AWE64_CALL AWE64_RequestStop(){stop.store(true);}
EXPORT int AWE64_CALL AWE64_IsGuestMidiReady(){return ready.load()?1:0;}
EXPORT void AWE64_CALL AWE64_SetAbsoluteSends(unsigned){}
EXPORT void AWE64_CALL AWE64_SetVoiceControls(uint64_t,unsigned){}
EXPORT void AWE64_CALL AWE64_SetGuestClockPCM(unsigned){}
EXPORT int AWE64_CALL AWE64_StartGuest(int,char**){
    const char* dir=std::getenv("AWE64_ISA_AUDIT_DIR");
    if(!dir||!midi||!pcm)return 91;
    std::ofstream log(std::filesystem::path(dir)/"midi.txt",std::ios::trunc);
    if(!log)return 92;
    ready.store(true);
    int note=-1;unsigned velocity=0;
    double phaseL=0.,phaseR=0.;
    std::array<int16_t,1024> samples{};
    using Clock=std::chrono::steady_clock;
    auto next=Clock::now();
    constexpr double pi=3.14159265358979323846;
    while(!stop.load()){
        for(unsigned i=0;i<4096;++i){
            unsigned char packet[11]{};
            auto n=midi(mc,packet,11);if(!n)break;
            if(n!=3)continue;
            log<<unsigned(packet[0])<<' '<<unsigned(packet[1])<<' '<<unsigned(packet[2])<<'\n'<<std::flush;
            if(packet[0]==0x90&&packet[2]){note=packet[1];velocity=packet[2];phaseL=phaseR=0.;}
            if((packet[0]==0x80||(packet[0]==0x90&&!packet[2]))&&note==packet[1])note=-1;
            if(packet[0]==0xb0&&(packet[1]==120||packet[1]==123))note=-1;
        }
        samples.fill(0);
        if(note>=0){
            const auto factor=std::pow(2.,(note-60)/12.);
            const double a=2*pi*441.*factor/44100.,b=2*pi*735.*factor/44100.;
            for(unsigned i=0;i<512;++i){
                samples[2*i]=int16_t(std::lround(5000.*velocity/127.*std::sin(phaseL)));
                samples[2*i+1]=int16_t(std::lround(5000.*velocity/127.*std::sin(phaseR)));
                phaseL+=a;phaseR+=b;
                if(phaseL>2*pi)phaseL-=2*pi;if(phaseR>2*pi)phaseR-=2*pi;
            }
        }
        pcm(pc,samples.data(),512);
        next+=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(512./44100.));
        std::this_thread::sleep_until(next);
        if(next<Clock::now()-std::chrono::milliseconds(100))next=Clock::now();
    }
    ready.store(false);return 0;
}
