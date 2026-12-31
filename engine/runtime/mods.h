// The player's mods: <save dir>/<title id>/mods/<name>/romfs/<the game's path> (or <name>/<title id>/romfs, or
// <name>/luma/titles/<title id>/romfs, as mods for Luma3DS and emulators are packed). A mod replaces or adds RomFS
// files; it is on unless settings.ini says mod.<name>=0, and a change applies at the next launch. Where two mods
// change the same file, the last one in alphabetical order wins. Code patches (code.ips, code.bin, ...) cannot
// work: the game's code is recompiled.
//
// Nothing here depends on the rest of the engine (planetport/prova_mods.py tests it alone). All strings are UTF-8.
#pragma once
#include <cstdint>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace mods {

struct Warning {
    std::string en, it;
};
struct Mod {
    std::string name;  // its folder's name
    bool on = false;
    int files = 0;  // RomFS files it has
    std::vector<Warning> warnings;
};
struct File {
    std::string path;  // in the RomFS: "/dir/file"
    std::string host;  // the file served in its place
    std::string mod;
};
struct Scan {
    std::vector<Mod> mods;    // in alphabetical order
    std::vector<File> files;  // what the mods that are on change, one entry per path
    std::vector<std::string> log;
};
// `off`: the names of the mods turned off
Scan scan(const std::string &folder, uint64_t title, const std::vector<std::string> &off);

// The RomFS image the game reads with the files in: the original one, plus what was changed. Replaced files keep the
// original tables, patched; new files or folders need new tables, placed past the end and named by the header. The
// files' data is past the end too, read from the host files.
class Image {
public:
    using Reader = std::function<int64_t(uint64_t off, void *buf, size_t n)>;  // the original romfs.bin
    void open(Reader base, uint64_t size, const std::vector<File> &files, std::vector<std::string> &log);
    uint64_t size() const { return end; }
    int64_t read(uint64_t off, void *buf, size_t n);

private:
    struct Patch {
        uint64_t off;
        std::vector<uint8_t> bytes;
    };
    struct Extra {
        uint64_t off, size;
        std::vector<uint8_t> memory;  // new tables...
        std::string host;             // ...or a mod's file
    };
    Reader base;
    uint64_t base_size = 0, end = 0;
    std::vector<Patch> patches;  // over the original image
    std::vector<Extra> extras;   // past it, sorted by offset
    std::mutex mx;
    std::ifstream file;  // the mod's file read last (hundreds of them cannot all stay open)
    std::string file_path;
};

}  // namespace mods
