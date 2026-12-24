// Bakes the tileable paper texture once.
in vec2 vUv;
out vec4 oCol;
float h2(vec2 p) { vec3 q = fract(p.xyx * .1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float vn(vec2 p, float per) {
    vec2 i = floor(p), f = fract(p); f = f * f * (3. - 2. * f);
    #define H(o) h2(mod(i + o, per) + per * .37)
    return mix(mix(H(vec2(0., 0.)), H(vec2(1., 0.)), f.x), mix(H(vec2(0., 1.)), H(vec2(1., 1.)), f.x), f.y);
}
float fb(vec2 u, float per) { float a = 0., w = .5; for (int i = 0; i < 5; i++) { a += w * vn(u * per, per); per *= 2.; w *= .5; } return a / .97; }
void main() {
    vec2 u = vUv;
    float grain = fb(u, 64.) * .6 + vn(u * 512., 512.) * .4;
    // fibres: short curved hairs scattered in cells
    float fib = 0.;
    for (int l = 0; l < 3; l++) {
        float N = 14. + float(l) * 9.; vec2 g = u * N, c = floor(g);
        for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) {
            vec2 cc = mod(c + vec2(x, y), N); float r = h2(cc + float(l) * 17.);
            if (r > .55) continue;
            vec2 o = c + vec2(x, y) + vec2(h2(cc + 3.), h2(cc + 7.)); float a = h2(cc + 11.) * 6.283;
            vec2 d = g - o; d = mat2(cos(a), -sin(a), sin(a), cos(a)) * d;
            d.y += (h2(cc + 23.) - .5) * 1.6 * d.x * d.x;
            fib = max(fib, smoothstep(.022, .006, abs(d.y)) * smoothstep(.55, .35, abs(d.x)) * (.4 + r));
        }
    }
    float laid = .5 + .5 * sin(u.y * 6.2832 * 150.);
    grain = mix(grain, laid, .10);
    float st = smoothstep(.52, .72, fb(u + .3, 4.)); 
    float ring = smoothstep(.03, .0, abs(fb(u + .61, 3.) - .60)) * .5;
    float fox = smoothstep(.80, .88, vn(u * 46., 46.)) * vn(u * 9., 9.);
    oCol = vec4(grain, fib, clamp(st * .6 + ring * .5 + fox * .5, 0., 1.), fb(u + .8, 7.));
}
