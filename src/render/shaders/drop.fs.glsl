in vec2 vQ; in vec4 vC; flat in float vSeed; flat in float vPx; flat in float vLen; in vec3 vP;
out vec4 oCol;
void main() {
    vec2 q = vQ; float t = q.y / vLen;                      // -1 tail .. 1 head
    float wob = (nz(vec3(q * 1.3 + vSeed * 40., vSeed * 9.)) - .5) * .7;
    float w = sqrt(max(0., 1. - t * t)) * mix(1., .55 + .45 * t, min(vLen - 1., 1.)) * (1. + wob);
    float d = (abs(q.x) - w) * .85;
    if (vLen < 1.3) d = length(q) - 1. - wob * .6;
    float a = clamp(.5 - d / max(vPx, .02), 0., 1.);
    if (a <= .01) discard;
    float edge = smoothstep(-max(.30, vPx * 1.4), -max(.10, vPx * .4), d);
    vec3 c = vC.rgb * (1.05 - .35 * smoothstep(-.2, 1., q.x));
    c = mix(c, vec3(1., .92, .86), smoothstep(.30, .18, length((q - vec2(-.35, vLen * .3)) * vec2(1., .7))) * step(vPx, .5));
    vec3 ek = uPaper.w > .5 ? vC.rgb * .35 : mix(uInk.rgb, vC.rgb * .3, .4);
    c = mix(c, ek, edge * smoothstep(.9, .35, vPx));
    oCol = vec4(c, a * vC.a);
}
