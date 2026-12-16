/* Textured local Overwatch meshes. Own GL state; resynchronize Halo after draws. */
#include "platform.h"
#include "xgpu.h"
#include <SDL3/SDL.h>
#define glDeleteProgram(p) ((PFNGLDELETEPROGRAMPROC)SDL_GL_GetProcAddress("glDeleteProgram"))(p)
#define glDeleteVertexArrays(n,p) ((PFNGLDELETEVERTEXARRAYSPROC)SDL_GL_GetProcAddress("glDeleteVertexArrays"))(n,p)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

struct hm_part { GLuint texture, buffer, vao; unsigned int count; };
struct hm_mesh { int tried; unsigned int parts,frames,fps; struct hm_part part[32]; };
#define HM_MESHES 12
static struct hm_mesh meshes[HM_MESHES];
static GLuint program;
static GLint matrix_uniform,phase_uniform,light_uniform;
static const char *vs_source="#version 330 core\nlayout(location=0)in vec3 p;layout(location=1)in vec3 n;layout(location=2)in vec2 uv;layout(location=3)in vec3 p1;layout(location=4)in vec3 n1;uniform vec4 m[4];uniform float phase;uniform vec4 lightdir;out vec2 tex;out float light;void main(){vec3 v=mix(p,p1,phase);gl_Position=m[0]*v.x+m[1]*v.y+m[2]*v.z+m[3];tex=uv;vec3 nn=normalize(mix(n,n1,phase));float ndl=max(dot(nn,normalize(lightdir.xyz)),0.0);float hemi=.5+.5*nn.z;light=.28+.52*ndl+.30*hemi;}";
static const char *fs_source="#version 330 core\nin vec2 tex;in float light;uniform sampler2D diffuse;out vec4 color;void main(){vec4 t=texture(diffuse,tex);if(t.a<.25)discard;color=vec4(t.rgb*light,t.a);}";
static GLuint compile(GLenum kind,const char *source){
    GLint ok;char log[1024];GLuint shader=glCreateShader(kind);glShaderSource(shader,1,&source,NULL);glCompileShader(shader);glGetShaderiv(shader,GL_COMPILE_STATUS,&ok);
    if(!ok){glGetShaderInfoLog(shader,sizeof(log),NULL,log);fprintf(stderr,"[HM_ASSET] shader error %s\n",log);glDeleteShader(shader);return 0;}return shader;
}
static int setup(void){
    GLuint vs,fs;GLint ok;
    if(program)return 1;vs=compile(GL_VERTEX_SHADER,vs_source);fs=compile(GL_FRAGMENT_SHADER,fs_source);if(!vs||!fs)return 0;
    program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);glDeleteShader(vs);glDeleteShader(fs);glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok){glDeleteProgram(program);program=0;return 0;}matrix_uniform=glGetUniformLocation(program,"m");phase_uniform=glGetUniformLocation(program,"phase");light_uniform=glGetUniformLocation(program,"lightdir");return 1;
}
static int read32(FILE *f,unsigned int *x){return fread(x,4,1,f)==1;}
static void unload(struct hm_mesh *m){unsigned int i;for(i=0;i<32;i++){if(m->part[i].texture)glDeleteTextures(1,&m->part[i].texture);if(m->part[i].buffer)glDeleteBuffers(1,&m->part[i].buffer);if(m->part[i].vao)glDeleteVertexArrays(1,&m->part[i].vao);}m->parts=0;}
static int load(struct hm_mesh *m,int which){
    static const char *names[HM_MESHES]={"mercy","hanzo","hanzo1p","hanzo1p_raise","hanzo1p_idle","hanzo1p_draw","hanzo1p_hold","hanzo1p_release","hanzo1p_melee","hanzo1p_climb","hanzo1p_lunge","hanzo1p_ult"};char path[1024],magic[4];const char *root=getenv("HALO_DATA_ROOT");FILE *f;unsigned int i;
    if(m->tried)return m->parts!=0;m->tried=1;
    snprintf(path,sizeof(path),"%s/heroes/%s.hmm",root?root:".",names[which]);f=fopen(path,"rb");if(!f){fprintf(stderr,"[HM_ASSET] Missing %s\n",path);return 0;}
    if(fread(magic,1,4,f)!=4||memcmp(magic,"HMM2",4)||!read32(f,&m->parts)||m->parts>32||!m->parts||!read32(f,&m->frames)||!m->frames||m->frames>120||!read32(f,&m->fps)||m->fps>120)goto fail;
    for(i=0;i<m->parts;i++){
        unsigned int w,h;size_t bytes;unsigned char *pixels;float *vertices;struct hm_part *p=&m->part[i];
        if(!read32(f,&p->count)||!p->count||p->count>500000||p->count%3||!read32(f,&w)||!read32(f,&h)||!w||!h||w>2048||h>2048)goto fail;
        bytes=(size_t)w*h*4;pixels=malloc(bytes);if(!pixels)goto fail;if(fread(pixels,1,bytes,f)!=bytes){free(pixels);goto fail;}
        glGenTextures(1,&p->texture);glBindTexture(GL_TEXTURE_2D,p->texture);glPixelStorei(GL_UNPACK_ALIGNMENT,1);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);free(pixels);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);glGenerateMipmap(GL_TEXTURE_2D);
        bytes=(size_t)p->count*m->frames*32;if(bytes>256*1024*1024)goto fail;vertices=malloc(bytes);if(!vertices)goto fail;if(fread(vertices,1,bytes,f)!=bytes){free(vertices);goto fail;}
        glGenBuffers(1,&p->buffer);glBindBuffer(GL_ARRAY_BUFFER,p->buffer);glBufferData(GL_ARRAY_BUFFER,bytes,vertices,GL_STATIC_DRAW);free(vertices);glGenVertexArrays(1,&p->vao);
    }
    if(fgetc(f)!=EOF)goto fail;fclose(f);fprintf(stderr,"[HM_ASSET] Loaded actual %s parts=%u frames=%u\n",names[which],m->parts,m->frames);return 1;
fail: fclose(f);unload(m);fprintf(stderr,"[HM_ASSET] Invalid or incomplete mesh pack %s\n",path);return 0;
}
void hm_mesh_draw(int which,const float *columns,float seconds,int first_person){
    struct hm_mesh *m;GLint vao,array,active,sampler;unsigned int i,frame,next;float phase;
    if(which<0||which>=HM_MESHES)return;m=&meshes[which];
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&array);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_SAMPLER_BINDING,&sampler);
    if(!setup()||!load(m,which))goto done;
    phase=fmodf(fmaxf(0,seconds)*(float)m->fps,(float)m->frames);frame=(unsigned int)phase;next=(frame+1)%m->frames;phase-=frame;
    glUseProgram(program);glUniform4fv(matrix_uniform,4,columns);glUniform1f(phase_uniform,phase);
    {/* first person: key light from above and behind the viewer (mesh space x forward, z up);
        world models: sun-like light from above */
     float l1[4]={-.55f,.25f,.80f,0},l3[4]={.35f,.30f,.88f,0};glUniform4fv(light_uniform,1,first_person?l1:l3);}glUniform1i(glGetUniformLocation(program,"diffuse"),0);
    glDisable(GL_CULL_FACE);glDisable(GL_STENCIL_TEST);glDisable(GL_POLYGON_OFFSET_FILL);glDisable(GL_SCISSOR_TEST);glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LEQUAL);glDepthMask(GL_TRUE);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);glDepthRange(0,first_person?.08:1);glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);glBlendEquation(GL_FUNC_ADD);glBindSampler(0,0);
    for(i=0;i<m->parts;i++){
        struct hm_part *p=&m->part[i];uintptr_t a=(uintptr_t)frame*p->count*32,b=(uintptr_t)next*p->count*32;
        glBindVertexArray(p->vao);glBindBuffer(GL_ARRAY_BUFFER,p->buffer);glBindTexture(GL_TEXTURE_2D,p->texture);
        glEnableVertexAttribArray(0);glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,32,(void*)a);
        glEnableVertexAttribArray(1);glVertexAttribPointer(1,3,GL_FLOAT,GL_FALSE,32,(void*)(a+12));
        glEnableVertexAttribArray(2);glVertexAttribPointer(2,2,GL_FLOAT,GL_FALSE,32,(void*)(a+24));
        glEnableVertexAttribArray(3);glVertexAttribPointer(3,3,GL_FLOAT,GL_FALSE,32,(void*)b);
        glEnableVertexAttribArray(4);glVertexAttribPointer(4,3,GL_FLOAT,GL_FALSE,32,(void*)(b+12));
        glDrawArrays(GL_TRIANGLES,0,p->count);
    }
done: glBindVertexArray(vao);glBindBuffer(GL_ARRAY_BUFFER,array);glBindSampler(0,sampler);glActiveTexture(active);xgpu_gl_state_invalidate();
}

/* Clip length in seconds, or 0 if the pack is missing. Loads on first use (render thread). */
float hm_mesh_duration(int which){
    struct hm_mesh *m;
    if(which<0||which>=HM_MESHES)return 0;m=&meshes[which];
    if(!setup()||!load(m,which)||!m->fps)return 0;
    return m->frames>1?(float)(m->frames-1)/(float)m->fps:0.0001f;
}
/* Wall-clock seconds for smooth viewmodel animation between 30 Hz game ticks. */
double hm_now(void){return (double)SDL_GetTicksNS()/1e9;}

/* Run fn with Halo's GL bindings saved and restored around it: loading a pack binds its own buffers,
   vertex arrays and textures, and Halo's renderer must not draw with those left bound (preloading
   the packs outside a draw call crashed the driver). */
void hm_gl_guarded(void (*fn)(void)){
    GLint vao,array,active,sampler,prog,tex;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&vao);glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&array);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
    glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_SAMPLER_BINDING,&sampler);glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);glGetIntegerv(GL_CURRENT_PROGRAM,&prog);
    fn();
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,(GLuint)tex);glUseProgram((GLuint)prog);
    glBindVertexArray((GLuint)vao);glBindBuffer(GL_ARRAY_BUFFER,(GLuint)array);glBindSampler(0,(GLuint)sampler);glActiveTexture((GLenum)active);
    xgpu_gl_state_invalidate();
}
