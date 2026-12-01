#version 330 core
in vec3 world, N;
in vec2 uv;
in vec4 lightPosition;
out vec4 color;
uniform sampler2D albedoMap, normalMap, emissionMap, roughnessMap, aoMap, shadowMap;
uniform vec3 eye, tint;
uniform float time, emissionStrength, normalStrength;
uniform int material;
uniform bool shadows;
const float PI=3.14159265;
float hash(vec2 p) { return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453); }
float noise(vec2 p) {
    vec2 i=floor(p), f=fract(p); f=f*f*(3.-2.*f);
    return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.),f.x),f.y);
}
float visibility(vec3 n, vec3 l) {
    if(!shadows) return 1.;
    vec3 p=lightPosition.xyz/lightPosition.w*.5+.5;
    if(p.z>1. || p.z<0. || any(lessThan(p.xy,vec2(0))) || any(greaterThan(p.xy,vec2(1)))) return 1.;
    float bias=max(.0015*(1.-dot(n,l)),.00035), s=0.;
    vec2 texel=1./vec2(textureSize(shadowMap,0));
    for(int x=-1;x<=1;x++) for(int y=-1;y<=1;y++)
        s += p.z-bias<=texture(shadowMap,p.xy+vec2(x,y)*texel).r ? 1.:0.;
    return s/9.;
}
// Cook-Torrance : distribution GGX, masquage Smith et Fresnel Schlick.
vec3 brdf(vec3 n, vec3 v, vec3 l, vec3 base, float rough, vec3 radiance) {
    vec3 h=normalize(v+l);
    float nv=max(dot(n,v),.001), nl=max(dot(n,l),0.), nh=max(dot(n,h),0.);
    float a=rough*rough, a2=a*a, d=nh*nh*(a2-1.)+1.;
    float D=a2/(PI*d*d+.00001), k=(rough+1.)*(rough+1.)/8.;
    float G=(nv/(nv*(1.-k)+k))*(nl/(nl*(1.-k)+k));
    vec3 F=.04+.96*pow(1.-max(dot(h,v),0.),5.);
    return ((1.-F)*base/PI+D*G*F/(4.*nv*max(nl,.001)))*radiance*nl;
}
void main() {
    vec3 n=normalize(N), v=normalize(eye-world), base, emit=vec3(0);
    float rough=.85, ao=1.;
    if(material==0) {
        base=pow(texture(albedoMap,uv).rgb,vec3(2.2));
        // Cotangent frame from screen derivatives: no extra mesh attributes required.
        vec3 dp1=dFdx(world), dp2=dFdy(world);
        vec2 du1=dFdx(uv), du2=dFdy(uv);
        vec3 t=cross(dp2,n)*du1.x+cross(n,dp1)*du2.x;
        vec3 b=cross(dp2,n)*du1.y+cross(n,dp1)*du2.y;
        float scale=inversesqrt(max(max(dot(t,t),dot(b,b)),1e-8));
        vec3 nm=texture(normalMap,uv).xyz*2.-1.; nm.xy*=normalStrength;
        n=normalize(mat3(t*scale,b*scale,n)*nm);
        rough=clamp(texture(roughnessMap,uv).r,.22,1.);
        ao=texture(aoMap,uv).r;
        vec3 e=texture(emissionMap,uv).rgb;
        float mask=max(e.r,max(e.g,e.b));
        float pulse=.82+.18*sin(time*1.35-world.y*.8+length(world.xz)*.4);
        emit=tint*mask*emissionStrength*pulse;
        base=mix(base,base*vec3(.35,.8,.85),.55);
    } else {
        float grain=noise(world.xz*2.)*.5+noise(world.xz*8.)*.25;
        base=mix(vec3(.012,.025,.028),vec3(.06,.10,.075),grain);
        // Filaments courbes et ramifies, determines en espace monde.
        vec2 p=world.xz;
        float r=length(p), angle=atan(p.y,p.x);
        float strand=abs(sin(angle*19.+sin(r*1.6)*1.5+noise(p*.7)*2.));
        float veins=1.-smoothstep(.015,.075,strand);
        float growth=exp(-r*.13)*smoothstep(.6,2.,r);
        emit=vec3(.06,.8,.6)*veins*growth*.8*(.65+.35*sin(r*1.8-time));
        rough=.82;
    }
    vec3 moon=normalize(vec3(-.5,1.,.3));
    vec3 c=base*vec3(.08,.16,.23)*ao;
    c+=brdf(n,v,moon,base,rough,vec3(1.6,2.3,3.5))*visibility(n,moon);
    // Lumiere de proximite suggeree par la colonie centrale.
    vec3 delta=vec3(0,3.,0)-world;
    c+=brdf(n,v,normalize(delta),base,rough,vec3(.12,2.8,2.2)/(1.+dot(delta,delta)*.09));
    delta=vec3(-5,1.5,3)-world;
    c+=brdf(n,v,normalize(delta),base,rough,vec3(2.8,.24,.65)/(1.+dot(delta,delta)*.2));
    c+=tint*pow(1.-max(dot(n,v),0.),4.)*.045;
    color=vec4(c+emit,1);
}
