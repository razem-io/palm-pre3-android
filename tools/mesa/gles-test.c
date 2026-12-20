/*
 * Draw a few test pictures with OpenGL ES 2 off screen, save them and measure
 * the time. Runs with Mesa and with the Adreno files of the phone, so that
 * both can be compared.
 *
 * gles-test DIRECTORY [FRAMES]
 */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef __GLIBC__
#include <execinfo.h>
#include <unistd.h>
static void crash(int n)
{
    void *at[40];
    backtrace_symbols_fd(at, backtrace(at, 40), 1);
    _exit(128 + n);
}
#endif

#define W 480
#define H 800

static const char *dir;
static int frames = 60;
static int errors;

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

static GLuint shader(GLenum type, const char *text)
{
    GLuint s = glCreateShader(type);
    GLint ok;
    glShaderSource(s, 1, &text, NULL);
    glCompileShader(s);
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[500] = "";
        glGetShaderInfoLog(s, sizeof log, NULL, log);
        printf("shader: %s\n", log);
        errors++;
    }
    return s;
}

static GLuint program(const char *vs, const char *fs)
{
    GLuint p = glCreateProgram();
    GLint ok;
    glAttachShader(p, shader(GL_VERTEX_SHADER, vs));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
    glBindAttribLocation(p, 0, "pos");
    glBindAttribLocation(p, 1, "extra");
    glLinkProgram(p);
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[500] = "";
        glGetProgramInfoLog(p, sizeof log, NULL, log);
        printf("link: %s\n", log);
        errors++;
    }
    return p;
}

static void save(const char *name)
{
    static unsigned char px[W * H * 4];
    char path[300];
    unsigned sum = 0;
    FILE *f;
    memset(px, 0x55, sizeof px);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (int i = 0; i < W * H * 4; i++)
        sum = sum * 31 + px[i];
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (int y = H - 1; y >= 0; y--)
            for (int x = 0; x < W; x++)
                fwrite(px + (y * W + x) * 4, 3, 1, f);
        fclose(f);
    }
    printf("%-9s sum %08x error %x\n", name, sum, glGetError());
    fflush(stdout);
}

static void quad(float x0, float y0, float x1, float y1)
{
    static GLfloat v[8];
    static const GLfloat t[] = {0, 0, 1, 0, 0, 1, 1, 1};
    v[0] = x0, v[1] = y0, v[2] = x1, v[3] = y0;
    v[4] = x0, v[5] = y1, v[6] = x1, v[7] = y1;
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, v);
    glVertexAttribPointer(1, 2, GL_FLOAT, 0, 0, t);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

static GLuint color, tex, cube;
static GLint mvp;

static void clear(int i)
{
    glClearColor(i & 1, 0.5, 0.25, 1);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void triangle(int i)
{
    static const GLfloat v[] = {-0.8, -0.8, 0.8, -0.8, 0, 0.8};
    static const GLfloat c[] = {1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1, 1};
    glClearColor(0.1, 0.1, 0.1, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(color);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, v);
    glVertexAttribPointer(1, 4, GL_FLOAT, 0, 0, c);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

/* Like a screen of Android: pictures on top of each other, half transparent. */
static void layers(int i)
{
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(tex);
    quad(-1, -1, 1, 1);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    for (int k = 0; k < 4; k++)
        quad(-0.9 + k * 0.2, -0.9 + k * 0.2, 0.1 + k * 0.2, 0.1 + k * 0.2);
    glDisable(GL_BLEND);
}

/* Depth buffer, indices, matrices and many triangles. */
static void mesh(int i)
{
    enum { N = 48 };
    static GLfloat v[N * N * 3], c[N * N * 4];
    static GLushort e[(N - 1) * (N - 1) * 6];
    static int ready;
    if (!ready) {
        int n = 0;
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                float a = x * 2 * (float)M_PI / (N - 1), b = y * 2 * (float)M_PI / (N - 1);
                GLfloat *p = v + (y * N + x) * 3, *q = c + (y * N + x) * 4;
                p[0] = (0.6f + 0.25f * cosf(b)) * cosf(a);
                p[1] = (0.6f + 0.25f * cosf(b)) * sinf(a);
                p[2] = 0.25f * sinf(b);
                q[0] = 0.5f + 0.5f * cosf(a), q[1] = 0.5f + 0.5f * cosf(b);
                q[2] = 0.5f + 0.5f * sinf(a), q[3] = 1;
            }
        for (int y = 0; y < N - 1; y++)
            for (int x = 0; x < N - 1; x++) {
                int o = y * N + x;
                e[n++] = o, e[n++] = o + 1, e[n++] = o + N;
                e[n++] = o + 1, e[n++] = o + N + 1, e[n++] = o + N;
            }
        ready = 1;
    }
    float a = 0.7f + i * 0.05f, s = sinf(a), k = cosf(a);
    GLfloat m[16] = {1, 0, 0, 0, 0, k * 0.6f, s, 0, 0, -s * 0.6f, k, 0, 0, 0, 0, 1};
    glClearColor(0.2, 0.2, 0.3, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glUseProgram(cube);
    glUniformMatrix4fv(mvp, 1, 0, m);
    glVertexAttribPointer(0, 3, GL_FLOAT, 0, 0, v);
    glVertexAttribPointer(1, 4, GL_FLOAT, 0, 0, c);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDrawElements(GL_TRIANGLES, (N - 1) * (N - 1) * 6, GL_UNSIGNED_SHORT, e);
    glDisable(GL_DEPTH_TEST);
}

static void run(const char *name, void (*draw)(int))
{
    double t;
    draw(0);
    save(name);
    t = now();
    for (int i = 0; i < frames; i++) {
        draw(i);
        /* A pixel forces every picture to be finished. */
        unsigned char px[4];
        glReadPixels(0, 0, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    if (frames)
        printf("%-9s %.1f ms per picture\n", name, (now() - t) / frames);
}

int main(int argc, char **argv)
{
    static const EGLint want[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
        EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE};
    static const EGLint size[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE};
    static const EGLint es2[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLConfig conf;
    EGLint n = 0, major = 0, minor = 0;

#ifdef __GLIBC__
    void *warm[1];
    backtrace(warm, 1);
    signal(SIGSEGV, crash);
    signal(SIGABRT, crash);
    signal(SIGBUS, crash);
#endif
    dir = argc > 1 ? argv[1] : ".";
    if (argc > 2)
        frames = atoi(argv[2]);
    if (!eglInitialize(d, &major, &minor)) {
        printf("eglInitialize %x\n", eglGetError());
        return 1;
    }
    if (!eglChooseConfig(d, want, &conf, 1, &n) || !n) {
        printf("eglChooseConfig %x\n", eglGetError());
        return 1;
    }
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLSurface s = eglCreatePbufferSurface(d, conf, size);
    EGLContext c = eglCreateContext(d, conf, EGL_NO_CONTEXT, es2);
    if (!eglMakeCurrent(d, s, s, c)) {
        printf("eglMakeCurrent %x\n", eglGetError());
        return 1;
    }
    printf("EGL %d.%d\n%s\n%s\n%s\n", major, minor, glGetString(GL_VENDOR),
           glGetString(GL_RENDERER), glGetString(GL_VERSION));
    fflush(stdout);
    glViewport(0, 0, W, H);

    color = program("attribute vec4 pos, extra; varying vec4 c;"
                    "void main() { gl_Position = pos; c = extra; }",
                    "precision mediump float; varying vec4 c;"
                    "void main() { gl_FragColor = c; }");
    tex = program("attribute vec4 pos, extra; varying vec2 t;"
                  "void main() { gl_Position = pos; t = extra.xy; }",
                  "precision mediump float; varying vec2 t; uniform sampler2D s;"
                  "void main() { gl_FragColor = texture2D(s, t) * 0.75; }");
    cube = program("attribute vec4 pos, extra; varying vec4 c; uniform mat4 m;"
                   "void main() { gl_Position = m * pos; c = extra; }",
                   "precision mediump float; varying vec4 c;"
                   "void main() { gl_FragColor = c; }");
    mvp = glGetUniformLocation(cube, "m");

    static unsigned char px[256 * 256 * 4];
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            unsigned char *p = px + (y * 256 + x) * 4;
            int on = ((x >> 5) ^ (y >> 5)) & 1;
            p[0] = x, p[1] = y, p[2] = on ? 255 : 0, p[3] = 255;
        }
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 256, 256, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);

    run("clear", clear);
    run("triangle", triangle);
    run("layers", layers);
    run("mesh", mesh);

    eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglTerminate(d);
    printf("done, errors %d\n", errors);
    return errors != 0;
}
