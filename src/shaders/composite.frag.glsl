#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D scene, bloomMap, depthMap;
uniform mat4 inverseVP, lightVP;
uniform sampler2D shadowMap;
uniform vec3 eye;
uniform float time, exposure, bloomStrength, fogDensity;
uniform bool fogEnabled, shaftsEnabled;
float hash(vec3 p) { return fract(sin(dot(p,vec3(127.1,311.7,74.7)))*43758.5453); }
float noise(vec3 p) {
    vec3 i=floor(p), f=fract(p); f=f*f*(3.-2.*f);
    return mix(mix(mix(hash(i),hash(i+vec3(1,0,0)),f.x),mix(hash(i+vec3(0,1,0)),hash(i+vec3(1,1,0)),f.x),f.y),
        mix(mix(hash(i+vec3(0,0,1)),hash(i+vec3(1,0,1)),f.x),mix(hash(i+vec3(0,1,1)),hash(i+1.),f.x),f.y),f.z);
}
float lit(vec3 p) {
    vec4 lp=lightVP*vec4(p,1); vec3 q=lp.xyz/lp.w*.5+.5;
    if(any(lessThan(q,vec3(0))) || any(greaterThan(q,vec3(1)))) return 1.;
    return q.z-.001<texture(shadowMap,q.xy).r ? 1.:.08;
}
vec3 aces(vec3 x) { return clamp((x*(2.51*x+.03))/(x*(2.43*x+.59)+.14),0.,1.); }
void main() {
    float depth=texture(depthMap,uv).r;
    vec4 endpoint=inverseVP*vec4(uv*2.-1.,depth*2.-1.,1);
    vec3 end=endpoint.xyz/endpoint.w;
    vec3 ray=normalize(end-eye);
    float distanceToSurface=min(length(end-eye),65.);
    vec3 c=texture(scene,uv).rgb;
    if(depth>.99999) {
        float horizon=exp(-abs(ray.y)*5.);
        c=mix(vec3(.002,.006,.018),vec3(.003,.012,.022),horizon);
        float moon=pow(max(dot(ray,normalize(vec3(-22.,38.,17.))),0.),900.);
        c+=vec3(.7,.9,1.)*moon*1.8;
    }
    if(fogEnabled) {
        // Integration de Beer-Lambert de l'avant vers l'arriere, limitee par la profondeur.
        float stepLength=distanceToSurface/40., transmittance=1.;
        vec3 scattering=vec3(0);
        float jitter=hash(vec3(gl_FragCoord.xy,0));
        float mu=dot(ray,normalize(vec3(-22.,38.,17.))), g=.55;
        float phase=(1.-g*g)/(12.56637*pow(1.+g*g-2.*g*mu,1.5));
        for(int i=0;i<40;i++) {
            vec3 p=eye+ray*(float(i)+jitter)*stepLength;
            float density=fogDensity*exp(-max(p.y,0.)*.36);
            density*=.45+.8*noise(p*.5+vec3(time*.025,0,time*.018));
            float attenuation=exp(-density*stepLength);
            vec3 local=vec3(.006,.018,.028);
            float glow=exp(-length(p-vec3(0,3.,0))*.36);
            local+=vec3(.04,.5,.35)*glow;
            if(shaftsEnabled) local+=vec3(.12,.23,.4)*lit(p)*phase*5.;
            scattering+=transmittance*(1.-attenuation)*local;
            transmittance*=attenuation;
        }
        c=c*transmittance+scattering;
    }
    c+=texture(bloomMap,uv).rgb*bloomStrength;
    c=aces(c*exposure);
    float vignette=1.-.32*pow(length((uv-.5)*vec2(1.1,1.)),1.5);
    c=pow(c*vignette,vec3(1./2.2));
    // Dithering subpixel pour les faibles gradients du ciel.
    c+=(hash(vec3(gl_FragCoord.xy,1))-.5)/255.;
    color=vec4(c,1);
}
