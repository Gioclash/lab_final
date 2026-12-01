#version 330 core

in vec3 world;
in vec3 N;
in vec2 uv;
in vec4 lightPosition;

out vec4 color;

uniform sampler2D baseMap;
uniform sampler2D mrMap;
uniform sampler2D normalMap;
uniform sampler2D emissiveMap;
uniform sampler2D shadowMap;

uniform bool hasBaseMap;
uniform bool hasMrMap;
uniform bool hasNormalMap;
uniform bool hasEmissiveMap;
uniform bool shadows;
uniform bool isDeathStar;

uniform vec4 baseColorFactor;
uniform vec3 emissiveFactor;
uniform vec3 eye;
uniform vec3 lightDir;
uniform vec3 lightColor;
uniform vec3 deathStarCenter;
uniform vec3 engineLightsPos[3];
uniform vec3 engineLightsColor;

uniform float metallicFactor;
uniform float roughnessFactor;
uniform float emissiveBoost;
uniform float normalStrength;

const float PI = 3.14159265;

vec3 perturbNormal(vec3 geomN) {
    vec3 dp1 = dFdx(world);
    vec3 dp2 = dFdy(world);
    vec2 du1 = dFdx(uv);
    vec2 du2 = dFdy(uv);

    vec3 t = cross(dp2, geomN) * du1.x + cross(geomN, dp1) * du2.x;
    vec3 b = cross(dp2, geomN) * du1.y + cross(geomN, dp1) * du2.y;
    float scale = inversesqrt(max(max(dot(t, t), dot(b, b)), 1e-8));

    vec3 nm = texture(normalMap, uv).xyz * 2.0 - 1.0;
    nm.xy *= normalStrength;
    return normalize(mat3(t * scale, b * scale, geomN) * nm);
}


float visibility(vec3 n, vec3 l) {
    if (!shadows || isDeathStar)
        return 1.0;

    vec3 p = lightPosition.xyz / lightPosition.w * 0.5 + 0.5;
    if (p.z > 1.0 || p.z < 0.0 || any(lessThan(p.xy, vec2(0.0))) || any(greaterThan(p.xy, vec2(1.0))))
        return 1.0;

    float bias = max(0.0018 * (1.0 - dot(n, l)), 0.0004);
    vec2 texel = 1.0 / vec2(textureSize(shadowMap, 0));
    float sum = 0.0;

    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float depthSample = texture(shadowMap, p.xy + vec2(x, y) * texel).r;
            sum += (p.z - bias <= depthSample) ? 1.0 : 0.0;
        }
    }
    return sum / 9.0;
}

vec3 brdf(vec3 n, vec3 v, vec3 l, vec3 base, float rough, float metal, vec3 radiance) {
    vec3 h = normalize(v + l);
    float nv = max(dot(n, v), 0.001);
    float nl = max(dot(n, l), 0.0);
    float nh = max(dot(n, h), 0.0);

    float a = rough * rough;
    float a2 = a * a;
    float denom = nh * nh * (a2 - 1.0) + 1.0;
    float D = a2 / (PI * denom * denom + 0.00001);

    float k = (rough + 1.0) * (rough + 1.0) / 8.0;
    float G = (nv / (nv * (1.0 - k) + k)) * (nl / (nl * (1.0 - k) + k));

    vec3 F0 = mix(vec3(0.04), base, metal);
    vec3 F = F0 + (1.0 - F0) * pow(1.0 - max(dot(h, v), 0.0), 5.0);

    vec3 diffuse = (1.0 - F) * (1.0 - metal) * base / PI;
    vec3 specular = D * G * F / (4.0 * nv * max(nl, 0.001));
    return (diffuse + specular) * radiance * nl;
}


vec3 spaceEnvironment(vec3 n, vec3 v, vec3 lKey, vec3 base, float rough, float metal) {
    vec3 r = reflect(-v, n);
    float nv = max(dot(n, v), 0.001);
    vec3 F0 = mix(vec3(0.04), base, metal);
    vec3 F = F0 + (max(vec3(1.0 - rough), F0) - F0) * pow(1.0 - nv, 5.0);

    vec3 toStation = normalize(deathStarCenter - world);
    float stationBounce = isDeathStar ? 0.0 : (0.5 + 0.5 * dot(r, toStation));

    vec3 envSpec = mix(vec3(0.015, 0.022, 0.040), vec3(0.14, 0.17, 0.22), stationBounce);
    envSpec += lightColor * pow(max(dot(r, lKey), 0.0), mix(96.0, 6.0, rough)) * 0.22 * (1.0 - rough * 0.75);
    return envSpec * F;
}

void main() {
    vec3 n = normalize(N);
    vec3 v = normalize(eye - world);

    if (hasNormalMap && normalStrength > 0.001)
        n = perturbNormal(n);

    vec3 base = baseColorFactor.rgb * (hasBaseMap ? texture(baseMap, uv).rgb : vec3(1.0));
    vec3 mr = hasMrMap ? texture(mrMap, uv).rgb : vec3(1.0);
    float ao = hasMrMap ? mr.r : 1.0;
    float rough = clamp(mr.g * roughnessFactor, 0.06, 1.0);
    float metal = clamp(mr.b * metallicFactor, 0.0, 1.0);

    vec3 lKey = normalize(lightDir);
    float vis = visibility(n, lKey);
    vec3 c = brdf(n, v, lKey, base, rough, metal, lightColor) * vis;

   
    if (!isDeathStar) {
        for (int i = 0; i < 3; ++i) {
            vec3 delta = engineLightsPos[i] - world;
            float dist2 = dot(delta, delta);
            vec3 lDir = delta * inversesqrt(max(dist2, 0.0001));
            float attenuation = 1.0 / (1.0 + dist2 * 1.4);
            c += brdf(n, v, lDir, base, rough, metal, engineLightsColor * attenuation);
        }
    }

    c += spaceEnvironment(n, v, lKey, base, rough, metal) * ao;

    float wrapLight = 0.5 + 0.5 * dot(n, lKey);
    vec3 ambient = base * (1.0 - metal) * mix(vec3(0.014, 0.018, 0.030), vec3(0.048, 0.056, 0.075), wrapLight) * ao;
    c += ambient;

    vec3 emit = emissiveFactor * (hasEmissiveMap ? texture(emissiveMap, uv).rgb : vec3(1.0)) * emissiveBoost;
    color = vec4(c + emit, 1.0);
}
