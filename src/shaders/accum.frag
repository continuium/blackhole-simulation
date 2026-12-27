#version 300 es
precision highp float;
uniform sampler2D uA, uB;            // history, new low-resolution frame
uniform vec2 size, low, jitter; uniform float w; out vec4 o;
void main(){
  vec2 p = gl_FragCoord.xy/size;
  // jittered sample (i+.5+jitter) nearest to this output pixel
  vec2 g = p*low, c = floor(g - jitter) + .5 + jitter;
  vec3 cur = texture(uB, w >= 1. ? p : (c - jitter)/low).rgb;
  // trust a new sample most where it lands close to this output pixel
  vec2 s = (c - g)*size/low;
  float k = w >= 1. ? 1. : w*(.15 + exp(-.7*dot(s, s)));
  o = vec4(mix(texture(uA, p).rgb, cur, min(k, 1.)), 1);
}
