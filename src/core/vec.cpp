#include "core/vec.h"

Quaternion quatFromUpSide(Vector3 up, Vector3 side) {
    Vector3 y = normalize(up);
    Vector3 x = side - y * dot(side, y);
    if (length(x) < 1e-4f) x = cross(y, fabsf(y.z) < 0.9f ? Vector3{0, 0, 1} : Vector3{1, 0, 0});
    x = normalize(x);
    Vector3 z = cross(x, y);
    Matrix m = MatrixIdentity();
    m.m0 = x.x; m.m1 = x.y; m.m2 = x.z;
    m.m4 = y.x; m.m5 = y.y; m.m6 = y.z;
    m.m8 = z.x; m.m9 = z.y; m.m10 = z.z;
    return QuaternionNormalize(QuaternionFromMatrix(m));
}
