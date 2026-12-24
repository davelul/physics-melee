// World shader. DYN = bodies, weapons, props, organs. Without DYN = the static arena with the blood map.
in vec3 vW, vWN, vL, vLN;
in float vShade;
flat in int vSurf;
layout(location = 0) out vec4 oCol;   // engraved colour
layout(location = 1) out vec4 oId;    // octahedral normal, line id, object id (0 = scenery, 1 = never outlined)
uniform sampler2DShadow uShadow;
#ifdef DYN
uniform mat4 uModel;
uniform vec4 uObj;    // object id, line id, screen-door fade, bloody
uniform vec4 uBind;   // reference part centre, part index or -1
uniform vec4 uScale;  // body scale, cloth variant
uniform vec4 uMisc;   // seed, clip height, bow bend, flags
uniform vec4 uTint;   // rgb, w = strength
uniform int uNW, uNC;
uniform vec4 uW[32];  // 4 per wound: tip+kind, dir+depth, edge+halfLen, width+age+seed
uniform vec4 uC[6];   // cut planes
const int FL_ARMOR = 1, FL_WET = 2, FL_FROZEN = 4, FL_BURN = 8, FL_HERO = 16, FL_ORGAN = 32;
#else
uniform sampler2D uBloodMap;
#endif

float shadowAt(vec3 w, vec3 n) {
    vec4 s = uShadowMat * vec4(w + n * .025, 1.);
    vec3 c = s.xyz * .5 + .5;
    if (any(lessThan(c, vec3(0.))) || any(greaterThan(c, vec3(1.)))) return 1.;
    vec2 t = 1. / vec2(textureSize(uShadow, 0));
    c.z -= .0006;
#ifdef FAST
    return textureLod(uShadow, c, 0.);
#else
    const vec2 K[6] = vec2[6](vec2(.2, .1), vec2(-.6, .5), vec2(.1, -.8), vec2(.9, .4), vec2(-.8, -.5), vec2(.3, 1.));
    float a = 0.;
    for (int i = 0; i < 6; i++) a += textureLod(uShadow, vec3(c.xy + K[i] * t * 2.2, c.z), 0.);
    return a / 6.;
#endif
}

#ifdef DYN
vec3 toBind(vec3 p) { return uBind.xyz + p / uScale.xyz; }

// > 0 inside the opening (metres to the wall). h = depth below the skin.
float wedge(int k, vec3 p, float px, out float h) {
    vec4 A = uW[k * 4], B = uW[k * 4 + 1], C = uW[k * 4 + 2], D = uW[k * 4 + 3];
    vec3 r = p - A.xyz;
    h = dot(r, B.xyz) + B.w;
    if (h > B.w) return -1.;
    vec3 N = cross(B.xyz, C.xyz);
    float rag = .72 + .56 * nz(vec3(dot(r, C.xyz) * 260., h * 90., D.z));
    if (A.w < .5) {
        float e = dot(r, C.xyz) / C.w, q = 1. - e * e;
        if (q <= 0.) return -1.;
        float hh = 1. - max(h, 0.) / (B.w * sqrt(q));
        return max(D.x, px * 1.6) * rag * pow(q, .7) * hh - abs(dot(r, N));
    }
    vec3 a = r - B.xyz * dot(r, B.xyz);
    return max(D.x, px * 1.8) * rag * (1. - .75 * max(h, 0.) / B.w) - length(a);
}

// How much blood sits on the skin here: soaking around wounds and stumps, runs downwards, general grime.
float bloodMask(vec3 p, vec3 n) {
    float m = 0., n1 = nz(p * 85.) - .5, n2 = nz(p * 31. + 3.) - .5;
    for (int k = 0; k < uNW; k++) {
        vec4 A = uW[k * 4], B = uW[k * 4 + 1], C = uW[k * 4 + 2], D = uW[k * 4 + 3];
        if (A.w > 2.5) continue;
        bool crush = A.w > 1.5;
        vec3 S = crush ? A.xyz : A.xyz - B.xyz * B.w;
        if (dot(n, B.xyz) > .35) continue;
        vec3 r = p - S;
        float L = A.w < .5 ? C.w : D.x;
        if (crush) L = C.w * .3;
        float grow = 1. - exp(-D.y * .7);
        float de = length(r - C.xyz * clamp(dot(r, C.xyz), -L, L));
        float R = (.006 + .010 * grow + .022 * uObj.w * uObj.w) * (crush ? .8 : 1.);
        m = max(m, smoothstep(R, R * .55, de + n1 * .012 + n2 * .010));
        // runs: each lane starts at the lower lip of the wound, wanders, and ends in a bead
        vec3 T = normalize(cross(B.xyz, vec3(0., -1., 0.)) + vec3(1e-4, 0., 0.));
        float eT = dot(C.xyz, T), span = (A.w < .5 ? L * abs(eT) : 0.) + D.x + .003;
        float raw = dot(r, T), y0 = A.w < .5 && abs(eT) > .15 ? C.y * clamp(raw / eT, -L, L) : 0.;
        float al0 = y0 - r.y;
        if (al0 > -.004 && abs(raw) < span + .012) {
            float lane = raw + (nz(vec3(D.z, p.y * 26., 0.)) - .5) * .020 * smoothstep(0., .05, al0) + (nz(vec3(D.z + 5., p.y * 90., 0.)) - .5) * .003;
            float wd = .0125, li = floor(lane / wd), h = hash2(vec2(li, D.z)), c = (li + .3 + .4 * hash2(vec2(li, D.z + 3.))) * wd;
            if (h > .42 && abs(c) < span) {
                float hh = (h - .42) / .58, len = grow * (.02 + .30 * hh * hh * hh) * (.6 + min(B.w * 12., 1.2)), al = al0 / len;
                float hw = (.0009 + .0022 * hh) * (1. - .55 * al) + (.0012 + .001 * hh) * smoothstep(.80, .93, al) * sqrt(sat((1. - al) * 12.));
                if (al < 1.) m = max(m, smoothstep(hw + .0006, hw - .0004, abs(lane - c)));
            }
        }
    }
    for (int k = 0; k < uNC; k++) {
        float d = uC[k].w - dot(p, uC[k].xyz);
        float R = .012 + .055 * uObj.w;
        m = max(m, smoothstep(R, R * .7, d + n1 * .03 + n2 * .05));
    }
    float g = nz(p * 19. + uMisc.x) * .6 + nz(p * 61.) * .4;
    m = max(m, smoothstep(0., .05, uObj.w * .82 - g - .04));
    return m;
}

// Ink features of a face. q = metres from the head centre in the reference body.
float faceInk(vec3 q, float px, inout float D) {
    if (q.z < .01) return 0.;
    float ax = abs(q.x), k = 0., s = max(px, .0012);
    vec2 e = vec2(ax - .031, q.y - .022);
    float almond = abs(e.y) - .0105 * sqrt(max(0., 1. - e.x * e.x / (.019 * .019)));
    float brow = abs(q.y - .046 - .010 * (ax - .02) / .03 + 6. * (ax - .032) * (ax - .032));
    if (abs(e.x) < .0185) {
        k = max(k, smoothstep(s * 1.1, s * .4, abs(almond)) * step(-.004, e.y) );
        k = max(k, smoothstep(s, s * .3, abs(almond)) * .7);
        k = max(k, smoothstep(.0062, .0052, length(e + vec2(0., -.001))) * step(almond, 0.));
        if (almond < 0.) D *= .25;
    }
    D += .35 * smoothstep(.024, .008, length(e * vec2(1., 1.25)));            // socket
    if (ax > .010 && ax < .052) k = max(k, smoothstep(.0042, .0022, brow + .003 * nz(q * 500.)));
    float mouth = abs(q.y + .066 + .012 * cos(q.x * 60.) * .15 + 3. * q.x * q.x * sign(hash1(uMisc.x) - .6));
    if (ax < .027) k = max(k, smoothstep(s * 1.6, s * .5, mouth));
    if (ax < .015) D += .3 * smoothstep(.012, .004, abs(q.y + .080));         // under the lip
    float fold = abs(ax - .022 - .35 * (-.025 - q.y)) + step(-.02, q.y) + step(q.y, -.062);
    k = max(k, smoothstep(s, s * .4, fold) * .8);
    if (ax < .013) k = max(k, smoothstep(s * 1.4, s * .5, abs(q.y + .031 - ax * .35)) * step(.004, ax));
    float crow = abs(q.y - .066 - .003 * sin(ax * 90.)) ;
    if (ax < .035) k = max(k, smoothstep(s * .8, s * .2, min(crow, abs(q.y - .078))) * .55);
    return k;
}
#endif

void main() {
    vec3 n = normalize(vWN), ln = normalize(vLN);
    vec3 toEye = uCam.xyz - vW;
    float dist = length(toEye);
    vec3 v = toEye / dist;
    if (dot(n, v) < 0. && !gl_FrontFacing) { n = -n; ln = -ln; }
    float z = dot(-toEye, uFwd.xyz), px = z * uScreen.z, ls = uScreen.w;
    int surf = vSurf;
    vec3 paper = uPaper.rgb, ink = uInk.rgb;
    float objId = 0., lineId = float(surf) * 9. + 3.;
    float sp = 5.4 * ls;
    bool inv = uPaper.w > .5;

#ifdef DYN
    int fl = int(uMisc.w + .5);
    vec3 p = vL;
    if (uObj.z > .01) {   // screen-door in the shape of engraved lines
        float ln2 = fract((gl_FragCoord.x * .5 + gl_FragCoord.y) / (6. * max(ls, .6)));
        if (ln2 < uObj.z) discard;
    }
    if (p.y > uMisc.y + .03 * nz(p * 90.) - .06 * p.x) discard;   // snapped blade
    objId = uObj.x;
    lineId = uObj.y + (surf == 9 ? 0. : float(surf) * 9.);
    int part = int(uBind.w + .5) ;
    bool body = uBind.w > -.5;
    mat3 M = mat3(uModel);
    float ms = 1. / dot(M[0], M[0]);
    vec3 lv = normalize((v * M) * ms);
    vec3 hp = body ? uBind.xyz * uScale.xyz + p : p;
    vec3 bp = body ? toBind(p) : p;
    sp = 4.6 * ls;
#else
    vec3 p = vW, lv = v, hp = vW;
#endif

    float shadow = shadowAt(vW, n);
    float ndl = dot(n, uSun.xyz);
    float ao = clamp(vShade, 0., 1.6);

#ifdef DYN
    float gloss = 0.;
    // ---- inside a wound? march from the skin into the wedge until the ray meets its wall
    int hit = -1; float hh = 0.; vec3 hq = p;
    if (surf != 1 && surf != 8) for (int k = 0; k < uNW; k++) {
        if (uW[k * 4].w > 1.5) continue;
        float h, w = wedge(k, p, px, h);
        if (w < 0. || dot(ln, uW[k * 4 + 1].xyz) > .3) continue;
        vec3 q = p; float t = 0., lim = uW[k * 4 + 1].w * 3.;
        for (int s = 0; s < 22; s++) {
            float dt = max(w * .8, lim * .012);
            q -= lv * dt; t += dt;
            w = wedge(k, q, px, h);
            if (w < 0. || t > lim) break;
        }
        hit = k; hh = sat(h / uW[k * 4 + 1].w); hq = q; break;
    }
    if (hit >= 0) {
        vec4 A = uW[hit * 4], B = uW[hit * 4 + 1], C = uW[hit * 4 + 2];
        vec3 N = cross(B.xyz, C.xyz);
        vec3 wn = normalize(mix(N * -sign(dot(hq - A.xyz, N)) - B.xyz * .5, -B.xyz, step(.96, hh)));
        vec3 wW = normalize(M * wn);
        vec3 c = (fl & FL_ARMOR) != 0 ? vec3(.16, .02, .02) : anat_color(toBind(hq), part, gloss);
        float li = sat(dot(wW, uSun.xyz) * .5 + .5) * mix(1., .35, hh * hh) * (.55 + .45 * shadow);
        c = mix(c, uBlood.rgb, .25 + .45 * smoothstep(.5, 1., hh));
        c = wetShade(c, wW, v, li, .8, hq);
        c = mix(c, ink * .6, strokes(hq, B.xyz, wn, lv, px, .15 + .5 * hh, sp * .8) * .8);
        oCol = vec4(c, 1.);
        oId = vec4(octEnc(wW), 250. / 255., uObj.z > .01 ? 1. : objId / 255.);
        return;
    }
    if (surf == 1) {   // ---- fresh cross-section
        vec3 c = anat_color(bp, part, gloss);
        float e = 1.5 * px;
        float lit = sat(ndl * .45 + .55) * (.6 + .4 * shadow);
        vec3 bn = normalize(n + (vec3(nz(p * 240.), nz(p * 240. + 9.), nz(p * 240. + 17.)) - .5) * .35 * gloss);
        c = mix(c, uBlood.rgb * .8, smoothstep(.62, .7, nz(p * 70. + uMisc.x) + uObj.w * .12) * .75);
        c = wetShade(c, bn, v, lit, gloss, p);
        c = mix(c, vec3(.13, .01, .02), strokes(hp, normalize(vec3(.7, .5, .6)), ln, lv, px, .10 + .42 * (1. - lit), sp) * .8);
        oCol = vec4(c, 1.);
        oId = vec4(octEnc(n), lineId / 255., uObj.z > .01 ? 1. : objId / 255.);
        return;
    }
#endif

    // ---- tone: D = darkness wanted from the lines
    float light = sat(ndl * .72 + .28) * mix(1., .30, (1. - shadow) * uSun.w);
#ifdef DYN
    light = sat(ndl * .62 + .40) * mix(1., .42, (1. - shadow) * uSun.w);
#endif
    float D = 1. - light, alb = 0., extra = 0.;
    vec3 base = paper, U1, U2, U3;
    float baseMul = 1.;

#ifdef DYN
    if (body) {
        // planes tilted toward the front so that the rings bend round the form
        bool limb = part >= 4;
        U1 = normalize(limb ? vec3(.10, 1., .55) : vec3(.05, 1., .75));
        U2 = normalize(vec3(.85, .75, .35)); U3 = normalize(vec3(-.9, .6, .3));
    } else { U1 = normalize(vec3(.35, 1., .5)); U2 = normalize(vec3(.9, .5, -.4)); U3 = normalize(vec3(-.6, .4, .8)); }
#else
    vec3 an = abs(n);
    if (n.y > .55 || n.y < -.55) { U1 = vec3(.28, 0., .96); U2 = vec3(.90, 0., -.44); U3 = vec3(.66, 0., .75); }
    else { U1 = normalize(vec3(.10, 1., .06)); U2 = normalize(vec3(.62, .62, .62)); U3 = normalize(vec3(-.62, .7, -.5)); }
#endif

    if (surf == 4 || surf == 8 || surf == 12) {   // ---- polished metal: bright sky, dark horizon, grey ground
        vec3 r = reflect(-v, n);
        float t = r.y + (nz(hp * 14.) - .5) * .22;
        float m = mix(.42, .92, smoothstep(-.35, -.02, t)); m = mix(m, .05, smoothstep(.10, .30, t)); m = mix(m, .46, smoothstep(.55, .95, t));
        float spec = pow(sat(dot(r, uSun.xyz)), 24.);
        D = mix(m, D, .30) + .12 * (1. - shadow);
        D *= 1. - smoothstep(.35, .6, spec);
        if (surf == 8) D = .25 + .3 * nz(hp * 300.);
        if (surf == 12) { base = mix(paper, vec3(.86, .62, .20), .85); base = mix(base, vec3(1., .93, .66), smoothstep(.3, .55, spec + .35 * smoothstep(.1, .3, t))); D *= .8; }
        sp *= .86;
    } else if (surf == 7) {                       // ---- mail: rows of little rings
        vec2 g = vec2(atan(hp.x, hp.z + 1e-4) * .11, hp.y);
#ifdef DYN
        if (body && part >= 4) g.x = atan(p.x, p.z + 1e-4) * .055;
#endif
        float cell = .0105; g /= cell; float row = floor(g.y); g.x += mod(row, 2.) * .5;
        vec2 f = fract(g) - .5; float rr = length(f * vec2(1., 1.15) - vec2(0., .1));
        float ring = barAA(abs(rr - .40) * cell / px, .085 * cell / px + .35), lod = smoothstep(3., 6., cell / px);
        extra = ring * lod; D = D * .8 + .22 + .2 * (1. - lod);
    } else if (surf == 5) {                       // ---- wood: grain follows the long axis, with knots
#ifdef DYN
        vec3 w = hp; 
#else
        vec3 w = an.y > .6 ? vW.xzy : vW;
#endif
        float warp = nz(w * vec3(9., 1.6, 9.)) * .10 + nz(w * vec3(30., 5., 30.)) * .012;
        float gx = dot(w, vec3(.7, 0., .7)) + warp;
        extra = strokes(vec3(gx, 0., 0.), vec3(1., 0., 0.), vec3(0., 0., 1.), vec3(0., 0., 1.), px, .26 + .4 * nz(w * vec3(40., 3., 40.) + 5.) * .6, sp * 1.25) * .9;
        D = D * .85 + .10;
    } else if (surf == 2) {                       // ---- cloth
#ifdef DYN
        float fold = nz(hp * vec3(26., 5., 26.) + uMisc.x) + .5 * nz(hp * vec3(60., 9., 60.)) - .75;
        D += fold * .42;
        int var = int(uScale.w + .5);
        float az = atan(bp.x, bp.z);
        if (var == 1) alb = .38; else if (var == 2) alb = .30 * step(.5, fract(az * 3.2)); else if (var == 3) alb = .55; else if (var == 4) alb = .34 * step(.5, fract(bp.y * 9.)); else if (var >= 5) alb = .32 * abs(step(.5, fract(bp.y * 8.)) - step(.5, fract(az * 2.6)));
#else
        D += (nz(vW * vec3(5., 1.2, 5.)) - .5) * .5; alb = .2;
#endif
    } else if (surf == 3) { alb = .34; D += .18 * smoothstep(.55, .75, nz(hp * 60.)); sp *= .95; }   // leather
    else if (surf == 6) { base = mix(paper, vec3(.97, .93, .82), .7); D = D * .8; }                  // bone
    else if (surf == 10) {                        // ---- hair: strands
        float az = atan(hp.x, hp.z + .02) * .1 + (nz(hp * vec3(16., 9., 16.)) - .5) * .035;
        extra = strokes(vec3(az, 0., 0.), vec3(1., 0., 0.), vec3(0., 0., 1.), vec3(0., 0., 1.), px, .50 + .35 * D + .3 * (nz(hp * 40.) - .5), sp * .9);
        D = D * .5;
    } else if (surf == 11) {                      // ---- stone
#ifndef DYN
        float mott = nz(vW * 1.7) * .6 + nz(vW * 6.3) * .4;
        D += (mott - .5) * .30;
        float cr = abs(nz(vW * 2.3 + 11.) + .35 * nz(vW * 9.) - .68), pick = nz(vW * .55 + 5.);
        extra = smoothstep(.016, .004, cr) * smoothstep(.60, .72, pick) * smoothstep(16., 7., dist) * .8;
        // a few pits and ticks of the burin on bare stone
        float tick = nz(vW * vec3(34., 34., 34.)); extra = max(extra, smoothstep(.80, .86, tick) * smoothstep(9., 4., dist) * .7);
#endif
        D = D * .9 + .02;
    } else if (surf == 13) { base = mix(vec3(1., .80, .38), vec3(1., .96, .8), .5 + .5 * sin(uCam.w * 9. + hp.x * 30.) * nz(hp * 30. + uCam.w * 2.)); D = 0.; ao = 1.; }

    float nv = sat(dot(n, v));
    D = 1. - (1. - sat(D)) * (1. - alb);
    D += (1. - min(ao, 1.)) * .75; D -= max(ao - 1., 0.) * .35;

#ifdef DYN
    D += .30 * pow(1. - nv, 2.5);
    D = D * .96 - .05;
    float blood = bloodMask(p, ln);
    if ((fl & FL_WET) != 0) blood = 0.;
    for (int k = 0; k < uNW; k++) {
        vec4 A = uW[k * 4], B = uW[k * 4 + 1], C = uW[k * 4 + 2];
        if (A.w < 1.5) {
            if ((fl & FL_ARMOR) != 0 || surf == 4 || surf == 7) {       // the blade skidded: bright scratches
                vec3 r = p - (A.xyz - B.xyz * B.w); float e = dot(r, C.xyz) / (C.w * 1.7), x = dot(r, cross(B.xyz, C.xyz)) + .006 * sin(e * 7. + float(k));
                if (abs(e) < 1. && length(r) < C.w * 2. + .02) { float s = smoothstep(px * 1.3, 0., abs(x)); D = mix(D, 0., s); extra = max(extra * (1. - s), smoothstep(px, 0., abs(abs(x) - px * 2.)) * .8); }
            }
            continue;
        }
        float r = length(p - A.xyz) / C.w, jag = (nz(p * 70.) - .5) * .5;
        if (A.w < 2.5) {
            float br = smoothstep(1.15, .35, r + jag);
            base = mix(base, (surf == 0 || surf == 9) ? vec3(.46, .27, .34) : base * .8, br * .75); D += br * .28;
            vec3 q = p - A.xyz; float a = atan(dot(q, cross(B.xyz, C.xyz)), dot(q, C.xyz));
            float split = abs(sin(a * 2.5 + nz(vec3(r * 3., uW[k * 4 + 3].z, 0.)) * 3.)) * r;
            float c = smoothstep(.13, .05, split + r * .10) * smoothstep(.85, .3, r) * step(dot(ln, B.xyz), .3);
            blood = max(blood, c);
        } else {
            float ch = smoothstep(1.1, .55, r + jag);
            D = mix(D, .97, ch); base = mix(base, paper * .55, ch);
            float cr = abs(nz(p * 95.) - .5); base = mix(base, vec3(.93, .33, .08), ch * smoothstep(.03, .0, cr) * exp(-uW[k * 4 + 3].y * .35));
        }
    }
    if (body && part == 3 && (surf == 9 || surf == 0) && (fl & FL_ARMOR) == 0) extra = max(extra, faceInk(bp - vec3(0., 1.65, .01), px / uScale.y, D));
    if ((fl & FL_FROZEN) != 0) { base = mix(base, vec3(.80, .90, .96), .65); extra = max(extra * .5, smoothstep(.03, .0, abs(nz(hp * 24.) - .5))); D *= .6; }
    if (uTint.w > 0.) base = mix(base, uTint.rgb, uTint.w);
#else
    float blood = 0., rim = 0., thick = 0.;
    vec4 bm = vec4(0.);
    if (n.y > .5) {
        vec2 buv = vW.xz / (2. * uArena.x) + .5;
        bm = textureLod(uBloodMap, buv, 0.);
        float th = bm.a + (nz(vW * 60.) - .5) * .16;
        blood = smoothstep(.40, .46, th); thick = smoothstep(.5, .95, th);
        rim = smoothstep(.30, .40, th) * (1. - smoothstep(.46, .56, th));
        // reflections need the slope of the puddle surface
        float e = 1. / float(textureSize(uBloodMap, 0).x) * 1.5;
        if (blood > 0.) {
            float hx = textureLod(uBloodMap, buv + vec2(e, 0.), 0.).a - bm.a, hz = textureLod(uBloodMap, buv + vec2(0., e), 0.).a - bm.a;
            n = normalize(n + vec3(-hx, 0., -hz) * 2.2 * (1. - thick) );
        }
    }
    D = min(D, .93);
#endif

    // ---- lay the ink
    float fog = 1. - exp(-pow(z / uInk.w, 1.6));
#ifdef DYN
    fog *= .55;
#endif
    D *= 1. - .75 * fog;
    D = sat(D);
    float want = inv ? 1. - D : D;
#ifdef DYN
    if (inv) want = want * .92 - .04;
#else
    if (inv) want = min(want * .62 - .06, .52);      // scenery stays dark so that the lit figures carry the picture
#endif
    float k = engrave(hp, U1, U2, U3, ln, lv, px, want, sp * (1. + .25 * fog));
    float block = smoothstep(.34, .42, D + (nz(hp * 7.) - .5) * .10);        // the second woodblock
    if (inv) { extra *= 1.; k = max(k * (1. - extra), 0.); base = mix(base, base * .0 + uTone.rgb, uTone.w * (1. - block)); }
    else { k = max(k, extra); base = mix(base, base * uTone.rgb, uTone.w * block); base = mix(base, base * uTone.rgb, .35 * uTone.w * smoothstep(.62, .70, D)); }
#ifdef DYN
    if (!inv) base = mix(base, vec3(1., .985, .94), .55 * smoothstep(.22, .10, D) * float(surf != 12));  // carved highlights lift the figures
#endif
    vec3 lineCol = ink;
    vec3 c = mix(base, lineCol, k);
#ifdef DYN
    if ((fl & FL_WET) != 0) {     // organs
        float lit = sat(ndl * .5 + .5) * (.55 + .45 * shadow);
        vec3 bn = normalize(n + (vec3(nz(p * 130.), nz(p * 130. + 9.), nz(p * 130. + 17.)) - .5) * .25);
        vec3 oc = uTint.rgb * (.85 + .3 * nz(p * 60.));
        oc = mix(oc, uBlood.rgb * .75, smoothstep(.55, .65, nz(p * 26. + uMisc.x) * .7 + uObj.w * .35));
        c = wetShade(oc, bn, v, lit * min(ao, 1.), 1., p);
        c = mix(c, vec3(.12, .01, .02), strokes(hp, U1, ln, lv, px, smoothstep(.35, .95, 1. - lit + .25 * (1. - nv)) * .6, sp) * .85);
    } else if (blood > .01) {
        float lit = sat(ndl * .5 + .5) * (.55 + .45 * shadow);
        float edge = smoothstep(.05, .35, blood) * (1. - smoothstep(.5, .95, blood));
        vec3 bc = wetShade(uBlood.rgb, n, v, lit, .55, p);
        bc = mix(bc, uBlood.rgb * .16, max(k * .75, edge * .7));
        c = mix(c, bc, smoothstep(.12, .3, blood));
    }
#else
    if (blood > .01 || rim > .01) {
        vec3 bcol = bm.rgb * (inv ? 1.25 : 1.);
        float fresh = smoothstep(.30, .62, bcol.r);
        float lit = sat(ndl * .5 + .5) * (.5 + .5 * shadow);
        vec3 bc = bcol * (.5 + .55 * lit) * mix(1.12, .82, thick);
        vec3 r = reflect(-v, n);
        // the puddle mirrors the sky as a few carved highlights
        float hl = smoothstep(.62, .70, nz(vec3(vW.x * 5., 1., vW.z * 16.)) + .25 * pow(sat(dot(r, uSun.xyz)), 12.)) * smoothstep(.05, .5, thick);
        bc = mix(bc, vec3(1., .90, .84), hl * fresh * .7 * smoothstep(18., 6., dist));
        bc = mix(bc, bcol * .22, strokes(vW, U1, vec3(0., 1., 0.), v, px, .12 + .5 * D, sp) * .85);
        c = mix(c, bc, blood);
        c = mix(c, inv ? bcol * .35 : ink, rim * (inv ? .8 : .75));
    }
#endif
    c = mix(c, uFog.rgb, fog * (surf == 13 ? .2 : 1.));
    oCol = vec4(c, 1.);
#ifdef DYN
    oId = vec4(octEnc(n), lineId / 255., uObj.z > .01 ? 1. : objId / 255.);
#else
    oId = vec4(octEnc(normalize(vWN)), lineId / 255., 0.);
#endif
}
