#version 330 core

layout(location = 0) in vec4 seed;

uniform mat4 viewProjection;
uniform float time;
uniform float height;
uniform vec3 shipDirections[3];
uniform vec3 engineOrigins[6];

out float kind;
out float opacity;

void main() {
    vec3 p;
    if (seed.w < 0.0) {
        vec3 fwd = normalize(shipDirections[0]);
        float travel = fract(seed.z + time * (0.08 + fract(abs(seed.w) * 13.7) * 0.06));
        p = vec3(seed.x, seed.y * 0.65, 0.0) + fwd * (14.0 - travel * 28.0);
        opacity = smoothstep(0.0, 0.15, travel) * (1.0 - smoothstep(0.75, 1.0, travel)) * 0.42;
        kind = 0.0;
    } else {
        int nozzle = clamp(int(seed.w), 0, 5);
        vec3 fwd = normalize(shipDirections[nozzle / 2]);
        float age = fract(seed.z + time * (1.45 + fract(seed.w * 1.73 + seed.z * 7.1) * 0.45));
        vec3 spread = vec3(seed.x, seed.y, seed.x - seed.y) * (0.0025 * age);

        p = engineOrigins[nozzle] - fwd * (age * 2.15) + spread;
        opacity = smoothstep(0.0, 0.07, age) * pow(1.0 - age, 2.0) * 0.42;
        kind = 1.0;
    }

    vec4 clip = viewProjection * vec4(p, 1.0);
    gl_Position = clip;

    float baseSize = mix(0.028, 0.095 * (1.0 - opacity * 0.2), kind);
    gl_PointSize = clamp(height * (baseSize + seed.z * 0.018) / max(clip.w, 0.1), 1.0, 22.0);
}
