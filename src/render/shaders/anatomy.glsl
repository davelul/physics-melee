// PLACEHOLDER - the anatomy agent owns this file. Mirrors the skeleton tissueAt().
int anat_tissue(vec3 p, int part) {
    if (part == 3) return length((p - vec3(0., 1.67, .01)) / vec3(.066, .1, .085)) < 1. ? 6 : length((p - vec3(0., 1.65, .01)) / vec3(.074, .14, .094)) < 1. ? 4 : 3;
    if (part == 1) return length(p.xz / vec2(.115, .075)) < 1. ? 12 : length(p.xz / vec2(.14, .095)) < 1. ? 3 : 2;
    if (part == 2) return length(p.xz / vec2(.14, .085)) < 1. ? 8 : length(p.xz / vec2(.15, .095)) < 1. ? 4 : length(p.xz / vec2(.17, .112)) < 1. ? 3 : 2;
    vec2 c = part == 0 ? p.xz : part < 4 ? p.xz : part < 10 ? vec2(abs(p.x) - .215, p.z) : vec2(abs(p.x) - .095, p.z);
    float r = length(c), k = part >= 10 ? 1.5 : 1.;
    return r < .007 * k ? 5 : r < .014 * k ? 4 : r < (part == 0 ? .13 : .036 * k * k * .9) ? 3 : 2;
}
vec3 anat_color(vec3 p, int part, out float gloss) {
    int t = anat_tissue(p, part);
    gloss = .8;
    if (t == 4) { gloss = .35; return vec3(.90, .83, .66); }
    if (t == 5) return vec3(.62, .16, .12);
    if (t == 6) { float f = sin(p.x * 260. + sin(p.y * 190.) * 2.) * sin(p.y * 240. + sin(p.z * 200.) * 2.); return mix(vec3(.80, .55, .50), vec3(.62, .22, .22), smoothstep(.0, .1, abs(f)) < .5 ? 1. : 0.); }
    if (t == 2) return vec3(.93, .78, .42);
    if (t == 12) { float f = sin(p.x * 150.) * sin(p.z * 170. + p.x * 40.); return mix(vec3(.86, .50, .46), vec3(.45, .08, .08), smoothstep(.25, .05, abs(f))); }
    if (t == 8) return vec3(.80, .36, .36);
    return vec3(.66, .07, .07) * (.8 + .4 * nz(p * 220.));
}
