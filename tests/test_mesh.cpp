#include <cstdio>
#include "cut/mesh.h"
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main() {
    int fails = 0;
    CpuMesh e = meshEllipsoid({0.1f, 0.3f, 0.15f}, 20, 14, SURF_SKIN);
    CHECK(e.volume() > 0.0f && fabsf(e.volume() - 4.18879f * 0.0045f) < 0.001f);
    CHECK(fabsf(meshBox({1, 2, 3}, 0).volume() - 48) < 1e-3f);
    Rng r(5);
    for (int k = 0; k < 500; k++) {
        CpuMesh m = e;
        float v0 = m.volume();
        for (int c = 0; c < 4; c++) {   // cut the result again and again
            Vector3 n = r.unit();
            auto s = splitMesh(m, n, dot(n, m.centroid()) + r.range(-0.03f, 0.03f), SURF_CAP);
            if (!s.split) continue;
            float a = s.below.volume(), b = s.above.volume();
            CHECK(a > -1e-7f && b > -1e-7f);
            if (fabsf(a + b - v0) > v0 * 0.004f + 1e-7f) { printf("volume %g vs %g\n", a + b, v0); fails++; }
            m = a > b ? s.below : s.above; v0 = m.volume();
        }
    }
    // hollow box: ring cap
    CpuMesh h = meshBox({1, 1, 1}, 4), in = meshBox({0.8f, 0.8f, 0.8f}, 4);
    for (size_t t = 0; t < in.i.size(); t += 3) std::swap(in.i[t], in.i[t + 1]);
    h.append(in);
    auto s = splitMesh(h, {0.1f, 1, 0.05f}, 0.1f, SURF_METAL_CAP);
    CHECK(s.split && fabsf(s.capArea - (4 - 2.56f) * 1.006f) < 0.05f);
    CHECK(fabsf(s.below.volume() + s.above.volume() - (8 - 4.096f)) < 0.01f);
    printf(fails ? "%d failures\n" : "ok\n", fails);
    return fails != 0;
}
