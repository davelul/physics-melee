// Press the plate: smoothing, misregistered colour block, paper, ink bleed, plate mark, vignette.
in vec2 vUv;
out vec4 oCol;
uniform sampler2D uSrc, uPaperTex;
uniform vec4 uView2;   // viewport size in pixels, offset in the window
vec3 S(vec2 uv) { return textureLod(uSrc, uv, 0.).rgb; }
void main() {
    vec2 res = uView2.xy, uv = vUv, px = 1. / vec2(textureSize(uSrc, 0));
    bool inv = uPaper.w > .5;
    vec3 c = S(uv);
#ifndef FAST
    // smoothing along edges (small FXAA)
    float lc = inkLuma(c), ln = inkLuma(S(uv + vec2(0., px.y))), lsd = inkLuma(S(uv - vec2(0., px.y))), le = inkLuma(S(uv + vec2(px.x, 0.))), lw = inkLuma(S(uv - vec2(px.x, 0.)));
    float hi = max(lc, max(max(ln, lsd), max(le, lw))), lo = min(lc, min(min(ln, lsd), min(le, lw)));
    if (hi - lo > .12) {
        vec2 g = vec2(ln - lsd, -(le - lw)); float m = max(abs(g.x), abs(g.y));
        if (m > .02) { g = g / m * px; c = mix(c, (S(uv + g * .5) + S(uv - g * .5)) * .5, .65); }
    }
#endif
    // the colour block sits a hair off the key block
    vec2 off = vec2(1.1, -.8) * uScreen.w * px;
    vec3 c2 = S(uv + off);
    float sa = c.r - max(c.g, c.b), sb = c2.r - max(c2.g, c2.b);
    float red = smoothstep(.12, .35, sb) * (1. - smoothstep(.10, .3, sa));
    if (!inv) c = mix(c, c * vec3(1., .62, .56), red * .55);

    vec2 pp = (vUv * res + uView2.zw) / (900. * max(res.y / 1080., .5));
    vec4 pt = textureLod(uPaperTex, pp, 0.);           // r = grain, g = fibres, b = stains, a = blotch
    float dark = 1. - inkLuma(c) / max(inkLuma(inv ? uInk.rgb : uPaper.rgb), .01);
    if (!inv) {
        c = mix(c, uPaper.rgb, smoothstep(.62, .85, pt.r) * smoothstep(.55, .9, dark) * .30);   // dry spots in the solids
        c *= mix(vec3(1.), uTone.rgb / max(uTone.r, max(uTone.g, uTone.b)) * .95, pt.b * .62);
        c *= 1. - .10 * pt.g - .07 * (pt.r - .5);
    } else {
        c = mix(c, uPaper.rgb, smoothstep(.58, .85, pt.r) * .22);
        c += uTone.rgb * .10 * pt.b; c *= 1. - .10 * (pt.r - .5);
    }

    // vignette: the hatching of the plate gathers in the corners
    vec2 q = vUv * 2. - 1.; float asp = res.x / res.y;
    float vg = smoothstep(.75, 1.55, length(q * vec2(.95, 1.)) + (pt.a - .5) * .25);
    vec3 edge = inv ? uPaper.rgb : mix(uPaper.rgb * uTone.rgb, uInk.rgb, .25);
    c = mix(c, c * (inv ? .35 : .62), vg * .8);

    // pain: ink creeps in from the rim, red where it is wet
    float hurt = uFocus.w;
    if (hurt > .005) {
        float ang = atan(q.y, q.x), rr = max(abs(q.x), abs(q.y));
        float tend = nz(vec3(ang * 7., rr * 2.2, uCam.w * .6)) * .5 + nz(vec3(ang * 21., rr * 4., uCam.w * .5 + 5.)) * .25 + nz(vec3(vUv * vec2(asp, 1.) * 34., 3.)) * .12;
        float e = rr + tend * .62 - (1.40 - .46 * hurt);
        float a = smoothstep(0., .035, e);
        vec3 blot = mix(uBlood.rgb * .85, uInk.rgb * (inv ? .1 : 1.) + (inv ? vec3(.10, 0., 0.) : vec3(0.)), smoothstep(.05, .30, e));
        blot *= .9 + .2 * pt.r;
        c = mix(c, blot, a * .94);
        c = mix(c, c * vec3(1., .72, .68), hurt * .35);
    }

    // plate mark: bare margin, double rule, slightly worn
    vec2 dpx = min(vUv, 1. - vUv) * res; float dm = min(dpx.x, dpx.y) + (nz(vec3(vUv * res / 34., 1.)) - .5) * 2.2 * uScreen.w;
    float m = 6.5 * uScreen.w;
    vec3 bare = (inv ? uPaper.rgb * 1.3 + .01 : uPaper.rgb * 1.02) * (1. - .08 * pt.g - .10 * pt.b);
    c = mix(bare, c, smoothstep(m - .7, m + .7, dm));
    float rule = barAA(abs(dm - m), 1.3 * uScreen.w) + barAA(abs(dm - m * .45), .35 * uScreen.w) * .8;
    c = mix(c, inv ? uInk.rgb * .8 : uInk.rgb, sat(rule) * .9);
    oCol = vec4(c, 1.);
}
