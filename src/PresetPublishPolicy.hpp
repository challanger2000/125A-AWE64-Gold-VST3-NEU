#pragma once
#include <cstdint>
namespace awe64::guest {
// A manual editor bank change starts at the first available preset.
// Recall and reactivation retain a valid selection; their caller owns recall.
constexpr std::uint8_t publishedProgram(std::uint8_t current,
                                        std::uint8_t first,
                                        bool currentAvailable,
                                        bool manualEditorChange) noexcept {
    return manualEditorChange || !currentAvailable ? first : current;
}
}
