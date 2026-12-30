// GLSL of the model rounding (PlanetPort, vk_round.inl): each triangle of a draw becomes n*n that follow the normals the
// game gives its corners ("Curved PN Triangles", Vlachos, Peters, Boyd and Mitchell, 2001).
#pragma once

namespace gpu {
// One thread per triangle, over the vertices as the game's vertex programs left them. A side's curve depends only on
// its two ends, and its points are always worked out from the same end: two neighbours get the very same points, so no
// cracks. A side where the neighbour's normals are others (a corner the artists wanted) stays straight. Texture
// coordinates, colours and the lighting's quaternions are spread as the GPU would over the flat triangle.
inline const char *const kVkRoundGLSL = R"(#version 450
layout(local_size_x = 32) in;
layout(std430, set = 0, binding = 15) readonly buffer GV { float gv[]; };
layout(std430, set = 0, binding = 16) readonly buffer CV { float cv[]; };
layout(std430, set = 0, binding = 17) readonly buffer IX { uint idx[]; };
layout(std430, set = 0, binding = 18) writeonly buffer OutV { float o[]; };
// for the search of neighbours: the camera (three), each group of 32 triangles' box (two), then each triangle's corners (three)
layout(std430, set = 0, binding = 19) buffer Near { vec4 near[]; };
layout(push_constant) uniform P {
    uint first, tris;  // the draw, in idx
    uint to, n;        // its first vertex in o; triangles a side
    float umin;        // only triangles whose texture coordinates are all at least this
    float reach;       // sides longer than this run along a straight pipe
    uint boxes;        // the draw's place in near
    uint pass;         // 0: writes near; 1: the triangles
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
uint corners() { return D.boxes + 3u + (D.tris + 31u) / 32u * 2u; }
bool chosen(uint t) {
    for (uint k = 0u; k < 3u; k++)
        if (V(corner(t, k), 12u) < D.umin) return false;
    return true;
}
bool before(vec3 a, vec3 b) { return a.x != b.x ? a.x < b.x : a.y != b.y ? a.y < b.y : a.z < b.z; }

vec3 p[3], arc[3];  // the corners; each side's bow (side k: corners k and k + 1)
vec4 c[3];
mat3 m;  // view space to clip x, y and z (differences)

// How far a side's two control points leave it: the arc whose ends lean as the two normals do on average. (Taking each
// end's own lean, as PN triangles do, bends a straight pipe into waves: the artists' normals lean opposite ways there.)
vec3 bow(vec3 a, vec3 b, vec3 na, vec3 nb) {
    const vec3 d = b - a, s = na + nb, dir = s - d * (dot(s, d) / dot(d, d));
    const float l = length(dir);
    return l > 1e-3 ? dir * (dot(d, nb - na) / (6.0 * l)) : vec3(0.0);
}
bool inside(vec3 v, vec3 a, vec3 b, float eps) {  // on the side from a to b, ends included
    const vec3 d = b - a;
    const float t = dot(v - a, d) / dot(d, d), e = eps / length(d);
    return t > -e && t < 1.0 + e && distance(v, a + d * t) < eps;
}
// A long side of a straight pipe: its own normals say nothing (they lean a little along the pipe, by chance), so one
// that runs along it stays straight, and one that crosses from ring to ring bows as the piece of ring beside it (x).
// y: whether the side a-b crosses, being the longest of its triangle (third corner v).
vec2 ring(vec3 a, vec3 b, vec3 v, vec3 na, vec3 nb, vec3 nv) {
    const vec3 s = v - a, r = b - v;
    const float ls = dot(s, s), lr = dot(r, r), l = dot(b - a, b - a);
    return vec2((ls < lr ? dot(s, nv - na) : dot(r, nb - nv)) / 6.0, l > max(ls, lr) ? 1.0 : 0.0);
}
// a point of side k, t of the way from its first end
void along(int k, float t, out vec3 fp, out vec3 at) {
    int a = k, b = (k + 1) % 3;
    if (before(p[b], p[a])) {
        const int s = a; a = b; b = s;
        t = 1.0 - t;
    }
    const float u = 1.0 - t;
    fp = p[a] * u + p[b] * t;
    at = fp + arc[k] * (3.0 * u * t);
}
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
    m = transpose(inverse(A) * B);
    for (uint k = 0u; k < 3u; k++) near[D.boxes + k] = vec4(m[k], 0.0);
}
shared vec3 lo[32], hi[32];
void main() {
    const uint t = gl_GlobalInvocationID.x;
    if (D.pass == 0u) {
        const uint l = gl_LocalInvocationID.x;
        lo[l] = vec3(1e30), hi[l] = vec3(-1e30);
        for (uint k = 0u; k < 3u && t < D.tris; k++) {
            const vec3 v = pos(corner(t, k));
            near[corners() + t * 3u + k] = vec4(v, 0.0);
            lo[l] = min(lo[l], v), hi[l] = max(hi[l], v);
        }
        barrier();
        if (l != 0u) return;
        for (uint k = 1u; k < 32u; k++) lo[0] = min(lo[0], lo[k]), hi[0] = max(hi[0], hi[k]);
        near[D.boxes + 3u + gl_WorkGroupID.x * 2u] = vec4(lo[0], 0.0);
        near[D.boxes + 4u + gl_WorkGroupID.x * 2u] = vec4(hi[0], 0.0);
        if (t == 0u) camera();
        return;
    }
    if (t >= D.tris) return;
    const uint n = D.n, base = D.to + t * n * n * 3u;
    const uint i[3] = uint[3](corner(t, 0u), corner(t, 1u), corner(t, 2u));
    if (!chosen(t)) {  // as it was, and nothing in the other places
        for (uint v = 0u; v < n * n * 3u; v++)
            for (uint k = 0u; k < 24u; k++) o[(base + v) * 24u + k] = v < 3u ? V(i[v], k) : 0.0;
        return;
    }
    vec3 nn[3];
    for (int k = 0; k < 3; k++) p[k] = pos(i[k]), c[k] = clip(i[k]), nn[k] = normal(i[k]);
    // the neighbour across each side
    for (int k = 0; k < 3; k++) {
        const vec3 a = p[k], b = p[(k + 1) % 3];
        const float eps = 3e-4 * abs(a.z);  // (the game's own pieces meet this closely, not better)
        vec3 ea = nn[k], eb = nn[(k + 1) % 3];  // the normals at its two ends
        bool curved = true;
        const uint kv = uint(k + 2) % 3u;
        vec2 rg = ring(a, b, p[kv], nn[k], nn[(k + 1) % 3], nn[kv]);
        const vec3 smin = min(a, b) - eps, smax = max(a, b) + eps;
        bool met = false;
        const uint groups = (D.tris + 31u) / 32u;
        for (uint n0 = 0u; n0 < groups && !met; n0++) {
          const uint g = (t / 32u + n0) % groups;  // (its own first: most neighbours are there)
          if (any(greaterThan(near[D.boxes + 3u + g * 2u].xyz, smax)) || any(lessThan(near[D.boxes + 4u + g * 2u].xyz, smin))) continue;
          for (uint j = g * 32u; j < min(D.tris, g * 32u + 32u); j++) {
            if (j == t) continue;
            uint la = 3u, lb = 3u, lv = 0u;  // which of its corners are a, b and the third
            vec3 w3[3];
            for (uint l = 0u; l < 3u; l++) w3[l] = near[corners() + j * 3u + l].xyz;
            if (any(greaterThan(min(min(w3[0], w3[1]), w3[2]), smax)) || any(lessThan(max(max(w3[0], w3[1]), w3[2]), smin))) continue;
            for (uint l = 0u; l < 3u; l++) {
                const vec3 w = w3[l];
                if (all(lessThan(abs(w - a), vec3(eps)))) la = l;
                else if (all(lessThan(abs(w - b), vec3(eps)))) lb = l;
                else lv = l;
            }
            if (la == 3u || lb == 3u) {
                // a corner halfway along the other's side: only straight ones meet
                for (uint l = 0u; l < 3u && curved; l++)
                    curved = !(inside(a, w3[l], w3[(l + 1u) % 3u], eps) && inside(b, w3[l], w3[(l + 1u) % 3u], eps)) &&
                             !(la != l && lb != l && inside(w3[l], a, b, eps));
                continue;
            }
            const vec3 na = normal(corner(j, la)), nb = normal(corner(j, lb));
            curved = chosen(j) && dot(na, ea) > 0.85 && dot(nb, eb) > 0.85;
            ea = normalize(na + ea);
            eb = normalize(nb + eb);
            const vec2 other = ring(a, b, w3[lv], na, nb, normal(corner(j, lv)));
            rg = vec2((rg.x + other.x) * 0.5, max(rg.y, other.y));
            met = true;
            break;
          }
        }
        arc[k] = !curved ? vec3(0.0) : before(b, a) ? bow(b, a, eb, ea) : bow(a, b, ea, eb);
        if (curved && distance(a, b) > D.reach) {
            const vec3 d = before(b, a) ? a - b : b - a, s = ea + eb, dir = s - d * (dot(s, d) / dot(d, d));
            arc[k] = rg.y > 0.0 ? normalize(dir) * rg.x : vec3(0.0);
        }
    }
    m = mat3(near[D.boxes].xyz, near[D.boxes + 1u].xyz, near[D.boxes + 2u].xyz);
    const vec3 mid = (arc[0] + arc[1] + arc[2]) * 0.5;  // the surface's middle control point: how far it leaves the triangle
    float at_corner[3][24];
    for (int l = 0; l < 3; l++) for (uint k = 4u; k < 24u; k++) at_corner[l][k] = V(i[l], k);
    const vec4 q0 = quat(i[0]);
    float sg[3] = float[3](1.0, 1.0, 1.0);  // (the vertex shader's: the corners' quaternions on the first one's side)
    for (int k = 1; k < 3; k++) if (dot(quat(i[k]), q0) < 0.0) sg[k] = -1.0;
    // n rows of 2r + 1 triangles, wound as the original
    uint at = base;
    for (uint r = 0u; r < n; r++)
        for (uint s = 0u; s < 2u * r + 1u; s++) {
            const uint h = s / 2u;
            const bool up = (s & 1u) == 0u;
            // rows from corner 0; (row, place along it)
            const uvec2 g[3] = up ? uvec2[3](uvec2(r, h), uvec2(r + 1u, h), uvec2(r + 1u, h + 1u))
                                  : uvec2[3](uvec2(r, h), uvec2(r + 1u, h + 1u), uvec2(r, h + 1u));
            for (int v = 0; v < 3; v++, at++) {
                const uint u2 = g[v].y, u0 = n - g[v].x, u1 = g[v].x - g[v].y;
                const vec3 b = vec3(float(u0), float(u1), float(u2)) / float(n);
                vec3 fp, np;
                if (u0 == n) fp = np = p[0];
                else if (u1 == n) fp = np = p[1];
                else if (u2 == n) fp = np = p[2];
                else if (u2 == 0u) along(0, b.y, fp, np);
                else if (u0 == 0u) along(1, b.z, fp, np);
                else if (u1 == 0u) along(2, b.x, fp, np);
                else {
                    fp = p[0] * b.x + p[1] * b.y + p[2] * b.z;
                    np = fp + mid * (6.0 * b.x * b.y * b.z);
                    for (int k = 0; k < 3; k++) np += arc[k] * (3.0 * b[k] * b[(k + 1) % 3] * (b[k] + b[(k + 1) % 3]));
                }
                for (uint k = 4u; k < 24u; k++) {
                    float x = 0.0;
                    for (int l = 0; l < 3; l++) x += at_corner[l][k] * b[l] * (k < 8u ? sg[l] : 1.0);
                    o[at * 24u + k] = x;
                }
                // sides: from the same end as the neighbour, so that both round alike
                vec4 cl;
                int sd = u2 == 0u ? 0 : u0 == 0u ? 1 : u1 == 0u ? 2 : -1;
                if (sd < 0 || b[0] == 1.0 || b[1] == 1.0 || b[2] == 1.0) cl = c[0] * b.x + c[1] * b.y + c[2] * b.z;
                else {
                    int ka = sd, kb = (sd + 1) % 3;
                    if (before(p[kb], p[ka])) { const int x = ka; ka = kb; kb = x; }
                    cl = c[ka] * b[ka] + c[kb] * b[kb];
                }
                const vec3 d = np - fp;
                cl += vec4(m * d, -d.z);
                o[at * 24u + 0u] = cl.x; o[at * 24u + 1u] = cl.y; o[at * 24u + 2u] = cl.z; o[at * 24u + 3u] = cl.w;
                o[at * 24u + 18u] = -np.x; o[at * 24u + 19u] = -np.y; o[at * 24u + 20u] = -np.z;
            }
        }
}
)";
}  // namespace gpu
