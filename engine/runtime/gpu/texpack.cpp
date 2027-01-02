#include "gpu/texpack.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <regex>
#include <sstream>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "gpu/pica.h"
#include "cityhash/cityhash.h"

namespace gpu {
bool (*g_read_png)(const std::string &path, u32 &w, u32 &h, std::vector<u32> &px) = nullptr;

namespace {
namespace fs = std::filesystem;

constexpr size_t kKeep = 128u << 20;  // pictures kept in memory after they were drawn, for a texture that comes back
constexpr u32 kMaxSide = 8192;

struct File {
    std::string path;
    u32 w = 0, h = 0;  // of the game's texture (0: not in the name)
    enum : int { kNew, kAsked, kReady, kBad };
    std::atomic<int> state{kNew};
    std::shared_ptr<const TexPackImage> image;  // the reading thread's until kReady, then the GX thread's
    u64 last_use = 0;
};
// (never destroyed: the reading threads may outlive the program's end)
struct Pack {
    std::unordered_map<u64, File> files;  // by hash; not changed once open
    std::unordered_set<u64> shapes;       // textures of these sizes and formats are looked up
    bool any_shape = false;               // pack.json gives names without a size
    bool raw_hash = false;                // use_new_hash: of the texture as stored, else of the decoded one
    bool upright = true;                  // flip_png_files: the pictures' first row is the top one
    std::mutex mtx;
    std::condition_variable cv;
    std::deque<File *> asked;
};
Pack &pack = *new Pack;
std::atomic<u32> count{0};
std::atomic<bool> enabled{true};
size_t kept = 0;  // (the GX thread's)
u64 uses = 0;

u64 shape(u32 w, u32 h, u32 fmt) { return (u64)w << 32 | (u64)h << 8 | fmt; }

// tex1_<w>x<h>_<16 hex digits>_<format>.png
bool parse_name(const std::string &n, u32 &w, u32 &h, u64 &hash, u32 &fmt) {
    unsigned long long v = 0;
    int end = 0;
    if (sscanf(n.c_str(), "tex1_%ux%u_%16llx_%u%n", &w, &h, &v, &fmt, &end) != 4) return false;
    hash = v;
    return end == (int)n.size() && fmt <= 13 && w >= 8 && h >= 8 && w <= 1024 && h <= 1024;
}
std::string lower(std::string s) {
    for (char &c : s) c = (char)tolower((unsigned char)c);
    return s;
}
std::string utf8(const fs::path &p) {
    const auto s = p.u8string();
    return std::string(s.begin(), s.end());
}

// what the hash of a pack without use_new_hash is made of: the texture by rows, the bottom one first; colour formats
// keep the bytes of their texels, the others become RGBA8
std::vector<u8> plain_bytes(const u8 *raw, const u32 *decoded, u32 w, u32 h, u32 fmt) {
    static const u32 kSize[5] = {4, 3, 2, 2, 2};
    const u32 n = fmt < 5 ? kSize[fmt] : 4;
    std::vector<u8> out((size_t)w * h * n);
    if (fmt >= 5) {
        memcpy(out.data(), decoded, out.size());
        return out;
    }
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++) {
            const size_t tile = (size_t)(y / 8) * (w / 8) + x / 8;
            memcpy(&out[((size_t)(h - 1 - y) * w + x) * n], raw + (tile * 64 + morton8(x & 7, y & 7)) * n, n);
        }
    return out;
}

// half the size, each texel the mean of four, colours weighted by how opaque they are
void halve(const u32 *s, u32 w, u32 h, u32 *d) {
    const u32 dw = std::max(1u, w / 2), dh = std::max(1u, h / 2);
    for (u32 y = 0; y < dh; y++)
        for (u32 x = 0; x < dw; x++) {
            const u32 x1 = std::min(x * 2 + 1, w - 1), y1 = std::min(y * 2 + 1, h - 1);
            const u32 c[4] = {s[(size_t)y * 2 * w + x * 2], s[(size_t)y * 2 * w + x1], s[(size_t)y1 * w + x * 2], s[(size_t)y1 * w + x1]};
            u32 a = 0, out = 0;
            for (u32 v : c) a += v >> 24;
            for (u32 sh = 0; sh < 24; sh += 8) {
                u32 t = 0;
                for (u32 v : c) t += (v >> sh & 255) * (a ? v >> 24 : 1);
                out |= (a ? (t + a / 2) / a : (t + 2) / 4) << sh;
            }
            d[(size_t)y * dw + x] = out | (a + 2) / 4 << 24;
        }
}

bool read(const File &f, TexPackImage &im) {
    if (!g_read_png || !g_read_png(f.path, im.w, im.h, im.px)) return false;
    if (!im.w || !im.h || im.w > kMaxSide || im.h > kMaxSide || im.px.size() != (size_t)im.w * im.h) return false;
    if (pack.upright)
        for (u32 y = 0; y < im.h / 2; y++)
            std::swap_ranges(im.px.begin() + (ptrdiff_t)((size_t)y * im.w), im.px.begin() + (ptrdiff_t)((size_t)(y + 1) * im.w),
                             im.px.begin() + (ptrdiff_t)((size_t)(im.h - 1 - y) * im.w));
    im.levels = (u32)std::bit_width(std::max(im.w, im.h));
    size_t total = 0;
    for (u32 l = 0; l < im.levels; l++) total += (size_t)std::max(1u, im.w >> l) * std::max(1u, im.h >> l);
    im.px.resize(total);
    size_t at = 0;
    for (u32 l = 0; l + 1 < im.levels; l++) {
        const u32 w = std::max(1u, im.w >> l), h = std::max(1u, im.h >> l);
        halve(&im.px[at], w, h, &im.px[at + (size_t)w * h]);
        at += (size_t)w * h;
    }
    return true;
}
void reader() {
    for (;;) {
        File *f;
        {
            std::unique_lock<std::mutex> lk(pack.mtx);
            pack.cv.wait(lk, [] { return !pack.asked.empty(); });
            f = pack.asked.front();
            pack.asked.pop_front();
        }
        auto im = std::make_shared<TexPackImage>();
        if (!read(*f, *im)) {
            LOG("texture pack: cannot use %s\n", f->path.c_str());
            f->state = File::kBad;
            continue;
        }
        f->image = std::move(im);
        f->state = File::kReady;
    }
}

bool option(const std::string &json, const char *name, bool otherwise) {
    std::smatch m;
    return std::regex_search(json, m, std::regex(std::string("\"") + name + "\"\\s*:\\s*(true|false)")) ? m[1] == "true" : otherwise;
}
}  // namespace

bool texpack_there(const std::string &dir) {
    bool json = false, png = false;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(fs::path(std::u8string(dir.begin(), dir.end())), fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e;
        if (!it->is_regular_file(e)) continue;
        const fs::path &p = it->path();
        json = json || lower(utf8(p.filename())) == "pack.json";
        if (lower(utf8(p.extension())) == ".png") {
            u32 w, h, fmt;
            u64 hash;
            if (parse_name(utf8(p.stem()), w, h, hash, fmt) && hash) return true;
            png = true;
        }
        if (json && png) return true;
    }
    return false;
}

u32 texpack_open(const std::string &dir) {
    if (count) return count;
    const fs::path root(std::u8string(dir.begin(), dir.end()));
    std::unordered_map<std::string, fs::path> by_name;  // (the names in pack.json)
    fs::path json_at;
    u32 other = 0;
    std::error_code ec;
    for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
        std::error_code e;
        if (!it->is_regular_file(e)) continue;
        const fs::path &p = it->path();
        const std::string name = utf8(p.filename()), ext = lower(utf8(p.extension()));
        if (lower(name) == "pack.json" && json_at.empty()) json_at = p;
        u32 w, h, fmt;
        u64 hash;
        const bool ours = parse_name(utf8(p.stem()), w, h, hash, fmt);
        if (ext != ".png") {
            other += ours && (ext == ".dds" || ext == ".ktx");
            continue;
        }
        by_name[lower(name)] = p;
        if (!ours || !hash) continue;
        File &f = pack.files[hash];
        if (f.path.empty()) f.path = utf8(p), f.w = w, f.h = h;
        pack.shapes.insert(shape(w, h, fmt));
    }
    if (!json_at.empty()) {
        std::ifstream in(json_at, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        const std::string json = ss.str();
        pack.raw_hash = option(json, "use_new_hash", true);
        pack.upright = option(json, "flip_png_files", true);
        // "textures": {"<hash>": "<file>"}, or a list of files; only names of files found above are taken
        if (const size_t at = json.find("\"textures\""); at != std::string::npos) {
            const std::regex one("\"(?:0x)?([0-9A-Fa-f]{1,16})\"\\s*:\\s*\\[?\\s*\"([^\"]+)\"");
            for (auto m = std::sregex_iterator(json.begin() + (ptrdiff_t)at, json.end(), one); m != std::sregex_iterator(); ++m) {
                const std::string file = (*m)[2];
                const auto found = by_name.find(lower(file.substr(file.find_last_of("/\\") + 1)));
                const u64 hash = strtoull((*m)[1].str().c_str(), nullptr, 16);
                if (found == by_name.end() || !hash) continue;
                File &f = pack.files[hash];
                f.path = utf8(found->second);
                f.w = f.h = 0;
                pack.any_shape = true;
            }
        }
    }
    count = (u32)pack.files.size();
    if (count || other)
        LOG("texture pack: %u textures in %s%s%s\n", count.load(), dir.c_str(), pack.raw_hash ? "" : " (old names)",
            other ? "; its DDS and KTX files are not supported" : "");
    if (count)
        for (int i = 0; i < 2; i++) std::thread(reader).detach();
    return count;
}
u32 texpack_count() { return count; }
void texpack_enable(bool on) { enabled = on; }
bool texpack_on() { return count && enabled; }

u64 texpack_find(const u8 *raw, const u32 *decoded, u32 w, u32 h, u32 fmt) {
    if (!count || (!pack.any_shape && !pack.shapes.count(shape(w, h, fmt)))) return 0;
    u64 hash;
    if (pack.raw_hash) {
        hash = city::hash64((const char *)raw, texture_level_bytes(w, h, fmt));
    } else {
        const std::vector<u8> b = plain_bytes(raw, decoded, w, h, fmt);
        hash = city::hash64((const char *)b.data(), b.size());
    }
    const auto it = pack.files.find(hash);
    return it != pack.files.end() && (!it->second.w || (it->second.w == w && it->second.h == h)) ? hash : 0;
}

std::shared_ptr<const TexPackImage> texpack_image(u64 name) {
    const auto it = pack.files.find(name);
    if (it == pack.files.end()) return nullptr;
    File &f = it->second;
    if (f.state == File::kNew) {
        f.state = File::kAsked;
        {
            std::lock_guard<std::mutex> lk(pack.mtx);
            pack.asked.push_back(&f);
        }
        pack.cv.notify_one();
    }
    if (f.state != File::kReady) return nullptr;
    const std::shared_ptr<const TexPackImage> im = f.image;
    if (!f.last_use) kept += im->px.size() * 4;
    f.last_use = ++uses;
    while (kept > kKeep) {  // the ones drawn longest ago are read again if they come back
        File *old = nullptr;
        for (auto &[h, o] : pack.files)
            if (&o != &f && o.last_use && (!old || o.last_use < old->last_use)) old = &o;
        if (!old) break;
        kept -= old->image->px.size() * 4;
        old->image = nullptr;
        old->last_use = 0;
        old->state = File::kNew;
    }
    return im;
}
}  // namespace gpu
