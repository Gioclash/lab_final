#version 330 core
in float warmth, opacity;
out vec4 color;
void main() {
    float r=length(gl_PointCoord*2.-1.);
    if(r>1.) discard;
    float core=exp(-r*r*10.);
    vec3 c=mix(vec3(.15,1.,.8),vec3(1.,.45,.16),step(.8,warmth));
    color=vec4(c*2.,core*opacity*.75);
}
