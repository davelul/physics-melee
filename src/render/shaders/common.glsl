// Prepended to every shader (after #version and #defines).
layout(std140) uniform Frame {
    mat4 uViewProj, uView, uShadowMat;
    vec4 uCam;       // xyz, w = time
    vec4 uSun;       // direction toward the light, w = shadow strength
    vec4 uScreen;    // width, height, metres per pixel at 1 m, line scale (1 at 1080p)
    vec4 uPaper;     // rgb, w = 1 for white-line-on-black palettes
    vec4 uInk;       // rgb, w = fog distance
    vec4 uTone;      // second block (chiaroscuro) colour, w = strength
    vec4 uFog;       // what the distance fades to, w = sky style
    vec4 uBlood;     // fresh blood, w = quality 0..2
    vec4 uArena;     // blood map half extent, radius, near, far
    vec4 uRight, uUp, uFwd;   // camera axes, right.w / up.w = tan of half fov
    vec4 uFocus;     // xyz = the fight, w = player hurt
};
uniform sampler3D uNoise;
const float PI = 3.14159265;

vec4 nz4(vec3 p) { return textureLod(uNoise, p / 32., 0.); }     // value noise, features ~1 unit
float nz(vec3 p) { return textureLod(uNoise, p / 32., 0.).r; }
float nzs(vec3 p) { vec3 i = floor(p - .5), f = p - .5 - i; return nz(i + .5 + f * f * (3. - 2. * f)); }     // no facets, for large shapes
float hash1(float n) { return fract(sin(n * 12.9898) * 43758.5453); }
float hash2(vec2 p) { vec3 q = fract(p.xyx * .1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float sat(float x) { return clamp(x, 0., 1.); }
float bandpass(float x, float a, float b) { return smoothstep(a, b, x); }
float inkLuma(vec3 c) { return dot(c, vec3(.3, .55, .15)); }

// Ink coverage of an anti-aliased bar of half width hw at distance d from its centre (both in pixels).
float barAA(float d, float hw) { return clamp(hw - d + .5, 0., 1.) - clamp(-hw - d + .5, 0., 1.); }

// One layer of engraved strokes. The lines are the level sets of dot(p, U), so they wrap around the form and are
// anchored to the surface. Spacing stays constant on screen: lines come in octaves, and every second line of the finest
// octave thins out to nothing before it disappears.
//   p anchored position (m), U unit direction across the strokes, n normal, v toward the eye (all in one space),
//   px metres per pixel at this depth, cov wanted ink coverage 0..1, sp line spacing in pixels.
float strokes(vec3 p, vec3 U, vec3 n, vec3 v, float px, float cov, float sp) {
    if (cov <= .015) return 0.;
    float nv = dot(n, v);
    nv = nv < 0. ? min(nv, -.2) : max(nv, .2);
    vec3 G = U - n * (dot(U, v) / nv);
    G -= v * dot(G, v);
    float g = clamp(length(G), .1, 5.);
    float lev = log2(sp * px * g), l0 = floor(lev), f = lev - l0, s = exp2(l0);
    float u = dot(p, U);
#ifndef FAST
    // hand wobble: long, lazy, proportional to the spacing
    float wa = nz(p / (s * 11.)), wb = nz(p / (s * 22.));
    u += (mix(wa, wb, f) - .5) * s * (1. + f) * 1.1;
#endif
    float x = u / s, i = floor(x + .5), d = abs(x - i);
    bool odd = mod(i, 2.) > .5;
    float w = cov * 2. / (2. - f);
#ifndef FAST
    // every stroke has its own pressure and lifts off the plate where the tone is light
    vec3 q = p + U * (i * s - u);
    float pr = mix(nz(q / (s * 4.) + 7.), nz(q / (s * 8.) + 7.), f);
    w += (pr - .5) * mix(.62, .22, sat(cov * 1.5));
#endif
    if (odd) w *= 1. - f;
    float k = s / (px * g);
    return w <= 0. ? 0. : barAA(d * k, min(w, 1.02) * .5 * k);
}

// Up to three crossing layers that together give roughly the darkness D (0 = bare paper, 1 = solid black).
float engrave(vec3 p, vec3 U1, vec3 U2, vec3 U3, vec3 n, vec3 v, float px, float D, float sp) {
    float a = smoothstep(.10, .85, D) * .66;
    float b = smoothstep(.44, 1., D) * .56;
    float k = strokes(p, U1, n, v, px, a, sp);
    k = max(k, strokes(p, U2, n, v, px, b, sp * 1.08));
#ifndef FAST
    k = max(k, strokes(p, U3, n, v, px, smoothstep(.74, 1.1, D) * .6, sp * .96));
#endif
    return k;
}

vec2 octEnc(vec3 n) {
    n /= abs(n.x) + abs(n.y) + abs(n.z);
    vec2 s = vec2(n.x >= 0. ? 1. : -1., n.y >= 0. ? 1. : -1.);
    vec2 e = n.z >= 0. ? n.xy : (1. - abs(n.yx)) * s;
    return e * .5 + .5;
}
vec3 octDec(vec2 e) {
    e = e * 2. - 1.;
    vec3 n = vec3(e, 1. - abs(e.x) - abs(e.y));
    if (n.z < 0.) { vec2 s = vec2(n.x >= 0. ? 1. : -1., n.y >= 0. ? 1. : -1.); n.xy = (1. - abs(n.yx)) * s; }
    return normalize(n);
}
float linZ(float d) { float a = uArena.z, b = uArena.w; return a * b / (b - d * (b - a)); }

// Wet flesh/blood: full colour, hard-edged highlights the way an engraver would leave the paper bare.
vec3 wetShade(vec3 col, vec3 n, vec3 v, float light, float gloss, vec3 seed) {
    vec3 h = normalize(uSun.xyz + v);
    float s1 = pow(sat(dot(n, h)), 28.), s2 = pow(sat(dot(n, normalize(v + vec3(0., .9, 0.)))), 14.);
    float jag = (nz(seed * 160.) - .5) * .25;
    vec3 c = col * (.42 + .72 * light);
    c = mix(c, vec3(1., .93, .86), gloss * .85 * smoothstep(.55, .68, s1 + jag) * step(.2, light));
    c = mix(c, col * 1.35 + .12, gloss * .55 * smoothstep(.62, .74, s2 + jag));
    return c;
}
