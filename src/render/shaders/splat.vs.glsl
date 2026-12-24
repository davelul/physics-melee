// Blood stamps. FLOOR: into the top-down blood map. Otherwise: decal quads on walls and props.
layout(location = 0) in vec2 aQ;
layout(location = 1) in vec4 iPos;    // xyz, size
layout(location = 2) in vec4 iNrm;    // xyz, seed
layout(location = 3) in vec4 iDir;    // xyz, stretch
layout(location = 4) in vec4 iCol;
out vec2 vQ; out vec3 vP; flat out float vSeed; flat out float vStretch; out vec4 vC; flat out vec3 vN;
uniform vec2 uMapHalf;
void main() {
    vec3 n = normalize(iNrm.xyz), d = iDir.xyz - n * dot(iDir.xyz, n);
    d = length(d) > 1e-3 ? normalize(d) : normalize(cross(n, abs(n.x) < .7 ? vec3(1., 0., 0.) : vec3(0., 0., 1.)));
    vec3 s = cross(n, d);
    float L = 1.7 + iDir.w * 2.2;
    vQ = vec2(aQ.x * 1.7, mix(-1.7, L, aQ.y * .5 + .5));
    vec3 p = iPos.xyz + (s * vQ.x + d * vQ.y) * iPos.w;
    vSeed = iNrm.w; vStretch = iDir.w; vC = iCol; vP = p; vN = n;
#ifdef FLOOR
    gl_Position = vec4(p.xz / uMapHalf, 0., 1.);
#else
    vec3 q = p + n * .006;
    gl_Position = uViewProj * vec4(q, 1.); gl_Position.z -= .00006 * gl_Position.w;
#endif
}
