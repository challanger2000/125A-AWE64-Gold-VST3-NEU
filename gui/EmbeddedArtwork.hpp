#pragma once
#include "EmbeddedArtworkIds.h"
#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/platform/platformfactory.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <array>
namespace AWE125 {
struct EmbeddedArtwork {
    unsigned id, width, height;
};
inline constexpr EmbeddedArtwork faceplateArtwork{AWE64_ART_FACEPLATE,1000,708};
inline constexpr EmbeddedArtwork buttonArtwork{AWE64_ART_BUTTONS,596,88};
inline constexpr EmbeddedArtwork standardKnobArtwork{AWE64_ART_KNOB_STANDARD,58,1914};
inline constexpr EmbeddedArtwork masterKnobArtwork{AWE64_ART_KNOB_MASTER,134,4422};
inline VSTGUI::CBitmap* loadEmbeddedArtwork(EmbeddedArtwork art) {
    // Resolve the plugin's own module, never the DAW executable or a
    // different plugin. The address belongs to this linked VST3 image.
    static int moduleAnchor=0;
    HMODULE module=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCWSTR>(&moduleAnchor),&module))
        return nullptr;
    const auto resource=FindResourceW(module,MAKEINTRESOURCEW(art.id),L"PNG");
    if(!resource)return nullptr;
    const DWORD size=SizeofResource(module,resource);
    const auto handle=LoadResource(module,resource);
    if(!size||!handle)return nullptr;
    const auto* bytes=LockResource(handle);
    if(!bytes)return nullptr;
    auto decoded=VSTGUI::getPlatformFactory().createBitmapFromMemory(bytes,size);
    if(!decoded||decoded->getSize().x!=art.width||decoded->getSize().y!=art.height||
       decoded->getScaleFactor()!=1.)return nullptr;
    return new VSTGUI::CBitmap(decoded);
}
inline bool embeddedArtworkAvailable() {
    // Missing or undecodable artwork must fail editor creation, not
    // silently display a fallback as though the approved GUI opened.
    for(const auto art:std::array{faceplateArtwork,buttonArtwork,standardKnobArtwork,masterKnobArtwork}){
        auto* bitmap=loadEmbeddedArtwork(art);
        if(!bitmap)return false;
        bitmap->forget();
    }
    return true;
}
}
