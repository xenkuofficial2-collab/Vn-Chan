// YU-RIS package probing tests use synthetic headers only; no game assets are needed.

#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "nyan/common/bytes.hpp"
#include "nyan/common/error.hpp"
#include "nyan/common/file_source.hpp"
#include "nyan/yuris/probe.hpp"

namespace {
using nyan::Bytes;
int failures = 0;

#define CHECK(condition) do { if (!(condition)) { \
    std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); ++failures; \
} } while (0)

class MemoryFile final : public nyan::RandomAccessFile {
public:
    explicit MemoryFile(Bytes bytes) : bytes_(std::move(bytes)) {}
    uint64_t size() const override { return bytes_.size(); }
    void readAt(uint64_t offset, void* dst, size_t length) const override {
        if (offset > bytes_.size() || length > bytes_.size() - static_cast<size_t>(offset)) {
            nyan::fail("synthetic file read out of range");
        }
        std::memcpy(dst, bytes_.data() + offset, length);
    }
private:
    Bytes bytes_;
};

class MemoryFolder final : public nyan::GameFolder {
public:
    void add(const std::string& path, Bytes data) { files_[path] = std::move(data); }
    std::vector<std::string> list() const override {
        std::vector<std::string> out;
        for (const auto& [path, data] : files_) if (path.find('/') == std::string::npos) out.push_back(path);
        return out;
    }
    std::vector<std::string> listDir(const std::string& sub) const override {
        std::vector<std::string> out;
        for (const auto& [path, data] : files_) {
            const auto slash = path.find('/');
            if (slash != std::string::npos && nyan::toLowerAscii(path.substr(0, slash)) == nyan::toLowerAscii(sub)) {
                out.push_back(path.substr(slash + 1));
            }
        }
        return out;
    }
    std::unique_ptr<nyan::RandomAccessFile> open(const std::string& name) const override {
        const std::string want = nyan::toLowerAscii(name);
        for (const auto& [path, data] : files_) {
            if (nyan::toLowerAscii(path) == want) return std::make_unique<MemoryFile>(data);
        }
        return nullptr;
    }
    std::string displayName() const override { return "synthetic-yuris"; }
private:
    std::map<std::string, Bytes> files_;
};

Bytes ypfHeader(uint32_t version = 495, uint32_t count = 1, uint32_t dataStart = 59, size_t size = 59) {
    Bytes out(size, 0);
    if (out.size() >= 4) std::memcpy(out.data(), "YPF\0", 4);
    if (out.size() >= 8) nyan::writeLE32(out.data() + 4, version);
    if (out.size() >= 12) nyan::writeLE32(out.data() + 8, count);
    if (out.size() >= 16) nyan::writeLE32(out.data() + 12, dataStart);
    return out;
}

void testRootPackage() {
    MemoryFolder folder;
    folder.add("DATA.YPF", ypfHeader());
    CHECK(nyan::yuris::isGameFolderCandidate(folder));
}

void testPacPackage() {
    MemoryFolder folder;
    folder.add("pac/voice.ypf", ypfHeader());
    CHECK(nyan::yuris::isGameFolderCandidate(folder));
}

void testRejectsFalsePositives() {
    MemoryFolder wrongMagic;
    wrongMagic.add("data.ypf", Bytes(59, 0x41));
    CHECK(!nyan::yuris::isGameFolderCandidate(wrongMagic));

    MemoryFolder truncated;
    truncated.add("data.ypf", Bytes{'Y', 'P', 'F', 0});
    CHECK(!nyan::yuris::isGameFolderCandidate(truncated));

    MemoryFolder impossibleCount;
    impossibleCount.add("data.ypf", ypfHeader(495, 100, 59, 59));
    CHECK(!nyan::yuris::isGameFolderCandidate(impossibleCount));

    MemoryFolder impossibleIndex;
    impossibleIndex.add("data.ypf", ypfHeader(495, 1, 32, 32));
    CHECK(!nyan::yuris::isGameFolderCandidate(impossibleIndex));

    MemoryFolder empty;
    CHECK(!nyan::yuris::isGameFolderCandidate(empty));
}

void testLegacyHeaderCandidate() {
    // Legacy packages store an index-block size rather than an absolute data offset.
    MemoryFolder folder;
    folder.add("legacy.ypf", ypfHeader(247, 1, 27, 59));
    CHECK(nyan::yuris::isGameFolderCandidate(folder));
}
}  // namespace

int main() {
    testRootPackage();
    testPacPackage();
    testRejectsFalsePositives();
    testLegacyHeaderCandidate();
    if (failures) std::printf("%d YU-RIS probe test(s) failed\n", failures);
    else std::puts("All YU-RIS probe tests passed");
    return failures ? 1 : 0;
}
