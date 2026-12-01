#version 330 core
layout(location=0) in vec4 seed;
uniform mat4 viewProjection;
uniform float time, height;
out float warmth, opacity;
void main() {
    float age=fract(seed.w+time*(.025+seed.z*.006));
    vec3 p=vec3(seed.x+sin(time*.3+seed.w*40.)*.45, .2+age*9.,seed.y+cos(time*.24+seed.w*31.)*.45);
    p.xz+=vec2(sin(age*6.+seed.w*20.),cos(age*5.+seed.w*17.))*.5;
    vec4 clip=viewProjection*vec4(p,1);
    gl_Position=clip;
    gl_PointSize=clamp(height*(.018+seed.z*.005)/max(clip.w,.1),1.,18.);
    opacity=smoothstep(0.,.12,age)*(1.-smoothstep(.65,1.,age));
    warmth=seed.w;
}
