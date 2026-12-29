#include "gpu/vk_aicache.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <thread>

#include "gpu/pica.h"

namespace gpu {
namespace {
namespace fs = std::filesystem;

constexpr u32 kMagic = 0x31494150;  // "PAI1"
struct Header {
    u32 magic, w, h, size;
    u64 hash;  // of the packed bytes
};

// (never destroyed: the thread may outlive the program's end)
struct Shared {
    std::mutex mtx;
    std::condition_variable cv;
    std::deque<std::function<void()>> loads, saves;  // what the player waits for goes first
};
Shared &sh = *new Shared;
std::string &dir = *new std::string;
u64 limit = 0, used = 0;  // (the thread's)
std::atomic<bool> is_open{false};

void worker() {
    for (;;) {
        std::function<void()> f;
        {
            std::unique_lock<std::mutex> lk(sh.mtx);
            sh.cv.wait(lk, [] { return !sh.loads.empty() || !sh.saves.empty(); });
            auto &q = sh.loads.empty() ? sh.saves : sh.loads;
            f = std::move(q.front());
            q.pop_front();
        }
        f();
    }
}
void post(std::deque<std::function<void()>> &q, std::function<void()> f) {
    {
        std::lock_guard<std::mutex> lk(sh.mtx);
        q.push_back(std::move(f));
    }
    sh.cv.notify_one();
}
std::string path_of(u64 key) {
    char s[32];
    snprintf(s, sizeof s, "/%016llx.tex", (unsigned long long)key);
    return dir + s;
}
// counts the files; over the limit, deletes those not used for longest until a fifth of it is free
void trim() {
    struct File {
        fs::path path;
        fs::file_time_type time;
        u64 size;
    };
    std::vector<File> files;
    std::error_code ec;
    used = 0;
    for (auto it = fs::directory_iterator(dir, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::error_code e;
        const std::string ext = it->path().extension().string();
        if (ext == ".tmp") fs::remove(it->path(), e);
        if (ext != ".tex") continue;
        File f = {it->path(), it->last_write_time(e), 0};
        if (!e) f.size = it->file_size(e);
        if (e) continue;
        used += f.size;
        files.push_back(std::move(f));
    }
    if (used <= limit) return;
    std::sort(files.begin(), files.end(), [](const File &a, const File &b) { return a.time < b.time; });
    for (const File &f : files) {
        if (used <= limit / 5 * 4) break;
        std::error_code e;
        if (fs::remove(f.path, e)) used -= f.size;
    }
}
bool read(u64 key, u32 w, u32 h, std::vector<u32> &px) {
    const std::string path = path_of(key);
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    Header hd;
    std::vector<u8> d;
    bool ok = fread(&hd, sizeof hd, 1, f) == 1 && hd.magic == kMagic && hd.w == w && hd.h == h && hd.size <= (u64)w * h * 16 * 5;
    if (ok) {
        d.resize(hd.size);
        ok = fread(d.data(), 1, d.size(), f) == d.size() && hash_mem(d.data(), d.size()) == hd.hash;
    }
    fclose(f);
    std::vector<u32> rows;
    ok = ok && ai_unpack(d, w * 4, h * 4, rows);
    std::error_code ec;
    if (!ok) {
        fs::remove(path, ec);
        return false;
    }
    fs::last_write_time(path, fs::file_time_type::clock::now(), ec);
    px.resize(rows.size());
    for (u32 y = 0; y < h * 4; y++)
        for (u32 x = 0; x < w * 4; x++) px[((size_t)(y / 4) * w + x / 4) * 16 + (y & 3) * 4 + (x & 3)] = rows[(size_t)y * w * 4 + x];
    return true;
}
void write(u64 key, u32 w, u32 h, const u32 *px) {
    std::vector<u32> rows((size_t)w * h * 16);
    for (u32 y = 0; y < h * 4; y++)
        for (u32 x = 0; x < w * 4; x++) rows[(size_t)y * w * 4 + x] = px[((size_t)(y / 4) * w + x / 4) * 16 + (y & 3) * 4 + (x & 3)];
    const std::vector<u8> d = ai_pack(rows.data(), w * 4, h * 4);
    const Header hd = {kMagic, w, h, (u32)d.size(), hash_mem(d.data(), d.size())};
    const std::string path = path_of(key), tmp = path + ".tmp";
    FILE *f = fopen(tmp.c_str(), "wb");
    if (!f) return;
    bool ok = fwrite(&hd, sizeof hd, 1, f) == 1 && fwrite(d.data(), 1, d.size(), f) == d.size();
    ok = fclose(f) == 0 && ok;
    std::error_code ec;
    if (ok) fs::rename(tmp, path, ec);
    if (!ok || ec) {
        fs::remove(tmp, ec);
        return;
    }
    if ((used += sizeof hd + d.size()) > limit) trim();
}
u32 slot(u32 c) { return ((c & 255) * 3 + (c >> 8 & 255) * 5 + (c >> 16 & 255) * 7 + (c >> 24) * 11) % 64; }
}  // namespace

// QOI's operations (qoiformat.org), without its header
std::vector<u8> ai_pack(const u32 *px, u32 w, u32 h) {
    std::vector<u8> out;
    out.reserve((size_t)w * h);
    u32 seen[64] = {}, last = 0xff000000, run = 0;
    const size_t n = (size_t)w * h;
    for (size_t i = 0; i < n; i++) {
        const u32 c = px[i];
        if (c == last) {
            if (++run == 62 || i + 1 == n) out.push_back((u8)(0xc0 | (run - 1))), run = 0;
            continue;
        }
        if (run) out.push_back((u8)(0xc0 | (run - 1))), run = 0;
        const u32 k = slot(c);
        if (seen[k] == c) {
            out.push_back((u8)k);
        } else {
            seen[k] = c;
            const int r = (s8)((c & 255) - (last & 255)), g = (s8)((c >> 8 & 255) - (last >> 8 & 255)),
                      b = (s8)((c >> 16 & 255) - (last >> 16 & 255)), rg = r - g, bg = b - g;
            if (c >> 24 != last >> 24) {
                for (u32 v : {0xffu, c & 255, c >> 8 & 255, c >> 16 & 255, c >> 24}) out.push_back((u8)v);
            } else if (r >= -2 && r < 2 && g >= -2 && g < 2 && b >= -2 && b < 2) {
                out.push_back((u8)(0x40 | (r + 2) << 4 | (g + 2) << 2 | (b + 2)));
            } else if (g >= -32 && g < 32 && rg >= -8 && rg < 8 && bg >= -8 && bg < 8) {
                out.push_back((u8)(0x80 | (g + 32)));
                out.push_back((u8)((rg + 8) << 4 | (bg + 8)));
            } else {
                for (u32 v : {0xfeu, c & 255, c >> 8 & 255, c >> 16 & 255}) out.push_back((u8)v);
            }
        }
        last = c;
    }
    return out;
}
bool ai_unpack(const std::vector<u8> &in, u32 w, u32 h, std::vector<u32> &px) {
    const size_t n = (size_t)w * h, size = in.size();
    px.resize(n);
    u32 seen[64] = {}, c = 0xff000000;
    size_t at = 0;
    for (size_t i = 0; i < n;) {
        if (at >= size) return false;
        const u32 op = in[at++];
        const u32 more = op == 0xff ? 4 : op == 0xfe ? 3 : op >> 6 == 2 ? 1 : 0;
        if (at + more > size) return false;
        if (op < 0xfe && op >> 6 == 3) {
            const size_t run = (op & 63) + 1;
            if (run > n - i) return false;
            std::fill_n(px.begin() + (ptrdiff_t)i, run, c);
            i += run;
            continue;
        }
        const auto add = [&](int r, int g, int b) {
            c = (c & 0xff000000) | ((c + (u32)r) & 255) | (((c >> 8) + (u32)g) & 255) << 8 | (((c >> 16) + (u32)b) & 255) << 16;
        };
        if (op >= 0xfe) {
            c = in[at] | in[at + 1] << 8 | in[at + 2] << 16 | (op == 0xff ? (u32)in[at + 3] << 24 : c & 0xff000000);
        } else if (op >> 6 == 0) {
            c = seen[op];
        } else if (op >> 6 == 1) {
            add((int)(op >> 4 & 3) - 2, (int)(op >> 2 & 3) - 2, (int)(op & 3) - 2);
        } else {
            const int g = (int)(op & 63) - 32;
            add(g + (in[at] >> 4) - 8, g, g + (in[at] & 15) - 8);
        }
        at += more;
        seen[slot(c)] = c;
        px[i++] = c;
    }
    return at == size;
}

void ai_cache_open(const std::string &d, u64 max_bytes) {
    if (is_open) return;
    std::error_code ec;
    fs::create_directories(d, ec);
    if (ec) return;
    dir = d;
    limit = max_bytes;
    std::thread(worker).detach();
    post(sh.saves, trim);
    is_open = true;
}
bool ai_cache_is_open() { return is_open; }
std::shared_ptr<AiStored> ai_cache_load(u64 key, u32 w, u32 h) {
    auto s = std::make_shared<AiStored>();
    post(sh.loads, [=] { s->state = read(key, w, h, s->px) ? AiStored::kFound : AiStored::kMissing; });
    return s;
}
void ai_cache_save(u64 key, u32 w, u32 h, const u32 *px, std::shared_ptr<void> owner) {
    post(sh.saves, [=] { write(key, w, h, px), (void)owner; });
}
}  // namespace gpu
