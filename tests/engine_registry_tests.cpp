// Engine registry and folder-detection regression tests. Run via ctest.

#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "nyan/common/engine.hpp"

namespace {

int failures = 0;

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::printf("FAIL %s:%d: %s\\n", __FILE__, __LINE__, #condition); \
        ++failures; \
    } \
} while (false)

class ListedFolder final : public nyan::GameFolder {
public:
    explicit ListedFolder(std::vector<std::string> names = {}) : names_(std::move(names)) {}

    std::vector<std::string> list() const override { return names_; }
    std::unique_ptr<nyan::RandomAccessFile> open(const std::string&) const override { return nullptr; }
    std::string displayName() const override { return "engine-registry-test"; }

private:
    std::vector<std::string> names_;
};

void testEngineNames() {
    CHECK(std::string(nyan::engineName(nyan::Engine::CatSystem2)) == "CatSystem2");
    CHECK(std::string(nyan::engineName(nyan::Engine::WA2)) == "WA2");
    CHECK(std::string(nyan::engineName(nyan::Engine::Diesel)) == "Diesel");
}

void testUnknownAndEmptyFolders() {
    const ListedFolder empty;
    CHECK(!nyan::detectEngine(empty).has_value());

    const ListedFolder unrelated({"readme.txt", "background.png", "config.ini"});
    CHECK(!nyan::detectEngine(unrelated).has_value());
}

void testCatSystemExtensionMatching() {
    const ListedFolder lower({"story.int"});
    const ListedFolder upper({"STORY.INT"});
    CHECK(nyan::detectEngine(lower) == nyan::Engine::CatSystem2);
    CHECK(nyan::detectEngine(upper) == nyan::Engine::CatSystem2);
}

void testArchiveNamesAloneAreNotEnough() {
    // WA2 and Diesel probes must validate archive contents, not trust filenames.
    const ListedFolder fakeWa2({"script.pak"});
    const ListedFolder fakeDiesel({"script.npk", "system.npk"});
    CHECK(!nyan::detectEngine(fakeWa2).has_value());
    CHECK(!nyan::detectEngine(fakeDiesel).has_value());
}

void testSpecificProbePrecedenceOverExtensionFallback() {
    // Invalid archive lookalikes must not mask the existing CatSystem2 fallback.
    const ListedFolder mixed({"script.pak", "script.npk", "story.int"});
    CHECK(nyan::detectEngine(mixed) == nyan::Engine::CatSystem2);
}

}  // namespace

int main() {
    testEngineNames();
    testUnknownAndEmptyFolders();
    testCatSystemExtensionMatching();
    testArchiveNamesAloneAreNotEnough();
    testSpecificProbePrecedenceOverExtensionFallback();

    if (failures) std::printf("%d engine registry test(s) failed\\n", failures);
    else std::puts("All engine registry tests passed");
    return failures ? 1 : 0;
}
