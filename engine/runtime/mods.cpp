// The player's mods (see mods.h).
#include "mods.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>

namespace fs = std::filesystem;

namespace mods {
namespace {

std::string utf8(const fs::path &p) {
    const auto s = p.generic_u8string();
    return {s.begin(), s.end()};
}
fs::path host_path(const std::string &s) { return fs::path(std::u8string(s.begin(), s.end())); }

// ASCII case folding: a 3DS's SD card (FAT) does not tell case apart, so mods are careless about it
template <class S>
S fold(S s) {
    for (auto &c : s)
        if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return s;
}

std::vector<fs::path> entries(const fs::path &dir) {
    std::vector<fs::path> v;
    std::error_code ec;
    for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
        v.push_back(it->path());
    std::sort(v.begin(), v.end(), [](const fs::path &a, const fs::path &b) {
        const std::string x = utf8(a.filename()), y = utf8(b.filename()), fx = fold(x), fy = fold(y);
        return fx != fy ? fx < fy : x < y;
    });
    return v;
}

// dir/a/b/..., each name in any case; empty if there is no such thing
fs::path child(fs::path dir, std::initializer_list<const char *> names) {
    for (const char *name : names) {
        fs::path found;
        for (const fs::path &p : entries(dir))
            if (fold(utf8(p.filename())) == fold(std::string(name))) {
                found = p;
                break;
            }
        if (found.empty()) return {};
        dir = found;
    }
    return dir;
}

bool inside(const fs::path &p, const fs::path &root) {
    std::error_code ec;
    const fs::path real = fs::canonical(p, ec);
    if (ec) return false;
    const fs::path rel = real.lexically_relative(root);
    return !rel.empty() && *rel.begin() != "..";
}

bool title_folder(const std::string &name) {
    return name.size() == 16 && name.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos;
}

void warn(Mod &m, const std::string &en, const std::string &it) {
    for (const Warning &w : m.warnings)
        if (w.en == en) return;
    m.warnings.push_back({en, it});
}

// the files of one romfs folder of a mod
void walk(Mod &m, const fs::path &romfs, const fs::path &mod_root, std::map<std::string, File> &files) {
    const std::string refused = " leads outside the mod's folder: ignored";
    const std::string rifiutato = " porta fuori dalla cartella della mod: ignorato";
    std::error_code ec;
    const fs::path root = fs::canonical(romfs, ec);
    if (ec || !inside(romfs, mod_root)) {
        warn(m, "romfs" + refused, "romfs" + rifiutato);
        return;
    }
    for (auto it = fs::recursive_directory_iterator(romfs, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        const std::string rel = utf8(it->path().lexically_relative(romfs));
        std::error_code e;
        if (!inside(it->path(), root)) {  // a link or a junction to somewhere else
            warn(m, "romfs/" + rel + refused, "romfs/" + rel + rifiutato);
            if (it->is_directory(e)) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(e)) continue;
        m.files++;
        files[fold("/" + rel)] = {"/" + rel, utf8(it->path()), m.name};
    }
    if (ec) warn(m, "some files could not be read", "alcuni file non si possono leggere");
}

}  // namespace

Scan scan(const std::string &folder, uint64_t title, const std::vector<std::string> &on) {
    Scan s;
    char tid[17];
    snprintf(tid, sizeof tid, "%016" PRIx64, title);
    std::map<std::string, File> all;  // folded path -> the file that wins
    std::map<std::string, std::string> conflicts;
    std::set<std::string> found;
    std::error_code ec;

    for (const fs::path &dir : entries(host_path(folder))) {
        if (!fs::is_directory(dir, ec)) continue;
        Mod m;
        m.name = utf8(dir.filename());
        m.on = std::find(on.begin(), on.end(), m.name) != on.end();
        found.insert(m.name);
        const fs::path root = fs::canonical(dir, ec);
        if (ec) continue;

        std::map<std::string, File> files;
        for (const fs::path &base : {dir, child(dir, {tid}), child(dir, {"luma", "titles", tid})}) {
            if (base.empty()) continue;
            const fs::path romfs = child(base, {"romfs"});
            if (!romfs.empty()) walk(m, romfs, root, files);
            for (const char *code : {"code.ips", "code.bps", "code.bin", "exheader.bin"})
                if (!child(base, {code}).empty() || !child(base, {"exefs", code}).empty())
                    warn(m, std::string(code) + " cannot work: the game is recompiled, its code cannot be patched",
                         std::string(code) + " non può funzionare: il gioco è ricompilato, il suo codice non si modifica");
            if (!child(base, {"romfs_ext"}).empty())
                warn(m, "romfs_ext (patches to the game's files) is not supported",
                     "romfs_ext (modifiche ai file del gioco) non è supportato");
        }
        bool other = false;
        for (const fs::path &base : {dir, child(dir, {"luma", "titles"})})
            for (const fs::path &p : entries(base))
                if (const std::string n = utf8(p.filename()); title_folder(n) && fold(n) != tid && !child(p, {"romfs"}).empty()) {
                    warn(m, "the files in " + n + " are for another game or version: ignored",
                         "i file in " + n + " sono per un altro gioco o un'altra versione: ignorati");
                    other = true;
                }
        if (!m.files && !other) warn(m, "no files in a romfs folder", "nessun file in una cartella romfs");
        if (m.name.find('=') != std::string::npos) {
            warn(m, "rename the folder: its name cannot contain =", "rinomina la cartella: il nome non può contenere =");
            m.on = false;
        }

        if (m.on)
            for (auto &[key, f] : files) {
                auto [it, fresh] = all.emplace(key, f);
                if (fresh) continue;
                conflicts[key] = "[mods] " + f.path + ": " + it->second.mod + " and " + m.name + " both change it, " + m.name + " wins";
                const std::string other = it->second.mod;
                warn(m, f.path + " is also changed by " + other, f.path + " è cambiato anche da " + other);
                for (Mod &o : s.mods)
                    if (o.name == other) warn(o, f.path + " is also changed by " + m.name, f.path + " è cambiato anche da " + m.name);
                it->second = f;
            }
        s.mods.push_back(std::move(m));
    }

    for (const Mod &m : s.mods) {
        s.log.push_back("[mods] " + m.name + (m.on ? ": on, " + std::to_string(m.files) + " files"
                                                   : ": off (add mod." + m.name + "=1 to settings.ini to turn it on)"));
        for (const Warning &w : m.warnings) s.log.push_back("[mods] " + m.name + ": " + w.en);
    }
    for (const auto &[key, line] : conflicts) s.log.push_back(line);
    for (const std::string &name : on)
        if (!found.count(name)) s.log.push_back("[mods] " + name + ": turned on in settings.ini but not found in " + folder);
    for (auto &[key, f] : all) s.files.push_back(std::move(f));
    return s;
}

// ---- the RomFS image
namespace {

constexpr uint32_t kNone = 0xFFFFFFFF;

struct Tables {
    std::vector<uint8_t> dirs, files;
    static uint32_t get(const std::vector<uint8_t> &t, size_t o) {
        uint32_t v = kNone;
        if (o + 4 <= t.size()) memcpy(&v, &t[o], 4);
        return v;
    }
    static void put(std::vector<uint8_t> &t, size_t o, uint32_t v) { memcpy(&t[o], &v, 4); }
    static std::u16string name(const std::vector<uint8_t> &t, size_t o, size_t head) {
        const uint32_t len = get(t, o + head - 4);
        std::u16string s;
        for (size_t i = 0; i + 1 < len && o + head + i + 1 < t.size(); i += 2)
            s += (char16_t)(t[o + head + i] | t[o + head + i + 1] << 8);
        return s;
    }
    // the entry called `name` among a folder's folders (head 24) or files (head 32), in the same case if there is one
    static uint32_t find(const std::vector<uint8_t> &t, uint32_t first, size_t head, const std::u16string &want) {
        uint32_t near = kNone;
        for (uint32_t e = first; e != kNone; e = get(t, e + 4)) {
            const std::u16string n = name(t, e, head);
            if (n == want) return e;
            if (near == kNone && fold(n) == fold(want)) near = e;
        }
        return near;
    }
    // a new entry, last in the parent's list (whose head is at parent + link)
    uint32_t add(std::vector<uint8_t> &t, size_t head, uint32_t parent, size_t link, const std::u16string &n) {
        const uint32_t at = (uint32_t)t.size();
        t.resize(at + head + ((n.size() * 2 + 3) & ~(size_t)3), 0);
        put(t, at, parent);
        put(t, at + 4, kNone);
        if (head == 24) {
            put(t, at + 8, kNone);
            put(t, at + 12, kNone);
        }
        put(t, at + head - 4, (uint32_t)n.size() * 2);
        for (size_t i = 0; i < n.size(); i++) t[at + head + 2 * i] = (uint8_t)n[i], t[at + head + 2 * i + 1] = (uint8_t)(n[i] >> 8);
        uint32_t last = get(dirs, parent + link);
        if (last == kNone) put(dirs, parent + link, at);
        else {
            while (get(t, last + 4) != kNone) last = get(t, last + 4);
            put(t, last + 4, at);
        }
        return at;
    }
    // every entry again into a hash table of at least as many buckets as entries
    static std::vector<uint8_t> rehash(std::vector<uint8_t> &t, size_t head, size_t old_buckets) {
        std::vector<uint32_t> at;
        for (size_t o = 0; o + head <= t.size(); o += head + ((get(t, o + head - 4) + 3) & ~3u)) at.push_back((uint32_t)o);
        const size_t buckets = std::max(old_buckets, at.size() | 1);
        std::vector<uint8_t> table(buckets * 4, 0xFF);
        for (uint32_t o : at) {
            uint32_t h = get(t, o) ^ 123456789;
            for (char16_t c : name(t, o, head)) h = ((h >> 5) | (h << 27)) ^ c;
            const size_t b = h % buckets * 4;
            put(t, o + head - 8, get(table, b));
            put(table, b, o);
        }
        return table;
    }
};

}  // namespace

void Image::open(Reader reader, uint64_t size, const std::vector<File> &files, std::vector<std::string> &log) {
    base = std::move(reader);
    base_size = end = size;
    patches.clear();
    extras.clear();
    if (files.empty()) return;

    uint32_t h[10];  // header size; offset and size of: dir hashes, dirs, file hashes, files; data offset
    Tables t;
    auto load = [&](uint32_t off, uint32_t len, std::vector<uint8_t> &out) {
        if ((uint64_t)off + len > size) return false;
        out.resize(len);
        return base(off, out.data(), len) == (int64_t)len;
    };
    if (base(0, h, sizeof h) != (int64_t)sizeof h || h[0] != 0x28 || !load(h[3], h[4], t.dirs) || !load(h[7], h[8], t.files) ||
        t.dirs.size() < 24) {
        log.push_back("[mods] the game's RomFS is not as expected: no mod applied");
        return;
    }
    const uint64_t data = h[9];
    uint64_t next = (size + 0xFFF) & ~(uint64_t)0xFFF;
    std::vector<uint32_t> changed;  // offsets of the file entries that now point to a mod's file
    bool grown = false;

    for (const File &f : files) {
        const fs::path path = host_path(f.host);
        std::error_code ec;
        const uint64_t bytes = fs::file_size(path, ec);
        if (ec) {
            log.push_back("[mods] " + f.mod + ": cannot read " + f.host);
            continue;
        }
        std::vector<std::u16string> parts;
        for (const fs::path &p : host_path(f.path))
            if (p != "/") parts.push_back(p.u16string());
        if (parts.empty()) continue;
        uint32_t dir = 0;
        bool blocked = false;
        for (size_t i = 0; i + 1 < parts.size() && !blocked; i++) {
            uint32_t sub = Tables::find(t.dirs, Tables::get(t.dirs, dir + 8), 24, parts[i]);
            if (sub == kNone) {
                if (Tables::find(t.files, Tables::get(t.dirs, dir + 12), 32, parts[i]) != kNone) {
                    blocked = true;
                    break;
                }
                sub = t.add(t.dirs, 24, dir, 8, parts[i]);
                grown = true;
            }
            dir = sub;
        }
        if (!blocked && Tables::find(t.dirs, Tables::get(t.dirs, dir + 8), 24, parts.back()) != kNone) blocked = true;
        if (blocked) {
            log.push_back("[mods] " + f.mod + ": " + f.path + " ignored: the game has a file where the mod has a folder, or the reverse");
            continue;
        }
        uint32_t entry = Tables::find(t.files, Tables::get(t.dirs, dir + 12), 32, parts.back());
        const bool added = entry == kNone;
        if (added) {
            entry = t.add(t.files, 32, dir, 12, parts.back());
            grown = true;
        }
        const uint64_t where[2] = {next - data, bytes};
        memcpy(&t.files[entry + 8], where, sizeof where);
        changed.push_back(entry);
        extras.push_back({next, bytes, {}, f.host});
        next = (next + bytes + 0xFFF) & ~(uint64_t)0xFFF;
        log.push_back("[mods] " + f.path + " <- " + f.mod + (added ? " (new file)" : ""));
    }

    if (grown) {
        std::vector<uint8_t> parts[4] = {Tables::rehash(t.dirs, 24, h[2] / 4), {}, Tables::rehash(t.files, 32, h[6] / 4), {}};
        parts[1] = t.dirs;  // (after rehash, which writes the chains into the entries)
        parts[3] = t.files;
        uint32_t header[8];
        uint64_t at = next;
        for (int i = 0; i < 4; i++) {
            header[2 * i] = (uint32_t)at;
            header[2 * i + 1] = (uint32_t)parts[i].size();
            at = (at + parts[i].size() + 0xF) & ~(uint64_t)0xF;
        }
        if (at > UINT32_MAX) {
            log.push_back("[mods] too much data: the game's tables would end past 4 GB. No mod applied");
            extras.clear();
            return;
        }
        for (int i = 0; i < 4; i++) extras.push_back({header[2 * i], parts[i].size(), std::move(parts[i]), ""});
        next = at;
        const uint8_t *p = (const uint8_t *)header;
        patches.push_back({4, std::vector<uint8_t>(p, p + sizeof header)});
    } else {
        for (uint32_t entry : changed)
            patches.push_back({(uint64_t)h[7] + entry + 8, std::vector<uint8_t>(&t.files[entry + 8], &t.files[entry + 8] + 16)});
    }
    std::sort(patches.begin(), patches.end(), [](const Patch &a, const Patch &b) { return a.off < b.off; });
    if (!extras.empty()) end = next;
}

int64_t Image::read(uint64_t off, void *buf, size_t n) {
    std::lock_guard<std::mutex> lk(mx);
    if (off >= end) return 0;
    n = (size_t)std::min<uint64_t>(n, end - off);
    uint8_t *out = (uint8_t *)buf;
    if (off < base_size) {
        const size_t len = (size_t)std::min<uint64_t>(n, base_size - off);
        const int64_t got = base(off, out, len);
        if (got < (int64_t)len) return got;
    }
    if (off + n > base_size) {
        const uint64_t from = std::max(off, base_size);
        memset(out + (from - off), 0, (size_t)(off + n - from));  // (the gaps between files)
    }
    // patches and files that overlap [off, off+n), from the last one starting at or before off
    auto p = std::upper_bound(patches.begin(), patches.end(), off, [](uint64_t v, const Patch &x) { return v < x.off; });
    if (p != patches.begin()) --p;
    for (; p != patches.end() && p->off < off + n; ++p) {
        const uint64_t a = std::max(off, p->off), b = std::min<uint64_t>(off + n, p->off + p->bytes.size());
        if (a < b) memcpy(out + (a - off), &p->bytes[a - p->off], (size_t)(b - a));
    }
    auto x = std::upper_bound(extras.begin(), extras.end(), off, [](uint64_t v, const Extra &e) { return v < e.off; });
    if (x != extras.begin()) --x;
    for (; x != extras.end() && x->off < off + n; ++x) {
        const uint64_t a = std::max(off, x->off), b = std::min(off + n, x->off + x->size);
        if (a >= b) continue;
        if (!x->memory.empty()) {
            memcpy(out + (a - off), &x->memory[a - x->off], (size_t)(b - a));
            continue;
        }
        if (file_path != x->host) {
            file.close();
            file.clear();
            file.open(host_path(x->host), std::ios::binary);
            file_path = x->host;
        }
        file.clear();
        file.seekg((std::streamoff)(a - x->off));
        file.read((char *)out + (a - off), (std::streamsize)(b - a));  // (a file that shrank since: zeros)
    }
    return (int64_t)n;
}

}  // namespace mods
