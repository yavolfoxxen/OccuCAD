// SPDX-License-Identifier: LGPL-2.1-or-later
// The method is "Screened Poisson Surface Reconstruction" (Kazhdan and Hoppe, 2013), on a regular grid with our own code.
// The solution is a number for each cell: 0 outside, -1 inside. Its gradient must be equal to the normals of the points.
// The direction of the normals is not known. A coarse grid finds it, similar to "Iterative Poisson Surface Reconstruction" (Hou and others, 2022).
#include "surface.h"
#include "tree.h"
#include <cfloat>
#include <numeric>
namespace occucloud {
namespace {
struct Sample { V3 p, n; float area; bool sure = true; };   // sure: the direction of the normal is known

struct Level {
    int nx = 0, ny = 0, nz = 0; double h = 1;
    std::vector<float> u, f, c;    // The solution, the right side, and the strength of the points
    size_t size() const { return size_t(nx) * size_t(ny) * size_t(nz); }
    size_t at(int x, int y, int z) const { return (size_t(z) * size_t(ny) + size_t(y)) * size_t(nx) + size_t(x); }
};
template <class F> void rows(Task& t, int n, F f) {   // Like parallel(), but it does not change the progress.
    std::atomic<int> next{0};
    auto work = [&] { for (int z; !t.stop && (z = next++) < n;) f(z); };
    std::vector<std::thread> pool;
    for (int i = 1; i < t.threads && n >= 16; ++i) pool.emplace_back(work);
    work();
    for (auto& p : pool) p.join();
    if (t.stop) throw Stopped();
}

// Solves "sum of the neighbours - 6 u - c u = f" for all cells. Outside of the grid, u is 0. f and c contain the square of the step.
class Solver {
public:
    std::vector<Level> levels;
    D3 lo;
    // mirror: below the grid is a copy of the grid, as in a mirror. Then the solid goes straight through the lowest plane.
    Solver(D3 lo_, int nx, int ny, int nz, double h, Task& t, bool mirror = false) : lo(lo_), t_(t), mirror_(mirror) {
        for (;;) {
            Level l; l.nx = nx; l.ny = ny; l.nz = nz; l.h = h;
            l.u.assign(l.size(), 0.f); l.f.assign(l.size(), 0.f); l.c.assign(l.size(), 0.f);
            levels.push_back(std::move(l));
            if (std::min({nx, ny, nz}) <= 4 || nx % 2 || ny % 2 || nz % 2) break;
            nx /= 2; ny /= 2; nz /= 2; h *= 2;
        }
    }
    size_t bytes() const { size_t n = 0; for (const Level& l : levels) n += l.size() * 12; return n; }
    void clear() { for (Level& l : levels) { std::fill(l.u.begin(), l.u.end(), 0.f); std::fill(l.f.begin(), l.f.end(), 0.f); std::fill(l.c.begin(), l.c.end(), 0.f); } }

    // Adds the normals, and the strength of the points. strength 0: only the normals.
    void splat(const std::vector<Sample>& s, float strength) {
        Level& l = levels[0];
        const float k = float(1 / l.h);
        for (const Sample& q : s) {
            const float g[3] = {float((q.p.x - lo.x) * k), float((q.p.y - lo.y) * k), float((q.p.z - lo.z) * k)};
            if (!q.sure) continue;
            const float a = q.area * k * k;                       // In squares of the grid
            float w[3][2]; int b[3];
            for (int d = 0; d < 3; ++d) { b[d] = int(std::floor(g[d] - 0.5f)); w[d][1] = g[d] - 0.5f - float(b[d]); w[d][0] = 1 - w[d][1]; }
            // The part of the normal in the direction d is on the faces between two cells in that direction.
            for (int d = 0; d < 3; ++d) {
                const int e = int(std::floor(g[d])); const float r = g[d] - float(e), n = q.n[d] * a;
                const int u = (d + 1) % 3, v = (d + 2) % 3;
                for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j) for (int m = 0; m < 2; ++m) {
                    const float x = n * (m ? r : 1 - r) * w[u][i] * w[v][j];
                    int c[3]; c[u] = b[u] + i; c[v] = b[v] + j; c[d] = e + m;      // The face is between the cells c - 1 and c.
                    l.f[l.at(c[0], c[1], low(c[2]))] -= x;
                    --c[d];
                    l.f[l.at(c[0], c[1], low(c[2]))] += x;
                }
            }
            if (strength > 0) for (int z = 0; z < 2; ++z) for (int y = 0; y < 2; ++y) for (int x = 0; x < 2; ++x) {
                const float m = strength * a * w[0][x] * w[1][y] * w[2][z];
                const float off = (float(b[0] + x) + 0.5f - g[0]) * q.n.x + (float(b[1] + y) + 0.5f - g[1]) * q.n.y + (float(b[2] + z) + 0.5f - g[2]) * q.n.z;
                const size_t i = l.at(b[0] + x, b[1] + y, low(b[2] + z));
                l.c[i] += m; l.f[i] -= m * (std::max(-0.5f, std::min(0.5f, off * 0.5f)) - 0.5f);
            }
        }
    }
    // The values around the grid. Without them, the value there is 0, and an area without points gets a dent.
    // A far point sees each group of samples as one sample. The value is the part of all directions that the surface covers.
    void border(const std::vector<Sample>& s, double cell) {
        struct Group { D3 p, n; double a = 0; };
        std::vector<V3> q(s.size()); std::vector<uint32_t> ids(s.size());
        for (size_t i = 0; i < s.size(); ++i) { q[i] = s[i].p; ids[i] = uint32_t(i); }
        const Grid cells(q, ids, cell, t_);
        std::vector<Group> all(cells.keys.size());
        for (size_t i = 0; i < s.size(); ++i) { Group& k = all[cells.cell[i]]; const double a = s[i].area; k.p = k.p + D3(s[i].p) * a; k.n = k.n + D3(s[i].n) * a; k.a += a; }
        all.erase(std::remove_if(all.begin(), all.end(), [](const Group& k) { return !(k.a > 0); }), all.end());
        for (Group& k : all) k.p = k.p * (1 / k.a);
        for (size_t i = 0, n = mirror_ ? all.size() : 0; i < n; ++i) { Group k = all[i]; k.p.z = 2 * lo.z - k.p.z; k.n.z = -k.n.z; all.push_back(k); }
        Level& l = levels[0];
        const auto value = [&](double x, double y, double z) {
            const D3 at = lo + D3(x + 0.5, y + 0.5, z + 0.5) * l.h;
            double u = 0;
            for (const Group& k : all) { const D3 d = k.p - at; const double m = dot(d, d); u -= dot(k.n, d) / (m * std::sqrt(m)); }
            return float(std::max(-0.4, std::min(0.4, u / (4 * 3.14159265358979))));
        };
        rows(t_, l.nz, [&](int z) {
            for (int y = 0; y < l.ny; ++y) { l.f[l.at(0, y, z)] -= value(-1, y, z); l.f[l.at(l.nx - 1, y, z)] -= value(l.nx, y, z); }
            for (int x = 0; x < l.nx; ++x) { l.f[l.at(x, 0, z)] -= value(x, -1, z); l.f[l.at(x, l.ny - 1, z)] -= value(x, l.ny, z); }
            if (z && z < l.nz - 1) return;
            for (int y = 0; y < l.ny; ++y) for (int x = 0; x < l.nx; ++x) {
                if (!z && !mirror_) l.f[l.at(x, y, 0)] -= value(x, y, -1);
                if (z) l.f[l.at(x, y, z)] -= value(x, y, l.nz);
            }
        });
    }
    void solve(int cycles) {
        for (size_t i = 0; i + 1 < levels.size(); ++i) {
            const Level& a = levels[i]; Level& b = levels[i + 1];
            half(a, b, [&](size_t n) { return a.f[n]; }, b.f); half(a, b, [&](size_t n) { return a.c[n]; }, b.c);
        }
        std::vector<std::vector<float>> right;                    // The cycles change the right side of the coarse levels.
        for (size_t i = 1; i < levels.size(); ++i) right.push_back(levels[i].f);
        for (int i = int(levels.size()) - 1; i >= 0; --i) {
            if (i) levels[size_t(i)].f.swap(right[size_t(i) - 1]);
            if (size_t(i) + 1 < levels.size()) { std::fill(levels[size_t(i)].u.begin(), levels[size_t(i)].u.end(), 0.f); refine(size_t(i)); }
            if (i) std::vector<float>().swap(right[size_t(i) - 1]);
            for (int k = 0; k < (i ? 1 : cycles); ++k) cycle(size_t(i));
        }
    }
    float value(const V3& p) const { return sample(p, [&](size_t i) { return levels[0].u[i]; }); }
    D3 gradient(const V3& p, double r) const {
        D3 g; r *= levels[0].h;
        g.x = value({float(p.x + r), p.y, p.z}) - value({float(p.x - r), p.y, p.z});
        g.y = value({p.x, float(p.y + r), p.z}) - value({p.x, float(p.y - r), p.z});
        g.z = value({p.x, p.y, float(p.z + r)}) - value({p.x, p.y, float(p.z - r)});
        return g;
    }
private:
    Task& t_;
    bool mirror_;
    int low(int z) const { return mirror_ && z < 0 ? 0 : z; }
    template <class G> float sample(const V3& p, G get) const {
        const Level& l = levels[0]; const double k = 1 / l.h;
        const double g[3] = {(p.x - lo.x) * k - 0.5, (p.y - lo.y) * k - 0.5, (p.z - lo.z) * k - 0.5};
        const int n[3] = {l.nx, l.ny, l.nz}; int b[3]; float w[3];
        for (int d = 0; d < 3; ++d) { b[d] = std::max(0, std::min(n[d] - 2, int(std::floor(g[d])))); w[d] = float(std::max(0.0, std::min(1.0, g[d] - b[d]))); }
        float s = 0;
        for (int i = 0; i < 8; ++i) s += (i & 1 ? w[0] : 1 - w[0]) * (i & 2 ? w[1] : 1 - w[1]) * (i & 4 ? w[2] : 1 - w[2]) * get(l.at(b[0] + (i & 1), b[1] + (i >> 1 & 1), b[2] + (i >> 2)));
        return s;
    }
    float around(const Level& l, const float* u, int x, int y, int z, size_t i) {
        const size_t sx = size_t(l.nx), sy = sx * size_t(l.ny);
        return (x ? u[i - 1] : 0) + (x + 1 < l.nx ? u[i + 1] : 0) + (y ? u[i - sx] : 0) + (y + 1 < l.ny ? u[i + sx] : 0) + (z ? u[i - sy] : mirror_ ? u[i] : 0) + (z + 1 < l.nz ? u[i + sy] : 0);
    }
    void smooth(Level& l, int times) {
        for (int k = 0; k < times * 2; ++k) rows(t_, l.nz, [&](int z) {
            float* u = l.u.data();
            for (int y = 0; y < l.ny; ++y) {
                const size_t r = l.at(0, y, z);
                for (int x = (y + z + k) & 1; x < l.nx; x += 2) u[r + size_t(x)] = (around(l, u, x, y, z, r + size_t(x)) - l.f[r + size_t(x)]) / (6 + l.c[r + size_t(x)]);
            }
        });
    }
    // The values of 8 cells for one coarse cell. The square of the step is 4 times larger there, so the factor is 4 / 8.
    template <class G> void half(const Level& a, const Level& b, G get, std::vector<float>& out) {
        rows(t_, b.nz, [&](int z) {
            for (int y = 0; y < b.ny; ++y) for (int x = 0; x < b.nx; ++x) {
                float s = 0;
                for (int i = 0; i < 8; ++i) s += get(a.at(2 * x + (i & 1), 2 * y + (i >> 1 & 1), 2 * z + (i >> 2)));
                out[b.at(x, y, z)] = s * 0.5f;
            }
        });
    }
    // Adds the coarse solution to the fine solution.
    void refine(size_t i) {
        Level& a = levels[i]; const Level& b = levels[i + 1];
        rows(t_, a.nz, [&](int z) {
            const int Z = z / 2, Z2 = low(Z + (z & 1 ? 1 : -1));
            for (int y = 0; y < a.ny; ++y) {
                const int Y = y / 2, Y2 = Y + (y & 1 ? 1 : -1);
                const bool y2 = Y2 >= 0 && Y2 < b.ny, z2 = Z2 >= 0 && Z2 < b.nz;
                const auto line = [&](int X) {
                    if (X < 0 || X >= b.nx) return 0.f;
                    return (9 * b.u[b.at(X, Y, Z)] + (y2 ? 3 * b.u[b.at(X, Y2, Z)] : 0) + (z2 ? 3 * b.u[b.at(X, Y, Z2)] : 0) + (y2 && z2 ? b.u[b.at(X, Y2, Z2)] : 0)) * (1.f / 64);
                };
                float was = 0, now = line(0);
                float* u = &a.u[a.at(0, y, z)];
                for (int X = 0; X < b.nx; ++X) { const float next = line(X + 1); u[2 * X] += 3 * now + was; u[2 * X + 1] += 3 * now + next; was = now; now = next; }
            }
        });
    }
    void cycle(size_t i) {
        Level& a = levels[i];
        if (i + 1 == levels.size()) { smooth(a, 20); return; }
        smooth(a, 2);
        Level& b = levels[i + 1];
        half(a, b, [&](size_t n) {
            const int x = int(n % size_t(a.nx)), y = int(n / size_t(a.nx) % size_t(a.ny)), z = int(n / size_t(a.nx) / size_t(a.ny));
            return a.f[n] - around(a, a.u.data(), x, y, z, n) + (6 + a.c[n]) * a.u[n];
        }, b.f);
        std::fill(b.u.begin(), b.u.end(), 0.f);
        cycle(i + 1);
        refine(i);
        smooth(a, 2);
    }
};

// One sample for each cube: the mean position. Then the normal of the near samples, without a direction.
std::vector<Sample> samplesOf(const std::vector<V3>& p, double cell, Task& t) {
    std::vector<uint32_t> ids(p.size());
    std::iota(ids.begin(), ids.end(), 0u);
    std::vector<V3> q;
    {
        const Grid g(p, ids, cell, t);
        std::vector<D3> sum(g.keys.size()); std::vector<uint32_t> n(g.keys.size(), 0);
        for (size_t i = 0; i < p.size(); ++i) { sum[g.cell[i]] = sum[g.cell[i]] + D3(p[i]); ++n[g.cell[i]]; }
        q.resize(sum.size());
        for (size_t i = 0; i < q.size(); ++i) q[i] = (sum[i] * (1.0 / n[i])).f();
    }
    ids.resize(q.size());
    const Tree tree(q, ids, t.threads);
    std::vector<Sample> out(q.size());
    parallel(t, q.size(), [&](size_t a, size_t b) {
        constexpr size_t k = 12;
        uint32_t near[k]; float d2[k];
        for (size_t i = a; i < b; ++i) {
            const size_t got = tree.nearest(q[i], k, near, d2);
            Moments m;
            for (size_t j = 0; j < got; ++j) m.add(D3(q[near[j]]) - D3(q[i]));
            D3 axis[3]; double value[3]; m.axes(axis, value);
            // The samples have approximately one point in each cube, so the area is not much larger than one square.
            const double r2 = got > 6 ? d2[6] : 0;
            out[i] = {q[i], axis[0].f(), float(std::min(3.14159265 * r2 / 6.5, 3 * cell * cell))};
        }
    });
    return out;
}

struct Box { D3 lo; int nx, ny, nz; };
Box boxOf(D3 lo, D3 hi, double h, bool flat = false) {
    const D3 d = hi - lo;
    const double side = std::max({d.x, d.y, d.z});
    const int margin = std::max(4, int(std::ceil(side * 0.12 / h)));
    Box b; int n[3]; const double e[3] = {d.x, d.y, d.z};
    int step = 1; while (step * 4 < side / h && step < 32) step *= 2;
    for (int i = 0; i < 3; ++i) n[i] = (int(std::ceil(e[i] / h)) + (flat && i == 2 ? 1 : 2) * margin + step - 1) / step * step;
    b.nx = n[0]; b.ny = n[1]; b.nz = n[2];
    b.lo = (lo + hi) * 0.5 - D3(n[0], n[1], n[2]) * (h / 2);
    if (flat) b.lo.z = lo.z;
    return b;
}

// The scanner saw each point from outside. Thus more rays go out of the scan from the outside of the surface.
// The cubes around each point are also full. Thus the rays do not go through the gaps between the points.
void look(std::vector<Sample>& s, const std::vector<Sample>& points, const Box& b, double h, D3 middle, Task& t) {
    std::vector<uint8_t> full(size_t(b.nx) * size_t(b.ny) * size_t(b.nz), 0);
    const auto cell = [&](D3 g) -> int64_t {
        const int x = int(std::floor(g.x)), y = int(std::floor(g.y)), z = int(std::floor(g.z));
        return x < 0 || y < 0 || z < 0 || x >= b.nx || y >= b.ny || z >= b.nz ? -1 : (int64_t(z) * b.ny + y) * b.nx + x;
    };
    for (const Sample& q : points) for (int i = 0; i < 27; ++i) {
        const int64_t c = cell((D3(q.p) - b.lo) * (1 / h) + D3(i % 3 - 1, i / 3 % 3 - 1, i / 9 - 1));
        if (c >= 0) full[size_t(c)] = 1;
    }
    parallel(t, s.size(), [&](size_t a, size_t e) {
        for (size_t i = a; i < e; ++i) {
            const D3 g = (D3(s[i].p) - b.lo) * (1 / h), n(s[i].n);
            D3 u, v; frame(n, u, v);
            double score = 0;
            for (int side = -1; side <= 1; side += 2) for (int r = 0; r < 96; ++r) {
                const double z = (r + 0.5) / 96, w = std::sqrt(1 - z * z), f = r * 2.39996323;
                const D3 d = n * (side * z) + u * (w * std::cos(f)) + v * (w * std::sin(f));
                D3 p = g + n * (side * 2.1);
                for (;; p = p + d * 0.8) { const int64_t c = cell(p); if (c < 0) { score += side; break; } if (full[size_t(c)]) break; }
            }
            s[i].sure = score != 0;
            if (score < 0 || (score == 0 && dot(n, D3(s[i].p) - middle) < 0)) s[i].n = (n * -1).f();
        }
    }, 256);
}

// The triangles of one cube, for each of the 256 groups of corners that are inside. "Marching cubes", with a table that the program calculates.
// Two cubes always divide their common face in the same way, so the surface is closed.
struct Cubes {
    static constexpr int kMiddle = 12;                            // A corner in the middle of the loop
    struct Loop { uint8_t n, edge[12]; bool middle; std::vector<uint8_t> tri; };
    std::vector<Loop> table[256];
    static int edgeOf(int a, int b) {                             // Corners are bits: x 1, y 2, z 4. Edges: direction * 4 + number.
        const int d = a ^ b, l = a & b;
        return d == 1 ? (l >> 1) : d == 2 ? 4 + ((l & 1) | (l >> 1 & 2)) : 8 + (l & 3);
    }
    static bool sameFace(int a, int b) {
        for (int d = 0; d < 3; ++d) for (int s = 0; s < 2; ++s) {
            const auto on = [&](int e) { for (int c = 0; c < 8; ++c) for (int k = 0; k < 3; ++k) if (!(c >> k & 1) && edgeOf(c, c | 1 << k) == e) return k != d && (c >> d & 1) == s; return false; };
            if (on(a) && on(b)) return true;
        }
        return false;
    }
    // Divides a loop. The inner lines must not be on a face of the cube, because the next cube could have the same line.
    static bool divide(const uint8_t* e, int a, int b, std::vector<uint8_t>& out) {
        if (b - a < 2) return true;
        for (int m = a + 1; m < b; ++m) {
            if ((m > a + 1 && sameFace(e[a], e[m])) || (m < b - 1 && sameFace(e[m], e[b]))) continue;
            const size_t n = out.size();
            out.push_back(uint8_t(a)); out.push_back(uint8_t(b)); out.push_back(uint8_t(m));
            if (divide(e, a, m, out) && divide(e, m, b, out)) return true;
            out.resize(n);
        }
        return false;
    }
    Cubes() {
        for (int in = 1; in < 255; ++in) {
            int next[12]; std::fill(next, next + 12, -1);
            for (int d = 0; d < 3; ++d) for (int s = 0; s < 2; ++s) {
                const int u = 1 << (d + 1) % 3, v = 1 << (d + 2) % 3, o = s << d;
                int c[4] = {o, o | u, o | u | v, o | v};          // Counterclockwise around the direction d
                if (!s) std::swap(c[1], c[3]);                    // From outside of the cube
                for (int i = 0; i < 4; ++i) {                     // Each group of inside corners gets one line.
                    const int a = c[i], b = c[(i + 1) % 4];
                    if (!(in >> a & 1) || (in >> b & 1)) continue;    // From inside to outside
                    int j = i; while (in >> c[(j + 3) % 4] & 1) j = (j + 3) % 4;
                    next[edgeOf(a, b)] = edgeOf(c[j], c[(j + 3) % 4]);
                }
            }
            for (int e = 0; e < 12; ++e) while (next[e] >= 0) {
                Loop l; l.n = 0;
                for (int k = e; next[k] >= 0;) { l.edge[l.n++] = uint8_t(k); const int m = next[k]; next[k] = -1; k = m; }
                l.middle = !divide(l.edge, 0, l.n - 1, l.tri);
                table[in].push_back(l);
            }
        }
    }
};

template <class G> void extract(int nx, int ny, int nz, D3 lo, double h, G value, Skin& out, Task& t) {
    static const Cubes cubes;
    // The numbers of the corners on the edges, for two layers
    const size_t layer = size_t(nx) * size_t(ny);
    std::vector<uint32_t> num[2]; for (auto& n : num) n.assign(layer * 3, 0);
    std::vector<float> v[2]; for (auto& a : v) a.resize(layer);
    const auto fill = [&](int z, std::vector<float>& a) {
        for (int y = 0; y < ny; ++y) for (int x = 0; x < nx; ++x) {
            const bool edge = !x || !y || x == nx - 1 || y == ny - 1 || z == nz - 1;
            a[size_t(y) * size_t(nx) + size_t(x)] = edge ? 0.5f : value(x, y, z);
        }
    };
    fill(0, v[0]);
    for (int z = 0; z + 1 < nz; ++z) {
        if (z % 8 == 0) t.at(float(z) / float(nz));
        fill(z + 1, v[1]);
        const auto corner = [&](int x, int y, int k) { return v[k >> 2][size_t(y + (k >> 1 & 1)) * size_t(nx) + size_t(x + (k & 1))]; };
        const auto number = [&](int x, int y, int e) -> uint32_t {
            const int d = e / 4, i = e % 4; const int bit = 1 << d;
            const int a = d == 0 ? i << 1 : d == 1 ? (i & 1) | (i & 2) << 1 : i;
            uint32_t& n = num[a >> 2][(size_t(y + (a >> 1 & 1)) * size_t(nx) + size_t(x + (a & 1))) * 3 + size_t(d)];
            if (!n) {
                const float p = corner(x, y, a), q = corner(x, y, a | bit);
                const double w = std::max(0.02, std::min(0.98, double(p) / (double(p) - q)));   // Two corners must not be at the same position.
                D3 g(x + (a & 1) + 0.5, y + (a >> 1 & 1) + 0.5, z + (a >> 2) + 0.5);
                (d == 0 ? g.x : d == 1 ? g.y : g.z) += w;
                out.pos.push_back((lo + g * h).f());
                n = uint32_t(out.pos.size());
            }
            return n - 1;
        };
        for (int y = 0; y + 1 < ny; ++y) for (int x = 0; x + 1 < nx; ++x) {
            int in = 0;
            for (int k = 0; k < 8; ++k) in |= (corner(x, y, k) < 0) << k;
            for (const Cubes::Loop& l : cubes.table[in]) {
                uint32_t id[12];
                for (int i = 0; i < l.n; ++i) id[i] = number(x, y, l.edge[i]);
                if (!l.middle) { for (uint8_t i : l.tri) out.tri.push_back(id[i]); continue; }
                D3 m; for (int i = 0; i < l.n; ++i) m = m + D3(out.pos[id[i]]);
                out.pos.push_back((m * (1.0 / l.n)).f());
                for (int i = 0; i < l.n; ++i) { out.tri.push_back(id[(i + 1) % l.n]); out.tri.push_back(id[i]); out.tri.push_back(uint32_t(out.pos.size() - 1)); }
            }
        }
        num[0].swap(num[1]); std::fill(num[1].begin(), num[1].end(), 0u); v[0].swap(v[1]);
    }
}

// Removes the pieces that have no points or that are very small.
void dropPieces(Skin& s) {
    std::vector<uint32_t> root(s.pos.size());
    std::iota(root.begin(), root.end(), 0u);
    auto top = [&](uint32_t i) { while (root[i] != i) i = root[i] = root[root[i]]; return i; };
    for (size_t i = 0; i < s.tri.size(); i += 3) for (int k = 1; k < 3; ++k) { const uint32_t a = top(s.tri[i]), b = top(s.tri[i + size_t(k)]); if (a != b) root[std::max(a, b)] = std::min(a, b); }
    std::vector<double> volume(s.pos.size(), 0), area(s.pos.size(), 0), good(s.pos.size(), 0);
    for (size_t i = 0; i < s.tri.size(); i += 3) {
        const D3 a(s.pos[s.tri[i]]), b(s.pos[s.tri[i + 1]]), c(s.pos[s.tri[i + 2]]); const uint32_t r = top(s.tri[i]);
        const double f = length(cross(b - a, c - a)) / 2;
        volume[r] += dot(a, cross(b, c)) / 6; area[r] += f;
        if (std::max({s.away[s.tri[i]], s.away[s.tri[i + 1]], s.away[s.tri[i + 2]]}) <= s.limit) good[r] += f;
    }
    const double most = *std::max_element(volume.begin(), volume.end());
    std::vector<uint32_t> tri, name(s.pos.size(), UINT32_MAX); std::vector<V3> pos; std::vector<float> away;
    const auto keep = [&](uint32_t r) { return std::fabs(volume[r]) > most * 0.002 && good[r] > area[r] * 0.1; };
    for (uint32_t i = 0; i < root.size(); ++i) if (root[i] == i && keep(i)) { ++s.pieces; s.area += area[i]; s.empty += area[i] - good[i]; s.volume += volume[i]; }
    for (size_t i = 0; i < s.tri.size(); ++i) {
        const uint32_t p = s.tri[i];
        if (!keep(top(p))) continue;
        if (name[p] == UINT32_MAX) { name[p] = uint32_t(pos.size()); pos.push_back(s.pos[p]); away.push_back(s.away[p]); }
        tri.push_back(name[p]);
    }
    s.pos.swap(pos); s.tri.swap(tri); s.away.swap(away);
}
}

std::vector<V3> Skin::normals() const {
    std::vector<D3> n(pos.size());
    for (size_t i = 0; i < tri.size(); i += 3) {
        const D3 a(pos[tri[i]]), c = cross(D3(pos[tri[i + 1]]) - a, D3(pos[tri[i + 2]]) - a);
        for (size_t k = 0; k < 3; ++k) n[tri[i + k]] = n[tri[i + k]] + c;
    }
    std::vector<V3> out(n.size());
    for (size_t i = 0; i < n.size(); ++i) out[i] = unit(n[i]).f();
    return out;
}

Skin makeSurface(const std::vector<V3>& points, double spacing, const SurfaceOptions& o, Task& t) {
    if (points.size() < 100) throw Error("The scan has too few points for a surface.");
    D3 lo(points[0]), hi = lo;
    for (const V3& p : points) { lo = {std::min(lo.x, double(p.x)), std::min(lo.y, double(p.y)), std::min(lo.z, double(p.z))}; hi = {std::max(hi.x, double(p.x)), std::max(hi.y, double(p.y)), std::max(hi.z, double(p.z))}; }
    const double side = std::max({hi.x - lo.x, hi.y - lo.y, hi.z - lo.z});
    if (!(side > 0)) throw Error("All points are at the same position.");
    const int detail = std::max(16, std::min(512, o.detail));
    Skin out;
    out.step = std::max(side / detail, std::min(spacing, side / 16));
    constexpr size_t kMost = 200u << 20;                          // Bytes. The Quest 2 has approximately 2 GB for the full app.
    Box b = boxOf(lo, hi, out.step, o.flat);
    while (size_t(b.nx) * size_t(b.ny) * size_t(b.nz) * 14 > kMost) { out.step *= 1.05; b = boxOf(lo, hi, out.step, o.flat); }

    t.range(0.f, 0.05f);
    std::vector<Sample> fine = samplesOf(points, out.step, t);

    // The direction of the normals, on a coarse grid
    t.range(0.05f, 0.08f);
    const double coarse = std::max(side / 56, out.step);
    {
        std::vector<V3> q(fine.size());
        for (size_t i = 0; i < q.size(); ++i) q[i] = fine[i].p;
        std::vector<Sample> s = samplesOf(q, coarse, t);
        const Box c = boxOf(lo, hi, coarse);
        const double block = std::max({side / 96, out.step, spacing});
        look(s, fine, boxOf(lo, hi, block), block, (lo + hi) * 0.5, t);
        Solver g(c.lo, c.nx, c.ny, c.nz, coarse, t);
        const int most = 30;
        t.range(0.08f, 0.35f);
        for (int k = 0; k < most; ++k) {
            t.at(float(k) / most);
            g.clear(); g.splat(s, 0); g.solve(1);
            size_t turned = 0;
            for (Sample& q : s) if (dot(g.gradient(q.p, 1.0), D3(q.n)) < 0) { q.n = (D3(q.n) * -1).f(); ++turned; }
            for (Sample& q : s) if (!q.sure) { q.sure = true; ++turned; }
            if (turned * 1000 <= s.size()) break;
        }
        for (Sample& q : fine) if (dot(g.gradient(q.p, 1.0), D3(q.n)) < 0) q.n = (D3(q.n) * -1).f();
    }
    t.range(0.35f, 0.8f);
    Solver g(b.lo, b.nx, b.ny, b.nz, out.step, t, o.flat);
    out.memory = g.bytes();
    g.splat(fine, 1);
    g.border(fine, side / 8);
    g.solve(2);
    t.range(0.8f, 0.9f);
    const Level& l = g.levels[0];
    // One more layer below the grid. With a flat bottom, its values put the surface exactly on the lowest plane.
    extract(b.nx, b.ny, b.nz + 1, b.lo - D3(0, 0, out.step), out.step, [&](int x, int y, int z) {
        if (!z && !o.flat) return 0.5f;
        const float v = l.u[l.at(x, y, z ? z - 1 : 0)] + 0.5f;
        return z ? v : std::fabs(v);
    }, out, t);
    if (out.tri.empty()) throw Error("The app cannot make a surface from these points.");

    t.range(0.9f, 1.f);
    std::vector<uint32_t> ids(fine.size()); std::vector<V3> q(fine.size());
    for (size_t i = 0; i < q.size(); ++i) { ids[i] = uint32_t(i); q[i] = fine[i].p; }
    const Tree tree(q, ids, t.threads);
    out.limit = 2.5 * std::max(out.step, spacing);
    out.away.resize(out.pos.size());
    parallel(t, out.pos.size(), [&](size_t a, size_t e) { for (size_t i = a; i < e; ++i) { uint32_t n; float d; tree.nearest(out.pos[i], 1, &n, &d); out.away[i] = std::sqrt(d); } });
    dropPieces(out);
    if (out.tri.empty()) throw Error("The app cannot make a surface from these points.");
    return out;
}
}
