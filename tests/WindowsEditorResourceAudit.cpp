// Separate fresh processes for valid and malformed external description.
#define main unused_legacy_probe_main
#include "WindowsVst3HostPcmSmoke.cpp"
#undef main
int main(int argc,char** argv){
    if(argc!=3)return fail("usage: module.vst3 valid|reject");
    const bool reject=std::strcmp(argv[2],"reject")==0;
    if(!reject&&std::strcmp(argv[2],"valid"))return fail("mode");
    struct Ole {HRESULT status=OleInitialize(nullptr);~Ole(){if(SUCCEEDED(status))OleUninitialize();}} ole;
    if(FAILED(ole.status))return fail("OLE");
    auto module=LoadLibraryExA(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if(!module)return fail("load");
    using Lifecycle=bool(*)();
    using Factory=S::IPluginFactory*(PLUGIN_API*)();
    const auto init=reinterpret_cast<Lifecycle>(GetProcAddress(module,"InitDll"));
    const auto exit=reinterpret_cast<Lifecycle>(GetProcAddress(module,"ExitDll"));
    const auto factoryFn=reinterpret_cast<Factory>(GetProcAddress(module,"GetPluginFactory"));
    if(!init||!exit||!factoryFn||!init())return fail("module init");
    auto* factory=factoryFn();S::PClassInfo ci{};
    if(!factory||factory->getClassInfo(0,&ci)!=S::kResultOk)return fail("factory");
    MinimalHostApplication host;
    V::IComponent* component=nullptr;V::IEditController* control=nullptr;
    if(factory->createInstance(ci.cid,V::IComponent::iid,reinterpret_cast<void**>(&component))!=S::kResultOk||
       !component||component->initialize(&host)!=S::kResultOk||
       component->queryInterface(V::IEditController::iid,reinterpret_cast<void**>(&control))!=S::kResultOk||!control)
        return fail("component");
    HWND parent=CreateWindowExW(0,L"STATIC",L"UIDESC audit",WS_OVERLAPPEDWINDOW,0,0,1050,780,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!parent)return fail("parent");
    NativeEditorFrame frame(parent);
    bool pass=true;
    for(unsigned i=0;i<3;++i){
        auto* view=control->createView(V::ViewType::kEditor);
        if(reject){if(view){view->release();pass=false;}if(GetWindow(parent,GW_CHILD))pass=false;}
        else {
            if(!view||view->setFrame(&frame)!=S::kResultOk){pass=false;break;}
            const auto attached=view->attached(parent,S::kPlatformTypeHWND);
            S::ViewRect sz{};
            if(attached!=S::kResultOk){view->release();pass=false;break;}
            pass=pass&&view->getSize(&sz)==S::kResultOk&&sz.right-sz.left==1000&&sz.bottom-sz.top==708&&GetWindow(parent,GW_CHILD);
            if(view->removed()!=S::kResultOk||view->setFrame(nullptr)!=S::kResultOk)pass=false;
            view->release();if(GetWindow(parent,GW_CHILD))pass=false;
        }
    }
    DestroyWindow(parent);control->release();component->terminate();component->release();factory->release();
    if(!exit())return fail("module exit");FreeLibrary(module);
    std::cout<<"UIDESC "<<argv[2]<<" "<<(pass?"PASS":"FAIL")<<"\n";
    return pass?0:1;
}
