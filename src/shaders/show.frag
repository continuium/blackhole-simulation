#version 300 es
precision highp float;
uniform sampler2D uA, uB; uniform vec2 size; uniform float fade, seed; out vec4 o;
void main(){
  vec2 p = gl_FragCoord.xy/size;
  vec3 x = texture(uA, p).rgb, b = texture(uB, p).rgb;
  x = x*.92 + b*.07;                               // soft film glow
  x *= 1. - .45*dot(p - .5, p - .5);
  x = clamp(x*(2.51*x + .03)/(x*(2.43*x + .59) + .14), 0., 1.);
  x = pow(x, vec3(1./2.2));
  float g = fract(sin(dot(gl_FragCoord.xy + seed, vec2(12.9898,78.233)))*43758.5453);
  o = vec4(x*fade + (g - .5)/255., 1);
}
