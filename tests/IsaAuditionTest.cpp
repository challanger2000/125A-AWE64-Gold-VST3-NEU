#include "../src/IsaAudition.hpp"
#include <array>
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <vector>
using awe64::rt::IsaAudition;
using Midi=std::array<unsigned,3>;
int main(){
    IsaAudition a,b;
    std::vector<Midi> events;
    auto send=[&](unsigned s,unsigned p,unsigned v){events.push_back({s,p,v});return true;};
    auto tick=[&](unsigned n=512,bool allow=true,bool priority=false){assert(a.process(n,allow,priority,send));};
    assert(!a.request(4));tick();assert(events.empty());
    for(unsigned i=0;i<4;++i){
        assert(a.request(i));tick();assert((events.back()==Midi{0x90,36+12*i,100}));
        a.cancel();tick();assert((events.back()==Midi{0x80,36+12*i,0}));
    }
    assert(a.request(2));tick();assert(a.request(3));tick();
    assert((events[events.size()-2]==Midi{0x80,60,0}));assert((events.back()==Midi{0x90,72,100}));
    tick(512,true,true);assert((events.back()==Midi{0x80,72,0}));
    auto size=events.size();
    a.observeHost(0x90,60,100);assert(a.request(0));tick();assert(events.size()==size);
    a.observeHost(0x90,60,0);assert(a.request(0));tick();assert(events.size()==size+1);
    tick(512,true,true);assert((events.back()==Midi{0x80,36,0}));size=events.size();
    a.observeHost(0xb0,64,127);assert(a.request(1));tick();assert(events.size()==size);
    a.observeHost(0xb0,121,0);assert(a.request(1));tick();assert(events.size()==size+1);
    a.cancel();tick();size=events.size();
    assert(a.request(0));tick(512,false);assert(events.size()==size);
    assert(a.request(0));tick(512,true,true);assert(events.size()==size);
    assert(a.request(0));tick(0);assert(events.size()==size);tick();assert(events.size()==size+1);a.cancel();tick();
    for(unsigned rate:{44100u,48000u,96000u,192000u}){
        a.resetGuest();a.configure(rate);events.clear();
        assert(a.request(2));tick(1);assert(events.size()==1);
        tick(rate*3/5-1);assert(events.size()==1);
        tick(1);assert(events.size()==2);assert((events.back()==Midi{0x80,60,0}));
    }
    a.resetGuest();events.clear();assert(a.request(3));tick();
    assert(b.process(512,true,false,send));assert(events.size()==1);
    a.resetGuest();tick();assert(events.size()==1);
    assert(a.request(1));assert(!a.process(512,true,false,[](auto,auto,auto){return false;}));
    a.resetGuest();tick();assert(events.size()==1);
    std::puts("ISA_AUDITION_POLICY_PASS: pitch, deadline, cancellation, priority, sustain, isolation, failure");
}
