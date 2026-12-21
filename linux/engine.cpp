#include <atomic>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <emmintrin.h>
#include <epoxy/egl.h>
#include <epoxy/gl.h>
using BYTE = unsigned char;
using u32 = uint32_t;
using u64 = uint64_t;
constexpr int MiB = 1024 * 1024;
static std::atomic<bool> cancelled{false};
extern "C" void cancel_run(int flag) { cancelled.store(flag); }
static bool stopped() { return cancelled.load(); }
static double now() {
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec + 1.e-9 * t.tv_nsec;
}
struct Pages {
  BYTE *ptr;
  explicit Pages(size_t n) : ptr((BYTE *)aligned_alloc(64, n)) {}
  ~Pages() { free(ptr); }
};
#include "../Kernels.h"

struct Job {
  pthread_mutex_t *gate;
  int task;
  double *end;
  double finished;
  u64 count;
  u32 checksum;
};
static void *work(void *param) {
  Job &w = *(Job *)param;
  pthread_mutex_lock(w.gate);
  pthread_mutex_unlock(w.gate);
  u32 input = 2148437;
  do {
    w.count += cpuBatch(w.task == 2, input);
    w.finished = now();
  } while (w.finished < *w.end && !stopped());
  w.checksum = input;
  return nullptr;
}
static double cpu(int task, int n, double seconds) {
  Job jobs[64] = {};
  pthread_t threads[64];
  double deadline;
  pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_lock(&gate);
  int created = 0;
  for (; created < n; created++) {
    jobs[created] = {&gate, task, &deadline, 0, 0, 0};
    if (pthread_create(threads + created, nullptr, work, jobs + created))
      break;
  }
  double start = now(), last = start;
  deadline = start + seconds;
  pthread_mutex_unlock(&gate);
  u64 count = 0;
  for (int i = 0; i < created; i++) {
    pthread_join(threads[i], nullptr);
    sink = jobs[i].checksum;
    if (jobs[i].finished > last)
      last = jobs[i].finished;
    count += jobs[i].count;
  }
  pthread_mutex_destroy(&gate);
  return n == created && last > start ? count / 1.e6 / (last - start) : 0;
}
extern "C" double measure(int task, int workers, double seconds) {
  if (stopped() || workers < 1 || workers > 64 || seconds <= 0)
    return 0;
  if (task >= 0 && task < 3) {
    int n = task == 0 ? 1 : workers;
    cpu(task, n, .12);
    return stopped() ? 0 : cpu(task, n, seconds);
  }
  return task >= 4 && task <= 7 ? memory(task, seconds) : 0;
}

// A pbuffer permits headless tests without a window server. Mesa can also
// expose software renderers, so return the actual renderer to the caller.
// The GUI only changes this selection while the engine is idle.
static EGLDeviceEXT devices[32];
static int selectedDevice = -1;
extern "C" int device_count() {
  EGLint n = 0;
  if ((!epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_EXT_device_enumeration") &&
       !epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_EXT_device_base")) ||
      !epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_EXT_platform_device") ||
      !eglQueryDevicesEXT(32, devices, &n))
    return 0;
  return n;
}
extern "C" int select_device(int i) {
  if (i < -1 || (i >= 0 && i >= device_count()))
    return 0;
  selectedDevice = i;
  return 1;
}
struct Context {
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLContext ctx = EGL_NO_CONTEXT;
  EGLSurface surface = EGL_NO_SURFACE;
  bool init(int w, int h) {
    if (selectedDevice >= 0) {
      display = eglGetPlatformDisplayEXT(EGL_PLATFORM_DEVICE_EXT, devices[selectedDevice], nullptr);
      if (display == EGL_NO_DISPLAY)
        return false;
    } else if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY") &&
               epoxy_has_egl_extension(EGL_NO_DISPLAY, "EGL_MESA_platform_surfaceless"))
      display =
          eglGetPlatformDisplayEXT(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    if (display == EGL_NO_DISPLAY)
      display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr) ||
        !eglBindAPI(EGL_OPENGL_API))
      return false;
    const EGLint config[] = {EGL_SURFACE_TYPE,
                             EGL_PBUFFER_BIT,
                             EGL_RENDERABLE_TYPE,
                             EGL_OPENGL_BIT,
                             EGL_RED_SIZE,
                             8,
                             EGL_GREEN_SIZE,
                             8,
                             EGL_BLUE_SIZE,
                             8,
                             EGL_NONE};
    EGLConfig chosen;
    EGLint n = 0;
    if (!eglChooseConfig(display, config, &chosen, 1, &n) || !n)
      return false;
    const EGLint size[] = {EGL_WIDTH, w, EGL_HEIGHT, h, EGL_NONE};
    surface = eglCreatePbufferSurface(display, chosen, size);
    const EGLint attrs[] = {EGL_CONTEXT_MAJOR_VERSION,
                            4,
                            EGL_CONTEXT_MINOR_VERSION,
                            3,
                            EGL_CONTEXT_OPENGL_PROFILE_MASK,
                            EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT,
                            EGL_NONE};
    ctx = eglCreateContext(display, chosen, EGL_NO_CONTEXT, attrs);
    return surface && ctx && eglMakeCurrent(display, surface, surface, ctx);
  }
  ~Context() {
    if (display != EGL_NO_DISPLAY) {
      eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (ctx)
        eglDestroyContext(display, ctx);
      if (surface)
        eglDestroySurface(display, surface);
      eglTerminate(display);
    }
    eglReleaseThread();
  }
};
static bool attach(GLuint program, GLenum stage, const char *src) {
  GLuint shader = glCreateShader(stage);
  glShaderSource(shader, 1, &src, nullptr);
  glCompileShader(shader);
  GLint ok;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[1536] = {};
    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
    fprintf(stderr, "%s\n", log);
  } else
    glAttachShader(program, shader);
  glDeleteShader(shader);
  return ok;
}
static bool use(GLuint program) {
  glLinkProgram(program);
  GLint ok;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (ok)
    glUseProgram(program);
  return ok;
}
static const char *compute = R"GLSL(#version 430
layout(local_size_x=256) in;
layout(std430,binding=0) writeonly buffer OutputData {vec4 data[];};
void main(){
 uint i=gl_GlobalInvocationID.x;
 vec4 x=fract(float(i)*vec4(.013,.021,.033,.057));
 for(int k=0;k<64;k++)x=fract(x*x.wxyz+vec4(.713,.509,.327,.911));
 data[i]=x;
}
)GLSL";
extern "C" double graphics(char *name, double seconds) {
  Context c;
  if (!c.init(1, 1))
    return 0;
  snprintf(name, 256, "%s", (const char *)glGetString(GL_RENDERER));
  if (seconds <= 0)
    return 1;
  GLuint program = glCreateProgram();
  if (!attach(program, GL_COMPUTE_SHADER, compute) || !use(program))
    return 0;
  GLuint buffer;
  glGenBuffers(1, &buffer);
  glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
  glBufferData(GL_SHADER_STORAGE_BUFFER, 4 * MiB, nullptr, GL_DYNAMIC_READ);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, buffer);
  int batches = 0;
  double start = 0;
  do {
    for (int j = 0; j < 8; j++) {
      glDispatchCompute(1024, 1, 1);
      glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT);
    }
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    u32 out[4];
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, 16, out);
    if (glGetError())
      return 0;
    sink = out[0];
    if (!start)
      start = now();
    else
      batches++;
  } while (!stopped() && now() - start < seconds);
  return batches * 8. * 262144 / 1e6 / (now() - start);
}

static const char *vertex = R"GLSL(#version 430
void main(){gl_Position=vec4(gl_VertexID==1?3:-1,gl_VertexID==2?3:-1,0,1);}
)GLSL";
#include "Orbit.h"
using Frame = void (*)(const unsigned char *, double, double);
extern "C" int orbit(int w, int h, double duration, Frame frame) {
  Context c;
  if (!c.init(w, h))
    return 0;
  GLuint program = glCreateProgram();
  if (!attach(program, GL_VERTEX_SHADER, vertex) ||
      !attach(program, GL_FRAGMENT_SHADER, fragment) || !use(program))
    return 0;
  GLuint vao;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glViewport(0, 0, w, h);
  glUniform2f(glGetUniformLocation(program, "size"), w, h);
  int loc = glGetUniformLocation(program, "clockTime");
  // A fixed-size preview keeps presentation overhead bounded at all resolutions.
  GLuint fbo, texture;
  glGenFramebuffers(1, &fbo);
  glGenTextures(1, &texture);
  glBindTexture(GL_TEXTURE_2D, texture);
  glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, 640, 360);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
  if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
    return 0;
  Pages preview(640 * 360 * 4);
  if (!preview.ptr)
    return 0;
  double start = now(), prev = start, last = 0;
  bool warm = true;
  while (!stopped()) {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glUniform1f(loc, prev - start);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glFinish();
    if (glGetError())
      return 0;
    BYTE *image = nullptr;
    if (prev - last > .05) {
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
      glBlitFramebuffer(0, 0, w, h, 0, 360, 640, 0, GL_COLOR_BUFFER_BIT, GL_LINEAR);
      glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
      glReadPixels(0, 0, 640, 360, GL_RGBA, GL_UNSIGNED_BYTE, preview.ptr);
      if (glGetError())
        return 0;
      last = prev;
      image = preview.ptr;
    }
    double t = now();
    frame(image, warm ? 0 : (t - prev) * 1000, warm ? 0 : t - start);
    prev = t;
    if (warm && t - start >= 1) {
      start = t;
      warm = false;
    }
    if (!warm && t - start >= duration)
      break;
  }
  return stopped() ? -1 : 1;
}
// One bounded, checked batch. Each caller owns its operands.
extern "C" int verify(int task) {
  if (task == 0) {
    volatile u32 seed = 123456789;
    u32 x = seed;
    for (int i = 0; i < 131072; i++)
      random32(x);
    return x == 1541073153u;
  }
  Pages memory(128 * MiB);
  if (!memory.ptr)
    return -1;
  auto words = (volatile u32 *)memory.ptr;
  u32 salt = (u32)(u64)(now() * 1000000);
  for (u32 j = 0; j < 32 * MiB; j++)
    words[j] = (j * 2654435761u) ^ salt;
  for (u32 j = 0; j < 32 * MiB; j++)
    if (words[j] != ((j * 2654435761u) ^ salt))
      return 0;
  return 1;
}

static const char *checked = R"GLSL(#version 430
layout(local_size_x=256) in;
layout(std430,binding=0) writeonly buffer OutputData {uvec4 data[];};
void main(){
 uint i=gl_GlobalInvocationID.x;
 uvec4 x=4u*i+uvec4(1,2,3,4);
 for(int k=0;k<128;k++){x^=x<<13;x^=x>>17;x^=x<<5;}
 data[i]=x;
}
)GLSL";
using Notify = void (*)();
extern "C" int verify_gpu(double seconds, Notify verified) {
  double start = now();
  Context c;
  if (!c.init(1, 1))
    return -1;
  GLuint p = glCreateProgram();
  if (!attach(p, GL_COMPUTE_SHADER, checked) || !use(p))
    return -1;
  GLuint buffer;
  glGenBuffers(1, &buffer);
  glBindBuffer(GL_SHADER_STORAGE_BUFFER, buffer);
  glBufferData(GL_SHADER_STORAGE_BUFFER, 4 * MiB, nullptr, GL_DYNAMIC_READ);
  glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, buffer);
  u32 sample = 0;
  while (now() - start < seconds && !stopped()) {
    glDispatchCompute(1024, 1, 1);
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
    u32 result[4] = {};
    glGetBufferSubData(GL_SHADER_STORAGE_BUFFER, sample * 16, 16, result);
    if (glGetError())
      return -1;
    for (u32 j = 0; j < 4; j++) {
      u32 x = sample * 4 + j + 1;
      for (int k = 0; k < 128; k++)
        random32(x);
      if (result[j] != x)
        return 0;
    }
    sample = (sample + 1031) % 262144;
    verified();
  }
  return 1;
}
