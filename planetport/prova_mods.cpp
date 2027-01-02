// Apre un RomFS con le mod come fa il motore e scrive l'immagine che vedrebbe il gioco (per prova_mods.py).
//   prova_mods <romfs.bin> <cartella mods> <title id> <immagine da scrivere> [mod spente...]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>

#include "mods.h"

int main(int argc, char **argv) {
    if (argc < 5) return 2;
    std::ifstream f(argv[1], std::ios::binary);
    const std::string base((std::istreambuf_iterator<char>(f)), {});
    const std::vector<std::string> off(argv + 5, argv + argc);
    mods::Scan s = mods::scan(argv[2], strtoull(argv[3], nullptr, 16), off);
    for (const auto &m : s.mods) {
        printf("mod %s %d %d\n", m.name.c_str(), (int)m.on, m.files);
        for (const auto &w : m.warnings) printf("warning %s %s\n", m.name.c_str(), w.en.c_str());
    }
    mods::Image image;
    image.open([&](uint64_t off, void *buf, size_t n) -> int64_t {
        if (off >= base.size()) return 0;
        n = std::min<size_t>(n, base.size() - off);
        memcpy(buf, base.data() + off, n);
        return (int64_t)n;
    }, base.size(), s.files, s.log);
    for (const auto &line : s.log) printf("log %s\n", line.c_str());
    std::string out;
    char chunk[37];  // odd-sized reads: they cross the header, the tables and the files
    for (int64_t n; (n = image.read(out.size(), chunk, sizeof chunk)) > 0;) out.append(chunk, (size_t)n);
    if (out.size() != image.size()) return 3;
    std::ofstream(argv[4], std::ios::binary) << out;
    return 0;
}
