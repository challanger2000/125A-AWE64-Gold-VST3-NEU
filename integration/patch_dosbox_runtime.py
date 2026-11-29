#!/usr/bin/env python3
"""In-process ABI patch for pinned DOSBox-X AWE32. No DSP/driver replacement."""
import argparse
import re
from pathlib import Path

def once(s,needle,new):
    if s.count(needle)!=1: raise ValueError("Missing or duplicate source anchor: "+needle[:85])
    return s.replace(needle,new,1)

PORT_BRIDGE = r'''
#ifdef AWE64_VST3_RUNTIME
// Emulated CPU thread reads Creative MIDI input port BEE0h..BEEFh.
using Awe64IORead = unsigned char (__cdecl *)(void*,unsigned short);
using Awe64IOWrite = void (__cdecl *)(void*,unsigned short,unsigned char);
// Disabled for unchanged original reference and synthetic tests until the
// real VST3 host publishes an absolute hardware send setting.
static std::atomic<unsigned> awe64_absolute_sends{0x10000u};
static std::atomic<uint64_t> awe64_voice_controls_lo{0};
static std::atomic<unsigned> awe64_voice_controls_hi{0};
extern "C" __declspec(dllexport) void __cdecl AWE64_SetVoiceControls(uint64_t lo,unsigned hi) noexcept {
    awe64_voice_controls_lo.store(lo,std::memory_order_release);
    awe64_voice_controls_hi.store(hi&65535u,std::memory_order_release);
}
extern "C" __declspec(dllexport) void __cdecl AWE64_SetAbsoluteSends(
    unsigned packed) noexcept {
    awe64_absolute_sends.store(packed<=0xffffu?packed:0x10000u,
                               std::memory_order_release);
}
static std::atomic<void*> awe64_port_context{nullptr};
static std::atomic<Awe64IORead> awe64_port_reader{nullptr};
static std::atomic<Awe64IOWrite> awe64_port_writer{nullptr};
extern "C" __declspec(dllexport) void __cdecl AWE64_HostRegisterIO(
    void* p,Awe64IORead reader,Awe64IOWrite writer) noexcept {
    awe64_port_reader.store(nullptr,std::memory_order_release);
    awe64_port_writer.store(nullptr,std::memory_order_release);
    awe64_port_context.store(p,std::memory_order_release);
    awe64_port_reader.store(reader,std::memory_order_release);
    awe64_port_writer.store(writer,std::memory_order_release);
}
static Bitu awe64_read_guest_port(Bitu p,Bitu len) {
    if(len!=1)return 0xff;
    auto fn=awe64_port_reader.load(std::memory_order_acquire);
    return fn?fn(awe64_port_context.load(std::memory_order_acquire),
                 static_cast<unsigned short>(p)):0xff;
}
static void awe64_write_guest_port(Bitu p,Bitu v,Bitu len) {
    if(len!=1)return;
    auto fn=awe64_port_writer.load(std::memory_order_acquire);
    if(fn)fn(awe64_port_context.load(std::memory_order_acquire),
             static_cast<unsigned short>(p),static_cast<unsigned char>(v));
}
#endif
'''
PCM_BRIDGE = r'''
#ifdef AWE64_VST3_RUNTIME
using Awe64ReceivePCM = void (__cdecl *)(void*,const int16_t*,unsigned int);
// Opt-in guest-clock PCM for the genuine VST3; direct references stay on SDL.
static std::atomic<bool> awe64_guest_clock_pcm{false};
extern "C" __declspec(dllexport) void __cdecl AWE64_SetGuestClockPCM(unsigned enabled) noexcept {
    awe64_guest_clock_pcm.store(enabled!=0,std::memory_order_release);
}
static std::atomic<void*> awe64_pcm_context{nullptr};
static std::atomic<Awe64ReceivePCM> awe64_pcm_receiver{nullptr};
extern "C" __declspec(dllexport) void __cdecl AWE64_HostRegisterPCM(
    void* ctx,Awe64ReceivePCM callback) noexcept {
    awe64_pcm_receiver.store(nullptr,std::memory_order_release);
    awe64_pcm_context.store(ctx,std::memory_order_release);
    awe64_pcm_receiver.store(callback,std::memory_order_release);
}
#endif
'''
def patch_emu(s):
    if 'AWE64_HostRegisterIO(' in s:raise ValueError('Already patched EMU8000')
    s=once(s,"#include <stdlib.h>","#include <stdlib.h>\n#ifdef AWE64_VST3_RUNTIME\n#include <new>\nextern void AWE64_ReportEmuInitFailure() noexcept;\nextern \"C\" int AWE64_AuditEmuInitFailure() noexcept;\n#endif")
    s=once(s,"\tunsigned int Base(void) const { return (unsigned int)base; }","\tunsigned int Base(void) const { return (unsigned int)base; }\n#ifdef AWE64_VST3_RUNTIME\n    bool Valid() const noexcept {return emu!=nullptr;}\n#endif")
    s=once(s,"\tstd::string empty_rom;\n\tif (rom.empty()) {","\tstd::string empty_rom;\n#ifdef AWE64_VST3_RUNTIME\n    if(rom.empty())return; // explicit ROM only, never create a fallback\n    rom_file=rom;\n#else\n\tif (rom.empty()) {")
    s=once(s,"\t\trom_file = rom;\n\t}\n\n\temu = (emu8k_t *)calloc(1, sizeof(emu8k_t));\n\tif (emu == NULL) E_Exit(\"EMU8000: out of memory\");","\t\trom_file = rom;\n\t}\n#endif\n#ifdef AWE64_VST3_RUNTIME\n    emu=AWE64_AuditEmuInitFailure()==6?nullptr:static_cast<emu8k_t*>(calloc(1,sizeof(emu8k_t)));\n    if(!emu)return;\n#else\n\temu = (emu8k_t *)calloc(1, sizeof(emu8k_t));\n\tif (emu == NULL) E_Exit(\"EMU8000: out of memory\");\n#endif")
    s=once(s,"\temu8k_init(emu, (uint16_t)base, ram_kb);\n\twavetable_pos_global = emu->pos;","\temu8k_init(emu, (uint16_t)base, ram_kb);\n#ifdef AWE64_VST3_RUNTIME\n    // Failed C initialization released all partially acquired resources.\n    if(!emu->rom||!emu->empty||(ram_kb>0&&!emu->ram)){free(emu);emu=nullptr;return;}\n#endif\n\twavetable_pos_global = emu->pos;")
    s=once(s,"\tconst std::string rom = AWE32ROM_Locate(rom_path);\n\temu8000 = new EMU8000_Device(sb_base, rom, ram_kb);","#ifdef AWE64_VST3_RUNTIME\n    AWE32ROM_AddMessages();\n    // Entry guard already validated the exact ROM. Do not search or prompt.\n    auto* candidate=new(std::nothrow) EMU8000_Device(sb_base,rom_path,ram_kb);\n    if(!candidate||!candidate->Valid()){\n        delete candidate;AWE64_ReportEmuInitFailure();return;\n    }\n    emu8000=candidate;\n#else\n\tconst std::string rom = AWE32ROM_Locate(rom_path);\n\temu8000 = new EMU8000_Device(sb_base, rom, ram_kb);\n#endif")
    math=(Path(__file__).resolve().parents[1]/"research/p165-control-port/VoiceOverlay.hpp").read_text(encoding="utf-8").replace("#pragma once\n","",1)
    s=once(s,'#include <string>','#include <string>\n#ifdef AWE64_VST3_RUNTIME\n#include <atomic>\n'+math+'\nextern uint64_t AWE64_OverlayMidiContext() noexcept;\n#endif')
    s=once(s,'class EMU8000_Device {',PORT_BRIDGE+'\nclass EMU8000_Device {')
    anchor='IO_WriteHandleObject WriteHandler[EMU_PORT_GROUPS];'
    s=once(s,anchor,anchor+'\n#ifdef AWE64_VST3_RUNTIME\n'
           '    IO_ReadHandleObject AweHostRead;\n    IO_WriteHandleObject AweHostWrite;\n#endif')
    anchor='\tchan = MixerChan.Install(emu8000_callback, EMU_RATE, EMU8000_MIXER_CHANNEL);'
    s=once(s,anchor,'''#ifdef AWE64_VST3_RUNTIME
    AweHostRead.Install(0xBEE0u,awe64_read_guest_port,IO_MB,16);
    AweHostWrite.Install(0xBEF0u,awe64_write_guest_port,IO_MB,1);
#endif
'''+anchor)
    # The original synth and effects stay untouched. Set only the two
    # documented send bytes through the actual EMU8000 register writer.
    s=once(s,'\t/* Emulated time in chip frames (44100 Hz) since the reset. */',r'''#ifdef AWE64_VST3_RUNTIME
    unsigned appliedSends=0x10000u;
    uint64_t overlayContext=0;
    awe64::overlay::Controls voiceControls{};
    struct FilterBase { uint16_t ifatn=0,pefe=0; bool haveIfatn=false,havePefe=false; };
    FilterBase filterBases[30]{};
    void VoiceWrite(Bitu port,Bitu word) {
        using namespace awe64::overlay;
        const auto context=AWE64_OverlayMidiContext();
        if(context!=overlayContext) {
            overlayContext=context;
            const auto lo=awe64_voice_controls_lo.load(std::memory_order_acquire);
            const auto hi=awe64_voice_controls_hi.load(std::memory_order_acquire);
            for(unsigned i=0;i<8;++i)voiceControls[i]=static_cast<uint8_t>(lo>>(8*i));
            voiceControls[8]=static_cast<uint8_t>(hi);
            voiceControls[9]=static_cast<uint8_t>(hi>>8);
            for(auto& f:filterBases)f=FilterBase{};
        }
        const unsigned voice=emu->cur_voice,reg=emu->cur_reg;
        const unsigned kind=static_cast<unsigned>(context&3u);
        // Only complete, actually consumed host MIDI packets, during the
        // synchronous original DEMO handler, and never DMA/reserved voices.
        const bool musical=kind && voice<30 && !(emu->voice[voice].ccca&0x04000000u);
        const bool any=std::any_of(voiceControls.begin(),voiceControls.end(),[](uint8_t x){return x!=0;});
        if(musical&&any) {
            const bool on=kind==1;
            const auto w=static_cast<uint16_t>(word);
            if(port==base+0x400u) {
                if(on&&reg==4)word=delay(w,voiceControls[0]);
                if(on&&reg==6)word=delay(w,voiceControls[4]);
                if(reg==5 && ((on&&!(w&0x8000u)&&!(w&0x80u))||(w&0x8000u)))
                    word=decaySustainRelease(w,on?voiceControls[1]:0,on?voiceControls[2]:0,voiceControls[3]);
                if(reg==7 && (on||(w&0x8000u)))
                    word=decaySustainRelease(w,on?voiceControls[5]:0,on?voiceControls[6]:0,voiceControls[7]);
            } else if(on&&port==base+0x402u) {
                if(reg==4)word=attack(w,voiceControls[0]);
                if(reg==6)word=attack(w,voiceControls[4]);
                if(reg==0&&!(w&0x0400u))word=resonance(w,voiceControls[9]);
            } else if(on&&port==base+0x800u&&(reg==1||reg==2)) {
                // Pair original IFATN/PEFE words in either driver order.
                // Apply only once both have been written in this NoteOn.
                auto& f=filterBases[voice];
                if(reg==1){f.ifatn=w;f.haveIfatn=true;}
                else {f.pefe=w;f.havePefe=true;}
                if(f.haveIfatn&&f.havePefe) {
                    const auto adjusted=filter(f.ifatn,f.pefe,voiceControls);
                    const unsigned otherReg=reg==1?2u:1u;
                    const uint16_t other=reg==1?adjusted.pefe:adjusted.ifatn;
                    const uint16_t before=reg==1?emu->voice[voice].pefe:emu->voice[voice].ifatn;
                    if(other!=before) {
                        AbsoluteSendWrite(base+0x802u,(otherReg<<5)|voice);
                        AbsoluteSendWrite(base+0x800u,other);
                        AbsoluteSendWrite(base+0x802u,(reg<<5)|voice);
                    }
                    word=reg==1?adjusted.ifatn:adjusted.pefe;
                } else if(reg==1) {
                    // Standalone cutoff still works if original driver
                    // does not subsequently write a modulation route.
                    Controls cutoffOnly{};cutoffOnly[8]=voiceControls[8];
                    word=filter(w,0,cutoffOnly).ifatn;
                }
            }
        }
        AbsoluteSendWrite(port,AbsoluteSendWord(port,word));
    }
    void AbsoluteSendWrite(Bitu port,Bitu value) {
        Trace(port,value);
        emu8k_outw((uint16_t)port,(uint16_t)value,emu);
    }
    void ApplyAbsoluteSends() {
        const unsigned requested=awe64_absolute_sends.load(std::memory_order_acquire);
        if(requested==appliedSends)return;
        appliedSends=requested;
        if(requested>0xffffu)return;
        const Bitu saved=(emu->cur_reg<<5)|emu->cur_voice;
        const unsigned rev=requested&255u,cho=requested>>8;
        bool changed=false;
        for(unsigned voice=0;voice<30;++voice) {
            const auto& v=emu->voice[voice];
            if(v.ptrx_revb_send!=rev) {
                AbsoluteSendWrite(base+0x802u,0x20u|voice);
                AbsoluteSendWrite(base,(v.ptrx&255u)|(rev<<8));
                changed=true;
            }
            if(v.csl_chor_send!=cho) {
                AbsoluteSendWrite(base+0x802u,0xe0u|voice);
                AbsoluteSendWrite(base+2,(v.csl>>16&255u)|(cho<<8));
                changed=true;
            }
        }
        if(changed)AbsoluteSendWrite(base+0x802u,saved);
    }
    Bitu AbsoluteSendWord(Bitu port,Bitu word) const {
        if(appliedSends>0xffffu||emu->cur_voice>=30)return word;
        if(port==base&&emu->cur_reg==1)
            return (word&255u)|((appliedSends&255u)<<8);
        if(port==base+2&&emu->cur_reg==7)
            return (word&255u)|(appliedSends&0xff00u);
        return word;
    }
#endif
'''+ '\t/* Emulated time in chip frames (44100 Hz) since the reset. */')
    a=s.index('void EMU8000_Device::Write(Bitu port, Bitu val, Bitu iolen) {')
    b=s.index('void EMU8000_Device::Mix(Bitu len) {',a)
    original=s[a:b]
    changed=once(original,'\tSync();',r'''\tSync();
#ifdef AWE64_VST3_RUNTIME
    ApplyAbsoluteSends();
    // Only rewrite the send byte of actual register writes, retaining the
    // exact other fields, including pitch/pan/loop address.
    if(appliedSends<=0xffffu) {
        if(iolen>=4) {
            const Bitu lo=AbsoluteSendWord(port,val&0xffffu);
            const Bitu hi=AbsoluteSendWord(port+2,(val>>16)&0xffffu);
            val=lo|(hi<<16);
        } else if(iolen==2) {
            val=AbsoluteSendWord(port,val&0xffffu);
        } else if((port&~(Bitu)1)==base || (port&~(Bitu)1)==base+2) {
            // Upstream byte writes are exactly zero-extended word writes.
            const Bitu word=(port&1)?(val&255u)<<8:val&255u;
            AbsoluteSendWrite(port&~(Bitu)1,AbsoluteSendWord(port&~(Bitu)1,word));
            return;
        }
    }
#endif'''.replace(r'\t','\t'))
    # The previous send-only rewrite is superseded by the same original
    # word writer with voice control handling. Split dwords in bus order.
    start=changed.index("#ifdef AWE64_VST3_RUNTIME")
    end=changed.index("#endif",start)+len("#endif")
    changed=changed[:start]+r'''#ifdef AWE64_VST3_RUNTIME
    ApplyAbsoluteSends();
    if(iolen>=4) {
        VoiceWrite(port,val&0xffffu);
        VoiceWrite(port+2,(val>>16)&0xffffu);
    } else if(iolen==2) {
        VoiceWrite(port,val&0xffffu);
    } else {
        VoiceWrite(port&~(Bitu)1,(port&1)?(val&255u)<<8:val&255u);
    }
    return;
#endif'''+changed[end:]
    s=s[:a]+changed+s[b:]
    s=once(s,'void EMU8000_Device::Mix(Bitu len) {\n\t/*',r'''void EMU8000_Device::Mix(Bitu len) {
#ifdef AWE64_VST3_RUNTIME
    Sync();
    ApplyAbsoluteSends();
#endif
\t/*'''.replace(r'\t','\t'))
    return s
def patch_mixer(s):
    if 'AWE64_HostRegisterPCM(' in s:raise ValueError('Already patched mixer')
    s=once(s,'#define MIXER_SSIZE 4',
        '#ifdef AWE64_VST3_RUNTIME\n#include <atomic>\n#endif\n'+PCM_BRIDGE+
        '\n#define MIXER_SSIZE 4')
    # SDL2 is statically linked into this private DOSBox DLL. Switch ONLY
    # this runtime's SDL audio backend to dummy so Studio Pro/ASIO never gets
    # a second hardware output. Dummy runs the same original callback clock.
    snd='    if (mixer.nosound) {'
    s=once(s,snd,'''#ifdef AWE64_VST3_RUNTIME
    if(!mixer.nosound && SDL_AudioInit("dummy")<0) {
        LOG(LOG_MISC,LOG_ERROR)("125A AWE64: internal SDL dummy audio unavailable: %s",SDL_GetError());
        mixer.nosound=true;  // fail closed, never open physical output
    }
#endif
'''+snd)
    # This export must be defined AFTER SDL2_AudioDevice, not before it:
    # MSVC previously rejected the inline function at the MIXER_SSIZE define
    # because the SDL2 device variable is declared several lines later.
    anchor='SDL_AudioDeviceID SDL2_AudioDevice = 0; /* valid IDs are 2 or higher, 1 for compat, 0 is never a valid ID */'
    s=once(s,anchor,'''SDL_AudioDeviceID SDL2_AudioDevice = 0; /* valid IDs are 2 or higher, 1 for compat, 0 is never a valid ID */
#ifdef AWE64_VST3_RUNTIME
extern "C" __declspec(dllexport) int __cdecl AWE64_IsInternalAudioOnly() noexcept {
    const char* name=SDL_GetCurrentAudioDriver();
    return name && strcmp(name,"dummy")==0 && SDL2_AudioDevice!=0 ? 1 : 0;
}
#endif''')
    anchor='    }\n}\n\nstd::string mixerinfo() {'
    s=once(s,anchor,'''    }
#ifdef AWE64_VST3_RUNTIME
    // Original final stereo mixer PCM, not a generated test signal.
    if(len>0 && len%MIXER_SSIZE==0) {
        auto fn=awe64_pcm_receiver.load(std::memory_order_acquire);
        if(fn)fn(awe64_pcm_context.load(std::memory_order_acquire),
                 reinterpret_cast<const int16_t*>(stream),
                 static_cast<unsigned int>(len/MIXER_SSIZE));
    }
#endif
}

std::string mixerinfo() {''')
    # Reuse the original final mixer callback on the guest's existing 1-ms
    # timer. SDL dummy remains open but paused. No change to the chip DSP.
    s=once(s,'static void MIXER_Mix(void) {',r'''#ifdef AWE64_VST3_RUNTIME
static void SDLCALL MIXER_CallBack(void*,Uint8*,int);
#endif
static void MIXER_Mix(void) {''')
    s=once(s,'    MIXER_FillUp();\n}\n\nstatic void SDLCALL MIXER_CallBack',r'''    MIXER_FillUp();
#ifdef AWE64_VST3_RUNTIME
    if(awe64_guest_clock_pcm.load(std::memory_order_acquire) && SDL2_AudioDevice!=0) {
        int remains=(int)mixer.work_in-(int)mixer.work_out;
        if(remains<0)remains+=(int)mixer.work_wrap;
        int16_t pcm[128*2];
        while(remains>0) {
            const int n=remains>128?128:remains;
            MIXER_CallBack(nullptr,reinterpret_cast<Uint8*>(pcm),n*MIXER_SSIZE);
            remains-=n;
        }
    }
#endif
}

static void SDLCALL MIXER_CallBack''')
    s=once(s,'        SDL_PauseAudioDevice(SDL2_AudioDevice, 0);',r'''#ifdef AWE64_VST3_RUNTIME
        if(!awe64_guest_clock_pcm.load(std::memory_order_acquire))
#endif
        SDL_PauseAudioDevice(SDL2_AudioDevice, 0);''')
    s=once(s,'        mixer.prebuffer_samples = ((unsigned int)ms * (unsigned int)mixer.freq) / 1000u;',r'''        mixer.prebuffer_samples = ((unsigned int)ms * (unsigned int)mixer.freq) / 1000u;
#ifdef AWE64_VST3_RUNTIME
        if(awe64_guest_clock_pcm.load(std::memory_order_acquire)) {
            mixer.prebuffer_samples=0;
            mixer.prebuffer_wait=false;
        }
#endif''')
    return s
MPU_BRIDGE = r'''
#ifdef AWE64_VST3_RUNTIME
// Host -> guest through the ORIGINAL MPU-401 UART FIFO at 330h/331h.
// The original, UNMODIFIED Creative DEMO.EXE polls those ports and calls
// Creative's genuine awe32NoteOn/Off/Controller/ProgramChange functions.
using Awe64PullMidi = unsigned int (__cdecl *)(void*,unsigned char*,unsigned int);
static std::atomic<void*> awe64_mpu_ctx{nullptr};
static std::atomic<Awe64PullMidi> awe64_mpu_pull{nullptr};
static std::atomic<bool> awe64_guest_midi_ready{false};
// Guest CPU thread only. Tags belong to actual FIFO entries, not host
// enqueue time. The last consumed byte opens the synchronous DEMO handler.
static unsigned char awe64_overlay_tags[32]{};
static uint64_t awe64_overlay_epoch=0,awe64_overlay_context=0;
uint64_t AWE64_OverlayMidiContext() noexcept { return awe64_overlay_context; }
extern bool AWE64_BootClockSettled() noexcept;
bool AWE64_RawGuestMidiReady() noexcept {
    return awe64_guest_midi_ready.load(std::memory_order_acquire);
}
extern "C" __declspec(dllexport) int __cdecl AWE64_IsGuestMidiReady() noexcept {
    return AWE64_RawGuestMidiReady()&&AWE64_BootClockSettled()?1:0;
}
extern "C" __declspec(dllexport) void __cdecl AWE64_HostRegisterMidi(
    void* p,Awe64PullMidi fn) noexcept {
    awe64_mpu_pull.store(nullptr,std::memory_order_release);
    awe64_mpu_ctx.store(p,std::memory_order_release);
    awe64_mpu_pull.store(fn,std::memory_order_release);
}
#endif
'''
def patch_mpu(s):
    if 'AWE64_HostRegisterMidi(' in s:raise ValueError('MPU already patched')
    s=once(s,'#include <assert.h>',
           '#include <assert.h>\n#ifdef AWE64_VST3_RUNTIME\n#include <atomic>\n#endif')
    s=once(s,'extern bool enable_slave_pic;',
           MPU_BRIDGE+'\nextern bool enable_slave_pic;')
    anchor='static void ClrQueue(void) {'
    pump='''#ifdef AWE64_VST3_RUNTIME
static void AWE64_PumpGuestMidi() {
    if(mpu.mode!=M_UART) {
        awe64_guest_midi_ready.store(false,std::memory_order_release);
        return;
    }
    // The untouched Creative DEMO consumes its UART ACK before SF2 load.
    // Only its subsequent status poll signals entry into the MIDI loop.
    // Do not let host MIDI contaminate the initialization ACK.
    if(!awe64_guest_midi_ready.load(std::memory_order_relaxed)) {
        if(mpu.queue_used!=0)return;
        awe64_guest_midi_ready.store(true,std::memory_order_release);
    }
    // Never consume host MIDI until the original playback clock is restored.
    if(!AWE64_BootClockSettled())return;
    auto pull=awe64_mpu_pull.load(std::memory_order_acquire);
    if(!pull)return;
    // The original UART FIFO holds 32 bytes. Queue complete messages only.
    for(unsigned n=0;n<8 && mpu.queue_used<=MPU401_QUEUE-3;++n) {
        unsigned char buf[11]{};
        const unsigned free_bytes=MPU401_QUEUE-mpu.queue_used;
        const unsigned capacity=free_bytes<11u?free_bytes:11u;
        unsigned len=pull(awe64_mpu_ctx.load(std::memory_order_acquire),buf,capacity);
        if(len==0)break;
        const unsigned type=buf[0]&0xf0u;
        if(len>capacity)continue;
        if(buf[0]==0xf0u) {
            // Complete documented 11-byte Creative effect SysEx only.
            if(len!=11u||buf[10]!=0xf7u)continue;
            bool valid=true;
            for(unsigned i=1;i<10u;++i)if(buf[i]>=0x80u)valid=false;
            if(!valid)continue;
        } else if(buf[0]<0x80u || buf[0]>=0xf0u ||
           len!=((type==0xc0u || type==0xd0u)?2u:3u))continue;
        unsigned kind=0;
        if(type==0x90u&&len==3)kind=buf[2]?1u:2u;
        if(type==0x80u&&len==3)kind=2u;
        if(type==0xb0u&&len==3&&(buf[1]==64||buf[1]==120||buf[1]==121||buf[1]==123))kind=2u;
        for(unsigned i=0;i<len;++i) {
            const Bitu before=mpu.queue_used;
            QueueByte(buf[i]);
            if(i+1==len && mpu.queue_used==before+1)
                awe64_overlay_tags[(mpu.queue_pos+mpu.queue_used-1)%MPU401_QUEUE]=static_cast<unsigned char>(kind);
        }
    }
}
#endif

'''
    s=once(s,anchor,pump+anchor)
    s=once(s,'mpu.queue[pos]=data;','mpu.queue[pos]=data;\n#ifdef AWE64_VST3_RUNTIME\n        awe64_overlay_tags[pos]=0;\n#endif')
    s=once(s,'ret=mpu.queue[mpu.queue_pos];','ret=mpu.queue[mpu.queue_pos];\n#ifdef AWE64_VST3_RUNTIME\n        const auto tag=awe64_overlay_tags[mpu.queue_pos];\n        awe64_overlay_tags[mpu.queue_pos]=0;\n        awe64_overlay_context=tag && mpu.mode==M_UART ? (++awe64_overlay_epoch<<2)|tag : 0;\n#endif')
    anchor='static Bitu MPU401_ReadStatus(Bitu port,Bitu iolen) {'
    s=once(s,anchor,anchor+'''
#ifdef AWE64_VST3_RUNTIME
    awe64_overlay_context=0; // previous synchronous DEMO handler returned
    AWE64_PumpGuestMidi();
#endif''')
    anchor='if (!MIDI_Available()) return;'
    s=once(s,anchor,'''#ifndef AWE64_VST3_RUNTIME
        if (!MIDI_Available()) return;
#else
        // The embedded DOSBox guest has a virtual UART even when the host
        // system has no physical MIDI device.
#endif''')
    return s

def patch_emu_header(s):
    if "int32_t *mod_attack_cache;" in s:
        raise ValueError("Already patched EMU8000 header")
    anchor = "typedef struct emu8k_t {\n    emu8k_voice_t voice[32];"
    return once(s, anchor, anchor + r'''
#ifdef AWE64_VST3_RUNTIME
    int32_t *mod_attack_cache;
#endif''')


def patch_emu_c_init(s):
    if 'awe64_release_init_memory(' in s:
        raise ValueError('Already patched EMU8000 C init')
    # A full-open unmodulated voice still bypasses exactly as upstream.
    # A bipolar filter LFO must not abruptly switch out the Chamberlin state
    # at every zero crossing. Keep its continuous, bounded cutoff path.
    s = once(s, "if (emu_voice->filterq_idx || emu_voice->ifatn_init_filter != 0xFF || emu_voice->filt_oct_curr < 0.0) {",
             "if (emu_voice->filterq_idx || emu_voice->ifatn_init_filter != 0xFF || emu_voice->filt_oct_curr < 0.0 || emu_voice->fmmod_lfo1_filt_mod != 0 || emu_voice->pefe_modenv_filter_height < 0) {")
    anchor = "/* onboard_ram in kilobytes */\nvoid\nemu8k_init"
    s = once(s, anchor, r'''#ifdef AWE64_VST3_RUNTIME
extern int AWE64_AuditEmuInitFailure(void);
static void awe64_release_init_memory(emu8k_t *e)
{
    free(e->rom);
    free(e->empty);
    free(e->ram);
    e->rom = NULL;
    e->empty = NULL;
    e->ram = NULL;
}
#endif
''' + anchor)
    # Keep remc2 and standalone ROM handling intact. The embedded DOSBox
    # integration owns an explicit file and requires an exact, checked read.
    anchor = r'''#ifndef EMU8K_ROM_READ
    fp = rom_fopen(EMU8K_ROM_PATH, "rb");
    if (!fp)
        fatal("AWE32.RAW not found\n");

#endif
    emu8k->rom = calloc(1024, 1024);
    /* AWE32Emu: also accept a card dump without the leading AWE-DUMP word
     * (1048574 bytes); the missing last word stays zero.
     * remc2: the image comes from rom_read (it may be stored packed), not rom_fopen
     * (EMU8K_ROM_READ, defined by its rom.h). */
#ifdef EMU8K_ROM_READ
    if (rom_read(emu8k->rom, 1048576) < 1048574)
        fatal("emu8k_init(): Error reading data\n");
#else
    if (fread(emu8k->rom, 1, 1048576, fp) < 1048574)
        fatal("emu8k_init(): Error reading data\n");
    fclose(fp);
#endif'''
    s = once(s, "#ifndef EMU8K_ROM_READ\n    FILE          *fp;\n#endif",
                "#if !defined(EMU8K_ROM_READ) && !defined(AWE64_VST3_RUNTIME)\n    FILE          *fp;\n#endif")
    s = once(s, anchor, r'''#ifdef AWE64_VST3_RUNTIME
    const int failure = AWE64_AuditEmuInitFailure();
    FILE *fp = failure == 1 ? NULL : rom_fopen(EMU8K_ROM_PATH, "rb");
    if (!fp)
        return;
    emu8k->rom = failure == 2 ? NULL : calloc(1024, 1024);
    if (!emu8k->rom) {
        fclose(fp);
        return;
    }
    const size_t count = fread(emu8k->rom, 1, failure == 3 ? 1024 : 1048576, fp);
    const int bad = ferror(fp);
    fclose(fp);
    if (bad || count != 1048576) {
        awe64_release_init_memory(emu8k);
        return;
    }
#else
''' + anchor + "\n#endif")
    s = once(s, "    emu8k->empty = calloc(2, BLOCK_SIZE_WORDS);", r'''#ifdef AWE64_VST3_RUNTIME
    emu8k->empty = failure == 4 ? NULL : calloc(2, BLOCK_SIZE_WORDS);
    if (!emu8k->empty) {
        awe64_release_init_memory(emu8k);
        return;
    }
#else
    emu8k->empty = calloc(2, BLOCK_SIZE_WORDS);
#endif''')
    s = once(s, "        emu8k->ram = calloc(1024, onboard_ram);", r'''#ifdef AWE64_VST3_RUNTIME
        emu8k->ram = failure == 5 ? NULL : calloc(1024, onboard_ram);
        if (!emu8k->ram) {
            awe64_release_init_memory(emu8k);
            return;
        }
#else
        emu8k->ram = calloc(1024, onboard_ram);
#endif''')

    # The upstream static pointer outlives the chip and has no free site.
    # Embedded chips prepare and own their optional cache, so neither the
    # first attack nor a failed cache allocation can allocate in render().
    anchor = r'''/* The values of emu8k_mod_attack_calc by the phase 0..1 << 21 (it clamps the
 * phase there), each computed at its first use and kept as value + 1 (0 = not
 * yet): the pow of every attack sample is the hot spot of the voice loop. The
 * table (8 MB) is allocated at the first use; without it the value is computed. */
static int32_t *emu8k_mod_attack_cache = NULL;

static inline int32_t
emu8k_mod_attack_value(int32_t phase)
{
    const int32_t index = (phase < 0) ? 0 : (phase > (1 << 21)) ? (1 << 21) : phase;
    if (!emu8k_mod_attack_cache) {
        emu8k_mod_attack_cache = (int32_t *) calloc((1 << 21) + 1, sizeof(int32_t));
        if (!emu8k_mod_attack_cache)
            return emu8k_mod_attack_calc(phase);
    }
    if (!emu8k_mod_attack_cache[index])
        emu8k_mod_attack_cache[index] = emu8k_mod_attack_calc(index) + 1;
    return emu8k_mod_attack_cache[index] - 1;
}'''
    s = once(s, anchor, r'''#ifndef AWE64_VST3_RUNTIME
static int32_t *emu8k_mod_attack_cache = NULL;
#endif

static inline int32_t
emu8k_mod_attack_value(emu8k_t *emu8k, int32_t phase)
{
#ifdef AWE64_VST3_RUNTIME
    int32_t *cache = emu8k->mod_attack_cache;
#else
    (void) emu8k;
    if (!emu8k_mod_attack_cache)
        emu8k_mod_attack_cache = (int32_t *) calloc((1 << 21) + 1, sizeof(int32_t));
    int32_t *cache = emu8k_mod_attack_cache;
#endif
    if (!cache)
        return emu8k_mod_attack_calc(phase);

    const int32_t index = (phase < 0) ? 0 : (phase > (1 << 21)) ? (1 << 21) : phase;
    if (!cache[index])
        cache[index] = emu8k_mod_attack_calc(index) + 1;
    return cache[index] - 1;
}''')
    s = once(s, "emu8k_mod_attack_value(modenv->value_amp_hz)",
                "emu8k_mod_attack_value(emu8k, modenv->value_amp_hz)")
    s = once(s, "emu8k_mod_attack_value(mod_env->value_amp_hz)",
                "emu8k_mod_attack_value(emu8k, mod_env->value_amp_hz)")
    anchor = "    emu8k->hwcf3 = 0x00;\n}"
    s = once(s, anchor, r'''    emu8k->hwcf3 = 0x00;
#ifdef AWE64_VST3_RUNTIME
    emu8k->mod_attack_cache = calloc((1 << 21) + 1, sizeof(*emu8k->mod_attack_cache));
#endif
}''')
    anchor = "emu8k_close(emu8k_t *emu8k)\n{"
    s = once(s, anchor, anchor + r'''
#ifdef AWE64_VST3_RUNTIME
    free(emu8k->mod_attack_cache);
    emu8k->mod_attack_cache = NULL;
#endif''')
    return patch_emu_idle_fastpath(s)


def patch_emu_idle_fastpath(s):
    # Only skip a proven fixed point. No oscillator, envelope, DMA, or
    # volume ramp activity. Reproduce the final filter and voice register
    # updates; never skip the global reverb/chorus/EQ or timing.
    anchor = "        for (pos = emu8k->pos; pos < wavetable_pos_global; pos++) {\n            int32_t dat;"
    return once(s, anchor, r'''#if defined(AWE64_VST3_RUNTIME) && !defined(AWE64_DISABLE_IDLE_FASTPATH)
        if (!emu_voice->env_engine_on &&
            !emu_voice->cvcf_curr_volume && !emu_voice->vtft_vol_target &&
            !emu_voice->volumeslide.last &&
            !emu_voice->cpf_curr_pitch && !emu_voice->ptrx_pit_target &&
            !CCCA_DMA_ACTIVE(emu_voice->ccca) &&
            (emu_voice->addr.addr < emu_voice->loop_end.addr ||
             (emu_voice->loop_end.int_address == emu_voice->loop_start.int_address &&
              (emu_voice->addr.int_address & EMU8K_MEM_ADDRESS_MASK) == emu_voice->addr.int_address))) {
            emu_voice->cvcf_curr_filt_ctoff = emu_voice->vtft_filter_target;
            emu_voice->filt_oct_curr = emu_voice->filt_oct_target;
        } else
#endif
''' + anchor)


def patch_main(s):
    a='int main(int argc, char* argv[]) SDL_MAIN_NOEXCEPT {'
    if s.count(a)!=1 or 'AWE64_StartGuest(' in s:
        raise ValueError('Unknown or already patched DOSBox main')
    event='void GFX_Events() {'
    injected='''
#ifdef AWE64_VST3_RUNTIME
#include <atomic>
static std::atomic<bool> awe64_guest_stop{false};
// GFX_Events is also called during initialization and teardown. Throwing
// there skips the original main() cleanup. Only the original run-machine
// try/catch is an established safe cancellation boundary.
static thread_local bool awe64_guest_can_stop=false;
static thread_local bool awe64_audit_sdl_init_failure=false;
static thread_local int awe64_audit_emu_init_failure=0;
static thread_local bool awe64_emu_init_failed=false;
extern "C" int AWE64_AuditEmuInitFailure() noexcept {return awe64_audit_emu_init_failure;}
void AWE64_ReportEmuInitFailure() noexcept {
    awe64_emu_init_failed=true;
    // The existing run-machine cancellation boundary performs normal
    // shutdown after the original VM initialization has completed.
    awe64_guest_stop.store(true,std::memory_order_release);
    fputs("AWE64_EMBEDDED_EMU_INIT_FAILED\\n",stderr);
    fflush(stderr);
}
struct AWE64GuestRunScope {
    AWE64GuestRunScope() noexcept { awe64_guest_can_stop=true; }
    ~AWE64GuestRunScope() { awe64_guest_can_stop=false; }
};
// Never exit() the DAW process. The emulator thread observes this flag,
// throws DOSBox-X's existing shutdown signal and releases its own state.
extern "C" __declspec(dllexport) void __cdecl AWE64_RequestStop() noexcept {
    awe64_guest_stop.store(true,std::memory_order_release);
}
#endif
'''
    # The only visible UI is the approved P165 VST3 editor. Do not display
    # an additional DOSBox-X emulation window inside the DAW.
    # This is ONLY applied to the private runtime DLL working copy.
    visible_flag='| SDL_WINDOW_SHOWN | (SDL2_resize_enable ? SDL_WINDOW_RESIZABLE : 0)'
    s=once(s,visible_flag,
           '| SDL_WINDOW_HIDDEN | (SDL2_resize_enable ? SDL_WINDOW_RESIZABLE : 0)')
    s=once(s,event,injected+'\n'+event+'''
#ifdef AWE64_VST3_RUNTIME
    if(awe64_guest_can_stop && awe64_guest_stop.load(std::memory_order_acquire))throw(0);
#endif''')
    # Standalone DOSBox owns these process-level facilities. An embedded
    # instrument must not register a process console shutdown handler
    # (which raises SIGTERM), or detect physical game controllers through
    # SDL's shared Win32 notification-window class "Message".
    # Keep the original standalone paths; don't change guest hardware/DSP.
    s=once(s,'        SetConsoleCtrlHandler((PHANDLER_ROUTINE) ConsoleEventHandler,TRUE);',r'''#ifndef AWE64_VST3_RUNTIME
        SetConsoleCtrlHandler((PHANDLER_ROUTINE) ConsoleEventHandler,TRUE);
#endif''')
    s=once(s,'        if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) >= 0) {',r'''#ifdef AWE64_VST3_RUNTIME
        sdl.num_joysticks = 0;
#else
        if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) >= 0) {''')
    s=once(s,"            LOG(LOG_GUI,LOG_WARN)(\"Failed to init joystick support\");\n            sdl.num_joysticks = 0;\n        }",r'''            LOG(LOG_GUI,LOG_WARN)("Failed to init joystick support");
            sdl.num_joysticks = 0;
        }
#endif''')
    # The embedded SDL copy now selects dummy audio/video directly.
    # Do not run the standalone environment-dependent driver-selection
    # branch, which otherwise sets using_windib despite dummy video.
    s=once(s,"        std::string videodriver = static_cast<Section_prop *>(control->GetSection(\"sdl\"))->Get_string(\"videodriver\");",r'''#ifdef AWE64_VST3_RUNTIME
        std::string videodriver="dummy";
        sdl.using_windib=false;
        sdl.init_ignore=true;
#else
        std::string videodriver = static_cast<Section_prop *>(control->GetSection("sdl"))->Get_string("videodriver");''')
    s=once(s,"            sdl.init_ignore = true;\n        }\n    {\n        Section_prop *section = static_cast<Section_prop *>(control->GetSection(\"dosbox\"));",r'''            sdl.init_ignore = true;
        }
#endif
    {
        Section_prop *section = static_cast<Section_prop *>(control->GetSection("dosbox"));''')
    s=once(s,"        if (sdl_videodrv != NULL && !strcmp(sdl_videodrv,\"windows\")) sdl.using_windib = true;",r'''#ifndef AWE64_VST3_RUNTIME
        if (sdl_videodrv != NULL && !strcmp(sdl_videodrv,"windows")) sdl.using_windib = true;
#endif''')
    # Standalone desktop/process policies are not owned by an embedded instrument.
    s=once(s,"static void SetPriority(PRIORITY_LEVELS level) {","static void SetPriority(PRIORITY_LEVELS level) {\n#ifdef AWE64_VST3_RUNTIME\n    (void)level;return; // process scheduling belongs to the DAW\n#endif")
    s=once(s,"void Windows_DPI_Awareness_Init() {","void Windows_DPI_Awareness_Init() {\n#ifdef AWE64_VST3_RUNTIME\n    return; // the DAW owns process DPI awareness\n#endif")
    s=once(s,"void sticky_keys(bool restore){","void sticky_keys(bool restore){\n#ifdef AWE64_VST3_RUNTIME\n    (void)restore;return; // never change user accessibility settings\n#endif")
    s=once(s,"void DOSBox_ShowConsole() {","void DOSBox_ShowConsole() {\n#ifdef AWE64_VST3_RUNTIME\n    return; // never redirect DAW standard streams or allocate its console\n#endif")
    s=once(s,'        if (!enableime&&!tonoime) ImmDisableIME((DWORD)(-1));',
           '#ifndef AWE64_VST3_RUNTIME\n        if (!enableime&&!tonoime) ImmDisableIME((DWORD)(-1));\n#endif')
    # The pinned fork loads/creates host configuration before checking
    # -noconfig (which concerns guest CONFIG.SYS). Skip both complete
    # standalone discovery/load phases; retain explicit -set handling.
    s=once(s,"    configfile = \"\";\n    exepath = GetDOSBoxXPath();\n    std::string config_path = Cross::GetPlatformConfigDir();","    configfile = \"\";\n#ifdef AWE64_VST3_RUNTIME\n    // Upstream -noconfig is not a host configuration isolation switch.\n    // Use compiled defaults plus the validated explicit -set overrides.\n    control->opt_defaultconf=true;\n    control->opt_promptfolder=0;\n    usecfgdir=false;\n#else\n    exepath = GetDOSBoxXPath();\n    std::string config_path = Cross::GetPlatformConfigDir();")
    s=once(s,"    /* -- Parse configuration files */\n    {\n\n#if defined(WIN32) && !defined(C_SDL2) && !defined(HX_DOS) && !defined(_WIN32_WINDOWS)","#endif // standalone config discovery, folder prompts and chdir\n    /* -- Parse configuration files */\n    {\n#ifndef AWE64_VST3_RUNTIME\n\n#if defined(WIN32) && !defined(C_SDL2) && !defined(HX_DOS) && !defined(_WIN32_WINDOWS)")
    s=once(s,"\t\tMSG_Add(\"PROGRAM_CONFIG_PROPERTY_ERROR\",\"No such section or property.\\n\");","#endif // standalone config load/save and migration\n\t\tMSG_Add(\"PROGRAM_CONFIG_PROPERTY_ERROR\",\"No such section or property.\\n\");")
    s=once(s,"#if (ENVIRON_LINKED)\n        /* -- parse environment block (why?) */\n        control->ParseEnv(environ);\n#endif","#if (ENVIRON_LINKED) && !defined(AWE64_VST3_RUNTIME)\n        /* -- parse environment block (why?) */\n        control->ParseEnv(environ);\n#endif")
    # Exact early SDL initialization boundary, before GUI/VM/device startup.
    # Do not intercept arbitrary fatal errors on unknown stacks.
    s=once(s,"        /* -- SDL init */\n        if (SDL_Init(SDL_INIT_AUDIO|SDL_INIT_VIDEO|SDL_INIT_TIMER|SDL_INIT_NOPARACHUTE) >= 0)\n            sdl.inited = true;\n        else\n            E_Exit(\"Can't init SDL %s\",SDL_GetError());",r'''        /* -- SDL init */
#ifdef AWE64_VST3_RUNTIME
        int awe64_sdl_init=SDL_Init(SDL_INIT_AUDIO|SDL_INIT_VIDEO|SDL_INIT_TIMER|SDL_INIT_NOPARACHUTE);
        // Explicit embedded diagnostic, removed from argv before main.
        // Never enable upstream -test (it hijacks the host console).
        if(awe64_sdl_init>=0 && awe64_audit_sdl_init_failure)
            awe64_sdl_init=SDL_SetError("125A diagnostic SDL init failure");
        if(awe64_sdl_init<0) {
            fprintf(stderr,"AWE64_EMBEDDED_SDL_INIT_FAILED: %s\n",SDL_GetError());
            fflush(stderr);
#if defined(C_HAVE_DUKTAPE)
            if(js_heap){duk_destroy_heap(js_heap);js_heap=NULL;}
#endif
            LOG::Exit();
            SDL_Quit();
            sdl.inited=false;
            fputs("AWE64_EMBEDDED_SDL_CLEANUP_RETURN\n",stderr);
            fflush(stderr);
            return -12566;
        }
        sdl.inited=true;
#else
        if (SDL_Init(SDL_INIT_AUDIO|SDL_INIT_VIDEO|SDL_INIT_TIMER|SDL_INIT_NOPARACHUTE) >= 0)
            sdl.inited = true;
        else
            E_Exit("Can't init SDL %s",SDL_GetError());
#endif''')
    s=once(s,"    CommandLine com_line(argc,argv);\n    Config myconf(&com_line);",r'''#if defined(AWE64_VST3_RUNTIME) && defined(WIN32) && !defined(HX_DOS)
    struct AWE64ComScope {
        HRESULT hr=E_FAIL;
        ~AWE64ComScope(){if(SUCCEEDED(hr))CoUninitialize();}
    } awe64_com;
#endif
    CommandLine com_line(argc,argv);
    Config myconf(&com_line);''')
    s=once(s,"#if defined(WIN32) && !defined(HX_DOS)\n    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);\n#endif",r'''#if defined(WIN32) && !defined(HX_DOS)
#ifdef AWE64_VST3_RUNTIME
    awe64_com.hr=CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
#else
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
#endif
#endif''')
    # Defer even a stop requested BEFORE main() until original init is
    # complete and the existing kill-switch handler can perform cleanup.
    run='            DOSBOX_RunMachine();\n        } catch (int x) {'
    s=once(s,run,'''
#ifdef AWE64_VST3_RUNTIME
            AWE64GuestRunScope awe64_run_scope;
            if(awe64_guest_stop.load(std::memory_order_acquire))throw(0);
#endif
'''+run)
    return s+'''
#ifdef AWE64_VST3_RUNTIME
#include <cstring>
#include <cstdio>
// Embedded callers have a deliberately small, explicit command-line contract.
// Fail before DOSBox initializes devices if an AWE ROM is missing or malformed.
// Do not enter the standalone fallback/ROM-download or temporary-empty-ROM path.
struct AWE64RomEntryGuard {
    HANDLE file=INVALID_HANDLE_VALUE;
    ~AWE64RomEntryGuard(){if(file!=INVALID_HANDLE_VALUE)CloseHandle(file);}
    bool open(const char* path) {
        if(!path||!*path)return false;
        file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                         FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        LARGE_INTEGER size{};
        return GetFileType(file)==FILE_TYPE_DISK&&GetFileSizeEx(file,&size)&&size.QuadPart==1048576;
    }
};
// Embedded entry accepts only options actually used by the product and its
// documented direct-DLL diagnostics. Standalone config/editor/reset options
// can call exit() or launch external programs before guest initialization.
static int AWE64_EmuAuditMode(const char* arg) noexcept {
    const char* names[]={"-awe64-audit-emu-open","-awe64-audit-emu-rom",
                         "-awe64-audit-emu-read","-awe64-audit-emu-empty",
                         "-awe64-audit-emu-ram","-awe64-audit-emu-chip"};
    for(int i=0;i<6;++i)if(std::strcmp(arg,names[i])==0)return i+1;
    return 0;
}
static bool AWE64_ValidateEmbeddedArgs(int argc,char** argv) noexcept {
    if(argc<1||argc>128||!argv||!argv[0])return false;
    bool noConfig=false;
    for(int i=1;i<argc;++i){
        const char* arg=argv[i];
        if(!arg)return false;
        if(std::strcmp(arg,"-noconfig")==0){noConfig=true;continue;}
        if(std::strcmp(arg,"-awe64-audit-sdl-init")==0||AWE64_EmuAuditMode(arg)||
           std::strcmp(arg,"-awe64-boot-boost")==0)continue;
        if(std::strcmp(arg,"-nogui")==0||std::strcmp(arg,"-nomenu")==0||
           std::strcmp(arg,"-noconsole")==0||std::strcmp(arg,"-silent")==0||
           std::strcmp(arg,"-test")==0)continue;
        const bool setting=std::strcmp(arg,"-set")==0;
        if(!setting&&std::strcmp(arg,"-c")!=0)return false;
        if(++i>=argc||!argv[i]||!*argv[i]||argv[i][0]=='-')return false;
        if(!setting)continue; // DOS command, not a host command-line option
        const char* value=argv[i];
        constexpr char romPrefix[]="sblaster awe32rom=";
        if(std::strncmp(value,romPrefix,sizeof(romPrefix)-1)==0)continue;
        if(std::strcmp(value,"sblaster sbtype=sbawe")==0||
           std::strcmp(value,"sblaster sbtype=sb16")==0||
           std::strcmp(value,"sblaster awe32ram=28672")==0||
           std::strcmp(value,"midi mpu401=intelligent")==0||
           std::strcmp(value,"mixer rate=44100")==0||
           // Exact synth-only option; no arbitrary mixer/config access.
           std::strcmp(value,"dc bias correction=false")==0||
           std::strcmp(value,"speaker pcspeaker=false")==0||
           std::strcmp(value,"sblaster oplmode=none")==0||
           std::strcmp(value,"sdl waitonerror=false")==0)continue;
        return false;
    }
    return noConfig;
}
static bool AWE64_ValidateExplicitRom(int argc,char** argv,AWE64RomEntryGuard& guard) {
    if(argc<1||!argv||!argv[0])return false;
    const char* rom=nullptr;
    bool awe=false;
    for(int i=1;i<argc;++i){
        if(!argv[i])return false;
        if(std::strcmp(argv[i],"-set")!=0)continue;
        if(++i>=argc||!argv[i])return false;
        constexpr char prefix[]="sblaster awe32rom=";
        if(std::strncmp(argv[i],prefix,sizeof(prefix)-1)==0){
            if(rom)return false; // ambiguous duplicate path
            rom=argv[i]+sizeof(prefix)-1;
        }else if(std::strcmp(argv[i],"sblaster sbtype=sbawe")==0)awe=true;
    }
    if(rom)return guard.open(rom);
    return !awe;
}
// Must be invoked on a dedicated host-owned worker, inside the VST3 process.
extern void AWE64_SetBootClockPending(bool enabled) noexcept;
extern "C" __declspec(dllexport) int __cdecl AWE64_StartGuest(
    int argc,char** argv) {
    if(!AWE64_ValidateEmbeddedArgs(argc,argv)){
        std::fputs("AWE64_EMBEDDED_ARG_PREFLIGHT_REJECTED\\n",stderr);
        std::fflush(stderr);
        return -12565;
    }
    AWE64RomEntryGuard rom;
    if(!AWE64_ValidateExplicitRom(argc,argv,rom)){
        std::fputs("AWE64_EMBEDDED_ROM_PREFLIGHT_REJECTED\\n",stderr);
        std::fflush(stderr);
        return -12564;
    }
    // Never reset a stop request here: the VST3 host can deactivate before
    // the worker has entered this call. A late reset would cause join() hang.
    // The DLL is loaded afresh for each activation, so the flag starts false.
    // Strip our diagnostic option, only at top-level (never inside -c/-set).
    // No CRT getenv, no process console, no changes to upstream arguments.
    char* forwarded[129]{};
    int count=0;
    bool inject=false;
    bool boost=false,boostCommand=false;
    int emuInject=0;
    forwarded[count++]=argv[0];
    for(int i=1;i<argc;++i){
        if(std::strcmp(argv[i],"-awe64-audit-sdl-init")==0){inject=true;continue;}
        if(std::strcmp(argv[i],"-awe64-boot-boost")==0){boost=true;continue;}
        if(const int mode=AWE64_EmuAuditMode(argv[i])){emuInject=mode;continue;}
        forwarded[count++]=argv[i];
        if(std::strcmp(argv[i],"-c")==0||std::strcmp(argv[i],"-set")==0){
            if(std::strcmp(argv[i],"-c")==0&&std::strcmp(argv[i+1],"config -set \\"cpu cycles=fixed 24000\\"")==0)
                boostCommand=true;
            forwarded[count++]=argv[++i];
        }
    }
    struct AWE64AuditScope {
        AWE64AuditScope(bool enabled,int emu){awe64_audit_sdl_init_failure=enabled;awe64_audit_emu_init_failure=emu;}
        ~AWE64AuditScope(){awe64_audit_sdl_init_failure=false;awe64_audit_emu_init_failure=0;}
    } audit(inject,emuInject);
    if(boost&&!boostCommand)return -12565;
    AWE64_SetBootClockPending(boost);
    const int result=main(count,forwarded);
    control=nullptr; // Config stack object has already been destroyed
    if(awe64_emu_init_failed){
        std::fputs("AWE64_EMBEDDED_EMU_CLEANUP_RETURN\\n",stderr);
        std::fflush(stderr);return -12567;
    }
    return result;
}
#endif
'''
def patch_sdl2_static(s):
    # The pinned fork statically links SDL2 from vs/sdl2/VisualC/SDL.
    # However vs/sdl2/src/SDL.c still compiles its own Windows
    # _DllMainCRTStartup when SDL_STATIC_LIB is undefined, which clashes
    # with the embedded DLL's proper CRT startup. Disable only SDL's
    # duplicate entrypoint in this CI working copy; SDL callback/DSP stay.
    if '#define SDL_STATIC_LIB 1' in s:
        raise ValueError('SDL2 static CRT entry already patched')
    anchor='#if (!defined(HAVE_LIBC) || defined(__WATCOMC__)) && !defined(SDL_STATIC_LIB)'
    if s.count(anchor)!=1:
        raise ValueError('SDL2 startup anchor missing/duplicated')
    s=once(s,anchor,
         '#define SDL_STATIC_LIB 1 /* 125A embedded DLL: SDL2 is a static library */\n'
         +anchor)
    # The already-tested dummy video backend is mandatory for this private
    # embedded SDL copy. Avoid shared Win32 window classes (SDL_app) and
    # dependence on the host's SDL_VIDEODRIVER environment variable.
    # SDL_nullvideo.c DUMMY_Available() requires this hint even when
    # SDL_VideoInit receives an explicit driver name. Set it in this
    # static SDL copy, never in the host process environment.
    s=once(s,'if (SDL_VideoInit(NULL) < 0) {',
                  'SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "dummy", SDL_HINT_OVERRIDE);\n'
                  '            if (SDL_VideoInit("dummy") < 0) {')
    # Match the successful dual-DLL test from the first SDL init, not
    # merely when the emulated mixer later reinitializes its audio.
    return once(s,'if (SDL_AudioInit(NULL) < 0) {',
                  'if (SDL_AudioInit("dummy") < 0) {')

def patch_direct3d(s):
    # The dummy SDL window has no native HWND. The standalone Direct3D
    # init checks getenv rather than the active SDL driver, restarts video
    # and invalidates the existing dummy window. Use the exact software
    # surface fallback immediately in the embedded runtime.
    anchor='void d3d_init(void)\n{'
    return once(s,anchor,anchor+'''
#ifdef AWE64_VST3_RUNTIME
    OUTPUT_SURFACE_Select();
    return;
#endif
''')

def patch_project(s):
    cond="'$(Configuration)|$(Platform)'=='Release SDL2|x64'"
    pre='  <PropertyGroup Condition="'+cond+'" Label="Configuration">\n'
    s=once(s,pre+'    <ConfigurationType>Application</ConfigurationType>',
           pre+'    <ConfigurationType>DynamicLibrary</ConfigurationType>')
    pre='  <PropertyGroup Condition="'+cond+'">\n'
    s=once(s,pre+'    <OutDir>',
           pre+'    <TargetName>AWE64DOSBoxRuntime</TargetName>\n    <OutDir>')
    marker='  <ItemDefinitionGroup Condition="'+cond+'">'
    if s.count(marker)!=1: raise ValueError('Release x64 build block missing')
    left,right=s.split(marker,1)
    group,tail=right.split('  </ItemDefinitionGroup>',1)
    group,count=re.subn(r'<PreprocessorDefinitions>([^<]+)</PreprocessorDefinitions>',
                       lambda m:m.group(0).replace('<PreprocessorDefinitions>',
                        '<PreprocessorDefinitions>AWE64_VST3_RUNTIME;'),group,count=1)
    if count!=1: raise ValueError('Compiler macro block missing')
    # Classic Release|x64 builds SDL1: no hidden window and no SDL2
    # dummy audio. The internal VST3 runtime MUST use Release SDL2|x64.
    if 'C_SDL2' not in group:raise ValueError('SDL2 build configuration missing')
    # Original Release SDL2|x64 project was authored for an executable.
    # When converted to an embedded DLL, VS linker omits the usual CRT
    # startup-library linkage and yields hundreds of unresolved UCRT/VCRUNTIME
    # imports. Explicitly name the STATIC CRT family in this DLL-only target.
    link_pattern=r'(<AdditionalDependencies>)([^<]+)(</AdditionalDependencies>)'
    def complete_static_crt(m):
        return (m.group(1)+'libvcruntime.lib;libucrt.lib;libcmt.lib;'
                +m.group(2)+m.group(3))
    group,n_crt=re.subn(link_pattern,complete_static_crt,group,count=1)
    if n_crt!=1:raise ValueError('Release SDL2 x64 linker dependencies missing')

    return left+marker+group+'  </ItemDefinitionGroup>'+tail


# Audit A01: opt-in host-demand pacing. Legacy reference and synthetic
# fixtures keep their original wall-clock behaviour. Never change SDL or
# EMU8000 synthesis for this scheduling adjustment.
_original_patch_mixer = patch_mixer
_original_patch_mpu = patch_mpu

def patch_mixer(s):
    s = _original_patch_mixer(s)
    anchor = 'static std::atomic<bool> awe64_guest_clock_pcm{false};'
    s = once(s, anchor, anchor + r"""
static std::atomic<bool> awe64_guest_clock_fault{false};
extern bool AWE64_HostDemandEnabled() noexcept;
bool AWE64_GuestClockEnabled() noexcept {
    return awe64_guest_clock_pcm.load(std::memory_order_acquire) && AWE64_HostDemandEnabled();
}
extern "C" __declspec(dllexport) int __cdecl AWE64_GuestClockFault() noexcept {
    return awe64_guest_clock_fault.load(std::memory_order_acquire)?1:0;
}
""")
    # In the synchronous guest mixer, only count real frames. The standalone
    # callback's backlog drop and last-DAC padding are not a clock source.
    anchor = '    if ((unsigned long)remains >= (mixer.blocksize*2UL)) {'
    s = once(s, anchor, r"""#ifdef AWE64_VST3_RUNTIME
    if(!AWE64_GuestClockEnabled())
#endif
""" + anchor)
    anchor = '    if (need > 0)\n        mixer.prebuffer_wait = true;'
    s = once(s, anchor, r"""#ifdef AWE64_VST3_RUNTIME
    const auto actualFrames=static_cast<unsigned int>(len/MIXER_SSIZE-need);
    if(AWE64_GuestClockEnabled() && need!=0)
        awe64_guest_clock_fault.store(true,std::memory_order_release);
#endif
"""+anchor)
    anchor = '        if(fn)fn(awe64_pcm_context.load(std::memory_order_acquire),\n                 reinterpret_cast<const int16_t*>(stream),\n                 static_cast<unsigned int>(len/MIXER_SSIZE));'
    s = once(s, anchor, r"""        const auto frames=AWE64_GuestClockEnabled()?actualFrames:static_cast<unsigned int>(len/MIXER_SSIZE);
        if(fn&&frames)fn(awe64_pcm_context.load(std::memory_order_acquire),
                 reinterpret_cast<const int16_t*>(stream),frames);""")
    anchor = '        int remains=(int)mixer.work_in-(int)mixer.work_out;\n        if(remains<0)remains+=(int)mixer.work_wrap;\n        int16_t pcm[128*2];\n        while(remains>0) {\n            const int n=remains>128?128:remains;\n            MIXER_CallBack(nullptr,reinterpret_cast<Uint8*>(pcm),n*MIXER_SSIZE);\n            remains-=n;\n        }'
    s = once(s, anchor, r"""        const auto available=[]() noexcept {
            int count=(int)mixer.work_in-(int)mixer.work_out;
            if(count<0)count+=(int)mixer.work_wrap;
            return count;
        };
        int remains=available();
        int16_t pcm[128*2];
        if(!AWE64_GuestClockEnabled()) {
            while(remains>0) {
                const int n=remains>128?128:remains;
                MIXER_CallBack(nullptr,reinterpret_cast<Uint8*>(pcm),n*MIXER_SSIZE);
                remains-=n;
            }
        } else {
        // Verify actual work-pointer progress, not requested sample count.
        // If the invariant fails, do not generate more padding or loop.
        while(remains>0 && !awe64_guest_clock_fault.load(std::memory_order_acquire)) {
            const int n=remains>128?128:remains;
            MIXER_CallBack(nullptr,reinterpret_cast<Uint8*>(pcm),n*MIXER_SSIZE);
            const int after=available();
            if(after!=remains-n) {
                awe64_guest_clock_fault.store(true,std::memory_order_release);
                break;
            }
            remains=after;
        }
        }""")
    return s

def patch_mpu(s):
    s = _original_patch_mpu(s)
    anchor = 'static unsigned char awe64_overlay_tags[32]{};'
    s = once(s, anchor, 'extern bool AWE64_HostDemandEnabled() noexcept;\n'+anchor)
    anchor = '    for(unsigned n=0;n<8 && mpu.queue_used<=MPU401_QUEUE-3;++n) {'
    s = once(s, anchor, r"""    // A control callback can update register overlays without emitting bytes.
    // Only pull at an empty UART after the previous original MIDI handler.
    // This applies to the asynchronous as well as the demand-clock path.
    if(mpu.queue_used!=0)return;
    for(unsigned n=0;n<1u && mpu.queue_used<=MPU401_QUEUE-3;++n) {""")
    return s

def patch_dosbox_clock(s):
    anchor = 'static Bitu Normal_Loop(void) {'
    s = once(s, anchor, r"""#ifdef AWE64_VST3_RUNTIME
#include <atomic>
using Awe64TickDecision = int (__cdecl *)(void*);
static std::atomic<void*> awe64_clock_ctx{nullptr};
static std::atomic<Awe64TickDecision> awe64_clock_decision{nullptr};
static std::atomic<bool> awe64_boot_clock_pending{false};
extern bool AWE64_RawGuestMidiReady() noexcept;
void AWE64_SetBootClockPending(bool enabled) noexcept {
    awe64_boot_clock_pending.store(enabled,std::memory_order_release);
}
bool AWE64_BootClockSettled() noexcept {
    return !awe64_boot_clock_pending.load(std::memory_order_acquire);
}
// Only on the guest CPU thread, between virtual milliseconds after
// PIC_RunQueue exhausted the previous cycle budget. No host-thread
// mutation of DOSBox CPU state and no change to EMU8000 sample processing.
static void AWE64_RestoreBootClock() noexcept {
    if(!awe64_boot_clock_pending.load(std::memory_order_relaxed)||!AWE64_RawGuestMidiReady())return;
    const auto previous=CPU_CycleMax;
    RDTSC_rebase();
    if(previous==24000)CPU_CycleLeft/=8;
    CPU_CycleMax=3000;
    CPU_OldCycleMax=3000;
    CPU_CyclesSet=3000;
    CPU_CycleAutoAdjust=false;
    CPU_AutoDetermineMode|=CPU_AUTODETERMINE_CYCLES;
    awe64_boot_clock_pending.store(false,std::memory_order_release);
    std::fprintf(stderr,"AWE64_BOOT_CLOCK_RESTORED from=%lld to=3000\n",static_cast<long long>(previous));
}
extern "C" __declspec(dllexport) void __cdecl AWE64_HostRegisterClock(void* ctx,Awe64TickDecision fn) noexcept {
    awe64_clock_decision.store(nullptr,std::memory_order_release);
    awe64_clock_ctx.store(ctx,std::memory_order_release);
    awe64_clock_decision.store(fn,std::memory_order_release);
}
bool AWE64_HostDemandEnabled() noexcept {
    return awe64_clock_decision.load(std::memory_order_acquire)!=nullptr;
}
static int AWE64_HostTickDecision() noexcept {
    auto fn=awe64_clock_decision.load(std::memory_order_acquire);
    return fn?fn(awe64_clock_ctx.load(std::memory_order_acquire)):0;
}
#endif
""" + anchor)
    anchor = '                GFX_Events();\n                if (DOSBox_Paused() == false && ticksRemain > 0) {'
    s = once(s, anchor, r"""                GFX_Events();
#ifdef AWE64_VST3_RUNTIME
                // At the original safe tick boundary, after the original
                // cooperative stop check. Boot/direct reference returns 0.
                AWE64_RestoreBootClock();
                const int hostTick=AWE64_HostTickDecision();
                if(hostTick!=0) {
                    if(hostTick==1 && !DOSBox_Paused())TIMER_AddTick();
                    else {SDL_Delay(1);return 0;}
                    continue;
                }
#endif
                if (DOSBox_Paused() == false && ticksRemain > 0) {""")
    return s

PATCHES={
    'src/dosbox.cpp':patch_dosbox_clock,
    'src/hardware/emu8000.cpp':patch_emu,
    'src/hardware/emu8k/snd_emu8k.c':patch_emu_c_init,
    'src/hardware/emu8k/include/86box/snd_emu8k.h':patch_emu_header,
    'src/hardware/mixer.cpp':patch_mixer,
    'src/hardware/mpu401.cpp':patch_mpu,
    'src/gui/sdlmain.cpp':patch_main,
    'src/output/output_direct3d.cpp':patch_direct3d,
    'vs/dosbox-x.vcxproj':patch_project,
    'vs/sdl2/src/SDL.c':patch_sdl2_static
}
def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('source',type=Path)
    root=parser.parse_args().source.resolve()
    writes={}
    for filename,fn in PATCHES.items():
        path=root/filename
        raw=path.read_bytes()
        bom=b'\xef\xbb\xbf' if raw.startswith(b'\xef\xbb\xbf') else b''
        end='\r\n' if b'\r\n' in raw else '\n'
        original=raw[len(bom):].decode('utf-8').replace('\r\n','\n')
        changed=fn(original)
        if changed==original:raise ValueError('No change: '+filename)
        writes[path]=bom+changed.replace('\n',end).encode('utf-8')
    # Validate ALL anchors before changing ANY checkout file.
    for path,data in writes.items():
        path.write_bytes(data)
        print('Patched '+str(path.relative_to(root)))
    print('DOSBox-X runtime source patch applied; no guest audio proof')
if __name__=='__main__':main()
