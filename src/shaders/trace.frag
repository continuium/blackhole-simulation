#version 300 es
precision highp float; precision highp int; precision highp sampler3D;
// Schwarzschild black hole, M = 1 (horizon r = 2). Disk axis = +y.
uniform vec2 size, jitter;
uniform vec3 pos, fw, rt, up;
uniform sampler3D uNoise;
uniform float time, expo, seed;
out vec4 o;
const float PI = 3.14159265, RIN = 6.0, ROUT = 24.0;

float hash(vec3 p){ p = fract(p*.3183099 + .1); p *= 17.; return fract(p.x*p.y*p.z*(p.x+p.y+p.z)); }
vec3 stars(vec3 d, float px){
  vec3 col = vec3(0);
  float s = 60., gain = .17;
  for(int k = 0; k < 3; k++){
    vec3 p = d*s, i = floor(p); float h = hash(i + float(k)*17.);
    if(h > .962){
      vec3 c = i + .25 + .5*vec3(hash(i+1.), hash(i+2.), hash(i+3.));
      float w = max(px*s*.7, .05), q = length(p - c)/w, m = (h - .962)/.038;
      col += mix(vec3(1.,.82,.66), vec3(.72,.82,1.), hash(i+4.)) * exp(-q*q) * gain*(.15 + 5.*m*m*m*m) * min(1., .1/w);
    }
    s *= 2.2; gain *= .7;
  }
  return col;
}
float thick(float R){
  float taper = 1. - .93*smoothstep(ROUT*.45, ROUT, R);    // wedge down to a thin outer edge
  return (.04 + .032*R*smoothstep(RIN*.9, RIN*1.6, R))*taper;
}
// colour of a black body at T kelvin, linear RGB, brightest channel = 1
vec3 blackbody(float T){
  float t = clamp(T, 1000., 40000.)/100.;
  vec3 c = vec3(t <= 66. ? 255. : 329.7*pow(t-60., -.1332),
                t <= 66. ? 99.47*log(t) - 161.12 : 288.12*pow(t-60., -.0755),
                t >= 66. ? 255. : t <= 19. ? 0. : 138.52*log(t-10.) - 305.04);
  c = pow(clamp(c/255., 0., 1.), vec3(2.2));
  return c/max(c.r, max(c.g, c.b));
}
// gas sheared by orbital motion; two phases cross-fade so it never winds up
float clouds(float R, float an, float y){
  float om = pow(R, -1.5), sum = 0., ws = 0.;
  for(int j = 0; j < 2; j++){
    float ph = fract(time/200. + .5*float(j)), w = 1. - abs(2.*ph - 1.);
    float s = an/(2.*PI) - om*(ph - .5)*200./(2.*PI) + .41*float(j);
    float n = textureLod(uNoise, vec3(s*3., R*.09 + .37*float(j), y*.17), 0.).r;
    n = .68*n + .32*textureLod(uNoise, vec3(s*13. + n*.5, R*.36 + n*.5, y*.6), 0.).r;
    sum += w*(n - .5); ws += w*w;
  }
  return .5 + sum/sqrt(ws);
}
void main(){
  vec2 uv = (gl_FragCoord.xy + jitter - .5*size)/size.y;
  vec3 n = normalize(uv.x*rt + uv.y*up + 1.1*fw);
  float d0 = length(pos);
  vec3 rh = pos/d0;
  float nr = dot(n, rh), lapse = sqrt(1. - 2./d0);
  vec3 x = pos, v = n - nr*rh + nr*lapse*rh;      // exact initial slope for a static observer
  vec3 hv = cross(x, v);
  float h2 = dot(hv, hv), b = sqrt(h2)/lapse;     // impact parameter
  float px = 1./(1.1*size.y);
  vec3 col = vec3(0), dir; float tr = 1.;

  if(b > ROUT*1.25 || (nr > 0. && d0 > ROUT*1.25)){
    // ray never reaches the disk: weak-field deflection, no marching
    vec3 toward = normalize(n*nr - rh);
    float alpha = 2./max(b, 4.)*(1. - nr);
    dir = normalize(n + alpha*toward);
  } else {
    float jit = hash(vec3(gl_FragCoord.xy*.731, seed*61.));
    bool fell = false;
    float lambda = -hv.y/lapse;                   // photon angular momentum about the disk axis
    for(int i = 0; i < 150; i++){
      float r = length(x);
      if(r < 2.05){ fell = true; break; }
      if(r > ROUT*1.3 && dot(x, v) > 0.) break;
      float R = length(x.xz), H = thick(R);
      float ds = .02 + .11*(r - 1.9);
      if(R < ROUT + ds && R > RIN - 1.) ds = min(ds, max(abs(x.y) - 1.6*H, .6*H + .04));
      float dt = ds/max(length(v), .3);
      if(i == 0) dt *= .3 + jit;
      // leapfrog on the exact photon equation x'' = -3 M h^2 x / r^5
      vec3 xm = x + .5*dt*v;
      float r2 = dot(xm, xm);
      v += -3.*h2*xm/(r2*r2*sqrt(r2))*dt;
      x = xm + .5*dt*v;

      float Rm = length(xm.xz);
      if(Rm > RIN && Rm < ROUT){
        float Hm = thick(Rm), q = xm.y/Hm;
        if(abs(q) < 2.){
          float cl = clouds(Rm, atan(xm.x, xm.z), xm.y);
          float edge = smoothstep(RIN, RIN + .5, Rm)*(1. - smoothstep(ROUT*.6, ROUT, Rm));
          // nearly solid gas with a slightly ragged surface
          float dens = smoothstep(0., .25, 1.05 + .9*(cl - .5) - abs(q))*edge;
          if(dens > .002){
            float g = sqrt(1. - 3./Rm) / (lapse*max(1. - pow(Rm, -1.5)*lambda, .2));
            g = clamp(mix(1., g, .7), .4, 1.8);
            // thin-disk temperature law, T ~ R^-3/4 (1 - sqrt(Rin/R))^1/4, peak 11000 K
            float T = 15000.*pow(Rm/8.17, -.75)*pow(max(1. - sqrt(RIN/Rm), .03)/.143, .25);
            float I = pow(T/15000., 2.6);
            float streak = .35 + 1.5*smoothstep(.25, .8, cl);
            float al = 1. - exp(-dens*ds*14.);
            col += tr*al*blackbody(T*g)*I*streak*g*g*g*1.3*expo;
            tr *= 1. - al;
          }
        }
      }
      if(tr < .03){ tr = 0.; break; }
    }
    if(fell) tr = 0.;
    // add the bending still to come, so this region joins the far field seamlessly
    float r = length(x); vec3 k = normalize(v), xh = x/r;
    float c = dot(k, xh);
    dir = normalize(k + 2./max(b, 4.)*(1. - c)*normalize(k*c - xh + 1e-5));
  }
  float w = clamp(length(fwidth(dir)), px*.5, b > 14. ? px*2. : .01);
  if(tr > 0.) col += tr*stars(dir, w);
  // never emit Inf/NaN: the glow filter would spread one bad pixel into a black screen
  o = vec4(any(isnan(col)) || any(isinf(col)) ? vec3(0) : min(col, vec3(30)), 1);
}
