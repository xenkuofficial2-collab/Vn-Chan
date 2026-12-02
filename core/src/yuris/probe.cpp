#include "nyan/yuris/probe.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "nyan/common/bytes.hpp"

namespace nyan::yuris {
namespace {

constexpr uint64_t kYpfHeaderSize = 0x20;
constexpr uint32_t kMaxYpfEntries = 99'999;
constexpr uint64_t kMinimumEntrySize = 27;  // name-length byte + fixed Meta22 fields

bool isYpfFile(const RandomAccessFile& file) {
    if (file.size() < kYpfHeaderSize) return false;

    const Bytes header = file.readAt(0, static_cast<size_t>(kYpfHeaderSize));
    if (header[0] != 'Y' || header[1] != 'P' || header[2] != 'F' || header[3] != 0) return false;

    const uint32_t version = readLE32(header.data() + 4);
    const uint32_t count = readLE32(header.data() + 8);
    const uint32_t dataStart = readLE32(header.data() + 12);
    if (count == 0 || count > kMaxYpfEntries) return false;

    // Every index entry consumes at least 27 bytes, even with an empty name.
    // Check with division to avoid integer overflow on malformed counts.
    const uint64_t availableAfterHeader = file.size() - kYpfHeaderSize;
    if (static_cast<uint64_t>(count) > availableAfterHeader / kMinimumEntrySize) return false;

    // In newer packages dataStart is an absolute offset; older packages store
    // the index-block size. Both must point inside the file and be large enough
    // to contain the minimum index. Do not infer a precise layout from version
    // alone: the runtime performs the full profile/structure validation.
    if (dataStart == 0 || dataStart > file.size()) return false;
    if (version >= 300) {
        if (dataStart < kYpfHeaderSize + static_cast<uint64_t>(count) * kMinimumEntrySize) return false;
    } else if (dataStart < static_cast<uint64_t>(count) * kMinimumEntrySize) {
        return false;
    }

    return true;
}

bool hasYpfIn(const GameFolder& folder, const std::vector<std::string>& names, const std::string& prefix) {
    for (const std::string& name : names) {
        if (toLowerAscii(name).size() < 4 || toLowerAscii(name).substr(toLowerAscii(name).size() - 4) != ".ypf") {
            continue;
        }
        auto file = folder.open(prefix.empty() ? name : prefix + "/" + name);
        if (file && isYpfFile(*file)) return true;
    }
    return false;
}

}  // namespace

bool isGameFolderCandidate(const GameFolder& folder) {
    // YU-RIS commonly stores packages at the root or under pac/. A filename
    // suffix alone is deliberately insufficient: validate the YPF header.
    if (hasYpfIn(folder, folder.list(), "")) return true;
    return hasYpfIn(folder, folder.listDir("pac"), "pac");
}

}  // namespace nyan::yuris
