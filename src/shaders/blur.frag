#version 300 es
precision highp float;
uniform sampler2D uA; uniform vec2 px; uniform float up; out vec4 o;
uniform vec2 size;
// zero Inf/NaN: the glow filter would smear one bad pixel into black areas
float fin(float v){ return (floatBitsToUint(v) & 0x7f800000u) == 0x7f800000u ? 0. : clamp(v, 0., 40.); }
vec3 fin3(vec3 v){ return vec3(fin(v.r), fin(v.g), fin(v.b)); }
vec3 t(vec2 uv, float x, float y){ return fin3(texture(uA, uv + px*vec2(x,y)).rgb); }
void main(){
  vec2 p = gl_FragCoord.xy/size; vec3 c;
  if(up < .5){
    c = t(p,0.,0.)*.125;
    c += (t(p,-1.,-1.)+t(p,1.,-1.)+t(p,-1.,1.)+t(p,1.,1.))*.125;
    c += (t(p,-2.,-2.)+t(p,2.,-2.)+t(p,-2.,2.)+t(p,2.,2.))*.03125;
    c += (t(p,0.,-2.)+t(p,-2.,0.)+t(p,2.,0.)+t(p,0.,2.))*.0625;
  } else {
    c = t(p,0.,0.)*4. + (t(p,-1.,0.)+t(p,1.,0.)+t(p,0.,-1.)+t(p,0.,1.))*2.
      + t(p,-1.,-1.)+t(p,1.,-1.)+t(p,-1.,1.)+t(p,1.,1.);
    c /= 16.;
  }
  o = vec4(c,1);
}