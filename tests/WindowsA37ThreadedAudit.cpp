// Native, black-box GUI and PCM regression for the exact shipped Windows module.
// Reuse the established SDK host helpers, never include plugin implementation.
#define main unused_legacy_probe_main
#include "WindowsVst3HostPcmSmoke.cpp"
#undef main
#include <mmsystem.h>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#ifndef AWE64_A37_BLOCK
#define AWE64_A37_BLOCK 512
#endif
static constexpr unsigned auditBlock=AWE64_A37_BLOCK;
static_assert(auditBlock==64||auditBlock==512);
static constexpr unsigned auditScale=512/auditBlock;

struct Bmp {
    std::vector<std::uint8_t> b;
    unsigned w=0,h=0,offset=0;
    explicit Bmp(const std::filesystem::path& path):b(probeRead(path)){
        if(b.size()<54||b[0]!='B'||b[1]!='M'||probe32(b,28)!=32)return;
        w=probe32(b,18);h=0u-probe32(b,22);offset=probe32(b,10);
        if(!w||!h||w>4000||h>4000||offset>b.size()||
           std::uint64_t(w)*h*4u>b.size()-offset)w=h=0;
    }
    unsigned at(int x,int y,unsigned ch) const {
        return b[offset+4u*(unsigned(y)*w+unsigned(x))+ch];
    }
    unsigned sample(int x,int y,unsigned ch) const {
        return at(int((x+.5)*w/1000.),int((y+.5)*h/708.),ch);
    }
};
static std::pair<double,double> region(const Bmp& a,const Bmp& b,
        int x0,int y0,int x1,int y1){
    double before=0,after=0,difference=0;
    unsigned count=0;
    for(int y=y0;y<y1;y+=2)for(int x=x0;x<x1;x+=2)for(unsigned c=0;c<3;++c){
        const auto p=a.sample(x,y,c),q=b.sample(x,y,c);
        before+=p;after+=q;difference+=std::abs(int(p)-int(q));++count;
    }
    return {after/std::max(1.,before),difference/count};
}

int main(int argc,char** argv){
    std::cout<<std::unitbuf;
    struct TimerResolution {MMRESULT status=timeBeginPeriod(1);~TimerResolution(){if(status==TIMERR_NOERROR)timeEndPeriod(1);}} timer;
    if(timer.status!=TIMERR_NOERROR)return fail("Host 1ms clock unavailable");
    if(argc!=4&&argc!=5)return fail("usage: audit module.vst3 output-directory state-v7.bin [--original]");
    const bool original=argc==5&&std::strcmp(argv[4],"--original")==0;
    if(argc==5&&!original)return fail("Invalid audit mode");
    if(original){
        const char* creative=std::getenv("AWE64_ORIGINAL_CREATIVE_ONLY");
        const char* sdl=std::getenv("SDL_AUDIODRIVER");
        if(!creative||std::strcmp(creative,"1")||!sdl||std::strcmp(sdl,"dummy"))
            return fail("Original test requires Creative-only and dummy SDL");
    }
    const auto out=std::filesystem::absolute(argv[2]);
    if(std::filesystem::exists(out/"threaded-callback-trace.csv"))return fail("Refuse stale evidence");
    std::filesystem::create_directories(out);
    struct Ole {HRESULT status=OleInitialize(nullptr);~Ole(){if(SUCCEEDED(status))OleUninitialize();}} ole;
    if(FAILED(ole.status))return fail("OLE");
    HMODULE module=LoadLibraryExA(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if(!module)return fail("Load module");
    using Lifecycle=bool(*)();
    const auto init=reinterpret_cast<Lifecycle>(GetProcAddress(module,"InitDll"));
    const auto exit=reinterpret_cast<Lifecycle>(GetProcAddress(module,"ExitDll"));
    using Factory=S::IPluginFactory*(PLUGIN_API*)();
    const auto getFactory=reinterpret_cast<Factory>(GetProcAddress(module,"GetPluginFactory"));
    if(!init||!exit||!getFactory||!init())return fail("Module init");
    auto* factory=getFactory();
    S::PClassInfo ci{};
    if(!factory||factory->getClassInfo(0,&ci)!=S::kResultOk||
       std::strcmp(ci.name,"125A AWE64 Gold"))return fail("Factory identity");
    MinimalHostApplication host;
    V::IComponent* component=nullptr;
    V::IAudioProcessor* processor=nullptr;
    V::IEditController* control=nullptr;
    if(factory->createInstance(ci.cid,V::IComponent::iid,reinterpret_cast<void**>(&component))!=S::kResultOk||
       !component||component->initialize(&host)!=S::kResultOk||
       component->queryInterface(V::IAudioProcessor::iid,reinterpret_cast<void**>(&processor))!=S::kResultOk||
       component->queryInterface(V::IEditController::iid,reinterpret_cast<void**>(&control))!=S::kResultOk||
       !processor||!control)return fail("Component interfaces");
    auto saved=probeRead(argv[3]);
    if(saved.size()<65||saved[4]!=7)return fail("Missing known embedded WAV v7");
    // Start from the default ROM bank, not an already imported WAV.
    S::MemoryStream before;
    if(component->getState(&before)!=S::kResultOk)return fail("Default state");
    ResetHostHandler handler;
    if(control->setComponentHandler(&handler)!=S::kResultOk)return fail("Host handler");
    V::ProcessSetup setup{};
    setup.processMode=V::kRealtime;setup.symbolicSampleSize=V::kSample32;
    setup.sampleRate=44100.;setup.maxSamplesPerBlock=auditBlock;
    if(component->activateBus(V::kAudio,V::kOutput,0,true)!=S::kResultOk||
       processor->setupProcessing(setup)!=S::kResultOk||
       component->setActive(true)!=S::kResultOk||processor->setProcessing(true)!=S::kResultOk)
        return fail("Activate");
    // Independent continuously paced audio thread. No editor pumping,
    // allocation, state copy, file read or PCM oracle in the callback
    // scheduler. Main/UI thread may do arbitrary work without producing
    // a fictitious catch-up burst of several blocks.
    using Clock=std::chrono::steady_clock;
    const auto period=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(double(auditBlock)/44100.));
    const auto origin=Clock::now();
    const auto us=[](auto d){return std::chrono::duration_cast<std::chrono::microseconds>(d).count();};
    auto pump=[](){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}};
    struct Snapshot {std::array<float,auditBlock> l{},r{};std::uint64_t block=0,request=0;};
    struct Timing {const char* bank;const char* phase;std::uint64_t block,request;long long start,gap,late,duration;unsigned missed,zeroLongest;};
    constexpr std::size_t capacity=1024*auditScale;
    std::vector<Snapshot> snapshots(capacity); // allocation before callbacks
    std::vector<Timing> timings;timings.reserve(16000*auditScale);
    std::atomic<std::uint64_t> written{0},read{0},pending{0};
    std::atomic<bool> workerFault{false};
    std::atomic<const char*> currentBank{"initial"},currentPhase{"initial"};
    std::mutex scheduleMutex;std::condition_variable scheduleCv;
    bool enabled=false,inFlight=false;
    std::uint64_t nextRequest=0,lastConsumed=0;
    std::array<float,auditBlock> l{},r{}; // main-thread oracle copy, never callback buffers
    std::jthread audio([&](std::stop_token stop){
        std::array<float,auditBlock> al{},ar{};float* channels[2]={al.data(),ar.data()};
        V::AudioBusBuffers output{};output.numChannels=2;output.channelBuffers32=channels;
        V::ProcessData data{};data.processMode=V::kRealtime;data.symbolicSampleSize=V::kSample32;
        data.numSamples=auditBlock;data.numOutputs=1;data.outputs=&output;
        MidiNoteHostEvents events;data.inputEvents=&events;
        Clock::time_point next{},previous{};
        std::uint64_t block=0;
        bool haveClock=false;
        while(!stop.stop_requested()){
            std::unique_lock<std::mutex> lock(scheduleMutex);
            if(!enabled){
                haveClock=false;
                scheduleCv.wait_for(lock,std::chrono::milliseconds(2),[&]{return enabled||stop.stop_requested();});
                continue;
            }
            if(!haveClock){next=Clock::now();previous={};haveClock=true;}
            scheduleCv.wait_until(lock,next,[&]{return !enabled||stop.stop_requested();});
            if(!enabled||stop.stop_requested())continue;
            inFlight=true;lock.unlock();
            const auto deadline=next;
            const auto command=pending.exchange(0,std::memory_order_acq_rel);
            const auto request=command>>16;
            const auto key=static_cast<unsigned>((command>>8)&127u);
            const bool off=(command&1u)!=0;
            events.setChord(1,command?key:60,100.f/127.f);
            events.setEnabled(command!=0,off);
            al.fill(0);ar.fill(0);
            const auto start=Clock::now();
            const auto lateness=start-deadline;
            // Do not catch up missed hardware periods in a zero-time loop.
            // Every such re-anchor is explicitly counted as an
            // environmental scheduling failure, not a clean timing PASS.
            const auto missed=lateness>=period?static_cast<unsigned>(lateness/period):0u;
            next=(missed?start:deadline)+period;
            const auto result=processor->process(data);
            const auto end=Clock::now();
            unsigned zeros=0,longest=0;
            bool valid=result==S::kResultOk;
            for(unsigned i=0;i<auditBlock;++i){
                valid=valid&&std::isfinite(al[i])&&std::isfinite(ar[i]);
                if(al[i]==0.f&&ar[i]==0.f){++zeros;longest=std::max(longest,zeros);}else zeros=0;
            }
            const auto wr=written.load(std::memory_order_relaxed),rd=read.load(std::memory_order_acquire);
            if(wr-rd>=capacity||timings.size()==timings.capacity())valid=false;
            if(valid){
                auto& slot=snapshots[wr%capacity];slot.l=al;slot.r=ar;slot.block=++block;slot.request=request;
                timings.push_back({currentBank.load(std::memory_order_acquire),currentPhase.load(std::memory_order_acquire),
                    block,request,us(start-origin),previous==Clock::time_point{}?0:us(start-previous),
                    us(lateness),us(end-start),missed,longest});
                written.store(wr+1,std::memory_order_release);previous=start;
            }else workerFault.store(true,std::memory_order_release);
            lock.lock();inFlight=false;lock.unlock();scheduleCv.notify_all();
            if(!valid)break;
        }
    });
    auto pauseAudio=[&](){
        std::unique_lock<std::mutex> lock(scheduleMutex);enabled=false;scheduleCv.notify_all();
        scheduleCv.wait(lock,[&]{return !inFlight;});
    };
    auto resumeAudio=[&](){
        std::lock_guard<std::mutex> lock(scheduleMutex);enabled=true;scheduleCv.notify_all();
    };
    auto flush=[&](){read.store(written.load(std::memory_order_acquire),std::memory_order_release);};
    auto mark=[&](const char* phase){currentPhase.store(phase,std::memory_order_release);};
    auto tick=[&](bool on=false,bool off=false,unsigned key=60){
        std::uint64_t request=0;
        if(on||off){
            flush();request=++nextRequest;
            pending.store((request<<16)|(static_cast<std::uint64_t>(key)<<8)|(off?1u:0u),std::memory_order_release);
        }
        const auto until=Clock::now()+std::chrono::seconds(2);
        while(Clock::now()<until){
            pump();
            if(workerFault.load(std::memory_order_acquire))return false;
            const auto rd=read.load(std::memory_order_relaxed);
            if(rd!=written.load(std::memory_order_acquire)){
                const auto& slot=snapshots[rd%capacity];
                const auto received=slot.request,number=slot.block;
                l=slot.l;r=slot.r;
                read.store(rd+1,std::memory_order_release);
                lastConsumed=number;
                if(!request||received==request)return true;
            }else std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    };
    auto settle=[&](unsigned blocks){for(unsigned i=0;i<blocks*auditScale;++i)if(!tick())return false;return true;};
    // No process callback before the first load: challenge cold/idle host.
    HWND parent=CreateWindowExW(0,L"STATIC",L"125A ISA black-box",WS_OVERLAPPEDWINDOW,
        0,0,1050,780,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!parent)return fail("Parent HWND");
    ShowWindow(parent,SW_SHOWNORMAL);
    NativeEditorFrame frame(parent);
    S::IPlugView* view=nullptr;HWND surface=nullptr;RECT rc{};
    auto open=[&](){
        view=control->createView(V::ViewType::kEditor);
        if(!view||view->setFrame(&frame)!=S::kResultOk||view->attached(parent,S::kPlatformTypeHWND)!=S::kResultOk)return false;
        pump();surface=nullptr;
        for(HWND child=GetWindow(parent,GW_CHILD);child;child=GetWindow(child,GW_HWNDNEXT)){
            RECT cr{};if(!GetClientRect(child,&cr)||cr.right<=0||cr.bottom<=0)continue;
            double sx=cr.right/1000.,sy=cr.bottom/708.;
            if(sx<.5||sx>3.||std::abs(sx-sy)>.025)continue;
            if(surface)return false;surface=child;rc=cr;
        }
        if(!surface)return false;
        SetFocus(surface);pump();return true;
    };
    auto close=[&](){
        if(view->removed()!=S::kResultOk||view->setFrame(nullptr)!=S::kResultOk)return false;
        view->release();view=nullptr;surface=nullptr;return true;
    };
    auto xy=[&](double x,double y){
        return MAKELPARAM(static_cast<WORD>(std::lround(x*rc.right/1000.)),
                          static_cast<WORD>(std::lround(y*rc.bottom/708.)));
    };
    auto click=[&](int x,int y,WPARAM modifiers=0){
        const auto p=xy(x,y);
        SendMessageW(surface,WM_MOUSEMOVE,modifiers,p);
        SendMessageW(surface,WM_LBUTTONDOWN,MK_LBUTTON|modifiers,p);
        SendMessageW(surface,WM_LBUTTONUP,modifiers,p);
    };

    if(!open())return fail("Initial editor");
    // All valid files independently generated, including repeated use of
    // both actual resident DOS slots. Distinct content, identical length.
    using B=std::vector<std::uint8_t>;
    auto makeWave=[&](const std::filesystem::path& path,unsigned rate,unsigned variant){
        B wav;
        auto tag=[&](const char* t){wav.insert(wav.end(),t,t+4);};
        auto w16=[&](unsigned v){wav.push_back(v&255);wav.push_back((v>>8)&255);};
        auto w32=[&](unsigned v){w16(v);w16(v>>16);};
        const unsigned frames=std::array<unsigned,4>{44100,384000,64000,132300}[variant%4];
        const unsigned chn=variant==2?1:2;
        const unsigned bits=variant==1?24:variant==3?32:16;
        const unsigned fmt=variant==3?3:1;
        const unsigned align=chn*bits/8;
        tag("RIFF");w32(36+frames*align);tag("WAVE");tag("fmt ");w32(16);
        w16(fmt);w16(chn);w32(rate);w32(rate*align);w16(align);w16(bits);
        tag("data");w32(frames*align);
        constexpr double pi=3.14159265358979323846;
        for(unsigned n=0;n<frames;++n)for(unsigned ch=0;ch<chn;++ch){
            const double hz=(ch?735.:441.)+147.*variant;
            const auto v=static_cast<std::int16_t>(std::lround(12000.*std::sin(2*pi*hz*n/rate)));
            if(bits==16)w16(static_cast<std::uint16_t>(v));
            else if(bits==24){const auto u=static_cast<std::uint32_t>(static_cast<std::int32_t>(v)*256);wav.push_back(u&255);wav.push_back((u>>8)&255);wav.push_back((u>>16)&255);}
            else {float f=static_cast<float>(v)/32768.f;std::uint32_t u=0;std::memcpy(&u,&f,4);w32(u);}
        }
        std::ofstream f(path,std::ios::binary|std::ios::trunc);
        f.write(reinterpret_cast<const char*>(wav.data()),wav.size());f.close();
        return bool(f);
    };
    auto state=[&](){
        S::MemoryStream m;
        if(component->getState(&m)!=S::kResultOk)return B{};
        const auto* p=reinterpret_cast<const std::uint8_t*>(m.getData());
        return B(p,p+m.getSize());
    };
    // Independent canonical fixture oracle, intentionally not using
    // product WAV/SF2 code. Check variable lengths, formats and both channels.
    auto exactImported=[](const B& state,const B& wav){
        if(state.size()<65||state[4]!=7||state[6]!=0||wav.size()<44)return false;
        const auto read16=[](const B& b,size_t p){return unsigned(b.at(p))|(unsigned(b.at(p+1))<<8);};
        const unsigned channels=read16(wav,22),bits=read16(wav,34),stride=bits/8;
        const unsigned align=channels*stride,frames=probe32(wav,40)/align,words=frames+46;
        const auto pathLength=probe32(state,25);const size_t begin=65ull+pathLength;
        if(channels<1||channels>2||!align||wav.size()!=44ull+frames*align||
           begin>state.size()||probe32(state,begin-4)!=state.size()-begin)return false;
        size_t pcm=0,shdr=0,igen=0;unsigned pcmBytes=0,shBytes=0,igBytes=0;
        for(size_t i=begin+12;i+8<=state.size();){
            const unsigned n=probe32(state,i+4);if(n>state.size()-i-8)return false;
            if(n>=4&&!std::memcmp(state.data()+i,"LIST",4))for(size_t j=i+12;j+8<=i+8+n;){
                const unsigned k=probe32(state,j+4);if(k>i+n-j)return false;
                if(!std::memcmp(state.data()+j,"smpl",4)){pcm=j+8;pcmBytes=k;}
                if(!std::memcmp(state.data()+j,"shdr",4)){shdr=j+8;shBytes=k;}
                if(!std::memcmp(state.data()+j,"igen",4)){igen=j+8;igBytes=k;}
                j+=8+k+(k&1u);
            }
            i+=8+n+(n&1u);
        }
        if(!pcm||!shdr||!igen||pcmBytes!=words*channels*2||shBytes!=(channels+1)*46||
           igBytes!=(channels*(channels==2?3:2)+1)*4)return false;
        for(unsigned c=0;c<channels;++c){
            const size_t h=shdr+c*46;
            if(probe32(state,h+20)!=c*words||probe32(state,h+24)!=c*words+frames||
               probe32(state,h+36)!=probe32(wav,24)||state[h+40]!=60||
               read16(state,h+42)!=(channels==1?0:1-c)||
               read16(state,h+44)!=(channels==1?1:c==0?4:2))return false;
            for(unsigned n=0;n<frames;++n){
                const auto p=44ull+n*align+c*stride;
                unsigned expected=0;
                if(bits==16)expected=read16(wav,p);
                else if(bits==24)expected=read16(wav,p+1);
                else {const auto u=probe32(wav,p);float v=0;std::memcpy(&v,&u,4);expected=static_cast<uint16_t>(std::lround(v*32768.));}
                if(read16(state,pcm+2ull*(c*words+n))!=expected)return false;
            }
            for(unsigned n=frames;n<words;++n)if(read16(state,pcm+2ull*(c*words+n)))return false;
        }
        return true;
    };
    auto expectedPath=[](const B& bytes,const std::filesystem::path& file){
        if(bytes.size()<65||bytes[4]!=7)return false;
        const auto n=probe32(bytes,25);auto u=file.u8string();
        return n==u.size()&&29ull+n<=bytes.size()&&std::memcmp(bytes.data()+29,u.data(),n)==0;
    };
    auto choose=[&](const std::filesystem::path& path){
        WavDialogBoundaryProbe d(path.wstring());d.accept=true;
        if(!d.install(module))return false;
        click(940,253);
        const bool ok=d.calls==1&&d.valid;
        return d.restore()&&ok;
    };
    unsigned failures=0;
    auto sequence=[&](const char* label,const std::filesystem::path& file,bool valid,unsigned variant,bool paused=false){
        currentBank.store(label,std::memory_order_release);mark("load");
        auto old=state();const unsigned dirty=handler.dirtyCount;
        if(old.empty())return false;
        if(paused){pauseAudio();flush();if(processor->setProcessing(false)!=S::kResultOk)return false;}
        if(!choose(file))return false;
        const auto until=Clock::now()+std::chrono::seconds(20);
        B now;bool accepted=false;
        while(Clock::now()<until){
            if(paused){pump();std::this_thread::sleep_for(std::chrono::milliseconds(12));}
            else if(!tick())return false;
            now=state();if(now.empty())return false;
            if(valid&&now!=old&&expectedPath(now,file)&&exactImported(now,probeRead(file))){accepted=true;break;}
            if(!valid&&now!=old)break;
            if(!valid&&Clock::now()+std::chrono::seconds(18)>until)break;
        }
        if(paused){
            if(processor->setProcessing(true)!=S::kResultOk)return false;
            resumeAudio();
        }
        mark("prime");flush();if(!settle(128))return false;
        now=state();
        const bool correct=valid?(accepted&&now!=old&&expectedPath(now,file)&&exactImported(now,probeRead(file))&&handler.dirtyCount==dirty+1):
            (now==old&&handler.dirtyCount==dirty);
        std::cout<<"WAV_REPEAT "<<label<<" valid="<<valid<<" accepted="<<accepted<<" stateBytes="<<now.size()
                 <<" dirtyDelta="<<handler.dirtyCount-dirty<<" paused="<<paused<<" result="<<(correct?"PASS":"FAIL")<<"\n";
        if(!correct){++failures;return true;}
        if(valid){
            // Exact source bytes alone do not prove the actual selected sound.
            // Synthetic fixture is deliberately not the Creative synth; only
            // original mode compares frequencies against the imported samples.
            mark("attack");if(!tick(true,false,60))return false;
            mark("sustain");
            double power[2]{},real[2]{},imag[2]{};
            constexpr double pi=3.14159265358979323846;
            auto last=lastConsumed;
            unsigned longestVoicedZero=0;
            for(unsigned k=0;k<48*auditScale;++k){
                if(!tick()||lastConsumed!=last+1)return false;
                last=lastConsumed;
                if(k>=12*auditScale&&k<40*auditScale){
                    unsigned z=0;
                    for(unsigned n=0;n<auditBlock;++n)if(l[n]==0.f&&r[n]==0.f){
                        ++z;longestVoicedZero=std::max(longestVoicedZero,z);
                    }else z=0;
                }
                if(k>=12*auditScale&&k<40*auditScale)for(unsigned n=0;n<auditBlock;++n)for(unsigned ch=0;ch<2;++ch){
                    const double v=(ch?r:l)[n],hz=(ch&&variant!=2?735.:441.)+147.*variant;
                    const double p=2*pi*hz*(auditBlock*k+n)/44100.;
                    power[ch]+=v*v;real[ch]+=v*std::cos(p);imag[ch]+=v*std::sin(p);
                }
            }
            for(unsigned ch=0;ch<2;++ch){
                const double rms=std::sqrt(power[ch]/(28.*512.));
                const double fraction=2*(real[ch]*real[ch]+imag[ch]*imag[ch])/std::max(28.*512.*power[ch],1.e-20);
                const bool ok=rms>.002&&(!original||fraction>.20);
                std::cout<<"WAV_REPEAT_PCM "<<label<<" CH="<<ch<<" RMS="<<rms<<" EXPECTED_TONE_FRACTION="<<fraction<<" "<<(ok?"PASS":"FAIL")<<"\n";
                if(!ok)++failures;
            }
            std::cout<<"THREADED_VOICED_ZERO "<<label<<" LONGEST="<<longestVoicedZero<<"\n";
            if(longestVoicedZero>=8)++failures;
            mark("release");if(!tick(false,true,60))return false;
            mark("tail");if(!settle(120))return false;
        }
        return true;
    };
    const auto first=out/"first.wav",second=out/L"zweite Gr\u00f6\u00dfe.wav",third=out/"mono.wav",bad=out/"unsupported.wav";
    if(!makeWave(first,44100,0)||!makeWave(second,48000,1)||!makeWave(third,32000,2)||
       !makeWave(bad,96000,0))return fail("Independent WAV fixtures");
    if(!sequence("cold_ROM_to_A",first,true,0,true)||
       !sequence("A_to_large_24bit_48k_unicode",second,true,1)||
       !sequence("B_to_mono_32k",third,true,2)||
       !sequence("reject_96k",bad,false,0)||
       !sequence("retry_A",first,true,0))return fail("Sequence harness");
    if(!makeWave(first,44100,3)||!sequence("same_path_changed_PCM_float32",first,true,3))
        return fail("Same path changed bytes");
    // The host may stop callbacks while the user is browsing.
    if(!sequence("paused_import",second,true,1,true)||
       !sequence("after_resume",third,true,2))return fail("Stopped-host sequence");
    // ROM button is independent of the picker. Verify previous external
    // bank actually disappears from saved project and a subsequent WAV
    // can still be imported in the very same editor.
    currentBank.store("ROM_restore",std::memory_order_release);mark("load");
    const auto dirty=handler.dirtyCount;click(855,253);
    bool rom=false;const auto until=Clock::now()+std::chrono::seconds(8);
    while(Clock::now()<until){
        if(!tick())return fail("ROM callbacks");
        auto v=state();if(v.size()>=61&&v[4]==6&&probe32(v,25)==0){rom=true;break;}
    }
    mark("prime");flush();if(!settle(64))return fail("ROM settle");
    const bool romPass=rom&&handler.dirtyCount==dirty+1;
    std::cout<<"WAV_REPEAT ROM_restore "<<(romPass?"PASS":"FAIL")<<"\n";if(!romPass)++failures;
    if(!sequence("ROM_to_WAV_again",first,true,3))return fail("ROM retry harness");
    if(handler.badDirty)return fail("Dirty wrong thread");
    if(!close())return fail("Close editor");
    pauseAudio();audio.request_stop();scheduleCv.notify_all();audio.join();
    if(workerFault.load(std::memory_order_acquire))return fail("Audio worker callback/queue failure");
    DestroyWindow(parent);control->setComponentHandler(nullptr);control->release();
    if(processor->setProcessing(false)!=S::kResultOk||component->setActive(false)!=S::kResultOk||
       component->terminate()!=S::kResultOk)return fail("Teardown");
    processor->release();component->release();factory->release();
    if(!exit())return fail("Module exit");FreeLibrary(module);
    std::ofstream trace(out/"threaded-callback-trace.csv");
    trace<<"bank,phase,block,request,start_us,gap_us,lateness_us,process_us,missed_host_periods,zero_longest\n";
    unsigned missed=0,shortGap=0,deadlineOverruns=0;long long maxProcess=0,maxLate=0;
    const auto deadlineUs=us(period);
    for(const auto& t:timings){
        trace<<t.bank<<','<<t.phase<<','<<t.block<<','<<t.request<<','<<t.start<<','<<t.gap<<','<<t.late<<','<<t.duration<<','<<t.missed<<','<<t.zeroLongest<<'\n';
        missed+=t.missed;if(t.gap>0&&t.gap<2000)++shortGap;
        if(t.duration>deadlineUs)++deadlineOverruns;
        maxProcess=std::max(maxProcess,t.duration);maxLate=std::max(maxLate,t.late);
    }
    trace.close();if(!trace)return fail("Threaded callback trace");
    std::cout<<"A37_THREADED_HOST buffer="<<auditBlock<<" blocks="<<timings.size()<<" missed_host_periods="<<missed<<" sub2ms="<<shortGap
             <<" callback_deadline_overruns="<<deadlineOverruns<<" max_process_us="<<maxProcess<<" max_late_us="<<maxLate<<"\n";
    // The existing functional marker remains independent from the
    // environmental scheduling qualification and internal PCM counters.
    if(missed||deadlineOverruns)std::cout<<"A37_HOST_TIMING_NOT_QUALIFIED\n";
    else std::cout<<"A37_HOST_TIMING_QUALIFIED\n";
    std::cout<<"WAV_REPEAT_EXECUTED failures="<<failures<<"\n";
    return failures?1:0;
}
