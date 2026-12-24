// Sky, occlusion hatching and all outlines.
in vec2 vUv;
out vec4 oCol;
uniform sampler2D uCol, uNid, uDepth, uAo;

vec3 sky(vec3 dir) {
    float el = dir.y, az = atan(dir.x, dir.z), t = uCam.w;
    bool inv = uPaper.w > .5;
    float px = uScreen.z;
    vec3 sunD = uSun.xyz;
    float sa = acos(clamp(dot(dir, sunD), -1., 1.));
    // cloud field, drifting and slowly boiling
    vec3 q = vec3(dir.xz / (abs(el) + .22) * 1.5 + vec2(t * .010, t * .004), t * .012);
    float f = nz(q * 1.3) * .55 + nz(q * 2.9 + 4.) * .28 + nz(q * 6.1 + 9.) * .17;
    float f2 = nz(q * 1.3 + vec3(sunD.x, sunD.z, 0.) * .35) * .55 + nz(q * 2.9 + 4. + vec3(sunD.x, sunD.z, 0.) * .35) * .28 + nz(q * 6.1 + 9.) * .17;
    float cl = smoothstep(.48, .62, f), under = sat((f - f2) * 5. + .45);
    float D = mix(.30 + .16 * el, mix(.06, .72, under), cl);
    D += uFog.w * .12;
    // strokes run level and swell round the clouds
    vec3 P = vec3(az, el, 0.);
    float bend = (f - .5) * .20 * cl;
    float sp = 6.2 * uScreen.w, u = el + bend + .012 * sin(az * 5. + 1.);
    float s = px * sp * 1.05;
    float i = floor(u / s), d = abs(fract(u / s) - .5);
    float pr = nz(vec3(az * 14., i * .37, 2.)) - .5;
    float want = inv ? 1. - D : D;
    if (inv) want *= .5;
    float w = want * .82 + pr * .35;
    float k = w <= 0. ? 0. : barAA(d * sp, w * .5 * sp);
    // rays of glory
    float ra = atan(dot(dir, normalize(cross(sunD, vec3(0., 1., 0.)))), dot(dir, normalize(cross(cross(sunD, vec3(0., 1., 0.)), sunD))));
    float n = 96., rx = abs(fract(ra / 6.2832 * n) - .5), ri = floor(ra / 6.2832 * n);
    float len = .35 + .75 * hash1(ri + 3.), wr = .34 * smoothstep(len, .15, sa) ;
    float ray = barAA(rx * sa * 6.2832 / n / px, wr * sa * 6.2832 / n / px) * step(.075, sa) * (1. - cl * .8);
    k = mix(k, 0., smoothstep(.62, .2, sa) * (1. - cl));
    k = max(k, ray);
    if (!inv) k = max(k, barAA(abs(sa - .070) / px, 1.1 * uScreen.w));
    if (sa < .068) k = inv ? 1. : 0.;
    vec3 base = mix(uPaper.rgb, uPaper.rgb * uTone.rgb, uTone.w * .7 * smoothstep(.45, .5, D) * (inv ? 0. : 1.));
    vec3 c = mix(base, uInk.rgb, k * (inv ? .75 : .62));
    return mix(uFog.rgb, c, smoothstep(-.02, .20, el) * .9);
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
                ivec2 h = AT(o * 7.5 * ls); vec4 ih = texelFetch(uNid, h, 0);
                if (ih.a > 0. && ih.a < .999 && ih.a != idA.a) { float zh = linZ(texelFetch(uDepth, h, 0).r); halo += smoothstep(.25, .8, zA - zh) * smoothstep(22., 8., zh); }
            }
            #endif
        }
        thick = smoothstep(.3, 2.6, thick / float(NT) * 8.);
        halo = smoothstep(0., 3., halo);
    }
    // engravers leave the paper bare around a figure so that it stands free of the background
    col = mix(col, inv ? uPaper.rgb : mix(uPaper.rgb, uFog.rgb, .3), halo * .62);
    float fog = 1. - exp(-pow(min(zA, fgZ) / uInk.w, 1.6));
    vec3 lc = mix(inv ? uInk.rgb : uInk.rgb * .8, uFog.rgb, fog * .8);
    col = mix(col, lc, max(thin * .92, thick));
    oCol = vec4(col, 1.);
}
