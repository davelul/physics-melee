// The inside of the body, as one procedural solid.
//
// SINGLE SOURCE: this very file is compiled twice. GLSL gets it pasted into the world shader (after #version), and
// src/anatomy/field.h #includes it as C++ (ANAT_CPP defined, vec3 & co. supplied there). tissueAt() and the pixels of a
// cut can therefore not drift apart. To keep that true, write only the common subset of the two languages:
//   * no swizzles (p.xz) and no vector comparisons, `f` on every float literal, functions marked ANAT_FN,
//   * ANAT_OUT(T) for out parameters, ANAT_IN(T) for structs, no arrays, nothing from the shader stage outside #ifndef ANAT_CPP.
// tests/test_anatomi.cpp checks the C++ side.
//
// GLSL entry points (bindP = partLocal / vec3(s*bulk, s, s*bulk) + partInfo(part).centre, s = height / 1.8):
//   int   anat_tissue(vec3 bindP, int part)                    -> Mat, 0 outside
//   vec3  anat_color(vec3 bindP, int part, out float gloss)    -> tissue colour for SURF_CAP, never "outside"
//   float anat_ink(vec3 bindP, int part, int surf)             -> 0..1 drawn key lines for SURF_SKIN/FACE/HAIR/CLOTH/LEATHER of the body mesh
//   float anat_face_ink(vec3 bindP, float mood, float shut)    -> the same for SURF_FACE with an expression
//   uniform vec4 anat_u[3]                                     -> bodyShape(body, part) from anatomy.h; all zero = reference body
#ifndef ANAT_CPP
#define ANAT_FN
#define ANAT_OUT(T) out T
#define ANAT_IN(T) in T
#endif

// s: x grow of the whole skin (m), y extra fat (m), z front bulge (m), w sideways squeeze (0 = none)
// o: x clothing thickness (m), y..z bind height range it covers, w 0 cloth / 1 leather
// f: head only: x jaw, y nose, z hair thickness (negative = crest), w beard thickness
struct anat_B { vec4 s; vec4 o; vec4 f; };

ANAT_FN float anat_sat(float x) { return clamp(x, 0.0f, 1.0f); }
ANAT_FN float anat_key(float y, float y0, float y1, float a, float b) {
    float t = anat_sat((y - y0) / (y1 - y0));
    return a + (b - a) * (t * t * (3.0f - 2.0f * t));
}
ANAT_FN float anat_smin(float a, float b, float k) {
    float h = max(k - abs(a - b), 0.0f) / k;
    return min(a, b) - h * h * k * 0.25f;
}
ANAT_FN float anat_bump(vec3 p, vec3 c, vec3 r) {
    vec3 q = (p - c) / r;
    float b = 1.0f - dot(q, q);
    return b > 0.0f ? b * b : 0.0f;
}
ANAT_FN float anat_ell(vec3 p, vec3 c, vec3 r) { return (length((p - c) / r) - 1.0f) * min(r.x, min(r.y, r.z)); }
// distance to the axis a-b; subtract a radius for a capsule. h = position along it 0..1
ANAT_FN float anat_seg(vec3 p, vec3 a, vec3 b, ANAT_OUT(float) h) {
    vec3 pa = p - a, ba = b - a;
    h = anat_sat(dot(pa, ba) / dot(ba, ba));
    return length(pa - ba * h);
}
ANAT_FN float anat_cap(vec3 p, vec3 a, vec3 b, float ra, float rb) {
    float h = 0.0f;
    float d = anat_seg(p, a, b, h);
    return d - (ra + (rb - ra) * h);
}
// Elliptic section with different front/back radii. e = how far past the end of the part (in end-cap heights H).
ANAT_FN float anat_sec(float x, float z, float e, float H, float rx, float rf, float rb, ANAT_OUT(float) lat) {
    float rz = z > 0.0f ? rf : rb;
    float a = x / rx, b = z / rz;
    float k2 = a * a + b * b, g = a * a / (rx * rx) + b * b / (rz * rz);
    float k = sqrt(k2);
    lat = (k - 1.0f) * (k > 0.001f ? k / sqrt(g) : min(rx, rz));
    if (e == 0.0f) return lat;
    k2 += e * e; g += e * e / (H * H);
    k = sqrt(k2);
    return (k - 1.0f) * (k > 0.001f ? k / sqrt(g) : H);
}

// ---------------------------------------------------------------------------------------------- outer shape
// Every function returns the solid distance of the PART (with its rounded ends) and `lat`, the distance to the body's skin
// alone. Inside the ends there is no skin, so a part that lost its neighbour shows meat there.
ANAT_FN float anat_torso(vec3 p, int part, float front, ANAT_OUT(float) lat) {
    float y0 = part == 0 ? 0.90f : part == 1 ? 1.06f : 1.22f, y1 = part == 0 ? 1.06f : part == 1 ? 1.22f : 1.40f;
    float yc = clamp(p.y, y0, y1), H = part == 2 && p.y > y1 ? 0.070f : 0.068f;
    float ax = abs(p.x), rx, rf, rb;
    if (yc < 1.13f) {
        rx = anat_key(yc, 0.92f, 1.13f, 0.166f, 0.134f); rf = anat_key(yc, 0.92f, 1.10f, 0.094f, 0.090f); rb = anat_key(yc, 0.92f, 1.13f, 0.098f, 0.080f);
    } else {
        rx = anat_key(yc, 1.13f, 1.37f, 0.134f, 0.178f); rf = anat_key(yc, 1.13f, 1.35f, 0.090f, 0.110f); rb = anat_key(yc, 1.13f, 1.36f, 0.080f, 0.112f);
    }
    float d = anat_sec(p.x, p.z, (p.y - yc) / H, H, rx, rf, rb, lat);
    float m = 0.0f;
    vec3 q = vec3(ax, p.y, p.z);
    if (p.z > 0.0f) {
        if (p.y > 1.27f) m = 0.016f * anat_bump(q, vec3(0.078f, 1.365f, 0.095f), vec3(0.080f, 0.066f, 0.075f));
        if (front != 0.0f) m += front * max(1.0f - (p.y - yc) * (p.y - yc) / (H * H), 0.0f) * anat_bump(p, vec3(0.0f, 1.09f, 0.10f), vec3(0.19f, 0.22f, 0.18f));
    } else {
        if (p.y < 1.04f) m = 0.026f * anat_bump(q, vec3(0.080f, 0.925f, -0.085f), vec3(0.085f, 0.095f, 0.085f));
        else m = 0.009f * anat_bump(q, vec3(0.088f, 1.36f, -0.10f), vec3(0.065f, 0.095f, 0.06f));
        if (ax < 0.028f) { float t = (1.0f - ax / 0.028f) * anat_sat(-28.0f * p.z - 0.3f); m -= (p.y < 1.0f ? 0.007f + 0.009f * anat_sat((1.0f - p.y) * 20.0f) : 0.007f) * t * t; }
    }
    d -= m; lat -= m;
    if (part == 2 && p.y > 1.30f) {   // shoulder yoke, trapezius and the root of the neck
        float x = max(ax - 0.158f, 0.0f), y = p.y - 1.450f + 0.13f * ax, z = p.z + 0.006f;
        float yoke = sqrt(x * x + y * y + z * z) - 0.057f;
        d = anat_smin(d, yoke, 0.045f);
        float yn = clamp(p.y, 1.42f, 1.502f), l2 = 0.0f;
        float neck = anat_sec(p.x, p.z + 0.012f, (p.y - yn) / 0.026f, 0.026f, 0.062f, 0.060f, 0.064f, l2);
        d = anat_smin(d, neck, 0.075f);
        lat = min(d, l2);   // no skin across the neck
    }
    if (part == 0 && p.y < 0.90f) lat = d;
    return d;
}
ANAT_FN float anat_arm(vec3 p, float y0, float y1, ANAT_OUT(float) lat) {   // p.x >= 0
    float yc = clamp(p.y, y0, y1), rx, rf, rb;
    if (yc > 1.27f) {
        rx = anat_key(yc, 1.27f, 1.41f, 0.047f, 0.060f); rf = anat_key(yc, 1.29f, 1.42f, 0.054f, 0.061f); rb = anat_key(yc, 1.27f, 1.41f, 0.052f, 0.060f);
    } else if (yc > 1.16f) {
        rx = anat_key(yc, 1.16f, 1.27f, 0.039f, 0.047f); rf = anat_key(yc, 1.16f, 1.29f, 0.039f, 0.054f); rb = anat_key(yc, 1.16f, 1.27f, 0.041f, 0.052f);
    } else if (yc > 1.085f) {
        rx = anat_key(yc, 1.085f, 1.16f, 0.044f, 0.039f); rf = anat_key(yc, 1.085f, 1.16f, 0.046f, 0.039f); rb = anat_key(yc, 1.085f, 1.16f, 0.043f, 0.041f);
    } else {
        rx = anat_key(yc, 0.915f, 1.085f, 0.025f, 0.044f); rf = anat_key(yc, 0.915f, 1.085f, 0.031f, 0.046f); rb = anat_key(yc, 0.915f, 1.085f, 0.030f, 0.043f);
    }
    float cx = 0.205f + 0.010f * anat_sat((1.44f - yc) / 0.28f), H = min(rx, rb) * (y0 > 1.0f && p.y > 1.4f ? 0.80f : 0.92f);
    float d = anat_sec(p.x - cx, p.z, (p.y - yc) / H, H, rx, rf, rb, lat);
    if (y0 > 1.0f && p.y > 1.38f) lat = d;   // the shoulder cap is real skin
    return d;
}
ANAT_FN float anat_hand(vec3 p, ANAT_OUT(float) lat) {   // a fist closed around the local Z axis, thumb in front
    float yc = min(p.y, 0.90f), l = 0.0f;
    float x = p.x - 0.216f, y = p.y - 0.803f, z = p.z;
    float t = anat_sat((p.y - 0.82f) / 0.08f);
    vec3 q = vec3(abs(x) - 0.017f, abs(y) - 0.026f, abs(z) - 0.027f);
    vec3 qo = vec3(max(q.x, 0.0f), max(q.y, 0.0f), max(q.z, 0.0f));
    float d = length(qo) + min(max(q.x, max(q.y, q.z)), 0.0f) - 0.017f;
    if (y < 0.012f && x > -0.02f) d += 0.0016f * (1.0f + cos(z * 330.0f)) * anat_sat(200.0f * d + 1.0f);   // knuckle valleys
    yc = max(yc, 0.845f);
    float palm = anat_sec(p.x - 0.216f - 0.004f * (1.0f - t), p.z, (p.y - yc) / 0.024f, 0.024f, 0.024f + 0.003f * (1.0f - t), 0.031f + 0.004f * (1.0f - t), 0.030f + 0.004f * (1.0f - t), l);
    d = anat_smin(d, palm, 0.02f);
    d = anat_smin(d, anat_cap(p, vec3(0.207f, 0.862f, 0.030f), vec3(0.190f, 0.812f, 0.040f), 0.014f, 0.012f), 0.010f);
    lat = p.y > 0.90f ? l : d;
    return d;
}
ANAT_FN float anat_leg(vec3 p, float y0, float y1, ANAT_OUT(float) lat) {   // p.x >= 0
    float yc = clamp(p.y, y0, y1), rx, rf, rb, cz = 0.0f;
    if (yc > 0.52f) {
        rx = anat_key(yc, 0.52f, 0.80f, 0.053f, 0.081f); rf = anat_key(yc, 0.52f, 0.78f, 0.053f, 0.084f); rb = anat_key(yc, 0.52f, 0.82f, 0.050f, 0.084f);
    } else if (yc > 0.35f) {
        rx = anat_key(yc, 0.35f, 0.52f, 0.056f, 0.053f); rf = anat_key(yc, 0.35f, 0.52f, 0.047f, 0.053f); rb = anat_key(yc, 0.35f, 0.48f, 0.067f, 0.050f);
    } else {
        rx = anat_key(yc, 0.13f, 0.35f, 0.034f, 0.056f); rf = anat_key(yc, 0.13f, 0.35f, 0.036f, 0.047f); rb = anat_key(yc, 0.13f, 0.35f, 0.038f, 0.067f);
    }
    float H = min(rx, rb) * (y0 > 0.4f && p.y > 0.8f ? 1.0f : 0.94f);
    float d = anat_sec(p.x - 0.095f, p.z - cz, (p.y - yc) / H, H, rx, rf, rb, lat);
    if (p.z > 0.02f && p.y < 0.60f && p.y > 0.40f) {
        float m = 0.010f * anat_bump(p, vec3(0.095f, 0.505f, 0.052f), vec3(0.040f, 0.055f, 0.04f));
        d -= m; lat -= m;
    }
    if (y0 > 0.4f && p.y > 0.88f) lat = d;
    return d;
}
ANAT_FN float anat_foot(vec3 p, ANAT_OUT(float) lat) {
    float l = 0.0f;
    float yc = clamp(p.y, 0.045f, 0.09f);
    float d = anat_sec(p.x - 0.095f, p.z, (p.y - yc) / 0.036f, 0.036f, 0.036f, 0.042f, 0.042f, l);
    d = anat_smin(d, anat_ell(p, vec3(0.095f, 0.038f, -0.032f), vec3(0.035f, 0.042f, 0.042f)), 0.03f);
    d = anat_smin(d, anat_cap(p, vec3(0.096f, 0.066f, 0.012f), vec3(0.102f, 0.030f, 0.112f), 0.036f, 0.027f), 0.03f);
    d = anat_smin(d, anat_ell(p, vec3(0.103f, 0.026f, 0.108f), vec3(0.047f, 0.027f, 0.066f)), 0.03f);
    d = max(d, 0.002f - p.y);
    lat = p.y > 0.09f ? l : d;
    return d;
}
ANAT_FN float anat_neck(vec3 p, ANAT_OUT(float) lat) {
    float yc = clamp(p.y, 1.50f, 1.63f);
    return anat_sec(p.x, p.z + 0.012f, (p.y - yc) / 0.030f, 0.030f, 0.056f, 0.055f, 0.058f, lat);
}
// bare = lat without hair and beard
ANAT_FN float anat_head(vec3 p, vec4 f, ANAT_OUT(float) lat, ANAT_OUT(float) bare) {
    float l = 0.0f, ax = abs(p.x);
    vec3 q = vec3(ax, p.y, p.z);
    float d = anat_ell(p, vec3(0.0f, 1.706f, 0.000f), vec3(0.077f, 0.091f, 0.097f));
    float neck = anat_neck(p, l);
    if (p.y > 1.50f) l = neck;
    if (d < -0.030f) { lat = d; bare = d; return d; }
    float face = anat_smin(anat_ell(p, vec3(0.0f, 1.650f, 0.036f), vec3(0.062f, 0.062f, 0.062f)),
                           anat_ell(p, vec3(0.0f, 1.612f, 0.034f), vec3(0.055f + 0.012f * f.x, 0.052f, 0.056f + 0.006f * f.x)), 0.02f);
    d = anat_smin(d, face, 0.028f);
    if (p.z > 0.02f && p.y > 1.53f && p.y < 1.76f && d < 0.06f) {
        d = anat_smin(d, anat_ell(q, vec3(0.0f, 1.572f, 0.074f + 0.010f * f.x), vec3(0.024f + 0.012f * f.x, 0.017f, 0.018f)), 0.018f);   // chin
        d = anat_smin(d, anat_ell(q, vec3(0.046f, 1.662f, 0.066f), vec3(0.020f, 0.017f, 0.022f)), 0.018f);     // cheekbone
        d = anat_smin(d, anat_cap(q, vec3(0.010f, 1.706f, 0.090f), vec3(0.046f, 1.704f, 0.070f), 0.011f, 0.009f), 0.014f);   // brow
        d = anat_smin(d, anat_cap(q, vec3(0.0f, 1.694f, 0.093f), vec3(0.0f, 1.652f - 0.004f * f.y, 0.110f + 0.014f * f.y), 0.008f, 0.0125f + 0.002f * f.y), 0.010f);   // nose
        d = anat_smin(d, anat_ell(q, vec3(0.010f, 1.650f, 0.100f), vec3(0.012f, 0.008f, 0.012f)), 0.006f);
        d = anat_smin(d, anat_ell(q, vec3(0.0f, 1.608f, 0.088f), vec3(0.024f, 0.011f, 0.012f)), 0.010f);       // lips
        float s = 0.021f - length(q - vec3(0.031f, 1.684f, 0.106f));                                          // eye socket
        d = -anat_smin(-d, -s, 0.012f);
        d = min(d, length(q - vec3(0.031f, 1.682f, 0.076f)) - 0.0135f);
    }
    if (ax > 0.055f) d = anat_smin(d, anat_ell(q, vec3(0.080f, 1.672f, -0.006f), vec3(0.011f, 0.030f, 0.019f)), 0.008f);   // ears
    bare = d;
    if (d < 0.05f) {
        if (f.z > 0.0f) {      // hair follows a line from the brow over the ears down the nape
            float line = p.z > 0.02f ? 1.712f + 0.032f * anat_sat((p.z - 0.02f) / 0.05f) : 1.700f - 0.115f * anat_sat((0.012f - p.z) / 0.045f);
            d -= f.z * anat_sat((p.y - line) / 0.012f) * (0.75f + 0.25f * anat_sat((p.y - 1.70f) / 0.08f));
        } else if (f.z < 0.0f) d += f.z * anat_sat(1.6f - ax / 0.018f) * anat_sat((p.y - 1.69f) / 0.03f) * anat_sat((0.085f - p.z) / 0.03f);
        if (f.w > 0.0f) d -= f.w * anat_sat((1.634f - p.y - 0.020f * anat_sat((ax - 0.024f) / 0.018f) + 1.3f * max(ax - 0.047f, 0.0f)) / 0.012f) * anat_sat((p.z - 0.012f) / 0.02f) * anat_sat((p.y - 1.535f) / 0.02f);
    }
    lat = anat_smin(d, l, 0.022f);
    bare = anat_smin(bare, l, 0.022f);
    return anat_smin(d, neck, 0.022f);
}
ANAT_FN vec3 anat_squeeze(vec3 p, int part, float w) {
    if (w == 0.0f) return p;
    float cx = part < 4 ? 0.0f : part < 10 ? 0.215f : 0.095f, x = part < 4 ? p.x : abs(p.x);
    x = cx + (x - cx) * (1.0f + w);
    return vec3(part >= 4 && p.x < 0.0f ? -x : x, p.y, p.z * (1.0f + w));
}
// lat.x = to the outside of skin and clothes, lat.y = same for the undressed reference body (head: without hair)
ANAT_FN float anat_solid(vec3 p, int part, ANAT_IN(anat_B) B, ANAT_OUT(vec2) lat) {
    float l = 0.0f, bare = 0.0f, d;
    vec3 q = vec3(abs(p.x), p.y, p.z);
    if (part < 3) d = anat_torso(p, part, B.s.z, l);
    else if (part == 3) d = anat_head(p, B.f, l, bare);
    else if (part == 4 || part == 7) d = anat_arm(q, 1.16f, 1.44f, l);
    else if (part == 5 || part == 8) d = anat_arm(q, 0.90f, 1.16f, l);
    else if (part == 6 || part == 9) d = anat_hand(q, l);
    else if (part == 10 || part == 13) d = anat_leg(q, 0.50f, 0.93f, l);
    else if (part == 11 || part == 14) d = anat_leg(q, 0.09f, 0.50f, l);
    else d = anat_foot(q, l);
    float g = B.s.x + (p.y > B.o.y && p.y < B.o.z ? B.o.x : 0.0f);
    lat = vec2(l - g, part == 3 ? bare : l);
    return d - g;
}

// ---------------------------------------------------------------------------------------------- inside
// Codes: Mat + 32 * variant. Variants only change the colour.
const int ANAT_SKIN = 1, ANAT_FAT = 2, ANAT_MUSCLE = 3, ANAT_BONE = 4, ANAT_MARROW = 5, ANAT_BRAIN = 6, ANAT_EYE = 7, ANAT_LUNG = 8,
          ANAT_HEART = 9, ANAT_LIVER = 10, ANAT_STOMACH = 11, ANAT_GUT = 12, ANAT_KIDNEY = 13, ANAT_ARTERY = 14, ANAT_SPINE = 15,
          ANAT_CLOTH = 16, ANAT_LEATHER = 17;
const int ANAT_AIRWALL = 35, ANAT_AIR = 67, ANAT_GULLET = 99, ANAT_TONGUE = 131, ANAT_MOUTH = 163, ANAT_TENDON = 195, ANAT_DIAPHRAGM = 227;   // muscle
const int ANAT_TOOTH = 36, ANAT_CARTILAGE = 68, ANAT_VERTEBRA = 100;   // bone
const int ANAT_CEREBELLUM = 38, ANAT_STEM = 70, ANAT_HEART_L = 41, ANAT_HEART_R = 73, ANAT_GALL = 42, ANAT_SPLEEN = 74;
const int ANAT_LUMEN = 43, ANAT_COLON = 44, ANAT_BLADDER = 76, ANAT_VEIN = 46, ANAT_BRONCHUS = 40, ANAT_MEDIA = 34, ANAT_HAIR = 33;

ANAT_FN float anat_spineZ(float y) {
    if (y < 1.12f) return anat_key(y, 0.94f, 1.12f, -0.039f, -0.034f);
    if (y < 1.31f) return anat_key(y, 1.12f, 1.31f, -0.034f, -0.062f);
    return anat_key(y, 1.31f, 1.54f, -0.062f, -0.028f);
}
// 0 = not part of the column
ANAT_FN int anat_column(vec3 p) {
    if (p.y > 1.645f || p.y < 0.90f) return 0;
    float ax = abs(p.x);
    if (ax > 0.045f) return 0;
    float zs = anat_spineZ(p.y), r = anat_key(p.y, 1.10f, 1.50f, 0.0225f, 0.0135f), z = p.z - zs;
    if (z > r) return 0;
    float cord = -r - 0.0085f;
    float zc = z - cord, dc2 = p.x * p.x * 0.7f + zc * zc;
    if (dc2 < 0.0074f * 0.0074f) return ANAT_SPINE;
    float ph = fract(p.y / 0.031f);
    if (p.x * p.x * 0.75f + z * z < r * r) return ph < 0.22f && p.y > 1.0f ? ANAT_CARTILAGE : ANAT_VERTEBRA;
    if (dc2 < 0.0125f * 0.0125f) return ANAT_VERTEBRA;
    if (ph > 0.35f && ph < 0.85f) {
        if (ax < 0.0055f && zc < 0.0f && zc > -0.031f - 0.02f * r) return ANAT_VERTEBRA;      // spinous process
        if (ax < 0.018f + r && abs(zc - 0.004f + ax * 0.15f) < 0.0055f) return ANAT_VERTEBRA;  // transverse processes
    }
    return 0;
}

ANAT_FN int anat_inTorso(vec3 p, float ref) {
    int c = anat_column(p);
    if (c != 0) return c;
    float ax = abs(p.x), zs = anat_spineZ(p.y);
    vec3 q = vec3(ax, p.y, p.z);
    bool chest = p.y > 1.17f;
    if (p.y > 1.415f) {   // neck root and shoulders: collar bones, airways, great vessels
        if (p.z > -0.03f && ax > 0.012f && anat_cap(q, vec3(0.018f, 1.452f, 0.052f), vec3(0.170f, 1.462f, 0.004f), 0.0085f, 0.0095f) < 0.0f) return ANAT_BONE;
        if (ax < 0.05f) {
            float dt = length(vec2(p.x, p.z - anat_key(p.y, 1.40f, 1.50f, 0.004f, 0.022f)));
            if (dt < 0.0115f) return dt < 0.0080f ? ANAT_AIR : ANAT_AIRWALL;
            if (length(vec2(p.x * 0.6f, p.z - anat_key(p.y, 1.40f, 1.50f, -0.014f, 0.004f))) < 0.0055f) return ANAT_GULLET;
            float cx = anat_key(p.y, 1.41f, 1.50f, 0.014f, 0.030f);
            if (length(vec2(ax - cx, p.z - 0.010f)) < 0.0068f) return ANAT_ARTERY;
            if (length(vec2(ax - cx - 0.014f, p.z - 0.018f)) < 0.0070f) return ANAT_VEIN;
        }
        if (ax > 0.06f && anat_cap(q, vec3(0.05f, 1.432f, 0.020f), vec3(0.185f, 1.425f, 0.004f), 0.0065f, 0.006f) < 0.0f) return ANAT_ARTERY;   // subclavian
    }
    float dcage = 1.0f;
    if (chest) {
        float rx, rf, rb, l = 0.0f, yc = min(p.y, 1.395f);
        rx = p.y < 1.34f ? anat_key(yc, 1.16f, 1.34f, 0.116f, 0.140f) : anat_key(yc, 1.34f, 1.46f, 0.140f, 0.098f);
        rf = anat_key(yc, 1.16f, 1.34f, 0.078f, 0.088f); rb = anat_key(yc, 1.16f, 1.34f, 0.064f, 0.092f);
        dcage = anat_sec(p.x, p.z, (p.y - yc) / 0.055f, 0.055f, rx, rf, rb, l);
        float arch = p.z > 0.0f ? 1.275f - 0.9f * max(ax - 0.015f, 0.0f) : 1.18f;
        if (dcage > -0.0115f && dcage < 0.001f && p.y > arch) {
            if (ax < 0.019f && p.z > 0.0f) return ANAT_BONE;   // sternum
            float yy = p.y + p.z * 0.42f + ax * 0.10f;
            float u = (fract(yy / 0.0285f) - 0.5f) * 0.0285f / 0.0085f, v = (dcage + 0.0055f) / 0.0052f;
            if (u * u + v * v < 1.0f) return p.z > 0.0f && ax < 0.055f ? ANAT_CARTILAGE : u * u + v * v < 0.30f ? ANAT_MARROW : ANAT_BONE;
            return ANAT_MUSCLE;
        }
        // shoulder blade
        if (p.z < -0.05f && ax > 0.045f && ax < 0.135f && p.y > 1.27f && abs(dcage - 0.007f) < 0.0035f && p.y > 1.27f + (0.135f - ax) * 0.4f - 0.02f) return ANAT_BONE;
        if (p.y > 1.30f && anat_cap(q, vec3(0.120f, 1.435f, -0.060f), vec3(0.178f, 1.462f, -0.010f), 0.008f, 0.010f) < 0.0f) return ANAT_BONE;
    }
    float t = 1.0f - (p.x * p.x + p.z * p.z) / 0.0190f;
    float dome = 1.222f + 0.058f * max(t, 0.0f) - 0.10f * p.x * max(t, 0.0f);
    if (chest && p.y > dome) {
        if (dcage > -0.0115f) return ANAT_MUSCLE;
        if (p.y < dome + 0.005f) return ANAT_DIAPHRAGM;
        vec3 h = vec3(p.x + 0.35f * (p.y - 1.318f), p.y, p.z + 0.2f * (p.y - 1.318f));
        float dh = anat_ell(h, vec3(0.016f, 1.322f, 0.032f), vec3(0.047f, 0.050f, 0.038f));
        if (dh < 0.0f) {
            if (anat_ell(h, vec3(0.031f, 1.312f, 0.028f), vec3(0.015f, 0.029f, 0.016f)) < 0.0f) return ANAT_HEART_L;
            if (anat_ell(h, vec3(-0.001f, 1.312f, 0.044f), vec3(0.015f, 0.026f, 0.013f)) < 0.0f) return ANAT_HEART_R;
            if (anat_ell(h, vec3(-0.008f, 1.353f, 0.022f), vec3(0.013f, 0.010f, 0.016f)) < 0.0f) return ANAT_HEART_R;
            if (anat_ell(h, vec3(0.032f, 1.353f, 0.022f), vec3(0.012f, 0.010f, 0.016f)) < 0.0f) return ANAT_HEART_L;
            return ANAT_HEART;
        }
        if (ax < 0.032f) {
            if (p.y > 1.345f && p.y < 1.425f) {   // ascending aorta and arch
                float dy = p.y - 1.385f, dz = p.z - 0.003f;
                float ring = p.y < 1.385f ? abs(dz) - 0.022f : sqrt(dy * dy + dz * dz) - 0.022f;
                float xa = p.x - 0.010f;
                if ((p.z > -0.03f || p.y > 1.385f) && xa * xa + ring * ring < 0.0112f * 0.0112f) return ANAT_ARTERY;
            }
            if (p.y > 1.33f && length(vec2(p.x + 0.020f, p.z - 0.018f)) < 0.0095f) return ANAT_VEIN;
        }
        if (p.y < 1.40f && length(vec2(p.x - 0.013f, p.z - zs - 0.034f)) < 0.0108f) return ANAT_ARTERY;   // descending aorta
        if (length(vec2(p.x + 0.010f, p.z - zs - 0.033f)) < 0.0065f) return ANAT_GULLET;
        // trachea, forking at 1.36
        float bx = p.y > 1.365f ? 0.0f : (1.365f - p.y) * 0.95f;
        if (p.y > 1.325f) {
            float db = length(vec2((ax - bx) * (bx > 0.0f ? 0.75f : 1.0f), p.z - 0.002f + bx * 0.3f));
            if (db < 0.0098f) return db < 0.0066f ? ANAT_AIR : ANAT_AIRWALL;
        }
        float med = 0.013f + 0.012f * anat_sat((p.z - 0.02f) / 0.05f) + (p.z < zs + 0.05f ? 0.010f : 0.0f);
        if (abs(p.x - 0.004f) < med || dh < 0.003f) return ANAT_MEDIA;
        return ANAT_LUNG;
    }
    // ---- belly and pelvis
    if (p.y < 1.055f) {
        // hip bones: a bowl, high at the sides, open in front above the pubic arch
        float bowl = anat_ell(p, vec3(0.0f, 1.030f, -0.004f), vec3(0.134f, 0.142f, 0.086f));
        float crest = 1.048f - 1.1f * max(p.z - 0.01f, 0.0f);
        if (abs(bowl + 0.004f) < 0.0062f && ax > 0.028f && p.y < crest && !(p.y < 0.925f && ax < 0.045f && p.z < 0.02f)) return ANAT_BONE;
        if (anat_cap(q, vec3(0.0f, 0.915f, 0.062f), vec3(0.078f, 0.932f, 0.024f), 0.0105f, 0.013f) < 0.0f) return ax < 0.004f ? ANAT_CARTILAGE : ANAT_BONE;
        if (anat_cap(q, vec3(0.030f, 0.900f, 0.040f), vec3(0.055f, 0.868f, -0.030f), 0.009f, 0.013f) < 0.0f) return ANAT_BONE;   // sitting bone
        float ds = length(q - vec3(0.095f, 0.93f, 0.0f));
        if (ds < 0.0245f) return ds > 0.0215f ? ANAT_CARTILAGE : ds < 0.014f ? ANAT_MARROW : ANAT_BONE;   // head of the femur sits here
        if (ds < 0.036f && ax < 0.099f) return ANAT_BONE;
        if (p.z < -0.03f && p.y > 0.90f && ax < 0.045f - 0.30f * max(1.0f - p.y, 0.0f) && abs(p.z - zs) < 0.016f) return ANAT_BONE;          // sacrum
        if (p.y < 1.01f) {   // iliac -> femoral vessels
            vec3 a = vec3(0.010f, 1.01f, zs + 0.036f), b = vec3(0.084f, 0.90f, 0.054f);
            float h = 0.0f, dv = anat_seg(q, a, b, h);
            if (dv < 0.0078f) return ANAT_ARTERY;
            if (anat_seg(q, a + vec3(-0.004f, -0.008f, -0.012f), b + vec3(-0.015f, 0.0f, -0.004f), h) < 0.0078f) return ANAT_VEIN;
        }
        if (anat_ell(p, vec3(0.0f, 0.945f, 0.034f), vec3(0.034f, 0.026f, 0.026f)) < 0.0f) return ANAT_BLADDER;
    }
    if (p.y >= 1.005f) {
        if (length(vec2(p.x - 0.010f, p.z - zs - 0.034f)) < 0.0108f) return ANAT_ARTERY;
        if (length(vec2(p.x + 0.014f, p.z - zs - 0.033f)) < 0.0105f) return ANAT_VEIN;
    }
    float wall = max(ref + 0.026f, chest ? dcage + 0.0125f : -1.0f);
    if (p.y < 1.04f) wall = max(wall, anat_ell(p, vec3(0.0f, 1.030f, 0.006f), vec3(0.120f, 0.128f, 0.086f)));
    if (wall > 0.0f || p.z < zs + 0.004f) {
        float dk = anat_ell(q, vec3(0.060f, 1.135f, -0.032f), vec3(0.024f, 0.045f, 0.020f));
        return dk < 0.0f ? ANAT_KIDNEY : ANAT_MUSCLE;
    }
    if (p.y > 1.07f) {
        if (ax > 0.03f && anat_ell(q, vec3(0.060f, 1.135f, -0.032f), vec3(0.024f, 0.045f, 0.020f)) < 0.0f) return ANAT_KIDNEY;
        if (anat_ell(p, vec3(-0.040f, 1.182f, 0.050f), vec3(0.013f, 0.022f, 0.014f)) < 0.0f) return ANAT_GALL;
        if (p.x < 0.05f && anat_ell(p, vec3(-0.052f, 1.232f + 0.25f * p.x, 0.016f), vec3(0.092f, 0.052f, 0.078f)) < 0.0f) return ANAT_LIVER;
        if (p.x > 0.0f) {
            float ds = anat_ell(vec3(p.x - 0.35f * (p.y - 1.205f), p.y, p.z), vec3(0.052f, 1.200f, 0.024f), vec3(0.045f, 0.056f, 0.038f));
            if (ds < 0.0f) return ds > -0.0060f ? ANAT_STOMACH : ANAT_LUMEN;
            if (anat_ell(p, vec3(0.094f, 1.215f, -0.028f), vec3(0.020f, 0.036f, 0.024f)) < 0.0f) return ANAT_SPLEEN;
        }
    }
    if (ax < 0.052f && ax > 0.020f && p.z < zs + 0.022f) return ANAT_MUSCLE;   // psoas
    float dco = anat_cap(q, vec3(0.093f, 1.02f, 0.006f), vec3(0.094f, 1.145f, 0.010f), 0.021f, 0.020f);
    dco = min(dco, anat_cap(q, vec3(0.094f, 1.145f, 0.012f), vec3(0.0f, 1.130f, 0.044f), 0.020f, 0.019f));
    return dco < 0.0f ? ANAT_COLON : ANAT_GUT;
}
ANAT_FN int anat_inHead(vec3 p, float ref) {
    int c = p.y < 1.632f ? anat_column(p) : 0;
    if (c != 0) return c;
    float ax = abs(p.x);
    vec3 q = vec3(ax, p.y, p.z);
    float cr = anat_ell(p, vec3(0.0f, 1.706f, 0.000f), vec3(0.077f, 0.091f, 0.097f));   // outside of the scalp
    if (length(q - vec3(0.031f, 1.682f, 0.076f)) < 0.0128f) return ANAT_EYE;
    bool vault = p.y > 1.690f - 0.45f * max(-p.z, 0.0f);
    if (vault) {
        if (cr > -0.0055f) return ANAT_MUSCLE;
        if (cr > -0.0145f) return cr < -0.0082f && cr > -0.0118f ? ANAT_MARROW : ANAT_BONE;
    }
    if (cr < -0.0135f) {
        float base = 1.668f - 0.50f * max(-p.z, 0.0f) + 0.55f * max(p.z, 0.0f);   // skull base slopes back and down
        if (p.y > base) {
            if (p.z < -0.012f && anat_ell(q, vec3(0.022f, 1.652f, -0.044f), vec3(0.034f, 0.022f, 0.032f)) < 0.0f) return ANAT_CEREBELLUM;
            if (ax < 0.013f && p.y < 1.700f && p.z < 0.006f && p.z > -0.034f) return ANAT_STEM;
            return ANAT_BRAIN;
        }
        if (ax < 0.010f && abs(p.z + 0.020f) < 0.010f) return ANAT_STEM;
        if (p.y > base - 0.0095f) return ANAT_BONE;
    } else if (cr < -0.0050f && p.y > 1.640f && p.z < 0.045f) return ANAT_BONE;
    if (p.z > 0.03f && p.y > 1.60f) {
        if (p.y > 1.640f && p.y < 1.712f && ref < -0.010f) {   // nose, sinuses, orbit walls, cheekbones
            if (ax < 0.0015f) return ANAT_CARTILAGE;
            if (ax < 0.011f && p.z < 0.098f && p.y < 1.690f) return fract(p.y / 0.0125f) < 0.28f && ax > 0.004f ? ANAT_AIRWALL : ANAT_AIR;
            if (anat_ell(q, vec3(0.029f, 1.656f, 0.062f), vec3(0.013f, 0.012f, 0.017f)) < 0.0f) return ANAT_AIR;
            if (length(q - vec3(0.031f, 1.682f, 0.074f)) < 0.0165f) return ANAT_FAT;
            return ANAT_BONE;
        }
    }
    if (p.y < 1.642f && p.y > 1.552f && p.z > -0.005f) {   // jaws: arcs of bone and teeth around the tongue
        float zc = 0.034f, arc = length(vec2(ax * 1.08f, max(p.z - zc, 0.0f) * 0.95f)) - 0.0375f;
        if (p.y > 1.630f && arc < 0.004f) return p.z > 0.02f && p.y < 1.637f ? ANAT_BONE : ANAT_MUSCLE;   // palate
        if (abs(arc) < 0.0072f) {
            float tooth = abs(p.y - 1.6085f);
            if (p.z > 0.022f && tooth < 0.0125f && abs(arc) < 0.0052f) return tooth < 0.0010f ? ANAT_MOUTH : ANAT_TOOTH;
            if (p.y > 1.619f && p.z > 0.022f) return ANAT_BONE;
            if (p.y < 1.597f && p.y > 1.566f - 0.10f * min(p.z - 0.06f, 0.0f)) return abs(arc) < 0.003f && p.y < 1.590f ? ANAT_MARROW : ANAT_BONE;
        } else if (arc < 0.0f) {
            if (p.y < 1.622f && p.y > 1.580f && anat_ell(p, vec3(0.0f, 1.596f, 0.036f), vec3(0.029f, 0.024f, 0.036f)) < 0.0f) return ANAT_TONGUE;
            if (p.y > 1.594f) return ANAT_MOUTH;
        }
    }
    if (ax > 0.036f && ax < 0.052f && p.z > -0.004f && p.z < 0.030f && p.y > 1.590f && p.y < 1.655f && abs(ax - 0.044f) < 0.0050f) return ANAT_BONE;   // jaw ramus
    if (p.y < 1.645f && ax < 0.05f) {
        float dt = length(vec2(p.x, p.z - 0.022f));
        if (p.y < 1.60f) {
            if (dt < 0.0115f) return dt < 0.0080f ? ANAT_AIR : ANAT_AIRWALL;
            if (length(vec2(p.x * 0.6f, p.z - 0.004f)) < 0.0055f) return ANAT_GULLET;
        }
        if (length(vec2(ax - 0.030f, p.z - 0.008f)) < 0.0068f) return ANAT_ARTERY;
        if (p.y < 1.60f && length(vec2(ax - 0.043f, p.z - 0.012f)) < 0.0066f) return ANAT_VEIN;
    }
    return ANAT_MUSCLE;
}
ANAT_FN int anat_shaft(float d, float r) { return d > r ? 0 : d < r * 0.52f ? ANAT_MARROW : ANAT_BONE; }
ANAT_FN int anat_inArm(vec3 p) {
    float h = 0.0f, x = p.x, y = p.y, z = p.z;
    if (y > 1.135f) {
        float cx = 0.205f + 0.010f * anat_sat((1.44f - y) / 0.28f);
        float sb = length(p - vec3(0.200f, 1.440f, 0.0f));
        if (sb < 0.0265f) return sb > 0.0238f ? ANAT_CARTILAGE : sb < 0.016f ? ANAT_MARROW : ANAT_BONE;
        if (y < 1.45f) {
            float w = anat_key(y, 1.165f, 1.215f, 2.05f, 1.0f) + anat_key(y, 1.36f, 1.42f, 0.0f, 0.5f);
            float dx = (x - cx) / w, r = 0.0118f;
            float d = sqrt(dx * dx + (z + 0.002f) * (z + 0.002f));
            if (y > 1.152f && d < r) return y < 1.160f ? ANAT_CARTILAGE : d < r * 0.52f ? ANAT_MARROW : ANAT_BONE;
        }
        if (length(vec2(x - cx + 0.021f, z - 0.004f)) < 0.0056f) return ANAT_ARTERY;
        if (length(vec2(x - cx + 0.026f, z + 0.008f)) < 0.0046f) return ANAT_VEIN;
        if (y > 1.17f && length(vec2(x - cx + 0.014f, z + 0.012f)) < 0.0032f) return ANAT_SPINE + 32;   // nerve
        if (y < 1.21f && anat_ell(p, vec3(cx, 1.17f, -0.030f), vec3(0.014f, 0.045f, 0.006f)) < 0.0f) return ANAT_TENDON;
    }
    if (y <= 1.155f) {
        // radius outside, ulna inside; the ulna hooks up behind the elbow
        float ru = anat_key(y, 0.90f, 1.12f, 0.0068f, 0.0102f), rr = anat_key(y, 0.92f, 1.10f, 0.0112f, 0.0082f);
        int b = anat_shaft(length(vec2(x - 0.2025f, z + 0.008f)), ru);
        if (b == 0) b = anat_shaft(length(vec2(x - 0.2285f, z - 0.004f)), rr);
        if (b != 0) return b;
        if (abs(x - 0.2155f) < 0.007f && abs(z + 0.002f) < 0.0010f) return ANAT_TENDON;   // membrane between them
        if (length(vec2(x - 0.226f, z - 0.021f)) < 0.0042f) return ANAT_ARTERY;
        if (length(vec2(x - 0.203f, z - 0.019f)) < 0.0040f) return ANAT_ARTERY;
        if (y < 0.985f && length(vec2((fract((x - 0.215f) / 0.0098f) - 0.5f) * 0.0098f, abs(z + 0.001f) - 0.0195f)) < 0.0034f) return ANAT_TENDON;
    } else if (length(p - vec3(0.2075f, 1.165f, -0.022f)) < 0.0135f) return ANAT_BONE;   // point of the elbow
    return ANAT_MUSCLE;
}
ANAT_FN int anat_inHand(vec3 p) {
    float x = p.x - 0.216f, y = p.y, z = p.z;
    if (y > 0.872f && y < 0.905f) {   // carpals: a pavement of small bones
        float u = fract((z + 0.024f) / 0.0125f) - 0.5f, v = fract((y - 0.872f) / 0.0130f) - 0.5f;
        if (abs(x) < 0.0125f && abs(z) < 0.0250f) return max(abs(u), abs(v)) < 0.42f ? ANAT_BONE : ANAT_CARTILAGE;
    }
    float zi = (floor(z / 0.0190f) + 0.5f) * 0.0190f, dz = z - zi;
    if (abs(z) < 0.038f) {
        if (y > 0.838f && y <= 0.872f) {
            float d = length(vec2(x - 0.008f, z - zi * (1.0f - 0.22f * anat_sat((y - 0.838f) / 0.034f))));
            if (d < 0.0052f) return d < 0.0024f ? ANAT_MARROW : ANAT_BONE;
        } else if (y <= 0.838f) {   // finger bones curl around the grip
            vec2 g = vec2(x + 0.002f, y - 0.806f);
            float ring = length(g) - 0.0225f;
            float an = atan(g.y, g.x);
            float d = length(vec2(ring, dz));
            if (d < 0.0056f && (an < 0.75f || an > 2.9f)) return fract(an / 1.05f + 0.1f) < 0.10f ? ANAT_CARTILAGE : d < 0.0024f ? ANAT_MARROW : ANAT_BONE;
            if (length(g) < 0.0125f) return ANAT_SKIN;   // the hollow of the fist
        }
    }
    if (anat_cap(p, vec3(0.206f, 0.872f, 0.022f), vec3(0.191f, 0.815f, 0.040f), 0.0055f, 0.0045f) < 0.0f) return ANAT_BONE;
    if (y > 0.85f && length(vec2(x + 0.012f, z - 0.018f)) < 0.0036f) return ANAT_ARTERY;
    return length(vec2(abs(x) - 0.0165f, (fract(z / 0.0095f) - 0.5f) * 0.0095f)) < 0.0030f ? ANAT_TENDON : ANAT_MUSCLE;
}
ANAT_FN int anat_inLeg(vec3 p) {
    float x = p.x - 0.095f, y = p.y, z = p.z;
    if (y > 0.47f) {
        float sb = length(p - vec3(0.095f, 0.93f, 0.0f));
        if (sb < 0.0245f) return sb > 0.0215f ? ANAT_CARTILAGE : sb < 0.014f ? ANAT_MARROW : ANAT_BONE;
        float cx = anat_key(y, 0.55f, 0.88f, 0.0f, 0.014f);
        if (y < 0.955f) {
            float w = anat_key(y, 0.505f, 0.575f, 2.0f, 1.0f) + anat_key(y, 0.86f, 0.90f, 0.0f, 0.5f) * (1.0f - anat_key(y, 0.915f, 0.95f, 0.0f, 0.8f));
            float dx = (x - cx) / w, dz = (z + 0.002f) / (1.0f + (w - 1.0f) * 0.55f), r = 0.0148f;
            float d = sqrt(dx * dx + dz * dz);
            if (y > 0.503f && d < r) return y < 0.510f ? ANAT_CARTILAGE : d < r * 0.54f ? ANAT_MARROW : ANAT_BONE;
        }
        if (anat_ell(p, vec3(0.095f, 0.512f, 0.046f), vec3(0.022f, 0.024f, 0.0095f)) < 0.0f) return ANAT_BONE;   // kneecap
        if (y < 0.60f && length(vec2(x * 0.45f, z - 0.041f)) < 0.0066f) return ANAT_TENDON;
        // femoral vessels spiral from the groin in front to the back of the knee
        float t = anat_sat((0.93f - y) / 0.38f);
        float ax = -0.012f - 0.022f * sin(t * 3.0f), az = 0.046f - 0.078f * t;
        if (length(vec2(x - ax, z - az)) < 0.0080f) return ANAT_ARTERY;
        if (length(vec2(x - ax + 0.012f, z - az + 0.010f)) < 0.0076f) return ANAT_VEIN;
        if (length(vec2(x - 0.004f, z + 0.036f)) < 0.0050f && y < 0.90f) return ANAT_SPINE + 32;   // sciatic nerve
    }
    if (y <= 0.503f) {
        float w = anat_key(y, 0.40f, 0.485f, 1.0f, 2.0f), wz = 1.0f + (w - 1.0f) * 0.6f;
        float wa = anat_key(y, 0.095f, 0.16f, 1.35f, 1.0f);
        float dx = (x + 0.007f - 0.007f * anat_key(y, 0.42f, 0.49f, 0.0f, 1.0f)) / (w * wa), dz = (z - 0.014f + 0.016f * anat_key(y, 0.42f, 0.49f, 0.0f, 1.0f) + 0.012f * anat_key(y, 0.09f, 0.20f, 1.0f, 0.0f)) / wz;
        float d = sqrt(dx * dx + dz * dz), r = 0.0142f;
        if (d < r) return y > 0.496f ? ANAT_CARTILAGE : d < r * 0.50f ? ANAT_MARROW : ANAT_BONE;
        if (y < 0.465f) {
            int b = anat_shaft(length(vec2(x - anat_key(y, 0.10f, 0.20f, 0.024f, 0.022f), z + 0.012f)), anat_key(y, 0.10f, 0.18f, 0.0088f, 0.0068f));
            if (b != 0) return b;
        }
        if (length(vec2(x + 0.004f, z + 0.018f)) < 0.0056f) return ANAT_ARTERY;
        if (length(vec2(x + 0.015f, z + 0.021f)) < 0.0050f) return ANAT_VEIN;
        if (y < 0.24f && length(vec2(x * 0.6f, z + 0.026f)) < 0.0066f) return ANAT_TENDON;   // Achilles
    }
    return ANAT_MUSCLE;
}
ANAT_FN int anat_inFoot(vec3 p) {
    float x = p.x - 0.095f, y = p.y, z = p.z;
    float d = anat_ell(p, vec3(0.095f, 0.036f, -0.036f), vec3(0.019f, 0.024f, 0.030f));                  // heel
    d = min(d, anat_ell(p, vec3(0.095f, 0.070f, 0.002f), vec3(0.021f, 0.018f, 0.026f)));                 // ankle bone
    if (d < 0.0f) return d < -0.006f ? ANAT_MARROW : ANAT_BONE;
    d = anat_ell(p, vec3(0.095f, 0.054f, 0.036f), vec3(0.024f, 0.014f, 0.018f));
    if (d < 0.0f) return abs(x) < 0.001f ? ANAT_CARTILAGE : ANAT_BONE;
    if (z > 0.046f && z < 0.160f) {
        float s = 0.0115f + 0.05f * (z - 0.046f), u = (x - 0.004f) / s, n = clamp(floor(u + 0.5f), -2.0f, 2.0f);
        float yb = 0.050f - 0.30f * (z - 0.046f), r = n == -2.0f ? 0.0072f : 0.0050f;
        float e = length(vec2((u - n) * s, y - max(yb, 0.018f)));
        if (e < r) return abs(z - 0.112f) < 0.0016f || abs(z - 0.138f) < 0.0014f ? ANAT_CARTILAGE : e < r * 0.45f ? ANAT_MARROW : ANAT_BONE;
    }
    if (length(vec2(x + 0.004f, z + 0.020f)) < 0.0044f && y > 0.06f) return ANAT_ARTERY;
    if (z < -0.045f && y > 0.045f) return ANAT_TENDON;
    return y < 0.022f ? ANAT_FAT : ANAT_MUSCLE;
}
// What is here, given the distances from anat_solid
ANAT_FN int anat_inside(vec3 p, int part, ANAT_IN(anat_B) B, vec2 lat) {
    if (lat.x > 0.0f) return 0;
    float d = lat.x;
    if (part == 3 && lat.y > 0.0f) return ANAT_HAIR;
    if (part == 3) d = lat.y;
    if (p.y > B.o.y && p.y < B.o.z) {
        d += B.o.x;
        if (d > 0.0f) return B.o.w > 0.5f ? ANAT_LEATHER : ANAT_CLOTH;
    }
    if (d > -0.0032f) return ANAT_SKIN;
    float fat = B.s.y;
    if (part < 2) fat += 0.0085f + 0.012f * anat_sat(abs(p.x) * 30.0f) * anat_sat(p.z * -30.0f) * anat_sat((1.06f - p.y) * 14.0f);
    else if (part == 2) fat += 0.0050f;
    else if (part == 3) fat = min(fat, 0.004f) + (p.y > 1.64f ? 0.0002f : 0.0026f);
    else if (part == 10 || part == 13) fat += 0.0060f;
    else if (part == 6 || part == 9 || part > 10) fat = min(fat, 0.004f) + 0.0022f;
    else fat += 0.0036f;
    if (d > -0.0032f - fat) return ANAT_FAT;
    if (part < 3) return anat_inTorso(p, lat.y);
    if (part == 3) return anat_inHead(p, lat.y);
    vec3 q = vec3(abs(p.x), p.y, p.z);
    if (part == 6 || part == 9) return anat_inHand(q);
    if (part < 10) return anat_inArm(q);
    if (part == 12 || part == 15) return anat_inFoot(q);
    return anat_inLeg(q);
}
ANAT_FN int anat_code(vec3 bindP, int part, ANAT_IN(anat_B) B) {
    vec3 p = anat_squeeze(bindP, part, B.s.w);
    vec2 lat = vec2(0.0f, 0.0f);
    anat_solid(p, part, B, lat);
    return anat_inside(p, part, B, lat);
}

// ---------------------------------------------------------------------------------------------- colour
ANAT_FN float anat_hash(vec3 p) {
    vec3 q = vec3(fract(p.x * 0.1031f), fract(p.y * 0.1030f), fract(p.z * 0.0973f));
    float d = dot(q, vec3(q.y + 33.33f, q.z + 33.33f, q.x + 33.33f));
    return fract((q.x + q.y + 2.0f * d) * (q.z + d));
}
ANAT_FN float anat_noise(vec3 p) {
    vec3 i = vec3(floor(p.x), floor(p.y), floor(p.z)), f = p - i;
    float u = f.x * f.x * (3.0f - 2.0f * f.x), v = f.y * f.y * (3.0f - 2.0f * f.y), w = f.z * f.z * (3.0f - 2.0f * f.z);
    float a = mix(mix(anat_hash(i), anat_hash(i + vec3(1.0f, 0.0f, 0.0f)), u), mix(anat_hash(i + vec3(0.0f, 1.0f, 0.0f)), anat_hash(i + vec3(1.0f, 1.0f, 0.0f)), u), v);
    float b = mix(mix(anat_hash(i + vec3(0.0f, 0.0f, 1.0f)), anat_hash(i + vec3(1.0f, 0.0f, 1.0f)), u), mix(anat_hash(i + vec3(0.0f, 1.0f, 1.0f)), anat_hash(i + vec3(1.0f, 1.0f, 1.0f)), u), v);
    return mix(a, b, w);
}
// Cells: x = distance to the nearest border (0 on it), y = random id
ANAT_FN vec2 anat_cells(vec2 p, float seed) {
    float cx = floor(p.x), cy = floor(p.y), f1 = 9.0f, f2 = 9.0f, id = 0.0f;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        vec3 c = vec3(cx + float(i), cy + float(j), seed);
        float hx = anat_hash(c + vec3(7.1f, 3.3f, 1.7f)), hy = anat_hash(c + vec3(1.9f, 9.2f, 5.1f));
        float dx = c.x + 0.15f + 0.7f * hx - p.x, dy = c.y + 0.15f + 0.7f * hy - p.y, d = dx * dx + dy * dy;
        if (d < f1) { f2 = f1; f1 = d; id = hx; } else if (d < f2) f2 = d;
    }
    return vec2(sqrt(f2) - sqrt(f1), id);
}
ANAT_FN float anat_step(float a, float b, float x) { float t = anat_sat((x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); }

ANAT_FN vec3 anat_muscle(vec3 p, int part, float px) {
    // fibre direction: along limbs; roughly along the body in the trunk, sideways in the chest and buttocks
    vec2 q = vec2(p.x, p.z);
    float along = p.y, n = anat_noise(p * 38.0f);
    if (part == 2 && p.z > 0.02f && p.y > 1.29f) { q = vec2(p.y + 0.35f * abs(p.x), p.z); along = p.x; }
    else if (part == 0 && p.z < -0.02f) { q = vec2(p.y + 0.8f * abs(p.x), p.z); along = p.x; }
    q = q + vec2(n - 0.5f, anat_noise(p * 41.0f + vec3(9.0f, 2.0f, 4.0f)) - 0.5f) * 0.012f;
    vec2 big = anat_cells(q * 38.0f, 1.0f);                  // muscle bellies, ~26 mm
    vec2 mid = anat_cells(q * 150.0f + vec2(big.y * 7.0f, 0.0f), 2.0f);   // fascicles, ~7 mm
    float lod = anat_sat(1.4f - px * 300.0f);
    vec3 c = mix(vec3(0.56f, 0.030f, 0.085f), vec3(0.83f, 0.095f, 0.115f), 0.25f + 0.55f * mid.y * lod + 0.35f * (big.y - 0.3f));
    float fib = anat_noise(vec3(q.x * 900.0f, along * 60.0f, q.y * 900.0f));
    c = c * (1.0f + (fib - 0.5f) * 0.42f * lod);
    c = mix(c, vec3(0.90f, 0.36f, 0.33f), (1.0f - anat_step(0.03f, 0.16f, mid.x)) * 0.55f * lod);
    float marb = anat_step(0.62f, 0.80f, anat_noise(vec3(q.x * 70.0f, along * 14.0f, q.y * 70.0f)));
    c = mix(c, vec3(0.99f, 0.76f, 0.52f), (1.0f - anat_step(0.02f, 0.07f + 0.09f * marb, big.x)) * 0.92f);   // fascia, thick with fat in places
    return c;
}
ANAT_FN vec3 anat_boneColor(vec3 p, float px) {
    float a = anat_noise(p * 260.0f), b = anat_noise(p * 90.0f);
    vec3 c = mix(vec3(0.99f, 0.95f, 0.80f), vec3(0.90f, 0.80f, 0.60f), b * 0.7f);
    return mix(c, vec3(0.74f, 0.50f, 0.36f), anat_step(0.72f, 0.80f, a) * 0.6f * anat_sat(1.3f - px * 350.0f));   // blood channels
}
ANAT_FN vec3 anat_sponge(vec3 p, vec3 hole, vec3 strut, float f, float px) {
    float n = abs(anat_noise(p * f) - 0.5f) + abs(anat_noise(p * f * 1.13f + vec3(5.0f, 7.0f, 3.0f)) - 0.5f);
    return mix(strut, hole, mix(0.55f, anat_step(0.10f, 0.26f, n), anat_sat(1.4f - px * f * 0.9f)));
}
// Colour of one code, without outlines. px = size of a pixel in metres (0 = infinitely sharp)
ANAT_FN vec3 anat_paint(vec3 p, int part, int code, vec2 lat, float px, ANAT_OUT(float) gloss) {
    int m = code & 31;
    float n1 = anat_noise(p * 60.0f), n2 = anat_noise(p * 210.0f);
    gloss = 0.55f;
    if (m == ANAT_CLOTH) { gloss = 0.0f; return vec3(0.60f, 0.53f, 0.42f) * (0.85f + 0.3f * n2); }
    if (m == ANAT_LEATHER) { gloss = 0.1f; return vec3(0.40f, 0.26f, 0.17f) * (0.85f + 0.3f * n2); }
    if (code == ANAT_HAIR) { gloss = 0.1f; return vec3(0.17f, 0.10f, 0.09f) * (0.6f + 0.9f * anat_noise(vec3(p.x * 900.0f, p.y * 90.0f, p.z * 900.0f))); }
    if (m <= ANAT_SKIN) { gloss = 0.35f; return mix(vec3(0.98f, 0.77f, 0.62f), vec3(0.93f, 0.56f, 0.46f), n1); }
    if (code == ANAT_MEDIA) return mix(vec3(0.99f, 0.74f, 0.42f), vec3(0.95f, 0.50f, 0.40f), n1);
    if (m == ANAT_FAT) {
        vec2 c = anat_cells(vec2(p.x + p.y * 0.6f, p.z - p.y * 0.7f) * 170.0f, 4.0f);
        vec3 f = mix(vec3(1.00f, 0.80f, 0.25f), vec3(1.00f, 0.89f, 0.47f), c.y);
        gloss = 0.8f;
        return mix(f, vec3(0.95f, 0.55f, 0.22f), (1.0f - anat_step(0.02f, 0.14f, c.x)) * 0.75f * anat_sat(1.4f - px * 260.0f));
    }
    if (m == ANAT_BONE) {
        gloss = 0.25f;
        if (code == ANAT_TOOTH) { gloss = 0.7f; float t = fract(atan(p.x, p.z - 0.030f) * 5.4f); return vec3(1.0f, 0.99f, 0.92f) * (t < 0.10f ? 0.55f : 1.0f); }
        if (code == ANAT_CARTILAGE) { gloss = 0.7f; return mix(vec3(0.74f, 0.88f, 0.90f), vec3(0.90f, 0.95f, 0.92f), n2); }
        if (code == ANAT_VERTEBRA) {
            float zs = anat_spineZ(p.y), r = anat_key(p.y, 1.10f, 1.50f, 0.0225f, 0.0135f);
            if (p.x * p.x * 0.75f + (p.z - zs) * (p.z - zs) < (r - 0.004f) * (r - 0.004f)) return anat_sponge(p, vec3(0.80f, 0.26f, 0.20f), vec3(0.99f, 0.86f, 0.64f), 330.0f, px);
        }
        return anat_boneColor(p, px);
    }
    if (m == ANAT_MARROW) return anat_sponge(p, vec3(0.70f, 0.07f, 0.08f), vec3(0.99f, 0.66f, 0.36f), 360.0f, px);
    if (m == ANAT_BRAIN) {
        gloss = 0.75f;
        if (code == ANAT_CEREBELLUM) {   // fine parallel leaves around a white tree
            float w = sin((p.y + 0.35f * abs(p.z + 0.02f)) * 1500.0f + 3.0f * n1);
            return mix(vec3(0.99f, 0.80f, 0.74f), vec3(0.83f, 0.34f, 0.43f), anat_sat(0.55f + 0.6f * w * anat_sat(1.4f - px * 500.0f)));
        }
        if (code == ANAT_STEM) return mix(vec3(1.0f, 0.90f, 0.72f), vec3(0.97f, 0.76f, 0.62f), n2);
        // folded cortex: depth below the surface, warped
        float d = -anat_ell(p, vec3(0.0f, 1.706f, 0.000f), vec3(0.0625f, 0.0765f, 0.0825f));
        vec3 w = p * 40.0f;
        w = w + vec3(anat_noise(p * 70.0f), anat_noise(p * 70.0f + vec3(3.0f, 8.0f, 1.0f)), anat_noise(p * 70.0f + vec3(8.0f, 1.0f, 6.0f))) * 1.7f;
        float fold = abs(anat_noise(w) - 0.5f) * 2.0f;                       // 0 along a sulcus
        float depth = d - 0.022f * (1.0f - anat_step(0.02f, 0.20f, fold));    // sulci cut the surface inwards
        float mid = abs(p.x);
        depth = min(depth, mid + max(1.700f - p.y, 0.0f) * 0.6f);            // cleft between the halves
        if (depth < 0.0014f) { gloss = 0.95f; return vec3(0.50f, 0.05f, 0.14f); }
        if (anat_ell(vec3(mid, p.y, p.z), vec3(0.011f, 1.712f, -0.002f), vec3(0.006f, 0.012f, 0.026f)) < 0.0f) return vec3(0.42f, 0.05f, 0.15f);   // ventricle
        return depth < 0.0068f ? mix(vec3(0.95f, 0.47f, 0.56f), vec3(0.88f, 0.38f, 0.49f), n2) : mix(vec3(1.0f, 0.86f, 0.82f), vec3(0.99f, 0.74f, 0.74f), n1);
    }
    if (m == ANAT_EYE) {
        gloss = 1.0f;
        vec3 q = vec3(abs(p.x), p.y, p.z) - vec3(0.031f, 1.682f, 0.076f);
        float r = length(vec2(q.x, q.y));
        if (q.z > 0.0055f) return r < 0.0030f ? vec3(0.03f, 0.02f, 0.05f) : r < 0.0072f ? vec3(0.16f, 0.44f, 0.52f) : vec3(0.99f, 0.97f, 0.94f);
        return length(q) > 0.0112f ? vec3(0.99f, 0.96f, 0.92f) : length(q) > 0.0102f ? vec3(0.80f, 0.16f, 0.14f) : vec3(0.74f, 0.86f, 0.84f);
    }
    if (m == ANAT_LUNG) {
        vec2 c = anat_cells(vec2(p.x + p.y * 0.8f, p.z + p.y * 0.55f) * 125.0f, 6.0f);
        vec3 a = mix(vec3(0.99f, 0.60f, 0.55f), vec3(0.93f, 0.41f, 0.43f), c.y);
        float hole = 1.0f - anat_step(0.10f, 0.20f, abs(anat_noise(p * 300.0f) - 0.62f));
        a = mix(a, vec3(0.60f, 0.10f, 0.18f), hole * 0.6f * anat_sat(1.4f - px * 330.0f));
        a = mix(a, vec3(0.78f, 0.22f, 0.28f), (1.0f - anat_step(0.03f, 0.13f, c.x)) * 0.8f);
        vec2 t = anat_cells(vec2(abs(p.x) + 0.7f * p.y, p.z - 0.5f * p.y) * 34.0f, 8.0f);   // branching airways and vessels
        float b = t.x < 0.0f ? 1.0f : anat_noise(p * 75.0f + vec3(t.y * 9.0f, 0.0f, 0.0f));
        if (b > 0.80f) return b > 0.86f ? vec3(0.22f, 0.02f, 0.08f) : vec3(0.98f, 0.88f, 0.80f);
        if (b < 0.17f) return t.y > 0.5f ? vec3(0.30f, 0.16f, 0.48f) : vec3(0.80f, 0.02f, 0.06f);
        gloss = 0.4f;
        return a;
    }
    if (m == ANAT_HEART) {
        gloss = 0.85f;
        if (code == ANAT_HEART_L) return mix(vec3(0.62f, 0.0f, 0.03f), vec3(0.34f, 0.0f, 0.03f), n1);
        if (code == ANAT_HEART_R) return mix(vec3(0.26f, 0.02f, 0.16f), vec3(0.15f, 0.0f, 0.10f), n1);
        vec3 h = vec3(p.x + 0.35f * (p.y - 1.318f), p.y, p.z + 0.2f * (p.y - 1.318f));
        float rim = anat_ell(h, vec3(0.016f, 1.322f, 0.032f), vec3(0.047f, 0.050f, 0.038f));
        if (rim > -0.0026f) return mix(vec3(1.0f, 0.77f, 0.36f), vec3(0.93f, 0.24f, 0.20f), anat_step(0.40f, 0.55f, n1));   // fat on the outside
        float w = sin((length(p - vec3(0.02f, 1.315f, 0.03f)) + 0.016f * n1) * 1100.0f);
        return mix(vec3(0.72f, 0.025f, 0.09f), vec3(0.93f, 0.13f, 0.14f), 0.5f + 0.32f * w * anat_sat(1.4f - px * 420.0f));
    }
    if (m == ANAT_LIVER) {
        gloss = 0.9f;
        if (code == ANAT_GALL) return mix(vec3(0.33f, 0.52f, 0.12f), vec3(0.58f, 0.68f, 0.16f), n1);
        if (code == ANAT_SPLEEN) return mix(vec3(0.33f, 0.05f, 0.25f), vec3(0.50f, 0.09f, 0.31f), n2);
        vec2 c = anat_cells(vec2(p.x + 0.5f * p.y, p.z + 0.6f * p.y) * 155.0f, 9.0f);
        vec3 a = mix(vec3(0.38f, 0.055f, 0.27f), vec3(0.55f, 0.11f, 0.35f), c.y * 0.8f + 0.2f * n1);
        a = mix(a, vec3(0.70f, 0.27f, 0.44f), (1.0f - anat_step(0.02f, 0.12f, c.x)) * 0.6f * anat_sat(1.4f - px * 260.0f));
        float v = anat_noise(p * 62.0f + vec3(2.0f, 5.0f, 1.0f));
        return v > 0.80f ? (v > 0.835f ? vec3(0.17f, 0.0f, 0.12f) : vec3(0.90f, 0.62f, 0.60f)) : a;
    }
    if (m == ANAT_STOMACH) {
        if (code == ANAT_LUMEN) return mix(vec3(0.66f, 0.70f, 0.18f), vec3(0.88f, 0.72f, 0.30f), anat_step(0.35f, 0.65f, n1)) * (0.80f + 0.4f * n2);   // supper
        return mix(vec3(0.99f, 0.62f, 0.54f), vec3(0.88f, 0.34f, 0.38f), n2);
    }
    if (m == ANAT_GUT) {
        gloss = 0.9f;
        if (code == ANAT_BLADDER) return mix(vec3(0.97f, 0.85f, 0.28f), vec3(0.93f, 0.70f, 0.20f), n1);
        if (code == ANAT_COLON) {
            float ax = abs(p.x);
            vec3 q = vec3(ax, p.y, p.z);
            float d = anat_cap(q, vec3(0.093f, 1.02f, 0.006f), vec3(0.094f, 1.145f, 0.010f), 0.021f, 0.020f);
            d = min(d, anat_cap(q, vec3(0.094f, 1.145f, 0.012f), vec3(0.0f, 1.130f, 0.044f), 0.020f, 0.019f));
            float pinch = 0.0035f * abs(sin((p.y + p.x) * 95.0f));
            if (d > -0.0052f - pinch) return mix(vec3(0.93f, 0.44f, 0.40f), vec3(0.80f, 0.27f, 0.32f), n2);
            return mix(vec3(0.40f, 0.17f, 0.09f), vec3(0.58f, 0.30f, 0.12f), n2);
        }
        // small intestine: a warped gyroid is two endless tubes folded around each other
        vec3 w = (p + vec3(n1 - 0.5f, anat_noise(p * 47.0f + vec3(4.0f, 4.0f, 4.0f)) - 0.5f, anat_noise(p * 53.0f) - 0.5f) * 0.014f) * 150.0f;
        w = vec3(w.x * 0.80f + w.y * 0.36f + w.z * 0.48f, w.y * 0.80f - w.x * 0.60f, w.z * 0.77f - w.x * 0.38f - w.y * 0.51f);
        float g = sin(w.x) * cos(w.y) + sin(w.y) * cos(w.z) + sin(w.z) * cos(w.x), s = g > 0.0f ? 1.0f : 0.0f;
        g = abs(g);
        if (g < 0.13f) return mix(vec3(0.62f, 0.10f, 0.16f), vec3(1.0f, 0.78f, 0.34f), anat_step(0.45f, 0.60f, n1));      // mesentery
        if (g < 0.92f) return mix(vec3(1.0f, 0.60f, 0.49f), vec3(0.96f, 0.43f, 0.41f), anat_step(0.13f, 0.90f, g) * (0.5f + 0.5f * s) + 0.25f * n2);
        return g < 1.10f ? vec3(0.74f, 0.19f, 0.22f) : mix(vec3(0.50f, 0.07f, 0.14f), vec3(0.62f, 0.26f, 0.14f), n1);
    }
    if (m == ANAT_KIDNEY) {
        gloss = 0.85f;
        vec3 q = vec3(abs(p.x), p.y, p.z);
        float d = anat_ell(q, vec3(0.060f, 1.135f, -0.032f), vec3(0.024f, 0.045f, 0.020f));
        if (d > -0.0058f) return mix(vec3(0.70f, 0.15f, 0.20f), vec3(0.82f, 0.24f, 0.25f), n2);
        if (q.x < 0.057f && abs(p.y - 1.135f) < 0.020f && d < -0.009f) return vec3(1.0f, 0.83f, 0.55f);
        float a = atan(p.y - 1.135f, q.x - 0.045f) * 4.5f;
        return abs(fract(a) - 0.5f) < 0.34f ? vec3(0.46f, 0.03f, 0.13f) : vec3(0.86f, 0.36f, 0.32f);
    }
    if (m == ANAT_ARTERY) { gloss = 1.0f; return code == ANAT_VEIN ? mix(vec3(0.24f, 0.13f, 0.50f), vec3(0.34f, 0.18f, 0.60f), n2) : mix(vec3(0.92f, 0.01f, 0.03f), vec3(0.72f, 0.0f, 0.03f), n2); }
    if (m == ANAT_SPINE) {
        gloss = 0.6f;
        if (part < 4) {   // grey butterfly in white matter
            float zs = anat_spineZ(p.y), r = anat_key(p.y, 1.10f, 1.50f, 0.0225f, 0.0135f), z = p.z - zs + r + 0.0085f, ax = abs(p.x);
            if (abs(z) < 0.0007f + 0.55f * ax && abs(ax - 0.0024f) < 0.0014f || (ax < 0.0024f && abs(z) < 0.0009f)) return vec3(0.93f, 0.50f, 0.56f);
        }
        return vec3(1.0f, 0.95f, 0.70f);
    }
    if (code == ANAT_AIR) { gloss = 0.7f; return vec3(0.20f, 0.02f, 0.07f); }
    if (code == ANAT_MOUTH) { gloss = 0.9f; return vec3(0.33f, 0.02f, 0.08f); }
    if (code == ANAT_AIRWALL) return mix(vec3(0.80f, 0.92f, 0.92f), vec3(0.98f, 0.72f, 0.70f), fract(p.y * 110.0f) < 0.35f ? 1.0f : 0.1f);
    if (code == ANAT_GULLET) return n2 > 0.62f ? vec3(0.45f, 0.05f, 0.12f) : vec3(0.95f, 0.50f, 0.48f);
    if (code == ANAT_TONGUE) return mix(vec3(0.93f, 0.33f, 0.40f), vec3(0.80f, 0.19f, 0.28f), n2);
    if (code == ANAT_TENDON) { gloss = 0.8f; return vec3(0.99f, 0.90f, 0.78f) * (0.86f + 0.2f * anat_noise(vec3(p.x * 700.0f, p.y * 40.0f, p.z * 700.0f))); }
    if (code == ANAT_DIAPHRAGM) return vec3(0.86f, 0.20f, 0.20f);
    return anat_muscle(p, part, px);
}
ANAT_FN vec3 anat_colorB(vec3 bindP, int part, ANAT_IN(anat_B) B, float px, ANAT_OUT(float) gloss) {
    vec3 p = anat_squeeze(bindP, part, B.s.w);
    vec2 lat = vec2(0.0f, 0.0f);
    anat_solid(p, part, B, lat);
    int code = anat_inside(p, part, B, vec2(min(lat.x, -0.00001f), lat.y));
    vec3 c = anat_paint(p, part, code, lat, px, gloss);
    // Engraver's contour where one tissue meets the next. Widens with distance so organs stay readable.
    float w = clamp(px * 0.9f, 0.0009f, 0.0040f);
    vec2 l2 = lat;
    int diff = 0, m = code & 31;
    for (int i = 0; i < 3; i++) {
        vec3 o = p + (i == 0 ? vec3(w, 0.0f, 0.0f) : i == 1 ? vec3(0.0f, w, 0.0f) : vec3(0.0f, 0.0f, w));
        anat_solid(o, part, B, l2);
        int k = anat_inside(o, part, B, vec2(min(l2.x, -0.00001f), l2.y));
        if (k != code && !(m == ANAT_SKIN && (k & 31) <= ANAT_FAT)) diff += (k & 31) == m ? 1 : 2;
    }
    if (diff > 0) { c = c * (diff > 1 ? 0.42f : 0.62f) + vec3(0.03f, 0.0f, 0.015f); gloss *= 0.6f; }
    return c;
}

// ---------------------------------------------------------------------------------------------- the drawn face
ANAT_FN float anat_line(float d, float w) { return 1.0f - anat_step(0.45f * w, w, abs(d)); }
// Ink for SURF_FACE, 0 = paper, 1 = black. e: x mood (-1 angry .. 1 afraid), y eyes shut 0..1
ANAT_FN float anat_faceInkB(vec3 p, vec4 f, float mood, float shut) {
    if (p.z < 0.015f) return 0.0f;
    float ax = abs(p.x), ink = 0.0f;
    float ex = ax - 0.031f, ey = p.y - 1.683f - ex * 0.10f;
    float open = 0.0062f * (1.0f - shut) * (1.0f + 0.35f * mood);
    float lid = open * (1.0f - (ex * ex) / (0.0165f * 0.0165f));
    if (abs(ex) < 0.0165f) {
        float o = abs(ey) - max(lid, 0.0f);
        ink = max(ink, 1.0f - anat_step(0.0008f, 0.0030f, abs(o)));                                        // lids
        if (o < 0.0f) ink = max(ink, 1.0f - anat_step(0.0040f, 0.0050f, length(vec2(ex + 0.001f, ey))));   // iris, black
    }
    ink = max(ink, (1.0f - anat_step(0.010f, 0.026f, length(vec2(ex * 0.8f, ey - 0.001f)))) * 0.42f);      // shadow in the socket
    float by = p.y - 1.7035f + (ax - 0.031f) * (0.30f * mood) + 14.0f * (ax - 0.032f) * (ax - 0.032f);
    if (ax > 0.011f && ax < 0.054f) ink = max(ink, 1.0f - anat_step(0.0028f, 0.0055f, abs(by) + 0.05f * max(ax - 0.035f, 0.0f)));   // brows
    if (mood < 0.2f && p.y > 1.693f && p.y < 1.712f) ink = max(ink, anat_line(ax - 0.0045f - 0.22f * (p.y - 1.693f), 0.0030f) * 0.9f);   // frown
    float mw = 0.026f, my = p.y - 1.6085f + 6.0f * ax * ax * (0.6f - mood);
    if (ax < mw) ink = max(ink, 1.0f - anat_step(0.0012f, 0.0034f, abs(my)));                              // mouth
    ink = max(ink, 1.0f - anat_step(0.0025f, 0.0050f, length(vec2(ax - 0.0085f, p.y - 1.6455f))));         // nostrils
    float fold = ax - 0.020f - (1.650f - p.y) * 0.34f;
    if (p.y < 1.650f && p.y > 1.606f) ink = max(ink, (1.0f - anat_step(0.0006f, 0.0026f, abs(fold))) * 0.75f);
    float jaw = anat_sat((1.628f - p.y) / 0.02f);
    if (f.w <= 0.0f && jaw > 0.0f) ink = max(ink, jaw * 0.75f * anat_step(0.60f, 0.72f, anat_noise(vec3(p.x, p.y * 0.5f, p.z) * 560.0f)));   // stubble
    return ink;
}

// ---------------------------------------------------------------------------------------------- the drawn surface
// The engraver's key lines on the outside of the body: anatomy on skin, folds and seams on clothes, strands in hair.
ANAT_FN float anat_skinInk(vec3 p, int part, ANAT_IN(anat_B) B) {
    float ax = abs(p.x), k = 0.0f;
    bool front = p.z > 0.0f;
    float lean = anat_sat(0.75f - B.s.y * 90.0f - B.s.z * 9.0f);   // muscle shows less through fat
    if (part < 3) {
        if (front) {
            float arc = p.y - 1.313f - 0.060f * anat_sat((ax - 0.075f) / 0.10f) + 3.2f * (ax - 0.070f) * (ax - 0.070f);
            if (ax > 0.008f && ax < 0.165f && part == 2) k = max(k, anat_line(arc, 0.0050f) * 0.9f);                       // breast
            if (part == 2 && p.y > 1.315f && p.y < 1.45f) k = max(k, anat_line(p.x, 0.0035f) * 0.7f);
            if (part == 2) k = max(k, anat_line(length(vec2(ax - 0.092f, p.y - 1.345f)) - 0.004f, 0.0040f) * 0.8f);
            if (part == 2 && p.y > 1.462f && ax < 0.15f && ax > 0.02f) k = max(k, anat_line(p.y - 1.470f - 0.06f * ax, 0.0040f) * 0.7f);   // collar bone
            if (p.y < 1.305f && p.y > 0.99f) k = max(k, anat_line(p.x, 0.0036f) * lean);
            if (part == 1 || p.y < 1.29f) {
                float row = fract((p.y - 1.015f) / 0.062f) * 0.062f - 0.031f;
                if (ax < 0.058f && p.y > 1.06f && p.y < 1.29f) k = max(k, anat_line(row - 0.10f * ax, 0.0040f) * lean);
                if (p.y > 1.01f && p.y < 1.29f) k = max(k, anat_line(ax - 0.060f - 0.10f * (p.y - 1.10f), 0.0042f) * lean * 0.9f);
            }
            k = max(k, 1.0f - anat_step(0.0035f, 0.0065f, length(vec2(p.x, (p.y - 1.085f) * 0.7f))));   // navel
        } else {
            k = max(k, anat_line(p.x, 0.0045f) * 0.9f);
            if (part == 2 && ax > 0.03f && ax < 0.14f) k = max(k, anat_line(p.y - 1.285f - 0.55f * (ax - 0.05f), 0.0050f) * 0.7f);
            if (part == 2 && p.y > 1.29f && p.y < 1.43f) k = max(k, anat_line(ax - 0.052f - 0.12f * (1.43f - p.y), 0.0045f) * 0.7f);
        }
        if (B.s.x < -0.004f && p.y > 1.18f && p.y < 1.40f && ax > 0.03f) {   // starved: ribs
            float yy = p.y + p.z * 0.42f + ax * 0.10f;
            k = max(k, anat_line((fract(yy / 0.0285f) - 0.02f) * 0.0285f, 0.0075f) * 0.85f * anat_sat((1.40f - p.y) * 25.0f));
        }
        return k;
    }
    if (part == 3) return anat_line(ax - 0.020f - 0.35f * (p.y - 1.50f), 0.0040f) * (front && p.y < 1.56f ? 0.75f : 0.0f);
    if (part == 4 || part == 7) {
        float a = atan(p.z, ax - 0.212f);
        k = anat_line(p.y - 1.352f + 0.030f * cos(a * 2.0f - 0.6f) , 0.0050f) * 0.75f * anat_step(-0.2f, 0.5f, cos(a));        // deltoid
        if (p.y < 1.345f && p.y > 1.195f) k = max(k, anat_line((abs(a) - 0.35f) * 0.045f, 0.0045f) * 0.7f * anat_sat((1.345f - p.y) * 30.0f));
        if (front) k = max(k, anat_line(p.y - 1.176f + 0.12f * (ax - 0.215f), 0.0040f) * 0.8f);                                 // crook of the elbow
        return k;
    }
    if (part == 5 || part == 8) {
        float a = atan(p.z, ax - 0.215f);
        k = anat_line((a - 0.55f - 2.2f * (1.12f - p.y)) * 0.038f, 0.0042f) * 0.7f * anat_sat((p.y - 0.95f) * 14.0f);
        return max(k, anat_line((abs(a - 1.5f) - 0.20f) * 0.032f, 0.0030f) * 0.6f * anat_sat((0.99f - p.y) * 20.0f));
    }
    if (part == 6 || part == 9) {
        float u = (fract(p.z / 0.0190f) - 0.5f) * 0.0190f;
        if (abs(p.z) < 0.043f && p.y < 0.838f) k = anat_line(0.0095f - abs(u), 0.0040f);                                        // between the fingers
        if (ax < 0.200f && abs(p.y - 0.806f) < 0.026f) k = max(k, anat_line(p.y - 0.826f, 0.0040f) * 0.8f);                     // finger tips on the palm
        if (ax > 0.21f) k = max(k, anat_line(p.y - 0.838f, 0.0050f) * 0.45f * (abs(u) < 0.006f ? 1.0f : 0.0f));                  // knuckles
        k = max(k, anat_line(length(vec2(p.y - 0.813f, (ax - 0.189f) * 0.8f)) - 0.0085f, 0.0030f) * (p.z > 0.040f ? 0.7f : 0.0f));  // thumb nail
        return k;
    }
    if (part == 10 || part == 13) {
        float a = atan(p.z, p.x < 0.0f ? -p.x - 0.095f : p.x - 0.095f);
        k = anat_line((abs(a - 1.65f) - 0.55f) * 0.07f, 0.0050f) * 0.65f * anat_sat((p.y - 0.58f) * 9.0f) * anat_sat((0.86f - p.y) * 9.0f);
        if (front) k = max(k, anat_line(length(vec2(ax - 0.095f, (p.y - 0.507f) * 0.8f)) - 0.027f, 0.0045f) * 0.8f);
        return k;
    }
    if (part == 11 || part == 14) {
        float a = atan(p.z, ax - 0.095f);
        if (front) k = anat_line(length(vec2(ax - 0.095f, (p.y - 0.507f) * 0.8f)) - 0.027f, 0.0045f) * 0.8f;
        k = max(k, anat_line((a - 1.75f) * 0.045f, 0.0040f) * 0.6f * anat_sat((0.44f - p.y) * 12.0f));
        return max(k, front ? 0.0f : anat_line(ax - 0.095f, 0.0045f) * 0.7f * anat_sat((0.43f - p.y) * 20.0f) * anat_sat((p.y - 0.25f) * 14.0f));
    }
    float s = 0.0115f + 0.05f * (p.z - 0.046f), u = (ax - 0.099f) / s;                                                          // toes
    if (p.z > 0.118f && p.y < 0.05f) k = anat_line((0.5f - abs(fract(u) - 0.5f)) * s, 0.0038f);
    return k;
}
ANAT_FN float anat_clothInk(vec3 p, int part, ANAT_IN(anat_B) B, bool leather) {
    float ax = abs(p.x), k = 0.0f;
    float n = anat_noise(vec3(p.x * 26.0f, p.y * 11.0f, p.z * 26.0f) + vec3(B.s.x, B.s.y, B.s.z) * 900.0f), m = anat_noise(p * 62.0f);
    if (part >= 4) { n = anat_noise(vec3(p.x * 15.0f + p.y * 9.0f, p.y * 34.0f, p.z * 15.0f)); }                                 // sleeves crease across
    float fold = abs(n - 0.5f) + 0.05f * m;
    k = (1.0f - anat_step(0.018f, leather ? 0.036f : 0.052f, fold)) * (leather ? 0.5f : 0.8f) * anat_step(0.25f, 0.5f, anat_noise(p * 13.0f + vec3(3.0f, 1.0f, 2.0f)));
    float hem = min(abs(p.y - B.o.y), abs(p.y - B.o.z));                                                                        // hems, with stitches
    k = max(k, anat_line(hem, 0.0050f));
    float dash = fract((ax + p.z) * 90.0f) < 0.6f ? 1.0f : 0.0f;
    k = max(k, anat_line(hem - 0.012f, 0.0030f) * 0.8f * dash);
    if (part == 2 && p.z > 0.0f && p.y > 1.30f) {                                                                               // lacing at the throat
        float w = 0.006f + 0.16f * max(p.y - 1.34f, 0.0f);
        if (p.y > 1.335f) k = max(k, anat_line(ax - w, 0.0038f));
        if (ax < w) { float u = fract(p.y / 0.024f) * 2.0f - 1.0f; k = max(k, anat_line((abs(u) - ax / w) * 0.012f, 0.0038f)); }
    }
    if (part < 3 && ax > 0.10f) k = max(k, anat_line(p.z - 0.004f, 0.0034f) * 0.7f * (leather ? dash : 1.0f));                   // side seam
    if (part == 0 && p.y > 1.008f && p.y < 1.052f) {                                                                            // belt and buckle
        k = max(0.0f, anat_line(min(p.y - 1.0102f, 1.0498f - p.y), 0.0045f));
        if (p.z > 0.0f && ax < 0.030f) {
            float b = max(ax - 0.022f, abs(p.y - 1.030f) - 0.016f);
            k = max(k, anat_line(b, 0.0045f)); k = max(k, ax < 0.022f ? anat_line(p.y - 1.030f, 0.0035f) : 0.0f);
        }
    }
    if (part == 0 && p.z > 0.0f && p.y < 1.0f) k = max(k, anat_line(p.x, 0.0034f) * 0.8f);
    if (leather && (part == 11 || part == 14) && p.z > 0.0f) {                                                                  // boot laces
        float x = abs(ax - 0.095f), u = abs(fract(p.y / 0.030f) * 2.0f - 1.0f);
        if (x < 0.013f) k = max(k, anat_line((u - x / 0.013f) * 0.013f, 0.0040f) * 0.9f);
        k = max(k, anat_line(x - 0.014f, 0.0030f) * 0.8f);
    }
    if (part == 12 || part == 15) k = max(k, anat_line(p.y - 0.014f, 0.0040f) * 0.9f);                                          // sole
    return k;
}
// surf = Surf of the fragment (cut/mesh.h): 0 skin, 2 cloth, 3 leather, 9 face, 10 hair; anything else gives 0
ANAT_FN float anat_inkB(vec3 bindP, int part, int surf, ANAT_IN(anat_B) B) {
    vec3 p = anat_squeeze(bindP, part, B.s.w);
    if (surf == 9) return anat_faceInkB(p, B.f, -0.35f, 0.0f);
    if (surf == 0) return anat_skinInk(p, part, B);
    if (surf == 2 || surf == 3) return anat_clothInk(p, part, B, surf == 3);
    if (surf == 10) {   // strands comb down and back from the crown
        float a = atan(p.x, p.z + 0.02f), n = anat_noise(vec3(a * 26.0f, p.y * 14.0f, 1.0f)) * 0.7f + 0.3f * anat_noise(vec3(a * 70.0f, p.y * 22.0f, 5.0f));
        return 0.45f + 0.55f * anat_step(0.42f, 0.56f, n);
    }
    return 0.0f;
}

#ifndef ANAT_CPP
uniform vec4 anat_u[3];
int anat_tissue(vec3 bindP, int part) { return anat_code(bindP, part, anat_B(anat_u[0], anat_u[1], anat_u[2])) & 31; }
vec3 anat_color(vec3 bindP, int part, out float gloss) {
    vec3 w = fwidth(bindP);
    return anat_colorB(bindP, part, anat_B(anat_u[0], anat_u[1], anat_u[2]), max(w.x, max(w.y, w.z)), gloss);
}
float anat_ink(vec3 bindP, int part, int surf) { return anat_inkB(bindP, part, surf, anat_B(anat_u[0], anat_u[1], anat_u[2])); }
// mood -1 angry .. 1 afraid, shut 0..1 (dead or blinking)
float anat_face_ink(vec3 bindP, float mood, float shut) { return anat_faceInkB(anat_squeeze(bindP, 3, anat_u[0].w), anat_u[2], mood, shut); }
#endif
