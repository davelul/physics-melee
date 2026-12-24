// Speed strokes: a fan of tapering burin lines that follow the arc, closest together near the tip.
in vec4 vT; flat in float vSd; in vec3 vP;
out vec4 oCol;
void main() {
    float age = vT.x, s = vT.y;
    float x = pow(s, 1.7) * 9., i = floor(x), f = abs(fract(x) - .5);
    float h = hash1(i * 7.1 + vSd), life = mix(.35, 1., h * .6 + .4 * s);
    float a = age / life;
    if (a > 1.) discard;
    float w = (1. - a) * mix(.10, .36, s) * (.6 + .8 * nz(vec3(i * 3. + vSd, age * 9., 1.)));
    w *= smoothstep(0., .06, age + .03);
    float aa = fwidth(x) + 1e-4;
    float k = smoothstep(aa * .7, -aa * .7, f - w);
    // the edge itself: one bold brush stroke
    float e = smoothstep(.93 - .10 * (1. - age) - aa * .1, .97 - .07 * (1. - age), s) * smoothstep(1., .5, age + .35 * nz(vec3(s * 30., age * 12., vSd)));
    k = max(k, e);
    bool inv = uPaper.w > .5;
    float bl = vT.w * step(.35 + .5 * h, .3 + vT.w);
    vec3 c = mix(uInk.rgb, uBlood.rgb, bl);
    oCol = vec4(c, k * vT.z);
}
