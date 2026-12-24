layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aNrm;
layout(location = 2) in vec4 aTag;   // surf, shade (0..255)
#ifdef DYN
uniform mat4 uModel;
uniform vec4 uMisc;
#endif
out vec3 vW, vWN, vL, vLN;
out float vShade;
flat out int vSurf;
void main() {
    vec3 p = aPos;
#ifdef DYN
    p.x -= uMisc.z * p.y * p.y;                      // drawn bow stave
    vec4 w = uModel * vec4(p, 1.);
    vWN = mat3(uModel) * aNrm.xyz;
#else
    vec4 w = vec4(p, 1.);
    vWN = aNrm.xyz;
#endif
    vW = w.xyz; vL = p; vLN = aNrm.xyz;
    vSurf = int(aTag.x + .5); vShade = aTag.y / 128.;
    gl_Position = uViewProj * w;
}
