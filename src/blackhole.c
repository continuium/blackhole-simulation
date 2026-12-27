// Black hole, live. Drag to orbit, scroll or pinch to approach.
// Build: ./build.sh
#include <emscripten.h>
#include <emscripten/html5.h>
#include <GLES3/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define LEVELS 4
#define DIST_MIN 14.0
#define DIST_MAX 60.0

static const char *VS =
  "#version 300 es\n"
  "void main(){gl_Position=vec4(vec2((gl_VertexID<<1)&2,gl_VertexID&2)*2.-1.,0,1);}";

typedef struct { GLuint tex, fb; int w, h; } Tgt;
static Tgt frameLo, hist[2], mip[LEVELS];
static GLuint trace, accum, blur, show, vao, noiseTex;
static double az = 3.14159, el = 0.14, dist = 40, goal = 40;
static double simTime, last, lastScale;
static float scale = 0.5f, frameAvg = 1.0f/60, fade;
static int histIdx, moved = 1;
static unsigned frameNo;
static GLint maxTex;

EMSCRIPTEN_KEEPALIVE void bh_orbit(double dx, double dy) {
  az -= dx*0.005; el += dy*0.004;
  if (el > 1.4) el = 1.4;
  if (el < -1.4) el = -1.4;
  moved = 1;
}
EMSCRIPTEN_KEEPALIVE void bh_zoom(double k) {
  goal = 3 + (goal - 3)*exp(k);
  if (goal < DIST_MIN) goal = DIST_MIN;
  if (goal > DIST_MAX) goal = DIST_MAX;
}

static char *slurp(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) { printf("missing %s\n", path); return calloc(1, 1); }
  fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
  char *s = calloc(n + 1, 1);
  if (fread(s, 1, n, f) != (size_t)n) printf("short read %s\n", path);
  fclose(f);
  return s;
}
static GLuint shader(GLenum type, const char *src) {
  GLuint s = glCreateShader(type); GLint ok;
  glShaderSource(s, 1, &src, 0); glCompileShader(s);
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) { char log[4096]; glGetShaderInfoLog(s, sizeof log, 0, log); printf("shader: %s\n", log); }
  return s;
}
static GLuint program(const char *path) {
  GLuint p = glCreateProgram(); GLint ok;
  glAttachShader(p, shader(GL_VERTEX_SHADER, VS));
  glAttachShader(p, shader(GL_FRAGMENT_SHADER, slurp(path)));
  glLinkProgram(p);
  glGetProgramiv(p, GL_LINK_STATUS, &ok);
  if (!ok) { char log[4096]; glGetProgramInfoLog(p, sizeof log, 0, log); printf("link: %s\n", log); }
  return p;
}
static void alloc(Tgt *t, int w, int h) {
  if (w < 1) w = 1;
  if (h < 1) h = 1;
  if (t->w == w && t->h == h) return;
  if (t->w) { glDeleteTextures(1, &t->tex); glDeleteFramebuffers(1, &t->fb); }
  t->w = w; t->h = h;
  glActiveTexture(GL_TEXTURE9);
  glGenTextures(1, &t->tex); glBindTexture(GL_TEXTURE_2D, t->tex);
  glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA16F, w, h);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &t->fb); glBindFramebuffer(GL_FRAMEBUFFER, t->fb);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->tex, 0);
  glClear(GL_COLOR_BUFFER_BIT);
}
// canvas is capped at 1920x1080 pixels and at the GL texture limit (Firefox
// fingerprinting resistance reports 2048); the ray march runs on a fraction of that
static void resize(void) {
  double cw, ch, d = emscripten_get_device_pixel_ratio();
  emscripten_get_element_css_size("#canvas", &cw, &ch);
  double W = cw*d, H = ch*d;
  if (W < 32 || H < 32) return;
  double k = sqrt(1920.0*1080.0/(W*H)); if (k > 1) k = 1;
  if (W*k > maxTex) k = maxTex/W;
  if (H*k > maxTex) k = maxTex/H;
  int w = (int)(W*k), h = (int)(H*k), ow, oh;
  emscripten_get_canvas_element_size("#canvas", &ow, &oh);
  if (ow != w || oh != h) { emscripten_set_canvas_element_size("#canvas", w, h); moved = 1; }
  if (hist[0].w != w || hist[0].h != h) moved = 1;
  alloc(&hist[0], w, h); alloc(&hist[1], w, h);
  for (int i = 0; i < LEVELS; i++) alloc(&mip[i], w >> (i+2), h >> (i+2));
  alloc(&frameLo, (int)(w*scale), (int)(h*scale));
}
// tileable 3D value noise, 3 octaves
static void makeNoise(void) {
  enum { S = 64 };
  float *acc = calloc(S*S*S, sizeof(float));
  unsigned char *out = malloc(S*S*S);
  srand(7);
  for (int o = 0; o < 3; o++) {
    int n = 8 << o;
    float *g = malloc(n*n*n*sizeof(float));
    for (int i = 0; i < n*n*n; i++) g[i] = rand()/(float)RAND_MAX;
    for (int z = 0; z < S; z++) for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
      float fx = (float)x*n/S, fy = (float)y*n/S, fz = (float)z*n/S;
      int i = (int)fx, j = (int)fy, k = (int)fz;
      float a = fx - i, b = fy - j, c = fz - k;
      a = a*a*(3 - 2*a); b = b*b*(3 - 2*b); c = c*c*(3 - 2*c);
      int i1 = (i+1)%n, j1 = (j+1)%n, k1 = (k+1)%n;
      #define G(X,Y,Z) g[((Z)*n + (Y))*n + (X)]
      float v0 = (G(i,j,k)*(1-a) + G(i1,j,k)*a)*(1-b) + (G(i,j1,k)*(1-a) + G(i1,j1,k)*a)*b;
      float v1 = (G(i,j,k1)*(1-a) + G(i1,j,k1)*a)*(1-b) + (G(i,j1,k1)*(1-a) + G(i1,j1,k1)*a)*b;
      #undef G
      acc[(z*S + y)*S + x] += (v0*(1-c) + v1*c)/(2 << o);
    }
    free(g);
  }
  for (int i = 0; i < S*S*S; i++) {
    float v = 0.5f + (acc[i] - 0.4375f)*1.8f;
    out[i] = v < 0 ? 0 : v > 1 ? 255 : (unsigned char)(v*255);
  }
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glActiveTexture(GL_TEXTURE8);
  glGenTextures(1, &noiseTex); glBindTexture(GL_TEXTURE_3D, noiseTex);
  glTexStorage3D(GL_TEXTURE_3D, 1, GL_R8, S, S, S);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexSubImage3D(GL_TEXTURE_3D, 0, 0, 0, 0, S, S, S, GL_RED, GL_UNSIGNED_BYTE, out);
  free(acc); free(out);
}

static void u1i(GLuint p, const char *n, int v) { glUniform1i(glGetUniformLocation(p, n), v); }
static void u1f(GLuint p, const char *n, float v) { glUniform1f(glGetUniformLocation(p, n), v); }
static void u2f(GLuint p, const char *n, float a, float b) { glUniform2f(glGetUniformLocation(p, n), a, b); }
static void u3f(GLuint p, const char *n, const double v[3]) { glUniform3f(glGetUniformLocation(p, n), v[0], v[1], v[2]); }
static void bindTex(int unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t); }
static void pass(const Tgt *t) {
  glViewport(0, 0, t->w, t->h); glBindFramebuffer(GL_FRAMEBUFFER, t->fb);
  glDrawArrays(GL_TRIANGLES, 0, 3);
}
static float halton(unsigned i, unsigned base) {
  float f = 1, r = 0;
  for (; i; i /= base) { f /= base; r += f*(i % base); }
  return r;
}

static void draw(void) {
  frameNo++;
  // stay above the cloud tops when close, so the view is never buried in gas
  double near = (30 - dist)/20; near = near < 0 ? 0 : near > 1 ? 1 : near;
  double e = el, lift = 0.28*near;
  if (fabs(e) < lift) e = e < 0 ? -lift : lift;
  double pos[3] = { dist*cos(e)*sin(az), dist*sin(e), dist*cos(e)*cos(az) };
  double fw[3] = { -pos[0]/dist, -pos[1]/dist, -pos[2]/dist };
  double rt[3] = { cos(az), 0, -sin(az) };
  double up[3] = { rt[1]*fw[2] - rt[2]*fw[1], rt[2]*fw[0] - rt[0]*fw[2], rt[0]*fw[1] - rt[1]*fw[0] };
  float jx = moved ? 0 : halton(frameNo % 16 + 1, 2) - 0.5f;
  float jy = moved ? 0 : halton(frameNo % 16 + 1, 3) - 0.5f;
  double x = (dist - 8)/30; x = x < 0 ? 0 : x > 1 ? 1 : x;

  glUseProgram(trace);
  u2f(trace, "size", frameLo.w, frameLo.h); u2f(trace, "jitter", jx, jy);
  u3f(trace, "pos", pos); u3f(trace, "fw", fw); u3f(trace, "rt", rt); u3f(trace, "up", up);
  u1f(trace, "time", fmod(simTime, 20000.0)); u1f(trace, "expo", 0.2 + 0.8*x);
  u1f(trace, "seed", moved ? 0.5f : fmod(frameNo*0.618034, 1.0)); u1i(trace, "uNoise", 8);
  pass(&frameLo);

  int next = histIdx ^ 1;
  glUseProgram(accum);
  bindTex(3, hist[histIdx].tex); bindTex(4, frameLo.tex);
  u1i(accum, "uA", 3); u1i(accum, "uB", 4);
  u2f(accum, "size", hist[next].w, hist[next].h); u2f(accum, "low", frameLo.w, frameLo.h);
  u2f(accum, "jitter", jx, jy); u1f(accum, "w", moved ? 1.0f : 0.22f);
  pass(&hist[next]);
  histIdx = next;

  glUseProgram(blur); u1i(blur, "uA", 3); u1f(blur, "up", 0);
  for (int i = 0; i < LEVELS; i++) {
    const Tgt *in = i ? &mip[i-1] : &frameLo;
    bindTex(3, in->tex);
    u2f(blur, "px", 1.0f/in->w, 1.0f/in->h); u2f(blur, "size", mip[i].w, mip[i].h);
    pass(&mip[i]);
  }
  u1f(blur, "up", 1);
  glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
  for (int i = LEVELS-1; i > 0; i--) {
    bindTex(3, mip[i].tex);
    u2f(blur, "px", 1.0f/mip[i].w, 1.0f/mip[i].h); u2f(blur, "size", mip[i-1].w, mip[i-1].h);
    pass(&mip[i-1]);
  }
  glDisable(GL_BLEND);

  glUseProgram(show);
  bindTex(3, hist[histIdx].tex); bindTex(4, mip[0].tex);
  u1i(show, "uA", 3); u1i(show, "uB", 4); u2f(show, "size", hist[0].w, hist[0].h);
  u1f(show, "fade", fade); u1f(show, "seed", frameNo % 97);
  glViewport(0, 0, hist[0].w, hist[0].h); glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  moved = 0;
}

static void frame(void) {
  double now = emscripten_get_now()*0.001, raw = last ? now - last : 1.0/60;
  last = now;
  double dt = raw > 0.05 ? 0.05 : raw;
  simTime += dt*9;
  fade += dt*1.5; if (fade > 1) fade = 1;
  double step = (goal - dist)*(1 - exp(-dt*6));
  if (fabs(step) > 1e-3) { dist += step; moved = 1; }
  // hold the frame rate by changing the ray-march resolution
  if (raw < 0.5) frameAvg += ((float)raw - frameAvg)*0.1f;
  if (now - lastScale > 0.5) {
    lastScale = now;
    float n = scale;
    if (frameAvg > 1.0f/45) n *= 0.82f; else if (frameAvg < 1.0f/57) n *= 1.08f;
    n = n < 0.22f ? 0.22f : n > 0.75f ? 0.75f : n;
    if (fabsf(n - scale) > 0.01f) scale = n;
  }
  resize();
  if (hist[0].w) draw();
}

int main(void) {
  EmscriptenWebGLContextAttributes at;
  emscripten_webgl_init_context_attributes(&at);
  at.majorVersion = 2; at.antialias = 0; at.alpha = 0; at.depth = 0;
  at.powerPreference = EM_WEBGL_POWER_PREFERENCE_HIGH_PERFORMANCE;
  EMSCRIPTEN_WEBGL_CONTEXT_HANDLE ctx = emscripten_webgl_create_context("#canvas", &at);
  if (ctx <= 0 || (emscripten_webgl_make_context_current(ctx),
                   !emscripten_webgl_enable_extension(ctx, "EXT_color_buffer_float"))) {
    EM_ASM({ document.body.textContent = "Needs WebGL2 with float textures."; });
    return 0;
  }
  glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
  trace = program("/trace.frag"); accum = program("/accum.frag");
  blur = program("/blur.frag"); show = program("/show.frag");
  glGenVertexArrays(1, &vao); glBindVertexArray(vao);
  makeNoise();
  emscripten_set_main_loop(frame, 0, 0);
  return 0;
}
