// Sky, occlusion hatching and all outlines.
in vec2 vUv;
out vec4 oCol;
uniform sampler2D uCol, uNid, uDepth, uAo;

float cloudField(vec3 q, float fine) { return nzs(q * 1.1) * .72 + abs(2. * nzs(q * 2.3 + 4.) - 1.) * .20 + mix(.3, abs(2. * nzs(q * 5.1 + 9.) - 1.), fine) * .10; }
vec3 sky(vec3 dir) {
    float el = dir.y, az = atan(dir.x, dir.z), t = uCam.w, ls = uScreen.w, px = uScreen.z;
    bool inv = uPaper.w > .5;
    vec3 sunD = uSun.xyz;
    float sa = acos(clamp(dot(dir, sunD), -1., 1.));
    // cloud field on a dome, drifting and slowly boiling; the lit side is found by looking a little toward the sun
    vec3 q = vec3(dir.xz / (max(el, 0.) + .30) * 1.35 + vec2(t * .012, t * .005), t * .010);
    float fine = smoothstep(.02, .35, el), f = cloudField(q, fine), f2 = cloudField(q + vec3(sunD.xz * .16, 0.), fine);
    float hv = .52 - uFog.w * .03, cl = smoothstep(hv - .015, hv + .025, f), under = sat((f2 - f) * 7. + .42);
    float body = smoothstep(hv, hv + .12, f), D = mix(.05 + .13 * smoothstep(.15, .9, el), mix(.0, .74, under * body), cl);
    D += uFog.w * .05 * (1. - cl);
    // level strokes that swell over the clouds
    float u = el + (f - hv) * .22 * cl + .010 * sin(az * 5. + 1.) + .004 * sin(az * 17.);
    float s = px * 7.2 * ls, x = u / s, i = floor(x), fw = max(fwidth(x), 1e-3);
    fw = fw > .9 ? .2 : fw;
    float d = abs(x - i - .5), pr = nz(vec3(az * 9., i * .37, 2.)) - .5 + .6 * (nz(vec3(az * 26., i * .71, 6.)) - .5);
    float want = inv ? mix(.10, .52, cl * (1. - under)) : D;
    float w = want * .95 + pr * .34, k = w <= 0. ? 0. : barAA(d / fw, w * .5 / fw);
    { float x2 = (az * .8 + el * .7 + (f - hv) * .15) / s, f3 = max(fwidth(x2), 1e-3), w2 = (want - .42) * 1.1 + pr * .2; if (w2 > 0. && f3 < .9) k = max(k, barAA(abs(fract(x2) - .5) / f3, w2 * .5 / f3)); }
    if (!inv) k = max(k, .8 * smoothstep(1.9 * ls, .7 * ls, abs(f - hv) / max(fwidth(f), .0006)) * smoothstep(.0003, .0010, fwidth(f)) * step(.25, nz(q * 9.)) * fine);             // scalloped cloud edge
    // rays of glory
    vec3 sx = normalize(cross(sunD, vec3(0., 1., .01))), sy = cross(sx, sunD);
    float ra = atan(dot(dir, sx), dot(dir, sy)), n = 88., rx = abs(fract(ra / 6.2832 * n) - .5), ri = floor(ra / 6.2832 * n);
    float len = .16 + .55 * hash1(ri + 3.), wr = .30 * sat(1. - sa / len);
    k *= smoothstep(.10, .45, sa) * .999 + .001;
    k = max(k, barAA(rx * sa * 6.2832 / n / px, wr * sa * 6.2832 / n / px) * step(.082, sa));
    float disc = barAA(abs(sa - .068) / px, 1.2 * ls);
    if (inv) {      // moon and stars
        k = max(k, 1. - smoothstep(.066, .068, sa)); 
        if (sa < .066) k -= .8 * smoothstep(.5, .56, nz(vec3(ra * 1.5, sa * 60., 3.)));
        vec2 g = vec2(az * 26. * max(.2, sqrt(1. - el * el)), el * 26.), c = floor(g), o = fract(g) - .5;
        float h = hash2(c + 91.); vec2 st = o - (vec2(hash2(c + 7.), hash2(c + 13.)) - .5) * .7;
        float ps = px * 26., tw = .6 + .4 * sin(t * 3. + h * 90.);
        if (h > .80) k = max(k, (max(barAA(abs(st.x) / ps, .5) * smoothstep(.09, .02, abs(st.y)), barAA(abs(st.y) / ps, .5) * smoothstep(.09, .02, abs(st.x)))) * tw * (1. - cl));
    } else { k = max(k, disc); if (sa < .066) k = barAA(abs(sa - .058) / px, .5 * ls); }
    vec3 base = inv ? uPaper.rgb : mix(uPaper.rgb, uPaper.rgb * uTone.rgb, uTone.w * .45 * smoothstep(.36, .42, D));
    vec3 c = mix(base, uInk.rgb, sat(k) * (inv ? .55 : .50));
    return mix(uFog.rgb, c, smoothstep(-.02, .16, el) * .92);
}

void main() {
    vec2 res = uScreen.xy, fc = gl_FragCoord.xy;
    float ls = uScreen.w, t = floor(uCam.w * 7.);
    // the hand is never quite steady: outlines wander and "boil" a few times a second
    vec2 wob = (nz4(vec3(fc / (26. * ls), t * .37)).xy - .5) * 2.2 * ls;
    vec2 p = fc + wob * .8;
    ivec2 lim = ivec2(res) - 1;
    #define AT(o) clamp(ivec2(p + (o)), ivec2(0), lim)
    ivec2 c0 = clamp(ivec2(fc), ivec2(0), lim), c1 = AT(vec2(0.));
    vec3 col = texelFetch(uCol, c0, 0).rgb;
    float dr = texelFetch(uDepth, c0, 0).r;
    vec2 ndc = vUv * 2. - 1.;
    vec3 dir = uFwd.xyz + uRight.xyz * ndc.x * uRight.w + uUp.xyz * ndc.y * uUp.w;
    if (dr >= 1.) col = sky(normalize(dir));
    vec4 id0 = texelFetch(uNid, c0, 0), idA = texelFetch(uNid, c1, 0);
    float z = linZ(dr), zA = linZ(texelFetch(uDepth, c1, 0).r), wA = 1. / zA;
    bool inv = uPaper.w > .5;

    #ifndef FAST
    if (dr < 1. && id0.a < .999) {
        float ao = textureLod(uAo, vUv, 0.).r;
        ao = (ao + textureLod(uAo, vUv + vec2(1.7, .6) / res * 2., 0.).r + textureLod(uAo, vUv + vec2(-.6, 1.7) / res * 2., 0.).r + textureLod(uAo, vUv + vec2(-1.7, -.6) / res * 2., 0.).r + textureLod(uAo, vUv + vec2(.6, -1.7) / res * 2., 0.).r) * .2;
        ao = smoothstep(.08, .75, ao) * exp(-z * .035);
        if (id0.a == 0.) {
            vec3 P = uCam.xyz + dir * z, n = octDec(id0.rg), v = -normalize(dir);
            vec3 U = abs(n.y) > .55 ? vec3(.75, 0., -.66) : normalize(vec3(-.7, .6, .55));
            float k = strokes(P, U, n, v, z * uScreen.z, ao * .72, 5. * ls);
            col = mix(col, inv ? uPaper.rgb : uInk.rgb, k * .9);
        }
        col *= 1. - .28 * ao;
    }
    #endif

    // ---- outlines
    float thin = 0., thick = 0., halo = 0., fgZ = zA;
    if (idA.a < .999 && id0.a < .999) {
        vec2 sunS = normalize(vec2(dot(uSun.xyz, uRight.xyz), dot(uSun.xyz, uUp.xyz)) + 1e-4);
        float press = .55 + .9 * nz(vec3(fc / (60. * ls), 5. + t * .1));
        vec3 nA = octDec(idA.rg);
        const vec2 K[4] = vec2[4](vec2(1., 0.), vec2(.7071, .7071), vec2(0., 1.), vec2(-.7071, .7071));
        float r1 = max(.95, .95 * ls);
        for (int i = 0; i < 4; i++) {
            ivec2 a = AT(K[i] * r1), b = AT(-K[i] * r1);
            vec4 ia = texelFetch(uNid, a, 0), ib = texelFetch(uNid, b, 0);
            if (ia.a > .999 || ib.a > .999) continue;
            float wa = 1. / linZ(texelFetch(uDepth, a, 0).r), wb = 1. / linZ(texelFetch(uDepth, b, 0).r);
            float dd = abs(wa + wb - 2. * wA) / wA;
            float e = smoothstep(.012, .05, dd);
            e = max(e, .8 * step(.004, abs(ia.b - idA.b) * step(abs(wa - wA) / wA, .2) + abs(ib.b - idA.b) * step(abs(wb - wA) / wA, .2)));
            e = max(e, .85 * smoothstep(.45, .9, max(length(octDec(ia.rg) - nA), length(octDec(ib.rg) - nA))));
            thin += e;
        }
        thin = smoothstep(.4, 1.9, thin) * mix(1., .55, idA.a == 0. ? 1. : 0.) * (.65 + .35 * press);
        #ifndef FAST
        const int NT = 8;
        #else
        const int NT = 6;
        #endif
        for (int i = 0; i < NT; i++) {
            float a = (float(i) + .5) * 6.28318 / float(NT); vec2 o = vec2(cos(a), sin(a));
            float r = 2.5 * ls * press * (1. + .55 * dot(o, sunS));
            ivec2 q = AT(o * r);
            vec4 iq = texelFetch(uNid, q, 0);
            if (iq.a > .999) continue;
            if (iq.a != idA.a) {
                float zq = linZ(texelFetch(uDepth, q, 0).r), fg = min(zq, zA), gap = abs(zq - zA);
                float s = smoothstep(.02, .10, gap) * clamp(7. / fg, .35, 1.);
                // drawn mostly on the far side so that figures keep their size
                thick += s * (zq < zA ? 1.25 : .55); fgZ = min(fgZ, fg);
            }
            #ifndef FAST
            if (zA > zA * 0. ) {
                ivec2 h = AT(o * 8.5 * ls); vec4 ih = texelFetch(uNid, h, 0);
                if (ih.a > 0. && ih.a < .999 && ih.a != idA.a) { float zh = linZ(texelFetch(uDepth, h, 0).r); halo += smoothstep(.25, .8, zA - zh) * smoothstep(22., 8., zh); }
            }
            #endif
        }
        thick = smoothstep(.3, 2.6, thick / float(NT) * 8.);
        halo = smoothstep(0., 3., halo);
    }
    // engravers leave the paper bare around a figure so that it stands free of the background
    col = mix(col, inv ? uPaper.rgb : mix(uPaper.rgb, uFog.rgb, .3), halo * .72);
    float fog = 1. - exp(-pow(min(zA, fgZ) / uInk.w, 1.6));
    vec3 lc = mix(inv ? uInk.rgb : uInk.rgb * .8, uFog.rgb, fog * .8);
    if (id0.a == 0. && idA.a == 0. && thick < .05) lc = mix(lc, inv ? uTone.rgb : uPaper.rgb * uTone.rgb * .8, inv ? .40 : .22);
    col = mix(col, lc, max(thin * .92, thick));
    oCol = vec4(col, 1.);
}
