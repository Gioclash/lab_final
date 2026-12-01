#version 330 core

in float kind;
in float opacity;
out vec4 color;

void main() {
    float r = length(gl_PointCoord * 2.0 - 1.0);
    if (r > 1.0)
        discard;

    float core = exp(-r * r * mix(9.0, 4.5, kind));
    vec3 dust = vec3(0.72, 0.80, 0.94);
    vec3 ion = vec3(1.0, 0.22, 0.14) * 1.45;
    vec3 c = mix(dust, ion, kind);

    color = vec4(c, core * opacity);
}
