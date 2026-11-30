#pragma once
#include <cstring>
#include <algorithm>
#include <cstddef>
namespace awe64::guest {
// Existing low-buffer latency is intentionally unchanged. At larger
// blocks the producer can lose more than the old 320-frame guard in a
// single scheduling delay. Add one measured, bounded guard increment;
// no change to the original DSP, queue capacity, or host-demand mode.
inline constexpr std::size_t legacyPrimeFrames(std::size_t hostBlock) noexcept {
    const auto block=std::min<std::size_t>(hostBlock,8192);
    return std::max<std::size_t>(576,block+(block>256?640u:320u));
}
enum class ResidentStartup { Legacy, Resident, Invalid };
// The private resident guest is a paired installation capability. Legacy
// remains available without those assets and for the clocked/offline path.
// A partial installation must not masquerade as the fast path.
inline ResidentStartup selectResidentStartup(const char* overrideMode,
        bool clocked,bool guestPresent,bool extenderPresent) noexcept {
    if(overrideMode){
        if(std::strcmp(overrideMode,"0")==0)return ResidentStartup::Legacy;
        if(std::strcmp(overrideMode,"1")!=0)return ResidentStartup::Invalid;
        return !clocked&&guestPresent&&extenderPresent?ResidentStartup::Resident:ResidentStartup::Invalid;
    }
    if(clocked)return ResidentStartup::Legacy;
    if(guestPresent!=extenderPresent)return ResidentStartup::Invalid;
    return guestPresent?ResidentStartup::Resident:ResidentStartup::Legacy;
}
}
