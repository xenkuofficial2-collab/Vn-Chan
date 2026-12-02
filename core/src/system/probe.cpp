#include "nyan/system/probe.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>
#include <unordered_set>

namespace nyan::system {
namespace {

std::string lowerAscii(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool endsWith(std::string_view value, std::string_view suffix) {
    return value.size() >= suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

}  // namespace

std::optional<Family> classifyFiles(const std::vector<std::string>& fileNames) {
    std::unordered_set<std::string> names;
    names.reserve(fileNames.size());
    for (const auto& name : fileNames) names.insert(lowerAscii(name));

    // System 4 launch/config markers and compiled AIN scripts are stronger
    // evidence than older-generation archive names.
    const bool system4Launch = names.contains("system40.ini") ||
                               names.contains("alicestart.ini") ||
                               names.contains("alicestart2.ini") ||
                               names.contains("alicestart.chs");
    const bool hasChsConfig = names.contains("alicestart.chs") || names.contains("chs.tbl");
    const bool system4Code = std::any_of(names.begin(), names.end(), [&](const std::string& name) {
        if (endsWith(name, ".ain") && name != "system39.ain") return true;
        return hasChsConfig && endsWith(name, ".chs") && name != "alicestart.chs";
    });
    if (system4Launch || system4Code) return Family::System4;

    // System 3.5–3.9 commonly has ALD scenario files or System39 metadata.
    const bool system35 = names.contains("system39.ini") || names.contains("system39.ain") ||
                          names.contains("adisk.ald") ||
                          std::any_of(names.begin(), names.end(), [](const std::string& name) {
                              return endsWith(name, "sa.ald") || endsWith(name, "sa_chs.ald");
                          });
    if (system35) return Family::System35To39;

    // The older DAT layout requires evidence from both archive groups.
    const bool dataDisk = names.contains("adisk.dat") || names.contains("gdisk.dat") ||
                          names.contains("agame.dat");
    const bool graphicsDisk = names.contains("acg.dat") || names.contains("acg0.dat") ||
                              names.contains("acg3.dat");
    if (dataDisk && graphicsDisk) return Family::System1To3;

    return std::nullopt;
}

}  // namespace nyan::system
