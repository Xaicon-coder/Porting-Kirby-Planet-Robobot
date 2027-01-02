// CityHash64 (Google, version 1.1), the hash that names the textures of the emulators' HD packs.
// Copyright (c) 2011 Google, Inc., by Geoff Pike and Jyrki Alakuijala; MIT licence, in LICENSE beside this file.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace city {
using u64 = uint64_t;
using u32 = uint32_t;
constexpr u64 k0 = 0xc3a5c85c97cb3127ull, k1 = 0xb492b66fbe98f273ull, k2 = 0x9ae16a3b2f90404full;
inline u64 f64(const char *p) { u64 v; memcpy(&v, p, 8); return v; }
inline u32 f32(const char *p) { u32 v; memcpy(&v, p, 4); return v; }
inline u64 rot(u64 v, int s) { return s ? (v >> s) | (v << (64 - s)) : v; }
inline u64 mix(u64 v) { return v ^ (v >> 47); }
inline u64 h16(u64 u, u64 v, u64 mul) {
    u64 a = (u ^ v) * mul;
    a ^= a >> 47;
    u64 b = (v ^ a) * mul;
    b ^= b >> 47;
    return b * mul;
}
inline u64 h16(u64 u, u64 v) { return h16(u, v, 0x9ddfea08eb382d69ull); }
inline std::pair<u64, u64> weak(const char *s, u64 a, u64 b) {
    const u64 w = f64(s), x = f64(s + 8), y = f64(s + 16), z = f64(s + 24);
    a += w;
    b = rot(b + a + z, 21);
    const u64 c = a;
    a += x;
    a += y;
    b += rot(a, 44);
    return {a + z, b + c};
}
inline u64 hash64(const void *data, size_t len) {
    const char *s = (const char *)data;
    if (len <= 16) {
        if (len >= 8) {
            const u64 mul = k2 + len * 2, a = f64(s) + k2, b = f64(s + len - 8);
            return h16(rot(b, 37) * mul + a, (rot(a, 25) + b) * mul, mul);
        }
        if (len >= 4) return h16(len + ((u64)f32(s) << 3), f32(s + len - 4), k2 + len * 2);
        if (len > 0) {
            const u32 y = (uint8_t)s[0] + ((u32)(uint8_t)s[len >> 1] << 8), z = (u32)len + ((u32)(uint8_t)s[len - 1] << 2);
            return mix(y * k2 ^ z * k0) * k2;
        }
        return k2;
    }
    if (len <= 32) {
        const u64 mul = k2 + len * 2, a = f64(s) * k1, b = f64(s + 8), c = f64(s + len - 8) * mul, d = f64(s + len - 16) * k2;
        return h16(rot(a + b, 43) + rot(c, 30) + d, a + rot(b + k2, 18) + c, mul);
    }
    if (len <= 64) {
        const u64 mul = k2 + len * 2;
        u64 a = f64(s) * k2, b = f64(s + 8);
        const u64 c = f64(s + len - 24), d = f64(s + len - 32), e = f64(s + 16) * k2, f = f64(s + 24) * 9, g = f64(s + len - 8),
                  h = f64(s + len - 16) * mul;
        const u64 u = rot(a + g, 43) + (rot(b, 30) + c) * 9, v = ((a + g) ^ d) + f + 1;
        const u64 w = __builtin_bswap64((u + v) * mul) + h, x = rot(e + f, 42) + c;
        const u64 y = (__builtin_bswap64((v + w) * mul) + g) * mul, z = e + f + c;
        a = __builtin_bswap64((x + z) * mul + y) + b;
        b = mix((z + a) * mul + d + h) * mul;
        return b + x;
    }
    u64 x = f64(s + len - 40), y = f64(s + len - 16) + f64(s + len - 56), z = h16(f64(s + len - 48) + len, f64(s + len - 24));
    auto v = weak(s + len - 64, len, z), w = weak(s + len - 32, y + k1, x);
    x = x * k1 + f64(s);
    len = (len - 1) & ~(size_t)63;
    do {
        x = rot(x + y + v.first + f64(s + 8), 37) * k1;
        y = rot(y + v.second + f64(s + 48), 42) * k1;
        x ^= w.second;
        y += v.first + f64(s + 40);
        z = rot(z + w.first, 33) * k1;
        v = weak(s, v.second * k1, x + w.first);
        w = weak(s + 32, z + w.second, y + f64(s + 16));
        std::swap(z, x);
        s += 64;
        len -= 64;
    } while (len);
    return h16(h16(v.first, w.first) + mix(y) * k1 + z, h16(v.second, w.second) + x);
}
}  // namespace city
