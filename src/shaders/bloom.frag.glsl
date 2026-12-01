#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D source;
uniform vec2 direction;
uniform bool extractBright;
vec3 sampleColor(vec2 p) {
    vec3 c=texture(source,p).rgb;
    if(extractBright) {
        float brightness=max(c.r,max(c.g,c.b));
        c*=max(brightness-.85,0.)/max(brightness,.0001);
    }
    return c;
}
void main() {
    vec2 d=direction/vec2(textureSize(source,0));
    vec3 c=sampleColor(uv)*.227027;
    c+=(sampleColor(uv+d*1.384615)+sampleColor(uv-d*1.384615))*.316216;
    c+=(sampleColor(uv+d*3.230769)+sampleColor(uv-d*3.230769))*.070270;
    color=vec4(c,1);
}
