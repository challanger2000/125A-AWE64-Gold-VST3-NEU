#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>
namespace awe64::guest {
// This helper operates only on the two known private DOS guest images.
// The caller MUST authenticate the complete input AND resulting image.
// No original executable or library is distributed with this code.
namespace capacity_detail {
inline std::uint32_t readLE(const std::vector<std::uint8_t>& image, std::size_t offset, unsigned width) noexcept {
    std::uint32_t value=0;
    for(unsigned i=0;i<width;++i)value|=std::uint32_t(image[offset+i])<<(8*i);
    return value;
}
inline void writeLE(std::vector<std::uint8_t>& image, std::size_t offset, unsigned width, std::uint32_t value) noexcept {
    for(unsigned i=0;i<width;++i)image[offset+i]=static_cast<std::uint8_t>(value>>(8*i));
}
constexpr std::uint32_t growth=88u*4u;
}
inline bool expandCreativeGeneratorCapacity(std::vector<std::uint8_t>& image, bool resident) noexcept {
    using namespace capacity_detail;
    if(image.size()!=(resident?74708u:40197u))return false;
    const std::size_t frame=resident?22845u:7921u;
    const unsigned width=resident?4u:2u;
    const std::array<std::size_t,2> guards=resident?std::array<std::size_t,2>{23145,24216}:std::array<std::size_t,2>{8225,8492};
    const std::array<std::size_t,16> residentOffsets{23131,23138,23563,23576,23601,23614,23653,23666,23730,23743,23759,23772,23809,23822,24202,24209};
    const std::array<std::size_t,30> driverOffsets{7942,7961,7965,8037,8123,8142,8247,8383,8402,8509,8630,8680,8756,8760,8767,8933,8937,8954,8987,8991,8998,9017,9021,9038,9072,9076,9083,9103,9107,9124};
    for(auto offset:guards)if(image[offset]!=40u)return false;
    // All displacement operands belong to the relocated stack array/locals.
    // Full input authentication at the call site is mandatory.
    writeLE(image,frame,width,readLE(image,frame,width)+growth);
    if(resident)for(auto offset:residentOffsets)writeLE(image,offset,width,readLE(image,offset,width)-growth);
    else for(auto offset:driverOffsets)writeLE(image,offset,width,readLE(image,offset,width)-growth);
    // Signed immediate: reject 127 and above rather than encode 128 as -128.
    for(auto offset:guards)image[offset]=127u;
    return true;
}
}
