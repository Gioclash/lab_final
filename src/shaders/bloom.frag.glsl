#version 330 core

in vec2 uv;
out vec4 color;

uniform sampler2D source;
uniform vec2 direction;
uniform bool extractBright;

vec3 sampleColor(vec2 coord) {
    vec3 c = texture(source, coord).rgb;
    if (extractBright) {
        float brightness = max(c.r, max(c.g, c.b));
        c *= max(brightness - 0.85, 0.0) / max(brightness, 0.0001);
    }
    return c;
}

void main() {
    vec2 texel = direction / vec2(textureSize(source, 0));
    vec3 c = sampleColor(uv) * 0.227027;
    c += (sampleColor(uv + texel * 1.384615) + sampleColor(uv - texel * 1.384615)) * 0.316216;
    c += (sampleColor(uv + texel * 3.230769) + sampleColor(uv - texel * 3.230769)) * 0.070270;
    color = vec4(c, 1.0);
}
