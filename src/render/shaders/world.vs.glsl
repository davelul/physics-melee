#version 330
in vec3 vertexPosition; in vec3 vertexNormal; in vec2 vertexTexCoord;
uniform mat4 mvp, matModel;
out vec3 wpos, wn, lpos; out vec2 uv;
void main() { wpos = (matModel * vec4(vertexPosition, 1)).xyz; wn = mat3(matModel) * vertexNormal; lpos = vertexPosition; uv = vertexTexCoord; gl_Position = mvp * vec4(vertexPosition, 1); }
