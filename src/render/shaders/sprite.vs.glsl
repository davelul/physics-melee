// Camera-facing or world-oriented quads for drawn effects.
layout(location = 0) in vec2 aQ;
layout(location = 1) in vec4 iPos;    // xyz, size
layout(location = 2) in vec4 iAxis;   // world direction of local +y (0 = screen up), w = stretch along it
layout(location = 3) in vec4 iPar;    // type, t 0..1, seed, extra
out vec2 vQ; flat out vec4 vPar; flat out float vPx; out vec3 vP;
void main() {
    vec3 toE = uCam.xyz - iPos.xyz; float z = max(.05, dot(-toE, uFwd.xyz));
    vec3 ax = uUp.xyz, sd = uRight.xyz;
    if (dot(iAxis.xyz, iAxis.xyz) > .01) {
        vec3 a = normalize(iAxis.xyz), e = normalize(toE); sd = cross(a, e);
        if (length(sd) > .05) { ax = a; sd = -normalize(sd); }
    }
    vQ = aQ; vPar = iPar; vPx = z * uScreen.z / iPos.w;
    vec3 p = iPos.xyz + (sd * aQ.x + ax * aQ.y * iAxis.w) * iPos.w;
    if (iPar.x > .5 && iPar.x < 1.5 && iPar.w < -.5) p -= normalize(toE) * .28;       // rays go behind the loot itself
    vP = p;
    gl_Position = uViewProj * vec4(p, 1.);
}
