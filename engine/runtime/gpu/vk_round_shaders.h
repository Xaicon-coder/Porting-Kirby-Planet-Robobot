// GLSL of the model rounding (PlanetPort, vk_round.inl): each triangle of a draw becomes n*n that follow the normals the
// game gives its corners (after "Curved PN Triangles", Vlachos, Peters, Boyd and Mitchell, 2001).
#pragma once

namespace gpu {
// Three kernels, PASS: 0 the search tables, 1 what each side and corner touches, 2 the finer triangles. They read the
// vertices as the game's vertex programs left them. What touches what does not change while a model moves: pass 1 runs
// only when a draw is new, and pass 2 checks that what it found still holds.
//
// What is round is told by the normals alone: a side curves when they turn along it, less than an edge's 70 degrees. A
// side where the neighbour's normals are others (a corner the artists wanted) stays straight, and so do triangles whose
// normals have little to do with their face (leaves lit from above) and faces that end in an edge or a narrow border (the
// ground's: there the normals lean because of what is beyond). A side's curve is worked out from the same numbers
// for both its triangles, so they get the same points and no cracks. Texture coordinates, colours and the lighting's
// quaternions are spread as the GPU would over the flat triangle.
inline const char *const kVkRoundGLSL = R"(
layout(local_size_x = 32) in;
layout(std430, set = 0, binding = 15) readonly buffer GV { float gv[]; };
layout(std430, set = 0, binding = 16) readonly buffer CV { float cv[]; };
layout(std430, set = 0, binding = 17) readonly buffer IX { uint idx[]; };
layout(std430, set = 0, binding = 18) writeonly buffer OutV { float o[]; };
// the camera (three), each group of 32 triangles' box (two), then each triangle's corners (three)
layout(std430, set = 0, binding = 19) buffer Near { vec4 near[]; };
layout(std430, set = 0, binding = 20) writeonly buffer Now { vec4 now[]; };  // where they are, for the next picture
// kept from picture to picture, ten a triangle: its sides (0 nothing beyond, 1 straight, a neighbour's side: 2, or the
// whole side it is half of: 3, with the triangle and its corners) and, for each corner that moves, the two ends of the
// side it is on (triangle * 3 + corner + 1); last, a bit for each side of a flat face
layout(std430, set = 0, binding = 21) buffer Links { uint links[]; };
layout(push_constant) uniform P {
    uint first, tris;  // the draw, in idx
    uint to, n;        // its first vertex in o; triangles a side
    uint tables;       // the draw's place in near
    uint keep;         // (interpolation) its first vertex in now; 0xffffffff: none
} D;
float V(uint i, uint k) { return (i & 0x80000000u) != 0u ? cv[(i & 0x7fffffffu) * 24u + k] : gv[i * 24u + k]; }
uint corner(uint t, uint k) { return idx[D.first + t * 3u + k]; }
vec3 pos(uint i) { return -vec3(V(i, 18u), V(i, 19u), V(i, 20u)); }
vec4 clip(uint i) { return vec4(V(i, 0u), V(i, 1u), V(i, 2u), V(i, 3u)); }
vec4 quat(uint i) { return vec4(V(i, 4u), V(i, 5u), V(i, 6u), V(i, 7u)); }
vec3 normal(uint i) {
    const vec4 q = normalize(quat(i));
    return vec3(2.0 * (q.x * q.z + q.w * q.y), 2.0 * (q.y * q.z - q.w * q.x), 1.0 - 2.0 * (q.x * q.x + q.y * q.y));
}
// are its normals those of its surface?
bool chosen(uint t) {
    const vec3 a = pos(corner(t, 0u)), f = cross(pos(corner(t, 1u)) - a, pos(corner(t, 2u)) - a);
    const float l = length(f);
    if (l < 1e-12) return false;
    const vec3 d = vec3(dot(normal(corner(t, 0u)), f), dot(normal(corner(t, 1u)), f), dot(normal(corner(t, 2u)), f)) / l;
    return all(greaterThan(d, vec3(0.5))) || all(lessThan(d, vec3(-0.5)));
}
uint corners() { return D.tables + 3u + (D.tris + 31u) / 32u * 2u; }
vec3 at(uint t, uint k) { return near[corners() + t * 3u + k].xyz; }
float slack(vec3 v) { return 3e-4 * abs(v.z); }  // (the game's own pieces meet this closely, not better)
bool same(vec3 a, vec3 b, float eps) { return all(lessThan(abs(a - b), vec3(eps))); }

#if PASS == 0
// the camera: clip = m * position + ..., least squares over a few of the draw's vertices
void camera() {
    const uint kS = 24u;
    vec3 pm = vec3(0.0), cm = vec3(0.0);
    for (uint k = 0u; k < kS; k++) { const uint q = idx[D.first + k * D.tris * 3u / kS]; pm += pos(q); cm += clip(q).xyz; }
    pm /= float(kS); cm /= float(kS);
    mat3 A = mat3(0.0), B = mat3(0.0);
    for (uint k = 0u; k < kS; k++) {
        const uint q = idx[D.first + k * D.tris * 3u / kS];
        const vec3 d = pos(q) - pm;
        A += outerProduct(d, d);
        B += outerProduct(d, clip(q).xyz - cm);
    }
    const float tr = A[0][0] + A[1][1] + A[2][2];
    for (int d = 0; d < 3; d++) A[d][d] += tr * 1e-6;
    const mat3 m = transpose(inverse(A) * B);
    for (uint k = 0u; k < 3u; k++) near[D.tables + k] = vec4(m[k], 0.0);
}
shared vec3 lo[32], hi[32];
void main() {
    const uint t = gl_GlobalInvocationID.x, l = gl_LocalInvocationID.x;
    lo[l] = vec3(1e30), hi[l] = vec3(-1e30);
    for (uint k = 0u; k < 3u && t < D.tris; k++) {
        const vec3 v = pos(corner(t, k));
        near[corners() + t * 3u + k] = vec4(v, 0.0);
        lo[l] = min(lo[l], v), hi[l] = max(hi[l], v);
    }
    barrier();
    if (l != 0u) return;
    for (uint k = 1u; k < 32u; k++) lo[0] = min(lo[0], lo[k]), hi[0] = max(hi[0], hi[k]);
    near[D.tables + 3u + gl_WorkGroupID.x * 2u] = vec4(lo[0], 0.0);
    near[D.tables + 4u + gl_WorkGroupID.x * 2u] = vec4(hi[0], 0.0);
    if (t == 0u) camera();
}
#endif

#if PASS == 1
bool apart(vec3 lo, vec3 hi, vec3 smin, vec3 smax) { return any(greaterThan(lo, smax)) || any(lessThan(hi, smin)); }
bool group_apart(uint g, vec3 smin, vec3 smax) { return apart(near[D.tables + 3u + g * 2u].xyz, near[D.tables + 4u + g * 2u].xyz, smin, smax); }
bool inside(vec3 v, vec3 a, vec3 b, float eps) {  // on the side from a to b, ends included
    const vec3 d = b - a;
    const float t = dot(v - a, d) / dot(d, d), e = eps / length(d);
    return t > -e && t < 1.0 + e && distance(v, a + d * t) < eps;
}
// Some rings have one more corner halfway along a straight side. Left where it is, it would be a dent between two round
// halves: it goes where the whole side, once round, passes. Is v such a corner of the side from a to b?
bool splits(vec3 v, vec3 nv, vec3 a, vec3 b, vec3 na, vec3 nb, float eps) {
    const float len = distance(a, b);
    return abs(distance(v, a) / len - 0.5) < 0.05 && dot(na, nv) > 0.85 && dot(nb, nv) > 0.85 && inside(v, a, b, eps);
}
// (one way out of the loops below: with a return inside them, NVIDIA's driver crashed building the pipeline)
uint side_link(uint t, uint k) {
    const uint k1 = (k + 1u) % 3u;
    const vec3 a = at(t, k), b = at(t, k1);
    const float eps = slack(a);
    const vec3 smin = min(a, b) - eps, smax = max(a, b) + eps;
    const uint groups = (D.tris + 31u) / 32u;
    uint r = 0u;
    bool met = false;
    for (uint n = 0u; n < groups && !met; n++) {
        const uint g = (t / 32u + n) % groups;  // (its own first: most neighbours are there)
        if (group_apart(g, smin, smax)) continue;
        for (uint j = g * 32u; j < min(D.tris, g * 32u + 32u) && !met; j++) {
            if (j == t) continue;
            const vec3 w[3] = vec3[3](at(j, 0u), at(j, 1u), at(j, 2u));
            if (apart(min(min(w[0], w[1]), w[2]), max(max(w[0], w[1]), w[2]), smin, smax)) continue;
            uint la = 3u, lb = 3u;
            for (uint l = 0u; l < 3u; l++) {
                if (same(w[l], a, eps)) la = l;
                else if (same(w[l], b, eps)) lb = l;
            }
            if (la != 3u && lb != 3u) {
                r = chosen(j) ? j << 6 | la << 4 | lb << 2 | 2u : 1u;
                met = true;
                continue;
            }
            // a corner halfway along the other's side: straight ones meet, and those of a corner that moves
            const vec3 na = normal(corner(t, k)), nb = normal(corner(t, k1));
            for (uint l = 0u; l < 3u; l++) {
                const uint l1 = (l + 1u) % 3u;
                if (inside(a, w[l], w[l1], eps) && inside(b, w[l], w[l1], eps)) {
                    const vec3 v = la == l || la == l1 ? b : a, nv = la == l || la == l1 ? nb : na;
                    const bool half_ = chosen(j) && splits(v, nv, w[l], w[l1], normal(corner(j, l)), normal(corner(j, l1)), eps) &&
                                       (la != 3u || lb != 3u);
                    r = half_ ? j << 6 | l << 4 | 3u : 1u;
                } else if (la != l && lb != l && inside(w[l], a, b, eps)) {
                    if (!(chosen(j) && splits(w[l], normal(corner(j, l)), a, b, na, nb, eps))) r = 1u;
                }
            }
        }
    }
    return r;
}
uvec2 corner_link(uint t, uint k) {
    const vec3 v = at(t, k), nv = normal(corner(t, k));
    const float eps = slack(v);
    uvec2 r = uvec2(0u);
    vec3 e[12];  // the other ends of the sides that start here, and whose they are
    uint of[12], ne = 0u;
    bool held = false;  // by a triangle that stays as it is
    for (uint g = 0u; g * 32u < D.tris; g++) {
        if (group_apart(g, v - eps, v + eps)) continue;
        for (uint j = g * 32u; j < min(D.tris, g * 32u + 32u); j++) {
            const vec3 w[3] = vec3[3](at(j, 0u), at(j, 1u), at(j, 2u));
            if (apart(min(min(w[0], w[1]), w[2]), max(max(w[0], w[1]), w[2]), v - eps, v + eps)) continue;
            if (!chosen(j)) {
                held = held || same(w[0], v, eps) || same(w[1], v, eps) || same(w[2], v, eps);
                continue;
            }
            for (uint l = 0u; l < 3u; l++) {
                const uint l1 = (l + 1u) % 3u;
                const bool here = same(w[l], v, eps), there = same(w[l1], v, eps);
                if (here != there) {
                    if (ne < 12u) {
                        e[ne] = here ? w[l1] : w[l];
                        of[ne++] = j * 3u + (here ? l1 : l);
                    }
                } else if (!here && r.x == 0u && splits(v, nv, w[l], w[l1], normal(corner(j, l)), normal(corner(j, l1)), eps)) {
                    r = uvec2(j * 3u + l, j * 3u + l1) + 1u;
                }
            }
        }
    }
    for (uint a = 0u; a < ne && r.x == 0u; a++)
        for (uint b = 0u; b < a && r.x == 0u; b++) {
            const vec3 da = e[a] - v, db = e[b] - v;
            if (dot(da, db) > -0.998 * length(da) * length(db)) continue;
            const vec3 na = normal(idx[D.first + of[a]]), nb = normal(idx[D.first + of[b]]);
            if (dot(na, nb) < 0.9 && dot(na, nv) > 0.85 && dot(nb, nv) > 0.85) r = uvec2(of[a], of[b]) + 1u;
        }
    return held ? uvec2(0u) : r;
}
// Beyond one of its ends, does the surface go on with a much shorter side that turns too, or bend sharply? Then the
// normal there leans because of that, not because the side is part of a curve. So it does when only that end's leans
// (the ground, long and flat up to its brink) unless the surface goes on turning there, as after a pipe's first piece.
bool flat_side(uint t, uint k) {
    const uint k1 = (k + 1u) % 3u;
    bool r = false;
    for (int e = 0; e < 2; e++) {
        const vec3 v = at(t, e == 0 ? k1 : k), a = at(t, e == 0 ? k : k1), nv = normal(corner(t, e == 0 ? k1 : k));
        const float eps = slack(v), len = distance(v, a);
        const vec3 d = (v - a) / len;
        float best = 0.45, on = len;
        bool bent = false, on_turning = false;
        const bool alone = abs(dot(d, nv)) > 4.0 * abs(dot(d, normal(corner(t, e == 0 ? k : k1))));
        for (uint g = 0u; g * 32u < D.tris; g++) {
            if (group_apart(g, v - eps, v + eps)) continue;
            for (uint j = g * 32u; j < min(D.tris, g * 32u + 32u); j++)
                for (uint l = 0u; l < 3u; l++) {
                    if (!same(at(j, l), v, eps) || dot(normal(corner(j, l)), nv) < 0.85) continue;
                    for (uint m = 1u; m < 3u; m++) {
                        const uint o1 = (l + m) % 3u;
                        const vec3 w = at(j, o1) - v;
                        const float lw = length(w), c = dot(w, d) / max(lw, 1e-9);
                        if (c > best + 1e-3) {
                            best = c;
                            on_turning = dot(normal(corner(j, o1)), nv) < 0.966;
                            on = on_turning ? lw : len;
                        }
                        bent = bent || (c > -0.5 && abs(dot(w, nv)) > 0.65 * lw);
                    }
                }
        }
        r = r || on < 0.4 * len || (bent && best == 0.45) || (alone && !on_turning);
    }
    return r;
}
void main() {
    const uint t = gl_GlobalInvocationID.x;
    if (t >= D.tris) return;
    const bool on = chosen(t);
    uint flats = 0u;
    for (uint k = 0u; k < 3u; k++) if (on && flat_side(t, k)) flats |= 1u << k;
    links[t * 10u + 9u] = flats;
    for (uint k = 0u; k < 3u; k++) {
        links[t * 10u + k] = on ? side_link(t, k) : 1u;
        const uvec2 c = on ? corner_link(t, k) : uvec2(0u);
        links[t * 10u + 3u + k * 2u] = c.x;
        links[t * 10u + 4u + k * 2u] = c.y;
    }
}
#endif

#if PASS == 2
// How much a side with these normals at its ends curves: not at all when they hardly turn (straight pipes, where the
// artists' normals lean a little along them, by chance), nor when they turn as over an edge, nor when they lean at one
// end only (the last flat piece before a rounded border).
float turns(vec3 a, vec3 b, vec3 na, vec3 nb) {
    const float c = dot(na, nb), x = -dot(b - a, na), y = dot(b - a, nb);
    if (x * y <= 0.0) return 0.0;
    return (1.0 - smoothstep(0.9848, 0.9976, c)) * smoothstep(0.2588, 0.4226, c)  // (10 and 4 degrees; 75 and 65)
           * min(1.0, 8.0 * min(abs(x), abs(y)) / abs(x + y));
}
// Its two control points leave it along the average of the two normals, as far as they lean apart on average. (Taking
// each end's own lean, as PN triangles do, bends a straight pipe into waves: the normals lean opposite ways there.)
vec3 bow(vec3 a, vec3 b, vec3 na, vec3 nb, float lean) {
    const vec3 d = b - a, s = na + nb, dir = s - d * (dot(s, d) / dot(d, d));
    const float l = length(dir);
    return l > 1e-3 ? dir * (lean / (6.0 * l)) : vec3(0.0);
}
// That lean for the side of triangle t from corner k to k1. A triangle's longest side crosses it, as from a pipe's ring
// to the next: it leans as the other two do, without what the straight one of them says by chance.
float lean(uint t, uint k, uint k1, vec3 a, vec3 b, vec3 v) {
    const uint kv = 3u - k - k1, flats = links[t * 10u + 9u];
    const vec3 na = normal(corner(t, k)), nb = normal(corner(t, k1)), nv = normal(corner(t, kv));
    const bool fwd = (k + 1u) % 3u == k1;  // (side i goes from corner i to the next)
    const vec3 s = v - a, r = b - v, ns = nv - na, nr = nb - nv;
    if (dot(b - a, b - a) <= max(dot(s, s), dot(r, r)))
        return (flats >> (fwd ? k : k1) & 1u) != 0u ? 0.0 : dot(b - a, nb - na) * turns(a, b, na, nb);
    const float ws = (flats >> (fwd ? kv : k) & 1u) != 0u ? 0.0 : turns(a, v, na, nv);
    const float wr = (flats >> (fwd ? k1 : kv) & 1u) != 0u ? 0.0 : turns(v, b, nv, nb);
    return dot(s, ns) * ws + dot(r, nr) * wr + (dot(s, nr) + dot(r, ns)) * ws * wr;
}
// where a corner halfway along a side goes
vec3 moved(uint t, uint k) {
    const vec3 p = at(t, k);
    const uint ia = links[t * 10u + 3u + k * 2u], ib = links[t * 10u + 4u + k * 2u];
    if (ia == 0u) return p;
    const uint ta = (ia - 1u) / 3u, ka = (ia - 1u) % 3u, tb = (ib - 1u) / 3u, kb = (ib - 1u) % 3u;
    const vec3 a = at(ta, ka), b = at(tb, kb), na = normal(corner(ta, ka)), nb = normal(corner(tb, kb));
    if (distance(p, (a + b) * 0.5) > 0.06 * distance(a, b)) return p;  // (no longer there)
    const float x = distance(p, a) / (distance(p, a) + distance(p, b));
    const float l = ta == tb ? lean(ta, ka, kb, a, b, at(ta, 3u - ka - kb)) : dot(b - a, nb - na) * turns(a, b, na, nb);
    return p + bow(a, b, na, nb, l) * (3.0 * x * (1.0 - x));
}
bool before(vec3 a, vec3 b) { return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z; }

vec3 p[3], q[3], arc[3];  // the corners, where they go, and each side's bow (side k: corners k and k + 1)
bool halved[3];           // half of a neighbour's side: every other point is on one of its straight pieces
bool whole[3];            // a side that stays straight is not cut: new points on it, rounded off, would leave pinholes
vec4 c[3];

// a point of side k, i steps from its first end
void along(int k, uint i, out vec3 fp, out vec3 np) {
    int a = k, b = (k + 1) % 3;
    if (before(p[b], p[a])) {
        const int s = a; a = b; b = s;
        i = D.n - i;
    }
    const float t = float(i) / float(D.n), u = 1.0 - t, h = 1.0 / float(D.n);
    fp = p[a] * u + p[b] * t;
    float bulge = 3.0 * u * t;
    if (halved[k] && (i & 1u) == 1u) bulge = 1.5 * ((u + h) * (t - h) + (u - h) * (t + h));
    np = q[a] * u + q[b] * t + arc[k] * bulge;
}
void main() {
    const uint t = gl_GlobalInvocationID.x;
    if (t >= D.tris) return;
    const uint n = D.n, base = D.to + t * n * n * 3u;
    const uint i[3] = uint[3](corner(t, 0u), corner(t, 1u), corner(t, 2u));
    vec3 nn[3];
    for (int k = 0; k < 3; k++) {
        p[k] = at(t, uint(k)), q[k] = moved(t, uint(k)), c[k] = clip(i[k]), nn[k] = normal(i[k]);
    }
    for (int k = 0; k < 3; k++) {
        const int k1 = (k + 1) % 3;
        const uint link = links[t * 10u + uint(k)], j = link >> 6;
        halved[k] = false;
        arc[k] = vec3(0.0);
        if (link == 1u) continue;
        const float eps = 4.0 * slack(p[k]);
        if ((link & 3u) == 3u) {  // (the whole side's curve, from its end to its middle)
            const uint l = link >> 4 & 3u, l1 = (l + 1u) % 3u;
            const vec3 a = at(j, l), b = at(j, l1);
            if ((n & 1u) != 0u || !(same(a, p[k], eps) || same(a, p[k1], eps) || same(b, p[k], eps) || same(b, p[k1], eps))) continue;
            arc[k] = bow(a, b, normal(corner(j, l)), normal(corner(j, l1)), lean(j, l, l1, a, b, at(j, 3u - l - l1))) * 0.25;
            halved[k] = true;
            continue;
        }
        vec3 ea = nn[k], eb = nn[k1];  // the normals at its two ends
        float le = lean(t, uint(k), uint(k1), q[k], q[k1], q[3 - k - k1]);
        if ((link & 3u) == 2u) {
            const uint la = link >> 4 & 3u, lb = link >> 2 & 3u;
            const vec3 na = normal(corner(j, la)), nb = normal(corner(j, lb));
            if (dot(na, ea) < 0.85 || dot(nb, eb) < 0.85 || !same(at(j, la), p[k], eps) || !same(at(j, lb), p[k1], eps)) continue;
            ea = normalize(na + ea);
            eb = normalize(nb + eb);
            le = (le + lean(j, la, lb, moved(j, la), moved(j, lb), moved(j, 3u - la - lb))) * 0.5;
        }
        // (worked out from the same end as the neighbour does)
        const bool flip = before(p[k1], p[k]);
        arc[k] = flip ? bow(q[k1], q[k], eb, ea, le) : bow(q[k], q[k1], ea, eb, le);
    }
    bool flat_ = true;
    for (int k = 0; k < 3; k++) {
        whole[k] = dot(arc[k], arc[k]) < 1e-14 && q[k] == p[k] && q[(k + 1) % 3] == p[(k + 1) % 3];
        flat_ = flat_ && whole[k];
    }
    if (flat_) {  // as it was, and nothing in the other places
        for (uint v = 0u; v < n * n * 3u; v++)
            for (uint k = 0u; k < 24u; k++) o[(base + v) * 24u + k] = v < 3u ? V(i[v], k) : 0.0;
        if (D.keep != 0xffffffffu)
            for (uint v = 0u; v < n * n * 3u; v++) now[D.keep + base - D.to + v] = v < 3u ? c[v] : vec4(0.0);
        return;
    }
    const mat3 m = mat3(near[D.tables].xyz, near[D.tables + 1u].xyz, near[D.tables + 2u].xyz);
    const vec3 mid = (arc[0] + arc[1] + arc[2]) * 0.5;  // the surface's middle control point: how far it leaves the triangle
    float at_corner[3][24];
    for (int l = 0; l < 3; l++) for (uint k = 4u; k < 24u; k++) at_corner[l][k] = V(i[l], k);
    const vec4 q0 = quat(i[0]);
    float sg[3] = float[3](1.0, 1.0, 1.0);  // (the vertex shader's: the corners' quaternions on the first one's side)
    for (int k = 1; k < 3; k++) if (dot(quat(i[k]), q0) < 0.0) sg[k] = -1.0;
    // n rows of 2r + 1 triangles, wound as the original
    uint to = base;
    for (uint r = 0u; r < n; r++)
        for (uint s = 0u; s < 2u * r + 1u; s++) {
            const uint h = s / 2u;
            const bool up = (s & 1u) == 0u;
            // rows from corner 0; (row, place along it)
            const uvec2 g[3] = up ? uvec2[3](uvec2(r, h), uvec2(r + 1u, h), uvec2(r + 1u, h + 1u))
                                  : uvec2[3](uvec2(r, h), uvec2(r + 1u, h + 1u), uvec2(r, h + 1u));
            for (int v = 0; v < 3; v++, to++) {
                uint u2 = g[v].y, u0 = n - g[v].x, u1 = g[v].x - g[v].y;
                if (u2 == 0u && whole[0]) u0 = u0 * 2u >= n ? n : 0u, u1 = n - u0;
                else if (u0 == 0u && whole[1]) u1 = u1 * 2u >= n ? n : 0u, u2 = n - u1;
                else if (u1 == 0u && whole[2]) u2 = u2 * 2u >= n ? n : 0u, u0 = n - u2;
                const vec3 b = vec3(float(u0), float(u1), float(u2)) / float(n);
                vec3 fp, np;  // on the flat triangle, and on the curved one
                vec4 cl;
                const int sd = u2 == 0u ? 0 : u0 == 0u ? 1 : u1 == 0u ? 2 : -1;
                if (u0 == n || u1 == n || u2 == n) {
                    const int k = u0 == n ? 0 : u1 == n ? 1 : 2;
                    fp = p[k], np = q[k], cl = c[k];
                } else if (sd >= 0) {
                    along(sd, sd == 0 ? u1 : sd == 1 ? u2 : u0, fp, np);
                    int ka = sd, kb = (sd + 1) % 3;
                    if (before(p[kb], p[ka])) { const int x = ka; ka = kb; kb = x; }
                    cl = c[ka] * b[ka] + c[kb] * b[kb];
                } else {
                    fp = p[0] * b.x + p[1] * b.y + p[2] * b.z;
                    np = q[0] * b.x + q[1] * b.y + q[2] * b.z + mid * (6.0 * b.x * b.y * b.z);
                    for (int k = 0; k < 3; k++) np += arc[k] * (3.0 * b[k] * b[(k + 1) % 3] * (b[k] + b[(k + 1) % 3]));
                    cl = c[0] * b.x + c[1] * b.y + c[2] * b.z;
                }
                for (uint k = 4u; k < 24u; k++) {
                    float x = 0.0;
                    for (int l = 0; l < 3; l++) x += at_corner[l][k] * b[l] * (k < 8u ? sg[l] : 1.0);
                    o[to * 24u + k] = x;
                }
                const vec3 d = np - fp;
                cl += vec4(m * d, -d.z);
                o[to * 24u + 0u] = cl.x; o[to * 24u + 1u] = cl.y; o[to * 24u + 2u] = cl.z; o[to * 24u + 3u] = cl.w;
                o[to * 24u + 18u] = -np.x; o[to * 24u + 19u] = -np.y; o[to * 24u + 20u] = -np.z;
                if (D.keep != 0xffffffffu) now[D.keep + to - D.to] = cl;
            }
        }
}
#endif
)";
}  // namespace gpu
