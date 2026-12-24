#version 330
in vec3 wpos, wn, lpos; in vec2 uv; out vec4 col;
uniform vec3 lightDir;
void main() {
    float l = clamp(dot(normalize(wn), -lightDir) * .5 + .5, 0., 1.);
    int s = int(uv.x + .5);
    vec3 paper = vec3(.93, .88, .76), ink = vec3(.09, .07, .06);
    float h = fract((gl_FragCoord.x + gl_FragCoord.y) / 6.);
    float k = smoothstep(-.1, .1, l * 1.15 - h);
    col = vec4(s == 1 ? vec3(.7, .08, .07) * (.5 + .5 * l) : mix(ink, paper, k), 1);
}
