// Native, black-box GUI and PCM regression for the exact shipped Windows module.
// Reuse the established SDK host helpers, never include plugin implementation.
#define main unused_legacy_probe_main
#include "WindowsVst3HostPcmSmoke.cpp"
#undef main
#include <mmsystem.h>
#include <stdexcept>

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
    const char* faultEnv=std::getenv("AWE64_AUDIT_MISSING_SLOT");
    const bool missingSlot=faultEnv&&std::strcmp(faultEnv,"1")==0;
    if(missingSlot&&!original)return fail("Missing-slot audit requires original resident mode");
    const auto stagedDirs=[](){
        wchar_t root[MAX_PATH+1]{};
        const auto n=GetTempPathW(MAX_PATH,root);
        if(!n||n>=MAX_PATH)throw std::runtime_error("GetTempPathW");
        std::vector<std::filesystem::path> result;
        for(const auto& item:std::filesystem::directory_iterator(root)){
            const auto name=item.path().filename().wstring();
            if(item.is_directory()&&name.size()>7&&_wcsnicmp(name.c_str(),L"AWE",3)==0&&_wcsicmp(item.path().extension().c_str(),L".tmp")==0)
                result.push_back(item.path());
        }
        return result;
    };
    const auto beforeStaging=missingSlot?stagedDirs():std::vector<std::filesystem::path>{};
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
    if(!settle(original?800:160))return fail("Guest warmup");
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
        SetFocus(surface);return settle(5);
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
        constexpr unsigned frames=132300;
        tag("RIFF");w32(36+frames*4);tag("WAVE");tag("fmt ");w32(16);
        w16(1);w16(2);w32(rate);w32(rate*4);w16(4);w16(16);
        tag("data");w32(frames*4);
        constexpr double pi=3.14159265358979323846;
        for(unsigned n=0;n<frames;++n)for(unsigned ch=0;ch<2;++ch){
            const double hz=(ch?735.:441.)+147.*variant;
            w16(static_cast<std::uint16_t>(std::lround(12000.*std::sin(2*pi*hz*n/rate))));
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
    auto sequence=[&](const char* label,const std::filesystem::path& file,bool valid,unsigned variant,bool paused=false,unsigned waitSeconds=8,const B* sf2Digest=nullptr){
        auto old=state();const unsigned dirty=handler.dirtyCount;
        if(old.empty())return false;
        auto correctState=[&](const B& v){
            if(!sf2Digest)return expectedPath(v,file)&&probeWavState(v,probeRead(file));
            if(v.size()<61||v[4]!=6||v[6]!=0||sf2Digest->size()!=32)return false;
            const auto n=probe32(v,25);const auto u=file.u8string();
            return n==u.size()&&61ull+n==v.size()&&
                std::memcmp(v.data()+29,u.data(),n)==0&&
                std::memcmp(v.data()+29+n,sf2Digest->data(),32)==0;
        };
        if(paused&&processor->setProcessing(false)!=S::kResultOk)return false;
        if(!choose(file))return false;
        const auto until=Clock::now()+std::chrono::seconds(waitSeconds);
        B now;bool accepted=false;
        while(Clock::now()<until){
            if(paused){pump();std::this_thread::sleep_for(std::chrono::milliseconds(12));}
            else if(!tick())return false;
            now=state();if(now.empty())return false;
            if(valid&&now!=old&&correctState(now)){accepted=true;break;}
            if(!valid&&now!=old)break;
            if(!valid&&Clock::now()+std::chrono::seconds(6)>until)break;
        }
        if(paused){
            if(processor->setProcessing(true)!=S::kResultOk)return false;
            next=Clock::now();
        }
        if(!settle(64))return false;
        now=state();
        const bool correct=valid?(accepted&&now!=old&&correctState(now)&&handler.dirtyCount==dirty+1):
            (now==old&&handler.dirtyCount==dirty);
        std::cout<<"WAV_REPEAT "<<label<<" valid="<<valid<<" accepted="<<accepted<<" stateBytes="<<now.size()
                 <<" dirtyDelta="<<handler.dirtyCount-dirty<<" paused="<<paused<<" result="<<(correct?"PASS":"FAIL")<<"\n";
        if(!correct){++failures;return true;}
        if(valid){
            // Exact source bytes alone do not prove the actual selected sound.
            // Synthetic fixture is deliberately not the Creative synth; only
            // original mode compares frequencies against the imported samples.
            if(!tick(true,false,60))return false;
            double power[2]{},real[2]{},imag[2]{};
            constexpr double pi=3.14159265358979323846;
            for(unsigned k=0;k<48;++k){
                if(!tick())return false;
                if(k>=12&&k<40)for(unsigned n=0;n<512;++n)for(unsigned ch=0;ch<2;++ch){
                    const double v=(ch?r:l)[n],hz=(ch?735.:441.)+147.*variant;
                    const double p=2*pi*hz*(512*k+n)/44100.;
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
            if(!tick(false,true,60)||!settle(120))return false;
        }
        return true;
    };
    const auto first=out/"first.wav",second=out/"second.wav",third=out/"third.wav",bad=out/"unsupported.wav";
    if(!makeWave(first,44100,0)||!makeWave(second,44100,1)||!makeWave(third,44100,2)||
       !makeWave(bad,96000,0))return fail("Independent WAV fixtures");
    if(!sequence("ROM_to_A",first,true,0))return fail("First import harness");
    const auto accepted=state();
    if(failures||!expectedPath(accepted,first)||!probeWavState(accepted,probeRead(first)))
        return fail("Cross-format/fault injection requires known accepted WAV");
    const auto begin=65ull+probe32(accepted,25);
    if(begin>=accepted.size())return fail("Embedded bank bounds");
    const B active(accepted.begin()+static_cast<std::ptrdiff_t>(begin),accepted.end());
    const B firstDigest(accepted.begin()+static_cast<std::ptrdiff_t>(begin-36),accepted.begin()+static_cast<std::ptrdiff_t>(begin-4));
    // Preserve the verified canonical sample bank as an external SF2 for
    // WAV->SF2->WAV. Its digest and expected first WAV tone are known.
    const auto externalSf2=out/"first-as-sf2.sf2";
    {std::ofstream f(externalSf2,std::ios::binary|std::ios::trunc);
     f.write(reinterpret_cast<const char*>(active.data()),active.size());
     f.close();if(!f)return fail("SF2 fixture");}
    if(missingSlot){
        std::vector<std::filesystem::path> candidates;
        for(const auto& dir:stagedDirs()){
            if(std::find(beforeStaging.begin(),beforeStaging.end(),dir)!=beforeStaging.end())continue;
            const auto a=dir/"BANKA.SF2",b=dir/"BANKB.SF2";
            if(!std::filesystem::is_regular_file(a)||!std::filesystem::is_regular_file(b))continue;
            const auto aBytes=probeRead(a),bBytes=probeRead(b);
            if(aBytes.empty()||bBytes.empty())continue;
            const bool aActive=aBytes==active,bActive=bBytes==active;
            if(aActive!=bActive)candidates.push_back(aActive?b:a);
        }
        if(candidates.size()!=1)return fail("Missing-slot fixture identity ambiguous");
        // Remove only the proven inactive file in this fresh isolated
        // instance's disposable runtime, never the owner's source bank.
        std::error_code ec;
        if(!std::filesystem::remove(candidates.front(),ec)||ec||
           std::filesystem::exists(candidates.front()))return fail("Missing-slot injection");
        std::cout<<"WAV_MISSING_INACTIVE_SLOT_INJECTED\n";
    }
    if(!sequence("A_to_B",second,true,1,false,missingSlot?35u:8u)||
       !sequence("B_to_C",third,true,2)||
       !sequence("reject_96k",bad,false,0)||
       !sequence("retry_A",first,true,0))return fail("Sequence harness");
    if(!makeWave(first,44100,3)||!sequence("same_path_changed_PCM",first,true,3))
        return fail("Same path changed bytes");
    // The host may stop callbacks while the user is browsing.
    if(!sequence("paused_import",second,true,1,true)||
       !sequence("after_resume",third,true,2))return fail("Stopped-host sequence");
    // ROM button is independent of the picker. Verify previous external
    // bank actually disappears from saved project and a subsequent WAV
    // can still be imported in the very same editor.
    const auto dirty=handler.dirtyCount;click(855,253);
    bool rom=false;const auto until=Clock::now()+std::chrono::seconds(8);
    while(Clock::now()<until){
        if(!tick())return fail("ROM callbacks");
        auto v=state();if(v.size()>=61&&v[4]==6&&probe32(v,25)==0){rom=true;break;}
    }
    if(!settle(64))return fail("ROM settle");
    const bool romPass=rom&&handler.dirtyCount==dirty+1;
    std::cout<<"WAV_REPEAT ROM_restore "<<(romPass?"PASS":"FAIL")<<"\n";if(!romPass)++failures;
    if(!sequence("ROM_to_WAV_again",first,true,3)||
       !sequence("WAV_to_SF2",externalSf2,true,0,false,8,&firstDigest)||
       !sequence("SF2_to_WAV",third,true,2))return fail("ROM/SF2/WAV cross-switch harness");
    if(handler.badDirty)return fail("Dirty wrong thread");
    if(!close())return fail("Close editor");
    DestroyWindow(parent);control->setComponentHandler(nullptr);control->release();
    if(processor->setProcessing(false)!=S::kResultOk||component->setActive(false)!=S::kResultOk||
       component->terminate()!=S::kResultOk)return fail("Teardown");
    processor->release();component->release();factory->release();
    if(!exit())return fail("Module exit");FreeLibrary(module);
    if(missingSlot)std::cout<<"WAV_MISSING_INACTIVE_SLOT_RECOVERY "<<(failures?"FAIL":"PASS")<<"\n";
    std::cout<<"WAV_REPEAT_EXECUTED failures="<<failures<<"\n";
    return failures?1:0;
}
