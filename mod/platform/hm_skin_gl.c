/* GPU skinning for Overwatch characters: one mesh (.hms) + bone animations (.hma) from the
   user's local extract. Bone palettes live in a float texture (3 texels per bone per frame). */
#include "platform.h"
#include "xgpu.h"
#include <SDL3/SDL.h>
#define glDeleteProgram(p) ((PFNGLDELETEPROGRAMPROC)SDL_GL_GetProcAddress("glDeleteProgram"))(p)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif

#define SK_CHARS 6
#define SK_CLIPS 24
struct sk_part { GLuint texture, buffer, vao; unsigned int count; };
struct sk_clip { char name[32]; int tried; GLuint palette; unsigned int frames, fps; float *cpu; };
struct sk_char { char name[32]; int tried; unsigned int parts, bones; struct sk_part part[32]; struct sk_clip clip[SK_CLIPS]; int nclips; };
static struct sk_char chars[SK_CHARS];
static int nchars;
static GLuint program;
static GLint u_m, u_f0, u_f1, u_phase, u_light, u_tex, u_pal, u_fx;

static const char *vs_src =
"#version 330 core\n"
"layout(location=0)in vec3 p;layout(location=1)in vec3 n;layout(location=2)in vec2 uv;layout(location=3)in vec4 bi;layout(location=4)in vec4 bw;\n"
"uniform vec4 m[4];uniform int f0;uniform int f1;uniform float phase;uniform vec4 lightdir;uniform sampler2D pal;\n"
"out vec2 tex;out float light;out float vw;\n"
"vec3 xf(int b,int f,vec4 v){vec4 r0=texelFetch(pal,ivec2(b*3,f),0),r1=texelFetch(pal,ivec2(b*3+1,f),0),r2=texelFetch(pal,ivec2(b*3+2,f),0);return vec3(dot(r0,v),dot(r1,v),dot(r2,v));}\n"
"vec3 skin(int f,vec4 v){return xf(int(bi.x),f,v)*bw.x+xf(int(bi.y),f,v)*bw.y+xf(int(bi.z),f,v)*bw.z+xf(int(bi.w),f,v)*bw.w;}\n"
"void main(){vec3 v=mix(skin(f0,vec4(p,1)),skin(f1,vec4(p,1)),phase);vec3 nn=normalize(mix(skin(f0,vec4(n,0)),skin(f1,vec4(n,0)),phase));\n"
"gl_Position=m[0]*v.x+m[1]*v.y+m[2]*v.z+m[3];vw=gl_Position.w;tex=uv;float ndl=max(dot(nn,normalize(lightdir.xyz)),0.0);light=.28+.52*ndl+.30*(.5+.5*nn.z);}\n";
static const char *fs_src = "#version 330 core\nin vec2 tex;in float light;in float vw;uniform sampler2D diffuse;uniform int fx;out vec4 color;void main(){vec4 t=texture(diffuse,tex);if(fx==1){color=vec4(t.rgb*t.a*0.55*smoothstep(0.4,2.5,vw),1.0);return;}if(t.a<.25)discard;color=vec4(t.rgb*light,t.a);}";

static GLuint compile(GLenum kind, const char *src){
    GLint ok; char log[1024]; GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &src, NULL); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if(!ok){ glGetShaderInfoLog(s, sizeof(log), NULL, log); fprintf(stderr, "[HM_SKIN] shader error %s\n", log); return 0; }
    return s;
}
static int setup(void){
    static int tried; GLuint vs, fs; GLint ok;
    if(program) return 1; if(tried) return 0; tried = 1;
    vs = compile(GL_VERTEX_SHADER, vs_src); fs = compile(GL_FRAGMENT_SHADER, fs_src); if(!vs || !fs) return 0;
    program = glCreateProgram(); glAttachShader(program, vs); glAttachShader(program, fs); glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &ok); if(!ok){ fprintf(stderr, "[HM_SKIN] link failed\n"); program = 0; return 0; }
    u_m = glGetUniformLocation(program, "m"); u_f0 = glGetUniformLocation(program, "f0"); u_f1 = glGetUniformLocation(program, "f1");
    u_phase = glGetUniformLocation(program, "phase"); u_light = glGetUniformLocation(program, "lightdir");
    u_tex = glGetUniformLocation(program, "diffuse"); u_pal = glGetUniformLocation(program, "pal"); u_fx = glGetUniformLocation(program, "fx");
    return 1;
}
static int read32(FILE *f, unsigned int *x){ return fread(x, 4, 1, f) == 1; }
static const char *root(void){ const char *r = getenv("HALO_DATA_ROOT"); return r ? r : "."; }
static struct sk_char *load_char(const char *name){
    int i; struct sk_char *c; char path[1024], magic[4]; FILE *f; unsigned int k;
    for(i = 0; i < nchars; i++) if(!strcmp(chars[i].name, name)) return chars[i].parts ? &chars[i] : NULL;
    if(nchars >= SK_CHARS) return NULL;
    c = &chars[nchars++]; memset(c, 0, sizeof(*c)); snprintf(c->name, sizeof(c->name), "%s", name);
    snprintf(path, sizeof(path), "%s/heroes/%s.hms", root(), name); f = fopen(path, "rb");
    if(!f){ fprintf(stderr, "[HM_SKIN] missing %s\n", path); return NULL; }
    if(fread(magic, 1, 4, f) != 4 || memcmp(magic, "HMS1", 4) || !read32(f, &c->parts) || !read32(f, &c->bones) || c->parts > 32 || c->bones > 1024) goto fail;
    for(k = 0; k < c->parts; k++){
        struct sk_part *p = &c->part[k]; unsigned int w, h; size_t bytes; unsigned char *px; float *v;
        if(!read32(f, &p->count) || !read32(f, &w) || !read32(f, &h) || !p->count || p->count > 2000000 || w > 4096 || h > 4096) goto fail;
        bytes = (size_t)w * h * 4; px = malloc(bytes); if(!px || fread(px, 1, bytes, f) != bytes){ free(px); goto fail; }
        glGenTextures(1, &p->texture); glBindTexture(GL_TEXTURE_2D, p->texture); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); free(px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT); glGenerateMipmap(GL_TEXTURE_2D);
        bytes = (size_t)p->count * 64; v = malloc(bytes); if(!v || fread(v, 1, bytes, f) != bytes){ free(v); goto fail; }
        glGenBuffers(1, &p->buffer); glBindBuffer(GL_ARRAY_BUFFER, p->buffer); glBufferData(GL_ARRAY_BUFFER, bytes, v, GL_STATIC_DRAW); free(v);
        glGenVertexArrays(1, &p->vao); glBindVertexArray(p->vao);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 64, (void *)0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 64, (void *)12);
        glEnableVertexAttribArray(2); glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 64, (void *)24);
        glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE, 64, (void *)32);
        glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, 64, (void *)48);
    }
    fclose(f); fprintf(stderr, "[HM_SKIN] loaded %s parts=%u bones=%u\n", name, c->parts, c->bones); return c;
fail:
    fclose(f); c->parts = 0; fprintf(stderr, "[HM_SKIN] invalid %s\n", path); return NULL;
}
static struct sk_clip *load_clip(struct sk_char *c, const char *clip){
    int i; struct sk_clip *k; char path[1024], magic[4]; FILE *f; unsigned int bones; size_t n; float *data;
    for(i = 0; i < c->nclips; i++) if(!strcmp(c->clip[i].name, clip)) return c->clip[i].palette ? &c->clip[i] : NULL;
    if(c->nclips >= SK_CLIPS) return NULL;
    k = &c->clip[c->nclips++]; memset(k, 0, sizeof(*k)); snprintf(k->name, sizeof(k->name), "%s", clip);
    snprintf(path, sizeof(path), "%s/heroes/%s_%s.hma", root(), c->name, clip); f = fopen(path, "rb");
    if(!f){ fprintf(stderr, "[HM_SKIN] missing %s\n", path); return NULL; }
    if(fread(magic, 1, 4, f) != 4 || memcmp(magic, "HMA1", 4) || !read32(f, &bones) || !read32(f, &k->frames) || !read32(f, &k->fps) ||
       bones != c->bones || !k->frames || k->frames > 4096 || !k->fps){ fclose(f); fprintf(stderr, "[HM_SKIN] bad clip %s\n", path); return NULL; }
    n = (size_t)bones * 12 * k->frames; data = malloc(n * 4);
    if(!data || fread(data, 4, n, f) != n){ free(data); fclose(f); return NULL; }
    fclose(f);
    glGenTextures(1, &k->palette); glBindTexture(GL_TEXTURE_2D, k->palette); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, (GLsizei)(bones * 3), (GLsizei)k->frames, 0, GL_RGBA, GL_FLOAT, data); k->cpu = data; /* kept for attachment points */
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    fprintf(stderr, "[HM_SKIN] clip %s_%s frames=%u\n", c->name, clip, k->frames);
    return k;
}
/* Length of a clip in seconds (0 if missing). */
float hm_skin_duration(const char *character, const char *clip){
    struct sk_char *c; struct sk_clip *k;
    if(!setup() || !(c = load_char(character)) || !(k = load_clip(c, clip))) return 0;
    return k->frames > 1 ? (float)(k->frames - 1) / k->fps : 0.0001f;
}
/* Draw a character posed at `seconds` into the clip; loop or hold the last frame. */
int hm_skin_draw(const char *character, const char *clip, const float *columns, float seconds, int loop, int first_person){
    struct sk_char *c; struct sk_clip *k; GLint vao, array, active, sampler; float ph, l1[4] = {-.55f,.25f,.8f,0}, l3[4] = {.35f,.3f,.88f,0};
    unsigned int i, f0, f1; int ok = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array); glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_SAMPLER_BINDING, &sampler);
    if(!setup() || !(c = load_char(character)) || !(k = load_clip(c, clip))) goto done;
    ph = fmaxf(0, seconds) * k->fps;
    if(loop) ph = fmodf(ph, (float)k->frames); else if(ph > k->frames - 1) ph = (float)(k->frames - 1);
    f0 = (unsigned int)ph; f1 = loop ? (f0 + 1) % k->frames : (f0 + 1 < k->frames ? f0 + 1 : f0); ph -= f0;
    glUseProgram(program); glUniform4fv(u_m, 4, columns); glUniform1i(u_f0, (GLint)f0); glUniform1i(u_f1, (GLint)f1); glUniform1f(u_phase, ph);
    glUniform4fv(u_light, 1, first_person == 1 ? l1 : l3); glUniform1i(u_tex, 0); glUniform1i(u_pal, 1); glUniform1i(u_fx, first_person == 2);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, k->palette); glBindSampler(1, 0); glActiveTexture(GL_TEXTURE0); glBindSampler(0, 0);
    glDisable(GL_CULL_FACE); glDisable(GL_STENCIL_TEST); glDisable(GL_POLYGON_OFFSET_FILL); glDisable(GL_SCISSOR_TEST);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(first_person == 2 ? GL_FALSE : GL_TRUE); glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthRange(0, first_person == 1 ? .08 : 1); glEnable(GL_BLEND); glBlendEquation(GL_FUNC_ADD);
    if(first_person == 2) glBlendFunc(GL_ONE, GL_ONE); else glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);   /* 2 = additive effect (spirit dragons) */
    for(i = 0; i < c->parts; i++){ glBindVertexArray(c->part[i].vao); glBindTexture(GL_TEXTURE_2D, c->part[i].texture); glDrawArrays(GL_TRIANGLES, 0, c->part[i].count); }
    glDepthRange(0, 1); glDepthMask(GL_TRUE); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); ok = 1;
done:
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, array); glBindSampler(0, sampler); glActiveTexture(active); xgpu_gl_state_invalidate();
    return ok;
}

/* Model-space position of a point carried by one bone (e.g. Mercy's staff tip), at the same
   frame blend hm_skin_draw uses. heroes/<name>.tip holds "bone x y z" in that bone's rest space. */
int hm_skin_tip(const char *character, const char *clip, float seconds, int loop, float out[3]){
    static struct { char name[32]; int ok, bone; float p[3]; } tips[SK_CHARS]; static int ntips;
    struct sk_char *c; struct sk_clip *k; int i, r; float ph, a, *m0, *m1, m[12]; unsigned int f0, f1;
    for(i = 0; i < ntips && strcmp(tips[i].name, character); i++);
    if(i == ntips){
        char path[1024]; FILE *f; if(ntips >= SK_CHARS) return 0;
        snprintf(tips[i].name, sizeof(tips[i].name), "%s", character); tips[i].ok = 0; ntips++;
        snprintf(path, sizeof(path), "%s/heroes/%s.tip", root(), character);
        if((f = fopen(path, "r"))){ tips[i].ok = fscanf(f, "%d %f %f %f", &tips[i].bone, &tips[i].p[0], &tips[i].p[1], &tips[i].p[2]) == 4; fclose(f); }
    }
    if(!tips[i].ok || !setup() || !(c = load_char(character)) || !(k = load_clip(c, clip)) || !k->cpu || tips[i].bone < 0 || (unsigned int)tips[i].bone >= c->bones) return 0;
    ph = fmaxf(0, seconds) * k->fps;
    if(loop) ph = fmodf(ph, (float)k->frames); else if(ph > k->frames - 1) ph = (float)(k->frames - 1);
    f0 = (unsigned int)ph; f1 = loop ? (f0 + 1) % k->frames : (f0 + 1 < k->frames ? f0 + 1 : f0); a = ph - f0;
    m0 = k->cpu + ((size_t)f0 * c->bones + tips[i].bone) * 12; m1 = k->cpu + ((size_t)f1 * c->bones + tips[i].bone) * 12;
    for(r = 0; r < 12; r++) m[r] = m0[r] + (m1[r] - m0[r]) * a;
    for(r = 0; r < 3; r++) out[r] = m[r*4] * tips[i].p[0] + m[r*4+1] * tips[i].p[1] + m[r*4+2] * tips[i].p[2] + m[r*4+3];
    return 1;
}

/* Caduceus Staff beam: a camera-facing ribbon from a to b (world space), additive, with a
   bright core, soft glow and energy pulses running toward the target. */
static GLuint beam_prog, beam_vao, beam_vbo;
static GLint ub_m, ub_a, ub_b, ub_cam, ub_col, ub_time, ub_width;
#define BEAM_SEGS 48
/* beams drawn through walls (Sonic Arrow's reveal) while set */
static int beam_xray;
void hm_beam_xray(int on){ beam_xray = on; }
int hm_beam_draw(const float *columns, const float a[3], const float b[3], const float cam[3], const float color[4], float time, float width){
    static int tried; GLint vao, array, prog; float A[4], B[4], E[4];
    if(!beam_prog){
        static const char *vs =
        "#version 330 core\nlayout(location=0)in vec2 q;uniform vec4 m[4];uniform vec4 a;uniform vec4 b;uniform vec4 cam;uniform float time;uniform float width;\n"
        "out vec2 uv;void main(){vec3 d=b.xyz-a.xyz;vec3 p=a.xyz+d*q.x;vec3 side=normalize(cross(d,p-cam.xyz));\n"
        "float sway=sin(q.x*9.0-time*7.0)*0.25*width*sin(q.x*3.14159);vec3 up=normalize(cross(side,d));\n"
        "p+=side*(q.y*width*(0.55+0.45*sin(q.x*3.14159)))+up*sway;uv=q;gl_Position=m[0]*p.x+m[1]*p.y+m[2]*p.z+m[3];}\n";
        static const char *fs =
        "#version 330 core\nin vec2 uv;uniform vec4 col;uniform float time;out vec4 o;\n"
        "void main(){float r=abs(uv.y);float core=exp(-r*r*40.0);float glow=exp(-r*r*5.0)*0.55;\n"
        "float pulse=0.75+0.25*sin(uv.x*60.0-time*30.0);float fade=smoothstep(0.0,0.06,uv.x)*smoothstep(1.0,0.9,uv.x);\n"
        "vec3 c=mix(col.rgb,vec3(1.0),core*0.35);o=vec4(c*(core*0.9+glow*1.2)*pulse*fade*col.a,1.0);}\n";
        GLuint v, f; GLint ok; float q[(BEAM_SEGS + 1) * 4]; int i;
        if(tried) return 0; tried = 1;
        v = compile(GL_VERTEX_SHADER, vs); f = compile(GL_FRAGMENT_SHADER, fs); if(!v || !f) return 0;
        beam_prog = glCreateProgram(); glAttachShader(beam_prog, v); glAttachShader(beam_prog, f); glLinkProgram(beam_prog);
        glGetProgramiv(beam_prog, GL_LINK_STATUS, &ok); if(!ok){ fprintf(stderr, "[HM_SKIN] beam link failed\n"); beam_prog = 0; return 0; }
        ub_m = glGetUniformLocation(beam_prog, "m"); ub_a = glGetUniformLocation(beam_prog, "a"); ub_b = glGetUniformLocation(beam_prog, "b");
        ub_cam = glGetUniformLocation(beam_prog, "cam"); ub_col = glGetUniformLocation(beam_prog, "col"); ub_time = glGetUniformLocation(beam_prog, "time");
        ub_width = glGetUniformLocation(beam_prog, "width");
        for(i = 0; i <= BEAM_SEGS; i++){ q[i*4] = (float)i / BEAM_SEGS; q[i*4+1] = -1; q[i*4+2] = (float)i / BEAM_SEGS; q[i*4+3] = 1; }
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array);
        glGenVertexArrays(1, &beam_vao); glBindVertexArray(beam_vao); glGenBuffers(1, &beam_vbo); glBindBuffer(GL_ARRAY_BUFFER, beam_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(q), q, GL_STATIC_DRAW); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, (void *)0);
        glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, array);
    }
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao); glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array); glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    A[0] = a[0]; A[1] = a[1]; A[2] = a[2]; A[3] = 1; B[0] = b[0]; B[1] = b[1]; B[2] = b[2]; B[3] = 1; E[0] = cam[0]; E[1] = cam[1]; E[2] = cam[2]; E[3] = 1;
    glUseProgram(beam_prog); glUniform4fv(ub_m, 4, columns); glUniform4fv(ub_a, 1, A); glUniform4fv(ub_b, 1, B); glUniform4fv(ub_cam, 1, E);
    glUniform4fv(ub_col, 1, color); glUniform1f(ub_time, time); glUniform1f(ub_width, width);
    glDisable(GL_CULL_FACE); glDisable(GL_STENCIL_TEST); glDisable(GL_SCISSOR_TEST); if(beam_xray) glDisable(GL_DEPTH_TEST); else glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthRange(0, 1); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE); glBlendEquation(GL_FUNC_ADD);
    glBindVertexArray(beam_vao); glDrawArrays(GL_TRIANGLE_STRIP, 0, (BEAM_SEGS + 1) * 2);
    glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, array); glUseProgram(prog); xgpu_gl_state_invalidate();
    return 1;
}

/* First-person nock track (heroes/<name>.nock, written by tools/bake_overwatch.py): per baked
   frame the bowstring's nock and the bow grip in camera space (Halo units: x forward, y left,
   z up) plus the pull (0 = string released). Sampled like the mesh packs (wrapping). Lives on the
   platform side because game code has no host file access. */
int hm_nock_sample(const char *name, float seconds, float out[7]){
    static struct { char name[32]; int ok; unsigned int frames, fps; float *d; } nk[8]; static int n;
    int i; unsigned int f0, f1, j; float ph, a;
    for(i = 0; i < n && strcmp(nk[i].name, name); i++);
    if(i == n){
        char path[1024], magic[4]; unsigned int hdr[2]; FILE *f;
        if(n >= 8) return 0;
        snprintf(nk[i].name, sizeof(nk[i].name), "%s", name); nk[i].ok = 0; n++;
        snprintf(path, sizeof(path), "%s/heroes/%s.nock", root(), name);
        if((f = fopen(path, "rb"))){
            if(fread(magic, 1, 4, f) == 4 && !memcmp(magic, "HNK1", 4) && fread(hdr, 4, 2, f) == 2 && hdr[0] && hdr[0] <= 120 && hdr[1] && hdr[1] <= 120
               && (nk[i].d = malloc(sizeof(float) * 7 * hdr[0])) && fread(nk[i].d, sizeof(float) * 7, hdr[0], f) == hdr[0]){
                nk[i].ok = 1; nk[i].frames = hdr[0]; nk[i].fps = hdr[1];
                fprintf(stderr, "[HM_ASSET] nock %s frames=%u\n", name, hdr[0]);
            } else fprintf(stderr, "[HM_ASSET] Invalid %s\n", path);
            fclose(f);
        } else fprintf(stderr, "[HM_ASSET] Missing %s\n", path);
    }
    if(!nk[i].ok) return 0;
    ph = fmodf(fmaxf(0, seconds) * (float)nk[i].fps, (float)nk[i].frames);
    f0 = (unsigned int)ph; if(f0 >= nk[i].frames) f0 = nk[i].frames - 1; f1 = (f0 + 1) % nk[i].frames; a = ph - (float)f0;
    for(j = 0; j < 7; j++) out[j] = nk[i].d[f0 * 7 + j] * (1 - a) + nk[i].d[f1 * 7 + j] * a;
    return 1;
}

/* Hidden test evidence: a short burst of frames right after an event (e.g. the moment an arrow
   leaves the bow), on top of the periodic HALO_SCREENSHOT_EVERY frames. */
static int hm_shots_left, hm_shot_gap;
void hm_screenshot_request(void){ hm_shots_left = 4; hm_shot_gap = 0; }
int hm_screenshot_take(void){
    if(hm_shots_left <= 0) return 0;
    if(hm_shot_gap++ % 12 == 0){ hm_shots_left--; return 1; }
    return 0;
}
