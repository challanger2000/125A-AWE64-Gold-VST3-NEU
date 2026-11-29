// Native, black-box GUI and PCM regression for the exact shipped Windows module.
// Reuse the established SDK host helpers, never include plugin implementation.
#define main unused_legacy_probe_main
#include "WindowsVst3HostPcmSmoke.cpp"
#undef main
#include <mmsystem.h>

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
    if(std::filesystem::exists(out/"base.bmp"))return fail("Refuse stale evidence");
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
    setup.sampleRate=44100.;setup.maxSamplesPerBlock=512;
    if(component->activateBus(V::kAudio,V::kOutput,0,true)!=S::kResultOk||
       processor->setupProcessing(setup)!=S::kResultOk||
       component->setActive(true)!=S::kResultOk||processor->setProcessing(true)!=S::kResultOk)
        return fail("Activate");
    std::array<float,512> l{},r{};
    float* channels[2]={l.data(),r.data()};
    V::AudioBusBuffers output{};output.numChannels=2;output.channelBuffers32=channels;
    V::ProcessData data{};
    data.processMode=V::kRealtime;data.symbolicSampleSize=V::kSample32;data.numSamples=512;
    data.numOutputs=1;data.outputs=&output;
    MidiNoteHostEvents events;data.inputEvents=&events;
    using Clock=std::chrono::steady_clock;
    auto next=Clock::now();
    auto pump=[](){MSG m{};while(PeekMessageW(&m,nullptr,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessageW(&m);}};
    auto tick=[&](bool on=false,bool off=false,unsigned key=60){
        pump();events.setChord(1,key,100.f/127.f);events.setEnabled(on||off,off);
        l.fill(0);r.fill(0);
        if(processor->process(data)!=S::kResultOk)return false;
        for(unsigned i=0;i<512;++i)if(!std::isfinite(l[i])||!std::isfinite(r[i]))return false;
        // Use the same fixed deadline as the synthetic producer; do not
        // accumulate 15.6ms Windows timer overshoot as a tempo error.
        if(next<Clock::now()-std::chrono::milliseconds(100))next=Clock::now();
        next+=std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(512./44100.));
        std::this_thread::sleep_until(next);return true;
    };
    auto settle=[&](unsigned blocks){for(unsigned i=0;i<blocks;++i)if(!tick())return false;return true;};
    const auto envCount=[](const char* name,unsigned fallback){const char* v=std::getenv(name);return v?static_cast<unsigned>(std::strtoul(v,nullptr,10)):fallback;};
    const auto beforeBlocks=envCount("AWE64_COLD_BEFORE",0),afterBlocks=envCount("AWE64_COLD_AFTER",128);
    if(beforeBlocks>1600||afterBlocks<128||afterBlocks>1600)return fail("Diagnostic warmup range");
    if(!settle(beforeBlocks))return fail("Diagnostic pre-import processing");
    std::cout<<"DIAGNOSTIC BEFORE="<<beforeBlocks<<" AFTER="<<afterBlocks<<"\n";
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
        auto old=state();const unsigned dirty=handler.dirtyCount;
        if(old.empty())return false;
        if(paused&&processor->setProcessing(false)!=S::kResultOk)return false;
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
            next=Clock::now();
        }
        std::ofstream quiet(out/"pre-note.f32",std::ios::binary);
        for(unsigned i=0;i<afterBlocks;++i){
            if(!tick())return false;
            for(unsigned k=0;k<512;++k){quiet.write(reinterpret_cast<const char*>(&l[k]),4);quiet.write(reinterpret_cast<const char*>(&r[k]),4);}
        }
        quiet.close();
        // Measure the actual silent lead-in, not just the subsequent pitch.
        // Leave the native synthetic fixture gate independent of Creative PCM.
        if(original){
            std::ifstream q(out/"pre-note.f32",std::ios::binary);
            if(!q)return false;
            q.seekg(-static_cast<std::streamoff>(28*512*2*4),std::ios::end);
            double sum[2]{},peak[2]{};
            for(unsigned i=0;i<28*512;++i)for(unsigned ch=0;ch<2;++ch){
                float v=0;if(!q.read(reinterpret_cast<char*>(&v),4)||!std::isfinite(v))return false;
                sum[ch]+=v*v;peak[ch]=std::max(peak[ch],std::abs(static_cast<double>(v)));
            }
            for(unsigned ch=0;ch<2;++ch){
                const double rms=std::sqrt(sum[ch]/(28.*512.));
                const bool pass=rms<.001&&peak[ch]<.005;
                std::cout<<"DIAGNOSTIC_SILENCE CH="<<ch<<" RMS="<<rms<<" PEAK="<<peak[ch]<<" "<<(pass?"PASS":"FAIL")<<"\n";
                if(!pass)++failures;
            }
        }
        now=state();
        const bool correct=valid?(accepted&&now!=old&&expectedPath(now,file)&&exactImported(now,probeRead(file))&&handler.dirtyCount==dirty+1):
            (now==old&&handler.dirtyCount==dirty);
        std::cout<<"WAV_REPEAT "<<label<<" valid="<<valid<<" accepted="<<accepted<<" stateBytes="<<now.size()
                 <<" dirtyDelta="<<handler.dirtyCount-dirty<<" paused="<<paused<<" result="<<(correct?"PASS":"FAIL")<<"\n";
        if(!correct){++failures;return true;}
        if(valid){
          for(unsigned repetition=0;repetition<2;++repetition){
            std::ofstream capture(out/(repetition==0?"note-first.f32":"note-repeat.f32"),std::ios::binary);
            // Exact source bytes alone do not prove the actual selected sound.
            // Synthetic fixture is deliberately not the Creative synth; only
            // original mode compares frequencies against the imported samples.
            if(!tick(true,false,60))return false;
            double power[2]{},real[2]{},imag[2]{},mean[2]{};
            constexpr double pi=3.14159265358979323846;
            for(unsigned k=0;k<48;++k){
                if(!tick())return false;
                for(unsigned n=0;n<512;++n){capture.write(reinterpret_cast<const char*>(&l[n]),4);capture.write(reinterpret_cast<const char*>(&r[n]),4);}
                if(k>=12&&k<40)for(unsigned n=0;n<512;++n)for(unsigned ch=0;ch<2;++ch){
                    const double v=(ch?r:l)[n],hz=(ch&&variant!=2?735.:441.)+147.*variant;
                    const double p=2*pi*hz*(512*k+n)/44100.;
                    power[ch]+=v*v;real[ch]+=v*std::cos(p);imag[ch]+=v*std::sin(p);mean[ch]+=v;
                }
            }
            for(unsigned ch=0;ch<2;++ch){
                const double rms=std::sqrt(power[ch]/(28.*512.));
                const double fraction=2*(real[ch]*real[ch]+imag[ch]*imag[ch])/std::max(28.*512.*power[ch],1.e-20);
                const double dc=mean[ch]/(28.*512.);
                const bool ok=rms>.002&&(!original||(fraction>.95&&std::abs(dc)<.002));
                std::cout<<"DIAGNOSTIC_NOTE "<<repetition<<" "<<label<<" CH="<<ch<<" RMS="<<rms<<" EXPECTED_TONE_FRACTION="<<fraction<<" DC="<<dc<<" "<<(ok?"PASS":"FAIL")<<"\n";
                if(!ok)++failures;
            }
            if(!tick(false,true,60)||!settle(120))return false;
            capture.close();
          }
        }
        return true;
    };
    const auto first=out/"first.wav",second=out/L"zweite Gr\u00f6\u00dfe.wav",third=out/"mono.wav",bad=out/"unsupported.wav";
    if(!makeWave(first,44100,0)||!makeWave(second,48000,1)||!makeWave(third,32000,2)||
       !makeWave(bad,96000,0))return fail("Independent WAV fixtures");
    if(!sequence("cold_ROM_to_A",first,true,0,true))return fail("Diagnostic sequence");
    if(handler.badDirty)return fail("Dirty wrong thread");
    if(!close())return fail("Close editor");
    DestroyWindow(parent);control->setComponentHandler(nullptr);control->release();
    if(processor->setProcessing(false)!=S::kResultOk||component->setActive(false)!=S::kResultOk||
       component->terminate()!=S::kResultOk)return fail("Teardown");
    processor->release();component->release();factory->release();
    if(!exit())return fail("Module exit");FreeLibrary(module);
    std::cout<<"WAV_REPEAT_EXECUTED failures="<<failures<<"\n";
    return failures?1:0;
}
