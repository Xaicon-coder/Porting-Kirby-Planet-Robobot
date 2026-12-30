// GLSL of the model rounding (PlanetPort, vk_round.inl): each triangle of a draw becomes n*n that follow the normals the
// game gives its corners (after "Curved PN Triangles", Vlachos, Peters, Boyd and Mitchell, 2001).
#pragma once

namespace gpu {
// Three kernels, PASS: 0 the search tables, 1 what each side and corner touches, 2 the finer triangles. They read the
// vertices as the game's vertex programs left them. What touches what does not change while a model moves: pass 1 looks at
// an eighth of a draw in each picture, and at all of it when the draw is another one.
//
// A side's curve depends only on its two ends, so two neighbours get the same points and no cracks. A side where the
// neighbour's normals are others (a corner the artists wanted) stays straight. Texture coordinates, colours and the
// lighting's quaternions are spread as the GPU would over the flat triangle.
inline const char *const kVkRoundGLSL = R"(
layout(local_size_x = 32) in;
layout(std430, set = 0, binding = 15) readonly buffer GV { float gv[]; };
layout(std430, set = 0, binding = 16) readonly buffer CV { float cv[]; };
layout(std430, set = 0, binding = 17) readonly buffer IX { uint idx[]; };
layout(std430, set = 0, binding = 18) writeonly buffer OutV { float o[]; };
// the camera (three), each group of 32 triangles' box (two), then each triangle's corners (three)
layout(std430, set = 0, binding = 19) buffer Near { vec4 near[]; };
layout(std430, set = 0, binding = 20) writeonly buffer Now { vec4 now[]; };  // where they are, for the next picture
// kept from picture to picture, nine a triangle: its sides (0 nothing beyond, 1 straight, a neighbour's side: 2, or the
// whole side it is half of: 3, with the triangle and its corners) and, for each corner that moves, the two ends of the
// side it is on (triangle * 3 + corner + 1)
layout(std430, set = 0, binding = 21) buffer Links { uint links[]; };
layout(push_constant) uniform P {
    uint first, tris;  // the draw, in idx
    uint to, n;        // its first vertex in o; triangles a side
    float umin;        // only triangles whose texture coordinates are all at least this
    float reach;       // sides longer than this run along a straight pipe
    uint tables;       // the draw's place in near
    uint keep;         // (interpolation) its first vertex in now; 0xffffffff: none
    uint phase;        // the eighth of the links to look at; 8: all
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
bool chosen(uint t) {
    for (uint k = 0u; k < 3u; k++)
        if (V(corner(t, k), 12u) < D.umin) return false;
    return true;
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
    return len <= D.reach && min(distance(v, a), distance(v, b)) > 0.2 * len && dot(na, nv) > 0.85 && dot(nb, nv) > 0.85 && inside(v, a, b, eps);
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
                                       (la != 3u || lb != 3u) && abs(distance(v, w[l]) / distance(w[l], w[l1]) - 0.5) < 0.05;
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
    for (uint g = 0u; g * 32u < D.tris && r.x == 0u; g++) {
        if (group_apart(g, v - eps, v + eps)) continue;
        for (uint j = g * 32u; j < min(D.tris, g * 32u + 32u) && r.x == 0u; j++) {
            const vec3 w[3] = vec3[3](at(j, 0u), at(j, 1u), at(j, 2u));
            if (apart(min(min(w[0], w[1]), w[2]), max(max(w[0], w[1]), w[2]), v - eps, v + eps) || !chosen(j)) continue;
            for (uint l = 0u; l < 3u; l++) {
                const uint l1 = (l + 1u) % 3u;
                const bool here = same(w[l], v, eps), there = same(w[l1], v, eps);
                if (here != there) {
                    if (ne < 12u && distance(w[l], w[l1]) <= D.reach) {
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
    return r;
}
void main() {
    const uint t = gl_GlobalInvocationID.x;
    if (t >= D.tris || (D.phase < 8u && gl_WorkGroupID.x % 8u != D.phase)) return;
    const bool on = chosen(t);
    for (uint k = 0u; k < 3u; k++) {
        links[t * 9u + k] = on ? side_link(t, k) : 1u;
        const uvec2 c = on ? corner_link(t, k) : uvec2(0u);
        links[t * 9u + 3u + k * 2u] = c.x;
        links[t * 9u + 4u + k * 2u] = c.y;
    }
}
#endif

#if PASS == 2
// How far a side's two control points leave it: the arc whose ends lean as the two normals do on average. (Taking each
// end's own lean, as PN triangles do, bends a straight pipe into waves: the artists' normals lean opposite ways there.)
vec3 bow(vec3 a, vec3 b, vec3 na, vec3 nb) {
    const vec3 d = b - a, s = na + nb, dir = s - d * (dot(s, d) / dot(d, d));
    const float l = length(dir);
    return l > 1e-3 ? dir * (dot(d, nb - na) / (6.0 * l)) : vec3(0.0);
}
// A long side of a straight pipe: its own normals say nothing (they lean a little along the pipe, by chance), so one
// that runs along it stays straight, and one that crosses from ring to ring bows as the piece of ring beside it (x).
// y: whether the side a-b crosses, being the longest of its triangle (third corner v).
vec2 ring(vec3 a, vec3 b, vec3 v, vec3 na, vec3 nb, vec3 nv) {
    const vec3 s = v - a, r = b - v;
    const float ls = dot(s, s), lr = dot(r, r), l = dot(b - a, b - a);
    return vec2((ls < lr ? dot(s, nv - na) : dot(r, nb - nv)) / 6.0, l > max(ls, lr) ? 1.0 : 0.0);
}
bool before(vec3 a, vec3 b) { return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z; }

vec3 p[3], q[3], arc[3];  // the corners, where they go, and each side's bow (side k: corners k and k + 1)
bool halved[3];           // half of a neighbour's side: every other point is on one of its straight pieces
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
    if (!chosen(t)) {  // as it was, and nothing in the other places
        for (uint v = 0u; v < n * n * 3u; v++)
            for (uint k = 0u; k < 24u; k++) o[(base + v) * 24u + k] = v < 3u ? V(i[v], k) : 0.0;
        if (D.keep != 0xffffffffu)
            for (uint v = 0u; v < n * n * 3u; v++) now[D.keep + base - D.to + v] = v < 3u ? clip(i[v]) : vec4(0.0);
        return;
    }
    vec3 nn[3];
    for (int k = 0; k < 3; k++) {
        p[k] = q[k] = at(t, uint(k)), c[k] = clip(i[k]), nn[k] = normal(i[k]);
        const uint ia = links[t * 9u + 3u + uint(k) * 2u], ib = links[t * 9u + 4u + uint(k) * 2u];
        if (ia != 0u) {
            const vec3 a = near[corners() + ia - 1u].xyz, b = near[corners() + ib - 1u].xyz;
            const float x = distance(p[k], a) / (distance(p[k], a) + distance(p[k], b));
            q[k] += bow(a, b, normal(idx[D.first + ia - 1u]), normal(idx[D.first + ib - 1u])) * (3.0 * x * (1.0 - x));
        }
    }
    for (int k = 0; k < 3; k++) {
        const int k1 = (k + 1) % 3, kv = (k + 2) % 3;
        const uint link = links[t * 9u + uint(k)], j = link >> 6;
        halved[k] = false;
        arc[k] = vec3(0.0);
        if (link == 1u) continue;
        if ((link & 3u) == 3u && (n & 1u) == 0u) {  // (the whole side's curve, from its end to its middle)
            const uint l = link >> 4 & 3u, l1 = (l + 1u) % 3u;
            arc[k] = bow(at(j, l), at(j, l1), normal(corner(j, l)), normal(corner(j, l1))) * 0.25;
            halved[k] = true;
            continue;
        }
        vec3 ea = nn[k], eb = nn[k1];  // the normals at its two ends
        vec2 rg = ring(p[k], p[k1], p[kv], nn[k], nn[k1], nn[kv]);
        if ((link & 3u) == 2u) {
            const uint la = link >> 4 & 3u, lb = link >> 2 & 3u, lv = 3u - la - lb;
            const vec3 na = normal(corner(j, la)), nb = normal(corner(j, lb));
            if (dot(na, ea) < 0.85 || dot(nb, eb) < 0.85) continue;
            ea = normalize(na + ea);
            eb = normalize(nb + eb);
            const vec2 other = ring(p[k], p[k1], at(j, lv), na, nb, normal(corner(j, lv)));
            rg = vec2((rg.x + other.x) * 0.5, max(rg.y, other.y));
        }
        // (worked out from the same end as the neighbour does)
        const bool flip = before(p[k1], p[k]);
        const vec3 a = flip ? q[k1] : q[k], b = flip ? q[k] : q[k1], na = flip ? eb : ea, nb = flip ? ea : eb;
        if (distance(a, b) <= D.reach) arc[k] = bow(a, b, na, nb);
        else if (rg.y > 0.0) {
            const vec3 d = b - a, s = na + nb;
            arc[k] = normalize(s - d * (dot(s, d) / dot(d, d))) * rg.x;
        }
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
                const uint u2 = g[v].y, u0 = n - g[v].x, u1 = g[v].x - g[v].y;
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
