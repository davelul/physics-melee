// Half resolution occlusion. r = occlusion, g = depth for the upsample.
in vec2 vUv;
out vec4 oAo;
uniform sampler2D uDepth, uNid;
void main() {
    float d = textureLod(uDepth, vUv, 0.).r;
    if (d >= 1.) { oAo = vec4(0.); return; }
    float z = linZ(d);
    vec3 n = octDec(textureLod(uNid, vUv, 0.).rg);
    vec2 ndc = vUv * 2. - 1.;
    vec3 P = uCam.xyz + (uFwd.xyz + uRight.xyz * ndc.x * uRight.w + uUp.xyz * ndc.y * uUp.w) * z;
    float R = .55, rot = hash2(floor(gl_FragCoord.xy)) * 6.283, o = 0.;
    for (int i = 0; i < 9; i++) {
        float a = rot + float(i) * 2.4, r = (float(i) + .6) / 9.;
        vec2 uv = vUv + vec2(cos(a), sin(a)) * r * R / z * vec2(1. / uRight.w, 1. / uUp.w) * .5;
        float zs = linZ(textureLod(uDepth, uv, 0.).r);
        vec2 q = uv * 2. - 1.;
        vec3 S = uCam.xyz + (uFwd.xyz + uRight.xyz * q.x * uRight.w + uUp.xyz * q.y * uUp.w) * zs - P;
        float l2 = dot(S, S);
        o += max(0., dot(S, n) - .02 - .004 * z) / (l2 + .02) * smoothstep(R * R * 2.2, R * R * .4, l2);
    }
    oAo = vec4(sat(o * R / 9. * 1.5), 0., 0., 1.);
}
