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
    // Previously measured normal host note is the positive control. Use
    // both normal and prefetch callbacks, which VST3 allows to alternate
    // without setupProcessing. Keep test timing identical.
    auto rmsWindow=[&](){
        double sum[2]{};
        for(unsigned b=0;b<48;++b){
            if(!tick())return std::array<double,2>{-1.,-1.};
            if(b>=12&&b<40)for(unsigned k=0;k<512;++k){
                sum[0]+=double(l[k])*l[k];sum[1]+=double(r[k])*r[k];
            }
        }
        return std::array<double,2>{std::sqrt(sum[0]/(28.*512.)),std::sqrt(sum[1]/(28.*512.))};
    };
    auto audible=[](const auto& a){return a[0]>.002&&a[1]>.002;};
    auto print=[](const char* name,const auto& a){std::cout<<name<<" L="<<a[0]<<" R="<<a[1]<<"\n";};
    click(630,684);
    const auto normal=rmsWindow();print("AUDIT_REALTIME_PREVIEW",normal);
    if(!audible(normal)||!settle(120))return fail("Realtime preview control");
    data.processMode=V::kPrefetch;
    if(!tick(true,false,60))return fail("Prefetch host control");
    const auto preHost=rmsWindow();print("AUDIT_PREFETCH_HOST_NOTE",preHost);
    if(!audible(preHost)||!tick(false,true,60)||!settle(120))return fail("Prefetch host audio control");
    click(630,684);
    const auto prePreview=rmsWindow();print("AUDIT_PREFETCH_PREVIEW",prePreview);
    if(prePreview[0]<0.||prePreview[1]<0.||!settle(120))return fail("Prefetch preview callbacks");
    data.processMode=V::kRealtime;
    click(630,684);
    const auto afterPreview=rmsWindow();print("AUDIT_REALTIME_PREVIEW_AFTER",afterPreview);
    if(!audible(afterPreview)||!settle(120))return fail("Realtime post-control");
    const bool prefetchPass=audible(prePreview);
    std::cout<<"AUDIT_A31_PREFETCH_PREVIEW "<<(prefetchPass?"PASS":"FAIL")<<"\n";
    if(!close())return fail("Close before bus test");
    // Active bus baseline already emitted genuine PCM. Deactivation and
    // reactivation are legal lifecycle operations. For an inactive output,
    // VST3 permits null sample buffer addresses. Even a nonnull buffer is
    // not authorization to overwrite an inactive bus.
    if(processor->setProcessing(false)!=S::kResultOk||
       component->setActive(false)!=S::kResultOk||
       component->activateBus(V::kAudio,V::kOutput,0,false)!=S::kResultOk||
       processor->setupProcessing(setup)!=S::kResultOk||
       component->setActive(true)!=S::kResultOk||
       processor->setProcessing(true)!=S::kResultOk)return fail("Inactive bus lifecycle");
    events.setEnabled(false);
    float* inactive[2]={nullptr,nullptr};
    output.channelBuffers32=inactive;output.silenceFlags=0;
    const auto nullResult=processor->process(data);
    output.channelBuffers32=channels;output.silenceFlags=2;
    l.fill(.123456f);r.fill(-.345678f);
    const auto sentinelResult=processor->process(data);
    const bool preserved=std::all_of(l.begin(),l.end(),[](float x){return x==.123456f;})&&
                         std::all_of(r.begin(),r.end(),[](float x){return x==-.345678f;})&&output.silenceFlags==2;
    const bool busPass=nullResult==S::kResultOk&&sentinelResult==S::kResultOk&&preserved;
    std::cout<<"AUDIT_A32_INACTIVE_OUTPUT "<<(busPass?"PASS":"FAIL")<<" NULL_RESULT="<<nullResult
             <<" NONNULL_RESULT="<<sentinelResult<<" SENTINELS_PRESERVED="<<preserved
             <<" FIRST_L="<<l[0]<<" FIRST_R="<<r[0]<<" FLAGS="<<output.silenceFlags<<"\n";
    S::MemoryStream after;
    if(component->getState(&after)!=S::kResultOk||after.getSize()!=before.getSize()||
       std::memcmp(after.getData(),before.getData(),before.getSize())||handler.invalid||
       handler.dirtyCount||handler.badDirty)return fail("Unexpected host state side effects");
    DestroyWindow(parent);
    control->setComponentHandler(nullptr);control->release();
    if(processor->setProcessing(false)!=S::kResultOk||component->setActive(false)!=S::kResultOk||
       component->terminate()!=S::kResultOk)return fail("Teardown");
    processor->release();component->release();factory->release();
    if(!exit())return fail("Module exit");FreeLibrary(module);
    std::cout<<"AUDIT_A31_A32_EXECUTED failures="<<(!prefetchPass+!busPass)<<"\n";
    return prefetchPass&&busPass?0:1;
}
