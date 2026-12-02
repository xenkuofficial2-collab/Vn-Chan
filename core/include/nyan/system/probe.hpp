#pragma once

#include <optional>
#include <string>
#include <vector>

namespace nyan::system {

// Classification only. A family must not be exposed by detectEngine() until
// its corresponding runtime can create a working render::Session.
enum class Family {
    System1To3,
    System35To39,
    System4,
};

// Classify a folder from its top-level filenames. This does not open game data
// and deliberately does not claim that a runtime is available.
std::optional<Family> classifyFiles(const std::vector<std::string>& fileNames);

}  // namespace nyan::system
