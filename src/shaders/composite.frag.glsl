#version 330 core

in vec2 uv;
out vec4 color;

uniform sampler2D scene;
uniform sampler2D bloomMap;
uniform sampler2D depthMap;
uniform sampler2D shadowMap;

uniform mat4 inverseVP;
uniform mat4 lightVP;

uniform vec3 eye;
uniform vec3 lightDir;
uniform vec3 skyTop;
uniform vec3 skyNebula;
uniform vec3 sunColor;
uniform vec3 shaftColor;
uniform vec3 engineLightsPos[3];

uniform float time;
uniform float exposure;
uniform float bloomStrength;
uniform float fogDensity;
uniform bool fogEnabled;
uniform bool shaftsEnabled;

float hash(vec3 p) {
    return fract(sin(dot(p, vec3(127.1, 311.7, 74.7))) * 43758.5453);
}

float interleavedGradientNoise(vec2 p) {
    return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715))));
}

float noise(vec3 p) {
    vec3 i = floor(p);
    vec3 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);

    return mix(
        mix(mix(hash(i), hash(i + vec3(1, 0, 0)), f.x),
            mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),
        mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x),
            mix(hash(i + vec3(0, 1, 1)), hash(i + 1.0), f.x), f.y),
        f.z);
}

float starLayer(vec3 ray, float scale, float threshold, float sizeBoost) {
    vec2 starUv = vec2(atan(ray.z, ray.x), asin(clamp(ray.y, -1.0, 1.0))) * scale;
    vec2 cell = floor(starUv);
    vec2 f = fract(starUv) - 0.5;

    float r = hash(vec3(cell, scale));
    vec2 jitter = (vec2(hash(vec3(cell, 13.0)), hash(vec3(cell, 29.0))) - 0.5) * 0.52;
    float pt = smoothstep(0.22 * sizeBoost, 0.02, length(f - jitter));
    return smoothstep(threshold, 0.9998, r) * pt;
}

vec3 renderSky(vec3 ray, vec3 lKey) {
    float band = exp(-pow((ray.y * 0.72 + ray.x * 0.45 + 0.05) * 3.4, 2.0));
    float neb = noise(ray * 3.5) * 0.6 + noise(ray * 8.2) * 0.4;
    vec3 sky = mix(skyTop, skyNebula, band * neb * 0.75);

    float s1 = starLayer(ray, 135.0, 0.985, 1.05);
    float s2 = starLayer(ray, 260.0, 0.990, 0.85);
    vec3 starTint = mix(vec3(0.75, 0.86, 1.0), vec3(1.0, 0.90, 0.76), hash(floor(ray * 120.0)));
    sky += starTint * (s1 * 1.15 + s2 * 0.65);

    float dSun = max(dot(ray, lKey), 0.0);
    sky += sunColor * pow(dSun, 900.0) * 3.2;
    sky += sunColor * pow(dSun, 42.0) * 0.14;
    sky += sunColor * pow(dSun, 6.0) * 0.03;
    return sky;
}

float lit(vec3 p) {
    vec4 lp = lightVP * vec4(p, 1.0);
    vec3 q = lp.xyz / lp.w * 0.5 + 0.5;
    if (any(lessThan(q, vec3(0.0))) || any(greaterThan(q, vec3(1.0))))
        return 1.0;
    return q.z - 0.001 < texture(shadowMap, q.xy).r ? 1.0 : 0.08;
}

vec3 aces(vec3 x) {
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main() {
    float depth = texture(depthMap, uv).r;
    vec4 endpoint = inverseVP * vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec3 end = endpoint.xyz / endpoint.w;
    vec3 ray = normalize(end - eye);
    float distanceToSurface = min(length(end - eye), 34.0);
    vec3 lKey = normalize(lightDir);

    vec3 c = texture(scene, uv).rgb;
    if (depth > 0.99999)
        c = renderSky(ray, lKey);

    if (fogEnabled && fogDensity > 0.0001) {
        const int steps = 28;
        float stepLength = distanceToSurface / float(steps);
        float transmittance = 1.0;
        vec3 scattering = vec3(0.0);
        float jitter = interleavedGradientNoise(gl_FragCoord.xy);

        float mu = dot(ray, lKey);
        float g = 0.72;
        float phase = (1.0 - g * g) / (12.56637 * pow(1.0 + g * g - 2.0 * g * mu, 1.5));

        for (int i = 0; i < steps; ++i) {
            vec3 p = eye + ray * (float(i) + jitter) * stepLength;
            float nearMask = exp(-length(p) * 0.045);
            float density = fogDensity * nearMask * (0.45 + 0.75 * noise(p * 0.22 + vec3(0.0, 0.0, time * 0.08)));
            float attenuation = exp(-density * stepLength);

            vec3 local = vec3(0.004, 0.007, 0.015);
            for (int k = 0; k < 3; ++k)
                local += vec3(0.45, 0.05, 0.06) * exp(-length(p - engineLightsPos[k]) * 0.95);

            if (shaftsEnabled)
                local += shaftColor * lit(p) * phase * 2.2;

            scattering += transmittance * (1.0 - attenuation) * local;
            transmittance *= attenuation;
        }
        c = c * transmittance + scattering;
    }

    c += texture(bloomMap, uv).rgb * bloomStrength;
    c = aces(c * exposure);

    float vignette = 1.0 - 0.22 * pow(length((uv - 0.5) * vec2(1.1, 1.0)), 1.5);
    c = pow(max(c * vignette, vec3(0.0)), vec3(1.0 / 2.2));
    c += (interleavedGradientNoise(gl_FragCoord.xy + 3.1) - 0.5) / 255.0;
    color = vec4(c, 1.0);
}
