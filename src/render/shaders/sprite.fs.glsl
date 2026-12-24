in vec2 vQ; flat in vec4 vPar; flat in float vPx; in vec3 vP;
out vec4 oCol;
// vPar: type, t, seed, extra
float seg(vec2 p, vec2 a, vec2 b) { vec2 d = b - a; return length(p - a - d * clamp(dot(p - a, d) / dot(d, d), 0., 1.)); }
float box(vec2 p, vec2 h) { vec2 d = abs(p) - h; return length(max(d, 0.)) + min(max(d.x, d.y), 0.); }
float heart(vec2 p) {
    p.x = abs(p.x); p.y += .45;
    if (p.x + p.y > 1.) return length(p - vec2(.25, .75)) - .35355;
    vec2 a = p - vec2(0., 1.), b = p - .5 * max(p.x + p.y, 0.);
    return sqrt(min(dot(a, a), dot(b, b))) * sign(p.x - p.y);
}
float icon(int k, vec2 p) {     // ItemKind
    if (k == 0) return min(min(box(p - vec2(0., .22), vec2(.075, .62)), box(p + vec2(0., .42), vec2(.30, .05))), box(p + vec2(0., .62), vec2(.05, .20)));
    if (k == 1) { float w = .50 * sqrt(sat(1. - pow(max(-p.y + .1, 0.) / .85, 2.2))); return max(max(abs(p.x) - w, p.y - .55 + .12 * abs(p.x)), -p.y - .75); }
    if (k == 2) { float d = length(vec2(abs(p.x), p.y) - vec2(0., -.38)) - .72, e = length(vec2(p.x, p.y) - vec2(0., .38)) - .72; return max(max(d, e), -(length(p) - .15)); }
    if (k == 3) return heart(p * 1.05) / 1.05;
    if (k == 4) { float d = 9.; for (int i = -1; i <= 1; i++) { vec2 q = p - vec2(float(i) * .26, 0.); d = min(d, box(q, vec2(.022, .6))); d = min(d, max(abs(q.x) * 1.8 + q.y - .82, .56 - q.y)); d = min(d, box(q + vec2(0., .52), vec2(.075, .13))); } return d; }
    if (k == 5) { float d = length((p - vec2(-.18, -.2)) * vec2(1., 1.25)) - .36; d = min(d, length((p - vec2(.24, -.12)) * vec2(1., 1.25)) - .34); return min(d, length((p - vec2(0., .22)) * vec2(1., 1.25)) - .34); }
    if (k == 6) return min(box(p + vec2(0., .2), vec2(.075, .55)), box(p - vec2(0., .45), vec2(.34, .18)));
    float d = box(p + vec2(0., .25), vec2(.26, .34)) - .06;            // a hand
    for (int i = 0; i < 4; i++) d = min(d, seg(p, vec2(-.21 + .14 * float(i), .1), vec2(-.25 + .165 * float(i), .56 - .06 * abs(float(i) - 1.5))) - .062);
    return min(d, seg(p, vec2(.26, -.25), vec2(.5, .12)) - .07);
}
void main() {
    vec2 q = vQ; int ty = int(vPar.x + .5); float t = vPar.y, sd = vPar.z, ex = vPar.w;
    bool inv = uPaper.w > .5;
    float r = length(q), a = atan(q.x, q.y), px = vPx;
    vec3 ink = uInk.rgb, paper = inv ? uTone.rgb * .3 : mix(uPaper.rgb, vec3(1.), .55), c = ink; float al = 0.;
    vec3 gold = vec3(.88, .64, .20);
    if (ty == 0) {                 // steel on steel: a carved white star with black rays
        float n = 17., k = floor(a / 6.2832 * n + sd * 9.), f = abs(fract(a / 6.2832 * n + sd * 9.) - .5) * 2.;
        float len = (.35 + .65 * hash1(k + sd * 77.)) * (.35 + .65 * smoothstep(0., .35, t));
        float w = (1. - r / len) * (1. - t) * .85, inner = t * t * 1.1;
        float ray = r < len && r > inner ? barAA(f * r * 3.1416 / n / px, w * r * 3.1416 / n / px + .4 * step(.0, w)) : 0.;
        float L2 = (.30 + .30 * hash1(k * 3. + sd)) * (1. - t);
        float star = smoothstep(px * 1.5, 0., r - L2 * mix(1., .32, f));
        c = mix(inv ? vec3(1., .8, .45) : ink, inv ? vec3(1., .97, .85) : vec3(1., .99, .95), star); al = max(ray, star);
        float rim = smoothstep(px * 1.8, 0., abs(r - L2 * mix(1., .32, f))) * star; if (!inv) c = mix(c, ink, rim * .8);
    } else if (ty == 1) {          // nimbus behind loot
        float n = 40., spin = uCam.w * .12, k = floor((a + spin) / 6.2832 * n), f = abs(fract((a + spin) / 6.2832 * n) - .5) * 2.;
        float len = mix(.74, .98, mod(k, 2.)) + .03 * sin(uCam.w * 3. + k);
        float ray = r > .54 && r < len ? barAA(f * r * 3.1416 / n / px, (mix(.50, .06, (r - .54) / (len - .54))) * r * 3.1416 / n / px) : 0.;
        float disc = smoothstep(px, -px, r - .50), rg = barAA(abs(r - .50) / px, 1.1) + barAA(abs(r - .455) / px, .45);
        c = mix(gold, ink, .0); al = ray;
        if (disc > 0.) { c = mix(c, inv ? uPaper.rgb : paper, disc); al = max(al, disc * .92); }
        c = mix(c, ink, sat(rg)); al = max(al, sat(rg));
        if (ex > -.5) {
            float d = icon(int(ex + .5), q / .40) * .40;
            vec3 f = ex > 2.5 && ex < 3.5 ? uBlood.rgb : ex > 4.5 && ex < 5.5 ? gold : (inv ? ink * .8 : paper * .82);
            float h = barAA((abs(fract((q.x + q.y) * 16.) - .5) / 16.) / px, .012 / px * smoothstep(-.1, .25, q.x - q.y * .4));
            f = mix(f, inv ? uPaper.rgb : ink, h * .8);
            c = mix(c, f, smoothstep(px, 0., d)); c = mix(c, ink, barAA(abs(d) / px, 1.2));
        }
    } else if (ty == 2) {          // engraved fire
        float y = q.y * .5 + .5, sway = (nz(vec3(q.x * 1.2 + sd, y * 2.6 - uCam.w * 2.6, sd * 9. + uCam.w * .4)) - .5) * (.25 + 1.1 * y);
        float w = .62 * pow(sat(1. - y), .55) * smoothstep(-.06, .22, y), x = q.x + sway;
        float lick = nz(vec3(q.x * 4. + sd * 5., y * 3.2 - uCam.w * 3.4, sd)) * .55;
        float d = abs(x) - w * (.55 + lick);
        float body = smoothstep(px, -px, d);
        if (body <= .01) discard;
        float lines = abs(fract((d * 5.5 + nz(vec3(q * 3., uCam.w)) * .35)) - .5);
        float k = barAA(lines / 5.5 / px, .020 / px * smoothstep(-.02, -.30, d) * 0. + .012 / px + .2);
        c = mix(vec3(.90, .34, .07), vec3(1., .82, .36), smoothstep(-.02, -.20, d)); c = mix(c, vec3(1., .97, .82), smoothstep(-.18, -.34, d));
        c = mix(c, inv ? vec3(.35, .05, .0) : ink, max(k * .75, smoothstep(-px * 2.6, -px * .6, d) * .9));
        al = body * ex;
    } else if (ty == 3) {          // the cut itself: one white stroke edged with ink
        float w = pow(sat(1. - q.y * q.y), .7) * (1. - t) * .055, d = abs(q.x + .02 * sin(q.y * 3. + sd)) - w;
        float grow = smoothstep(-1.1 + t * 7., -1. + t * 7., q.y); 
        al = smoothstep(px, 0., d - px * 1.5) * (1. - grow * step(t, .28));
        c = mix(inv ? uBlood.rgb : ink, vec3(1., .98, .94), smoothstep(px * .5, -px * .5, d));
    } else if (ty == 4) {          // explosion: rolling engraved smoke
        float R = mix(.35, .95, sqrt(t)), n1 = nz(vec3(q * 3.5, sd * 9. + t * 1.5)) - .5, n2 = nz(vec3(q * 8., sd * 9. + t * 2.)) - .5;
        float d = r - R * (.72 + n1 * .8 + n2 * .3);
        if (d > px) discard;
        float ln = abs(fract(d * 9.) - .5), shade = sat(.5 + (q.y + q.x) * .5 + n1);
        float k = barAA(ln / 9. / px, mix(.045, .008, shade) / px);
        c = mix(inv ? uTone.rgb : paper, vec3(1., .72, .25), smoothstep(.35, .0, t) * smoothstep(0., -.4, d));
        c = mix(c, ink, max(k, smoothstep(-px * 2.5, -px, d))); al = smoothstep(px, 0., d) * smoothstep(1., .75, t + n2 * .3);
    } else if (ty == 5) {          // spark line
        float y = q.y * .5 + .5, d = abs(q.x) - (1. - y) * y * 3. * (1. - t);
        al = smoothstep(px, -px, d); c = inv ? vec3(1., .85, .5) : mix(ink, vec3(.95, .62, .18), step(.5, hash1(sd)));
    } else if (ty == 7) {          // blunt impact: short thick black wedges
        float n = 11., k = floor(a / 6.2832 * n + sd * 5.), f = abs(fract(a / 6.2832 * n + sd * 5.) - .5) * 2.;
        float r0 = .18 + .5 * sqrt(t), r1 = r0 + (.18 + .3 * hash1(k + sd * 31.)) * (1. - t * .6), u = (r - r0) / (r1 - r0);
        if (u > 0. && u < 1.) al = barAA(f * r * 3.1416 / n / px, u * (1. - t) * .75 * r * 3.1416 / n / px);
        c = ex > .5 ? uBlood.rgb : ink;
    } else if (ty == 8) {          // dust puff
        float n1 = nz(vec3(q * 2.6, sd * 9. + t)) - .5, d = r - mix(.4, .92, sqrt(t)) * (.8 + n1 * .9);
        float ln = abs(fract(d * 7.) - .5);
        al = smoothstep(px, 0., d) * max(barAA(ln / 7. / px, .5 * (1. - t) + .1), smoothstep(-px * 2., -px * .5, d) * (1. - t)); c = ink;
    }
    if (al <= .01) discard;
    oCol = vec4(c, sat(al));
}
