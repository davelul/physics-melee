in vec2 vQ; in vec3 vP; flat in float vSeed; flat in float vStretch; in vec4 vC; flat in vec3 vN;
layout(location = 0) out vec4 oCol;
float sm(float a, float b, float k) { float h = clamp(.5 + .5 * (b - a) / k, 0., 1.); return mix(b, a, h) - k * h * (1. - h); }
float field(vec2 q) {      // signed distance-ish, unit = splat size
    float a = atan(q.x, q.y), s = vSeed * 57.31;
    float lob = (nz(vec3(cos(a) * 2.6 + s, sin(a) * 2.6, s * .31)) - .5) * .55 + (nz(vec3(cos(a) * 7. + s, sin(a) * 7., s * .7)) - .5) * .28;
    vec2 e = q; if (e.y > 0.) e.y /= 1. + vStretch * .8;
    float d = length(e) - .52 - lob;
    for (int i = 0; i < 7; i++) {      // satellites thrown along dir
        float h1 = hash1(s + float(i) * 3.1), h2 = hash1(s + float(i) * 7.7 + 1.), h3 = hash1(s + float(i) * 5.3 + 2.);
        float an = (h1 - .5) * mix(6.28, 1.0, min(vStretch, 1.)), r = .75 + h2 * (.65 + vStretch * 1.9);
        vec2 c = vec2(sin(an), cos(an)) * r, t = vec2(sin(an), cos(an)), o = q - c;
        float al = dot(o, t), ac = dot(o, vec2(t.y, -t.x));
        float rr = .05 + .13 * h3 * h3, st = 1. + vStretch * 1.6;
        float dd = length(vec2(ac * (al < 0. ? 1. + -al * 1.5 : 1.), al / st)) - rr * (al < 0. ? 1. : .9);
        d = sm(d, dd, .10);
    }
    return d;
}
void main() {
    float d = field(vQ);
#ifdef FLOOR
    float a = smoothstep(.13, -.35, d);
    if (a <= 0.) discard;
    oCol = vec4(vC.rgb, a * vC.a);
#else
    // blood on a wall runs
    vec3 wn = normalize(vN);
    float px = fwidth(vQ.x) + 1e-4;
    if (d > .03) discard;
    vec3 v = normalize(uCam.xyz - vP);
    float ed = smoothstep(-.10 - px, -.02, d);
    vec3 c = wetShade(vC.rgb, normalize(wn + (nz(vP * 40.) - .5) * .5), v, .75, .5, vP);
    float k = strokes(vP, normalize(vec3(.1, 1., .06)), wn, v, dot(vP - uCam.xyz, uFwd.xyz) * uScreen.z, .18, 5. * uScreen.w);
    c = mix(c, vC.rgb * .18, max(ed * .8, k * .7));
    oCol = vec4(c, 1.);
#endif
}
