#pragma once
#include <array>
#include <atomic>
#include <cstdint>

namespace awe64::rt {
// UI publishes only a bounded audition request. MIDI remains owned by the
// audio thread. No allocation, locks, SDK calls or extra synth.
class IsaAudition final {
    static constexpr int none=-1, cancelRequest=-2;
    std::atomic<int> requested_{none};
    std::array<std::uint8_t,128> hostNotes_{};
    bool sustain_=false;
    int playing_=none;
    unsigned remaining_=0, duration_=26460;
public:
    // Studio One octave notation: C3 = MIDI 60.
    static constexpr std::array<std::uint8_t,4> notes{36,48,60,72};
    bool request(unsigned index) noexcept {
        if(index>=notes.size())return false;
        requested_.store(static_cast<int>(index),std::memory_order_release);
        return true;
    }
    void cancel() noexcept {requested_.store(cancelRequest,std::memory_order_release);}
    // Called only under runtime lifecycle serialization or by process after
    // recovery has been requested (the guest receives all-notes-off).
    void resetGuest() noexcept {
        requested_.store(none,std::memory_order_release);
        hostNotes_.fill(0);sustain_=false;playing_=none;remaining_=0;
    }
    void configure(unsigned rate) noexcept {
        // Supported host rates are bounded by HostRateConverter.
        duration_=rate*3u/5u;
        cancel();
    }
    // Observe actual successfully submitted host MIDI, never preview MIDI.
    void observeHost(std::uint8_t status,std::uint8_t pitch,std::uint8_t value) noexcept {
        if((status&15u)!=0||pitch>=128)return;
        switch(status&0xf0u){
        case 0x90u:
            if(value){if(hostNotes_[pitch]!=255)++hostNotes_[pitch];break;}
            [[fallthrough]];
        case 0x80u:
            if(hostNotes_[pitch])--hostNotes_[pitch];
            break;
        case 0xb0u:
            if(pitch==64)sustain_=value>=64;
            if(pitch==120||pitch==123)hostNotes_.fill(0);
            if(pitch==121)sustain_=false;
            break;
        default: break;
        }
    }
    bool hostBusy() const noexcept {
        if(sustain_)return true;
        for(auto n:hostNotes_)if(n)return true;
        return false;
    }
    // Invoke before the sorted host MIDI batch: a preview release must be
    // sent before a host note-on of the same pitch, never after it. New
    // previews are suppressed while channel 1 is in use, during loading,
    // while offline or when there is no real callback. Single finite notes.
    template<class Send>
    bool process(unsigned frames,bool allow,bool hostPriority,Send&& send) noexcept {
        if(!frames&&allow&&!hostPriority&&requested_.load(std::memory_order_acquire)!=cancelRequest)return true;
        const int req=requested_.exchange(none,std::memory_order_acq_rel);
        if(playing_==none&&req<0)return true;
        const bool available=allow&&frames!=0&&!hostPriority&&!hostBusy();
        if(playing_!=none&&(!available||req!=none||remaining_==0)){
            const auto pitch=notes[static_cast<unsigned>(playing_)];
            playing_=none;remaining_=0;
            if(!send(0x80u,pitch,0u))return false;
        }
        if(req>=0&&available){
            if(!send(0x90u,notes[static_cast<unsigned>(req)],100u))return false;
            playing_=req;remaining_=duration_;
        }
        remaining_=frames>=remaining_?0u:remaining_-frames;
        return true;
    }
};
} // namespace awe64::rt
