/* Offscreen Adreno check. Uses the driver libraries directly, so the running
 * SurfaceFlinger keeps its software renderer. Each stage is written first. */
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

extern int main(void);
extern void __libc_init(void *,void (*)(void),int (*)(void),void *);
static void (*none[])(void)={(void (*)(void))-1,0};
void *arrays[]={none,none,none};
__asm__(".text\n.arm\n.global _start\n_start:\n mov r0,sp\n mov r1,#0\n ldr r2,=main\n ldr r3,=arrays\n b __libc_init\n.ltorg\n");

static int out;
static void say(const char *key,long value){
    char b[96];
    int n=snprintf(b,sizeof b,"%s=%ld\n",key,value);
    write(out,b,n);
}
static void text(const char *key,const char *value){
    char b[160];
    int n=snprintf(b,sizeof b,"%s=%.120s\n",key,value?value:"none");
    write(out,b,n<(int)sizeof b?n:(int)sizeof b-1);
}
static void stage(long n){say("stage",n);usleep(250000);}
static long ms(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000+t.tv_nsec/1000000;}
static void *egl,*gl;
#define E(type,name) static type (*p_##name)()
#define LOAD(lib,name) if(!(*(void **)&p_##name=dlsym(lib,#name))){text("missing",#name);_exit(3);}
E(EGLDisplay,eglGetDisplay);E(EGLBoolean,eglInitialize);E(EGLBoolean,eglChooseConfig);E(EGLSurface,eglCreatePbufferSurface);
E(EGLContext,eglCreateContext);E(EGLBoolean,eglMakeCurrent);E(EGLint,eglGetError);E(EGLBoolean,eglTerminate);
E(const GLubyte *,glGetString);E(GLenum,glGetError);E(GLuint,glCreateShader);E(GLuint,glCreateProgram);
E(void,glShaderSource);E(void,glCompileShader);E(void,glGetShaderiv);E(void,glAttachShader);E(void,glLinkProgram);
E(void,glGetProgramiv);E(void,glUseProgram);E(void,glBindAttribLocation);E(void,glVertexAttribPointer);
E(void,glEnableVertexAttribArray);E(void,glDrawArrays);E(void,glReadPixels);E(void,glFinish);E(void,glClear);
static void (*p_glClearColor)(GLfloat,GLfloat,GLfloat,GLfloat);
static void (*p_glViewport)(GLint,GLint,GLsizei,GLsizei);

static GLuint shader(GLenum type,const char *s){
    GLuint id=p_glCreateShader(type);
    GLint ok=0;
    p_glShaderSource(id,1,&s,NULL);
    p_glCompileShader(id);
    p_glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){say("shader",type);_exit(6);}
    return id;
}
static long pixel(int x,int y){
    unsigned char c[4]={0};
    p_glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,c);
    return c[0]<<16|c[1]<<8|c[2];
}
int main(void){
    out=open("/data/rib-gpu",O_WRONLY|O_APPEND|O_SYNC);
    if(out<0)return 1;
    alarm(40);
    stage(1);
    int fd=open("/dev/kgsl-3d0",O_RDWR);
    say("device",fd>=0);
    if(fd<0)return 2;
    close(fd);
    stage(2);
    if(!(egl=dlopen("/system/lib/egl/libEGL_adreno200.so",RTLD_NOW)) || !(gl=dlopen("/system/lib/egl/libGLESv2_adreno200.so",RTLD_NOW))){
        text("library",dlerror());return 3;
    }
    LOAD(egl,eglGetDisplay)LOAD(egl,eglInitialize)LOAD(egl,eglChooseConfig)LOAD(egl,eglCreatePbufferSurface)
    LOAD(egl,eglCreateContext)LOAD(egl,eglMakeCurrent)LOAD(egl,eglGetError)LOAD(egl,eglTerminate)
    LOAD(gl,glGetString)LOAD(gl,glGetError)LOAD(gl,glCreateShader)LOAD(gl,glCreateProgram)LOAD(gl,glShaderSource)
    LOAD(gl,glCompileShader)LOAD(gl,glGetShaderiv)LOAD(gl,glAttachShader)LOAD(gl,glLinkProgram)LOAD(gl,glGetProgramiv)
    LOAD(gl,glUseProgram)LOAD(gl,glBindAttribLocation)LOAD(gl,glVertexAttribPointer)LOAD(gl,glEnableVertexAttribArray)
    LOAD(gl,glDrawArrays)LOAD(gl,glReadPixels)LOAD(gl,glFinish)LOAD(gl,glClear)LOAD(gl,glClearColor)LOAD(gl,glViewport)
    stage(3);
    EGLint major=0,minor=0,count=0;
    EGLDisplay d=p_eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if(!p_eglInitialize(d,&major,&minor)){say("initialize",p_eglGetError());return 4;}
    say("egl",major*10+minor);
    stage(4);
    static const EGLint want[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    static const EGLint size[]={EGL_WIDTH,480,EGL_HEIGHT,800,EGL_NONE},version[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLConfig config;
    if(!p_eglChooseConfig(d,want,&config,1,&count) || count<1){say("config",p_eglGetError());return 5;}
    EGLSurface s=p_eglCreatePbufferSurface(d,config,size);
    EGLContext c=p_eglCreateContext(d,config,EGL_NO_CONTEXT,version);
    if(!p_eglMakeCurrent(d,s,s,c)){say("current",p_eglGetError());return 5;}
    text("renderer",(const char *)p_glGetString(GL_RENDERER));
    text("version",(const char *)p_glGetString(GL_VERSION));
    stage(5);
    p_glViewport(0,0,480,800);
    p_glClearColor(0,0,1,1);
    p_glClear(GL_COLOR_BUFFER_BIT);
    say("blue",pixel(10,790));
    stage(6);
    GLuint program=p_glCreateProgram();
    p_glAttachShader(program,shader(GL_VERTEX_SHADER,"attribute vec4 p;void main(){gl_Position=p;}"));
    p_glAttachShader(program,shader(GL_FRAGMENT_SHADER,"precision mediump float;void main(){gl_FragColor=vec4(0.0,1.0,0.0,1.0);}"));
    p_glBindAttribLocation(program,0,"p");
    p_glLinkProgram(program);
    GLint linked=0;
    p_glGetProgramiv(program,GL_LINK_STATUS,&linked);
    say("linked",linked);
    p_glUseProgram(program);
    static const GLfloat v[]={-1,-1,1,-1,-1,1};
    p_glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,0,v);
    p_glEnableVertexAttribArray(0);
    stage(7);
    p_glDrawArrays(GL_TRIANGLES,0,3);
    long inside=pixel(20,20),outside=pixel(470,790);
    say("inside",inside);say("outside",outside);say("glerror",p_glGetError());
    stage(8);
    long begin=ms();
    for(int i=0;i<120;i++){p_glClear(GL_COLOR_BUFFER_BIT);p_glDrawArrays(GL_TRIANGLES,0,3);p_glFinish();}
    say("frames120_ms",ms()-begin);
    p_eglTerminate(d);
    say("ok",inside==0x00ff00 && outside==0x0000ff);
    return 0;
}
