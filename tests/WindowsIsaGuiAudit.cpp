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
    S::MemoryStream input(saved.data(),saved.size()),before;
    if(component->setState(&input)!=S::kResultOk||component->getState(&before)!=S::kResultOk||
       before.getSize()!=static_cast<S::TSize>(saved.size())||
       std::memcmp(before.getData(),saved.data(),saved.size()))return fail("Exact WAV state precondition");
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
    auto drag=[&](int dy){
        const auto start=xy(890,679),end=xy(890,679+dy);
        SendMessageW(surface,WM_MOUSEMOVE,0,start);
        SendMessageW(surface,WM_LBUTTONDOWN,MK_LBUTTON,start);
        SendMessageW(surface,WM_MOUSEMOVE,MK_LBUTTON,end);
        SendMessageW(surface,WM_LBUTTONUP,0,end);
    };
    auto screenshot=[&](const wchar_t* name){
        if(!settle(5))return false;
        RedrawWindow(surface,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
        pump();return captureEditorBitmap(surface,(out/name).c_str());
    };
    if(!open()||!screenshot(L"base.bmp"))return fail("Base GUI image");
    handler.arm();
    drag(-85);
    if(!screenshot(L"middle.bmp"))return fail("Dim middle");
    drag(-190);
    if(!screenshot(L"dark.bmp"))return fail("Dim max");
    if(!close()||!open()||!screenshot(L"reopen.bmp"))return fail("Dim reopen");
    // Drag down to the physical zero end (rather than relying on OS key state).
    // Horizontal left movement contributes 0.25 per pixel; 800 px is sufficient.
    {const auto start=xy(890,679),end=xy(70,679);
     SendMessageW(surface,WM_MOUSEMOVE,0,start);
     SendMessageW(surface,WM_LBUTTONDOWN,MK_LBUTTON,start);
     SendMessageW(surface,WM_MOUSEMOVE,MK_LBUTTON,end);
     SendMessageW(surface,WM_LBUTTONUP,0,end);}
    if(!screenshot(L"reset.bmp"))return fail("Dim reset");
    Bmp base(out/"base.bmp"),mid(out/"middle.bmp"),dark(out/"dark.bmp"),
        reopen(out/"reopen.bmp"),reset(out/"reset.bmp");
    if(!base.w||!mid.w||!dark.w||!reopen.w||!reset.w)return fail("Invalid BMP evidence");
    auto board=[&](const Bmp& a,const Bmp& b){return region(a,b,40,58,309,207);};
    auto lcd=region(base,dark,374,102,725,156);
    auto isa=region(base,dark,180,672,470,696);
    auto m=board(base,mid),d=board(base,dark),re=board(dark,reopen),zero=board(base,reset);
    std::cout<<"PCB_PIXEL_RATIOS MID="<<m.first<<" DARK="<<d.first
             <<" LCD_DELTA="<<lcd.second<<" ISA_DELTA="<<isa.second
             <<" REOPEN_DELTA="<<re.second<<" ZERO_DELTA="<<zero.second<<"\n";
    if(!(m.first>.55&&m.first<.85&&d.first>.25&&d.first<.60&&
         lcd.second<3.&&isa.second<3.&&re.second<3.&&zero.second<3.))
        return fail("Dim pixel/unchanged LCD/contact/reopen/reset oracle");
    if(handler.invalid||handler.dirtyCount||handler.badDirty)return fail("GUI-only dim sent host edit/dirty");
    std::cout<<"PCB_DIM_NATIVE_PIXELS_REOPEN_RESET_PASS\n";
    // The single-threaded host deliberately stopped calling process during
    // synchronous screenshot captures. Reset the paused capture epoch, as
    // a real host does, instead of measuring an artificial FIFO of stale
    // PCM. Keep the product module and all pitch/level thresholds unchanged.
    if(processor->setProcessing(false)!=S::kResultOk)return fail("Pause after visual tests");
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    if(processor->setProcessing(true)!=S::kResultOk)return fail("Resume after visual tests");
    next=Clock::now();
    if(!settle(64))return fail("Resume priming");
    // No MIDI sent by clicking outside the four contact zones.
    click(510,680);
    if(!settle(12))return fail("Outside click");
    constexpr double pi=3.14159265358979323846;
    // Mandatory actual host note positive control before ISA; if silent,
    // classify the fixture/transport as unqualified, not an ISA failure.
    if(!tick(true,false,60))return fail("Host note positive control");
    double controlEnergy[2]{};
    for(unsigned i=0;i<48;++i){
        if(!tick())return fail("Host positive callback");
        if(i>=12&&i<40)for(unsigned k=0;k<512;++k){
            controlEnergy[0]+=double(l[k])*l[k];controlEnergy[1]+=double(r[k])*r[k];
        }
    }
    const auto leftRms=std::sqrt(controlEnergy[0]/(28.*512.));
    const auto rightRms=std::sqrt(controlEnergy[1]/(28.*512.));
    std::cout<<"HOST_NOTE_POSITIVE_CONTROL RMS_L="<<leftRms<<" RMS_R="<<rightRms<<"\n";
    if(leftRms<.002||rightRms<.002)return fail("Host note positive control silent; fixture or transport not qualified");
    if(!tick(false,true,60)||!settle(120))return fail("Host positive release");
    const std::array<int,4> xs{245,390,630,760};
    for(unsigned note=0;note<4;++note){
        click(xs[note],684);
        const double factor=std::pow(2.,double(int(note)-2));
        double energy[2]{},signal[2]{},wrong[2]{},tail[2]{};
        // Six disjoint 4096-frame windows, each independent of absolute phase.
        for(unsigned window=0;window<6;++window){
            double re[2]{},im[2]{},loR[2]{},loI[2]{},hiR[2]{},hiI[2]{};
            for(unsigned block=0;block<8;++block){
                if(!tick())return fail("ISA callback");
                for(unsigned c=0;c<2;++c){
                    const auto& buf=c?r:l;
                    for(unsigned k=0;k<512;++k){
                        const auto t=block*512+k;const double v=buf[k];
                        const double p=2*pi*(c?735.:441.)*factor*t/44100.;
                        energy[c]+=v*v;re[c]+=v*std::cos(p);im[c]+=v*std::sin(p);
                        loR[c]+=v*std::cos(p*.5);loI[c]+=v*std::sin(p*.5);
                        hiR[c]+=v*std::cos(p*2.);hiI[c]+=v*std::sin(p*2.);
                    }
                }
            }
            for(unsigned c=0;c<2;++c){
                signal[c]+=re[c]*re[c]+im[c]*im[c];
                wrong[c]+=loR[c]*loR[c]+loI[c]*loI[c]+hiR[c]*hiR[c]+hiI[c]*hiI[c];
            }
        }
        // Capture the release tail well after the 600 ms MIDI deadline.
        for(unsigned block=0;block<104;++block){
            if(!tick())return fail("ISA release callback");
            if(block>=80)for(unsigned k=0;k<512;++k){
                tail[0]+=double(l[k])*l[k];tail[1]+=double(r[k])*r[k];
            }
        }
        for(unsigned c=0;c<2;++c){
            const auto rms=std::sqrt(energy[c]/(6.*4096.)),late=std::sqrt(tail[c]/(24.*512.));
            const auto ratio=signal[c]/std::max(wrong[c],1.e-20);
            const auto fraction=2.*signal[c]/std::max(4096.*energy[c],1.e-20);
            std::cout<<"ISA_PCM NOTE="<<36+12*note<<" CHANNEL="<<c<<" RMS="<<rms
                     <<" RELEASE="<<late<<" OCTAVE_RATIO="<<ratio<<" TONE_FRACTION="<<fraction<<"\n";
            if(rms<.002||ratio<6.||fraction<.20||late>.002||late>rms*.1)
                return fail("ISA wrong pitch/silent/stuck note");
        }
    }
    // Collision: preview C3 is released before an independent host C3.
    click(xs[2],684);if(!settle(12)||!tick(true,false,60))return fail("Host collision");
    click(xs[0],684);if(!settle(12)||!tick(false,true,60)||!settle(120))return fail("Host priority");
    // Replacement and closing the editor: note-off must precede the next on.
    click(xs[0],684);if(!settle(12))return fail("ISA replace first");
    click(xs[3],684);if(!settle(12)||!close()||!settle(120))return fail("ISA close cancellation");
    // Ordinary host audio must remain independent of preview state.
    if(!tick(true,false,48)||!settle(12)||!tick(false,true,48)||!settle(120))
        return fail("Host after editor close");
    S::MemoryStream after;
    if(component->getState(&after)!=S::kResultOk||after.getSize()!=before.getSize()||
       std::memcmp(after.getData(),before.getData(),before.getSize())||handler.invalid||
       handler.dirtyCount||handler.badDirty)return fail("GUI-only state/host side effects");
    DestroyWindow(parent);
    control->setComponentHandler(nullptr);control->release();
    if(processor->setProcessing(false)!=S::kResultOk||component->setActive(false)!=S::kResultOk||
       component->terminate()!=S::kResultOk)return fail("Teardown");
    processor->release();component->release();factory->release();
    if(!exit())return fail("Module exit");FreeLibrary(module);
    if(!original){
        // Synthetic engine writes the actual bytes delivered through the ABI.
        // Compare independently expected order; no private plugin introspection.
        std::ifstream log(out/"midi.txt");
        std::vector<std::array<unsigned,3>> actual;
        unsigned s=0,p=0,v=0;
        while(log>>s>>p>>v)if((s&0xf0u)==0x80u||(s&0xf0u)==0x90u)actual.push_back({s,p,v});
        std::vector<std::array<unsigned,3>> expected;
        auto pair=[&](unsigned key){expected.push_back({0x90,key,100});expected.push_back({0x80,key,0});};
        pair(60); // independent host positive control
        for(auto key:{36u,48u,60u,72u})pair(key);
        pair(60);pair(60);pair(36);pair(72);pair(48);
        if(actual!=expected){
            for(auto e:actual)std::cerr<<"ACTUAL_MIDI "<<e[0]<<" "<<e[1]<<" "<<e[2]<<"\n";
            return fail("Independent exact ISA/host note order");
        }
        std::cout<<"ISA_EXACT_ABI_NOTE_ORDER_PASS (synthetic engine only)\n";
    }
    std::cout<<(original?"ISA_ORIGINAL_CREATIVE_WAV_NATIVE_PASS":"ISA_NATIVE_GUI_SYNTHETIC_PCM_PASS")<<"\n";
    return 0;
}
