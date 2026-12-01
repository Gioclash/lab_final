#version 330 core

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec2 texcoord;

uniform mat4 model;
uniform mat4 viewProjection;
uniform mat4 lightVP;

out vec3 world;
out vec3 N;
out vec2 uv;
out vec4 lightPosition;

void main() {
    vec4 worldPos = model * vec4(position, 1.0);
    world = worldPos.xyz;
    N = transpose(inverse(mat3(model))) * normal;
    uv = texcoord;
    lightPosition = lightVP * worldPos;
    gl_Position = viewProjection * worldPos;
}
