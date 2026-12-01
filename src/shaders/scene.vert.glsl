#version 330 core
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 texcoord;
uniform mat4 model, viewProjection, lightVP;
out vec3 world, N, localPosition;
out vec2 uv;
out vec4 lightPosition;
void main() {
    vec4 p = model * vec4(position,1);
    world = p.xyz;
    localPosition = position;
    N = transpose(inverse(mat3(model))) * normal;
    uv = texcoord;
    lightPosition = lightVP * p;
    gl_Position = viewProjection * p;
}
