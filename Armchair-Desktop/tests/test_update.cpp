// The update check: versions, GitHub's release list, picking the file, and checking a download against SHA256SUMS.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include "../core/sha256.h"
#include "../core/update.h"
using namespace arm;
static int bad = 0;
#define CHECK(c)                                               \
    do {                                                       \
        if (!(c)) {                                            \
            std::printf("FAILED line %d: %s\n", __LINE__, #c); \
            bad++;                                             \
        }                                                      \
    } while (0)
int main() {
    // versions
    CHECK(update::compare("0.9.2", "0.9.1") == 1);
    CHECK(update::compare("v0.9.2", "0.9.2") == 0);
    CHECK(update::compare("0.9", "0.9.0") == 0);
    CHECK(update::compare("0.10.0", "0.9.9") == 1);
    CHECK(update::compare("1.0", "0.99.99") == 1);
    CHECK(update::compare("0.9.2-beta", "0.9.2") == 0);
    CHECK(update::compare("nightly", "0.9.2") == -1);
    CHECK(update::compare("nightly", "latest") == 0);
    std::vector<int> v;
    CHECK(update::parse_version("v1.2.3", v) && v.size() == 3 && v[2] == 3);
    CHECK(!update::parse_version("", v) && !update::parse_version("v", v));

    // streaming SHA-256 matches the one-piece version at every length around a block edge, and over many blocks
    CHECK(update::Sha256().hex() == sha256_hex(""));
    {
        update::Sha256 h;
        h.add("abc", 3);
        CHECK(h.hex() == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    }
    for (size_t n : {1u, 54u, 55u, 56u, 57u, 63u, 64u, 65u, 119u, 120u, 128u, 1000u, 100000u}) {
        std::string s;
        for (size_t i = 0; i < n; i++) s += static_cast<char>('a' + (i * 7) % 26);
        update::Sha256 h;
        size_t at = 0, step = 1;
        while (at < s.size()) {  // fed in pieces of growing size
            size_t take = std::min(step, s.size() - at);
            h.add(s.data() + at, take);
            at += take;
            step = step * 2 + 1;
        }
        CHECK(h.hex() == sha256_hex(s));
    }

    // GitHub's list
    std::string body = R"([
      {"tag_name":"v0.9.4","name":"draft","draft":true,"prerelease":false,"assets":[]},
      {"tag_name":"v0.9.3","name":"ArmchairIPTV 0.9.3","body":"Fixes","html_url":"https://github.com/x/y/releases/tag/v0.9.3","prerelease":true,"assets":[
        {"name":"ArmchairIPTV-linux-x86_64.AppImage","browser_download_url":"https://h/l","size":123},
        {"name":"ArmchairIPTV-0.9.3-setup.exe","browser_download_url":"https://h/w","size":456},
        {"name":"ArmchairIPTV-android.apk","browser_download_url":"https://h/a","size":789},
        {"name":"SHA256SUMS","browser_download_url":"https://h/s","size":300},
        {"name":"LICENSE","browser_download_url":"https://h/lic","size":5}]},
      {"tag_name":"v0.9.2","name":"0.9.2","prerelease":false,"assets":[
        {"name":"ArmchairIPTV-android.apk","browser_download_url":"https://h/a2","size":1}]},
      {"tag_name":"nightly","prerelease":false,"assets":[]}
    ])";
    auto list = update::parse_releases(body);
    CHECK(list.size() == 3);  // the draft is left out
    CHECK(list[0].tag == "v0.9.3" && list[0].prerelease && list[0].assets.size() == 5 && list[0].notes == "Fixes");
    CHECK(update::parse_releases("not json").empty() && update::parse_releases("{}").empty());

    {
        auto o = update::pick(list, "0.9.2", "linux", true);
        CHECK(o && o->version == "0.9.3" && o->file.url == "https://h/l" && o->sums.ok() && o->can_install());
        o = update::pick(list, "0.9.2", "windows", true);
        CHECK(o && o->file.name == "ArmchairIPTV-0.9.3-setup.exe" && o->can_install());
        o = update::pick(list, "0.9.2", "android", true);
        CHECK(o && o->file.size == 789);
        CHECK(!update::pick(list, "0.9.2", "linux", false));  // the only newer one is a pre-release
        CHECK(!update::pick(list, "0.9.3", "linux", true));   // already on it
        CHECK(!update::pick(list, "0.9.9", "linux", true));   // ahead of every release
        o = update::pick(list, "0.9.1", "android", false);    // the stable 0.9.2 has an apk but no checksum file
        CHECK(o && o->version == "0.9.2" && o->file.ok() && !o->sums.ok() && !o->can_install());
        o = update::pick(list, "0.9.2", "linux-x86_64", true);
        CHECK(o && o->file.url == "https://h/l");
        o = update::pick(list, "0.9.2", "linux-aarch64", true);  // a Raspberry Pi is never offered the Intel file
        CHECK(o && !o->file.ok() && !o->can_install());
        CHECK(update::matches_platform("linux-aarch64", "ArmchairIPTV-linux-aarch64.AppImage") && !update::matches_platform("linux-x86_64", "ArmchairIPTV-linux-aarch64.AppImage"));
        o = update::pick(list, "0.9.1", "linux", false);      // and no file for Linux at all
        CHECK(o && !o->file.ok() && !o->can_install() && o->release.page.empty());
    }

    // SHA256SUMS
    std::string abc = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    std::string sums = abc + "  ArmchairIPTV-android.apk\n" + std::string(64, 'A') + " *ArmchairIPTV-linux-x86_64.AppImage\r\n" +
                       "short  nothing\n" + abc + "  other name.bin";
    CHECK(update::checksum_for(sums, "ArmchairIPTV-android.apk") == abc);
    CHECK(update::checksum_for(sums, "ArmchairIPTV-linux-x86_64.AppImage") == std::string(64, 'a'));  // lower-cased, * dropped
    CHECK(update::checksum_for(sums, "other name.bin") == abc);
    CHECK(update::checksum_for(sums, "missing") == "");
    CHECK(update::checksum_for(sums, "android.apk") == "");  // the whole name, not the end of one
    CHECK(update::checksum_for("", "x") == "");

    // a file against the list
    auto dir = std::filesystem::temp_directory_path() / "armchair_update_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    {
        std::ofstream(dir / "f.bin", std::ios::binary) << "abc";
    }
    CHECK(update::file_sha256((dir / "f.bin").string()) == abc);
    CHECK(update::file_matches((dir / "f.bin").string(), sums, "ArmchairIPTV-android.apk"));
    CHECK(!update::file_matches((dir / "f.bin").string(), sums, "ArmchairIPTV-linux-x86_64.AppImage"));  // another file's hash
    CHECK(!update::file_matches((dir / "f.bin").string(), sums, "missing"));
    CHECK(!update::file_matches((dir / "none.bin").string(), sums, "ArmchairIPTV-android.apk"));
    std::filesystem::remove_all(dir);

    std::printf(bad ? "update: %d failed\n" : "update: all passed\n", bad);
    return bad ? 1 : 0;
}
