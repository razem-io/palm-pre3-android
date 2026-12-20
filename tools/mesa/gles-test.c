/*
 * Draw a few test pictures with OpenGL ES 2 off screen, save them and measure
 * the time. Runs with Mesa and with the Adreno files of the phone, so that
 * both can be compared.
 *
 * gles-test DIRECTORY [FRAMES [REPEATS]]
 *
 * With REPEATS every picture is drawn that often and compared with the first
 * one, as all of them have to be the same.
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
static int frames = 60, repeats;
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

static void store(const char *name, const unsigned char *px)
{
    char path[300];
    FILE *f;
    snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
    f = fopen(path, "wb");
    if (f) {
        fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (int y = H - 1; y >= 0; y--)
            for (int x = 0; x < W; x++)
                fwrite(px + (y * W + x) * 4, 3, 1, f);
        fclose(f);
    }
}

static void save(const char *name)
{
    static unsigned char px[W * H * 4];
    unsigned sum = 0;
    memset(px, 0x55, sizeof px);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
    for (int i = 0; i < W * H * 4; i++)
        sum = sum * 31 + px[i];
    store(name, px);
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

/* Like a list of Android: backgrounds from one small buffer and text, whose
 * squares share a list of indices, all in front of each other. */
static GLint rect;
static GLuint flat;
static void list(int i)
{
    enum { MOST = 40 };
    static GLuint unit, order;
    static GLfloat v[MOST * 4 * 4];
    if (!unit) {
        static const GLfloat u[] = {0, 0, 1, 0, 0, 1, 1, 1};
        GLushort e[MOST * 6];
        for (int k = 0; k < MOST; k++) {
            static const int o[] = {0, 1, 2, 2, 1, 3};
            for (int n = 0; n < 6; n++)
                e[k * 6 + n] = k * 4 + o[n];
        }
        glGenBuffers(1, &unit);
        glBindBuffer(GL_ARRAY_BUFFER, unit);
        glBufferData(GL_ARRAY_BUFFER, sizeof u, u, GL_STATIC_DRAW);
        glGenBuffers(1, &order);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, order);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof e, e, GL_STATIC_DRAW);
    }
    glClearColor(0.9, 0.9, 0.9, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, order);
    for (int row = 0; row < 24; row++) {
        float y = 0.95f - row * 0.08f;
        glUseProgram(flat);
        glDisableVertexAttribArray(1);
        glBindBuffer(GL_ARRAY_BUFFER, unit);
        glVertexAttribPointer(0, 2, GL_FLOAT, 0, 0, 0);
        glUniform4f(rect, -0.95f, y, 1.9f - row * 0.03f, -0.07f);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

        int n = 1 + (row * 17) % MOST;
        for (int k = 0; k < n; k++)
            for (int c = 0; c < 4; c++) {
                GLfloat *p = v + (k * 4 + c) * 4;
                p[0] = -0.9f + (k + (c & 1) * 0.8f) * 0.045f;
                p[1] = y - 0.01f - (c >> 1) * 0.05f;
                p[2] = ((k & 7) + (c & 1)) / 8.0f, p[3] = ((row & 7) + (c >> 1)) / 8.0f;
            }
        glUseProgram(tex);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, v);
        glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, v + 2);
        glDrawElements(GL_TRIANGLES, n * 6, GL_UNSIGNED_SHORT, 0);
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

/* Android puts its windows together from fans of four, */
static void fan(float x0, float y0, float x1, float y1)
{
    static GLfloat v[16];
    GLfloat n[16] = {x0, y0, 0, 0, x0, y1, 0, 1, x1, y1, 1, 1, x1, y0, 1, 0};
    memcpy(v, n, sizeof v);
    glVertexAttribPointer(0, 2, GL_FLOAT, 0, 16, v);
    glVertexAttribPointer(1, 2, GL_FLOAT, 0, 16, v + 2);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
}

static void fans(int i)
{
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(tex);
    fan(-1, 1, 1, -1);
    fan(-1, 1, 1, 0.9);
    fan(-0.5, 0.5, 0.7, -0.3);
    fan(-1, -0.8, 1, -1);
}

/* and some of them are much larger than the screen. */
static void large(int i)
{
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glUseProgram(tex);
    quad(-1.7, -1.4, 2.6, 1.3);
    quad(-9, -0.2, 9, 0.1);
    quad(0.2, -12, 0.4, 14);
}

static void repeat(const char *name, void (*draw)(int))
{
    static unsigned first[W * H], px[W * H];
    int bad = 0;
    for (int n = 0; n <= repeats; n++) {
        int count = 0, x0 = W, y0 = H, x1 = 0, y1 = 0;
        draw(0);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, n ? px : first);
        for (int i = 0; n && i < W * H; i++)
            if (px[i] != first[i]) {
                int x = i % W, y = H - 1 - i / W;
                count++;
                x0 = x < x0 ? x : x0, x1 = x > x1 ? x : x1;
                y0 = y < y0 ? y : y0, y1 = y > y1 ? y : y1;
            }
        if (count && !bad) {
            char other[40];
            snprintf(other, sizeof other, "%s-other", name);
            store(other, (unsigned char *)px);
        }
        if (count && ++bad <= 4)
            printf("%-9s %d: %d pixels in %d,%d-%d,%d\n", name, n, count, x0, y0, x1, y1);
    }
    printf("%-9s %d of %d differ\n", name, bad, repeats);
    fflush(stdout);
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
    if (repeats)
        repeat(name, draw);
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
    if (argc > 3)
        repeats = atoi(argv[3]);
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
    flat = program("attribute vec4 pos; uniform vec4 r;"
                   "void main() { gl_Position = vec4(pos.xy * r.zw + r.xy, 0, 1); }",
                   "void main() { gl_FragColor = vec4(1, 1, 0.8, 1); }");
    rect = glGetUniformLocation(flat, "r");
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
    run("list", list);
    run("fans", fans);
    run("large", large);

    eglMakeCurrent(d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglTerminate(d);
    printf("done, errors %d\n", errors);
    return errors != 0;
}
