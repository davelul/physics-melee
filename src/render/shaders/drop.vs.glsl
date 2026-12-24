layout(location = 0) in vec2 aQ;
layout(location = 1) in vec4 iPos;    // xyz, size
layout(location = 2) in vec4 iVel;    // xyz, seed
layout(location = 3) in vec4 iCol;
out vec2 vQ; out vec4 vC; flat out float vSeed; flat out float vPx; flat out float vLen; out vec3 vP;
void main() {
    vec3 toE = normalize(uCam.xyz - iPos.xyz);
    vec3 sv = iVel.xyz - toE * dot(iVel.xyz, toE);
    float sp = length(sv);
    vec3 ax = sp > .05 ? sv / sp : uUp.xyz, sd = normalize(cross(ax, toE));
    float z = max(.05, dot(iPos.xyz - uCam.xyz, uFwd.xyz)), px = z * uScreen.z;
    float r = max(iPos.w, px * .9);
    float st = clamp(sp * .013 / r, 0., 5.);
    vLen = 1. + st;
    vQ = vec2(aQ.x * 1.5, aQ.y * (vLen + .5));
    vec3 p = iPos.xyz + (sd * vQ.x + ax * (vQ.y - st * .5)) * r;
    vPx = px / r; vC = iCol; vSeed = iVel.w; vP = p;
    gl_Position = uViewProj * vec4(p, 1.);
}
