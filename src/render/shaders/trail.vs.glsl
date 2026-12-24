layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aUv;     // age 0..1, across 0..1 (tip = 1), strength, bloody
layout(location = 2) in float aSeed;
out vec4 vT; flat out float vSd; out vec3 vP;
void main() { vT = aUv; vSd = aSeed; vP = aPos; gl_Position = uViewProj * vec4(aPos, 1.); }
