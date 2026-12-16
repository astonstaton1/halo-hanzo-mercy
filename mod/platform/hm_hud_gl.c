/* 2D overlay for the Overwatch-style HUD: real ability icons + glyphs from mod-runtime/hud/hud.pak.
   Coordinates are a virtual 1080-pixel-tall screen; width follows the aspect ratio. */
#include "platform.h"
#include "xgpu.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define HUD_MAX 96
struct hud_tex { char name[32]; GLuint tex; int w, h; };
static struct hud_tex texs[HUD_MAX];
static int ntex, tried;
static GLuint program, vao, vbo, white;
static GLint u_screen, u_color, u_tex;
static float vp_w, vp_h, scale, vwidth;

static const char *vs_src = "#version 330 core\nlayout(location=0)in vec2 p;layout(location=1)in vec2 uv;uniform vec4 screen;out vec2 t;void main(){t=uv;gl_Position=vec4(p.x/screen.x*2.0-1.0,1.0-p.y/screen.y*2.0,0.0,1.0);}";
static const char *fs_src = "#version 330 core\nin vec2 t;uniform sampler2D tex;uniform vec4 color;out vec4 o;void main(){o=texture(tex,t)*color;}";

static GLuint compile(GLenum kind, const char *src){
    GLint ok; char log[512]; GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &src, NULL); glCompileShader(s); glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if(!ok){ glGetShaderInfoLog(s, sizeof(log), NULL, log); fprintf(stderr, "[HM_HUD] shader %s\n", log); return 0; }
    return s;
}
static GLuint upload(int w, int h, const unsigned char *rgba){
    GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D); return t;
}
static int setup(void){
    GLuint vs, fs; GLint ok; unsigned char px[4] = {255,255,255,255};
    if(program) return 1;
    if(tried) return 0; tried = 1;
    vs = compile(GL_VERTEX_SHADER, vs_src); fs = compile(GL_FRAGMENT_SHADER, fs_src); if(!vs || !fs) return 0;
    program = glCreateProgram(); glAttachShader(program, vs); glAttachShader(program, fs); glLinkProgram(program);
    glGetProgramiv(program, GL_LINK_STATUS, &ok); if(!ok){ program = 0; return 0; }
    u_screen = glGetUniformLocation(program, "screen"); u_color = glGetUniformLocation(program, "color"); u_tex = glGetUniformLocation(program, "tex");
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); white = upload(1, 1, px);
    {
        const char *root = getenv("HALO_DATA_ROOT"); char path[1024], magic[4]; unsigned int count, i; FILE *f;
        snprintf(path, sizeof(path), "%s/hud/hud.pak", root ? root : ".");
        f = fopen(path, "rb");
        if(!f){ fprintf(stderr, "[HM_HUD] missing %s\n", path); return 1; }
        if(fread(magic, 1, 4, f) == 4 && !memcmp(magic, "HMH1", 4) && fread(&count, 4, 1, f) == 1){
            for(i = 0; i < count && ntex < HUD_MAX; i++){
                struct hud_tex *t = &texs[ntex]; unsigned int wh[2]; unsigned char *px2; size_t n;
                if(fread(t->name, 1, 32, f) != 32 || fread(wh, 4, 2, f) != 2 || wh[0] > 4096 || wh[1] > 4096) break;
                t->name[31] = 0; t->w = (int)wh[0]; t->h = (int)wh[1]; n = (size_t)t->w * t->h * 4;
                px2 = malloc(n); if(!px2 || fread(px2, 1, n, f) != n){ free(px2); break; }
                t->tex = upload(t->w, t->h, px2); free(px2); ntex++;
            }
        }
        fclose(f); fprintf(stderr, "[HM_HUD] loaded %d images\n", ntex);
    }
    return 1;
}
static struct hud_tex *find(const char *name){ int i; for(i = 0; i < ntex; i++) if(!strcmp(texs[i].name, name)) return &texs[i]; return NULL; }

/* ---- public API (virtual pixels: y down, 1080 tall) ---- */
float hm_hud_width(void){ return vwidth; }
int hm_hud_begin(void){
    GLint vp[4];
    if(!setup()) return 0;
    glGetIntegerv(GL_VIEWPORT, vp); vp_w = (float)vp[2]; vp_h = (float)vp[3];
    if(vp_w < 1 || vp_h < 1) return 0;
    scale = vp_h / 1080.f; vwidth = vp_w / scale;
    glUseProgram(program); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, (void *)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, (void *)8);
    {float s[4] = {vp_w, vp_h, 0, 0}; glUniform4fv(u_screen, 1, s);}
    glUniform1i(u_tex, 0); glActiveTexture(GL_TEXTURE0); glBindSampler(0, 0);
    glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE); glDisable(GL_STENCIL_TEST); glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); glBlendEquation(GL_FUNC_ADD);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthRange(0, 1);
    return 1;
}
void hm_hud_end(void){ glDepthMask(GL_TRUE); xgpu_gl_state_invalidate(); }

static void draw(GLuint tex, const float *v, int n, GLenum mode, const float *color){
    glBindTexture(GL_TEXTURE_2D, tex); glUniform4fv(u_color, 1, color);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(n * 16), v, GL_STREAM_DRAW); glDrawArrays(mode, 0, n);
}
/* quad with optional horizontal shear (Overwatch's slanted panels) */
static void quad(GLuint tex, float x, float y, float w, float h, float shear, const float *c){
    float s = scale, k = shear * h, v[16] = {
        (x + k) * s, y * s, 0, 0,   (x + w + k) * s, y * s, 1, 0,
        x * s, (y + h) * s, 0, 1,   (x + w) * s, (y + h) * s, 1, 1 };
    draw(tex, v, 4, GL_TRIANGLE_STRIP, c);
}
void hm_hud_rect(float x, float y, float w, float h, float shear, const float *c){ quad(white, x, y, w, h, shear, c); }
int hm_hud_image(const char *name, float x, float y, float w, float h, const float *c){
    struct hud_tex *t = find(name); if(!t) return 0; quad(t->tex, x, y, w, h, 0, c); return 1;
}
/* text in the slanted glyph font; align 0 left, 1 center, 2 right; returns width */
float hm_hud_text(const char *s, float x, float y, float size, int align, const float *c){
    float total = 0, cx; const char *p; char name[8];
    for(p = s; *p; p++){ struct hud_tex *t; snprintf(name, sizeof(name), "g%d", (unsigned char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p)); t = find(name);
        if(t) total += (t->w - t->h * .2f - 6) * size / t->h; }
    cx = align == 1 ? x - total / 2 : align == 2 ? x - total : x;
    for(p = s; *p; p++){ struct hud_tex *t; snprintf(name, sizeof(name), "g%d", (unsigned char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p)); t = find(name);
        if(!t) continue; quad(t->tex, cx, y, t->w * size / t->h, size, 0, c); cx += (t->w - t->h * .2f - 6) * size / t->h; }
    return total;
}
/* ring from 12 o'clock clockwise covering fraction 0..1 */
void hm_hud_ring(float cx, float cy, float r0, float r1, float fraction, const float *c){
    float v[130 * 4]; int i, n = 0, seg = 64;
    if(fraction <= 0) return; if(fraction > 1) fraction = 1;
    for(i = 0; i <= seg; i++){
        float a = -1.5707963f + 6.2831853f * fraction * i / seg, ca = cosf(a), sa = sinf(a);
        v[n++] = (cx + ca * r1) * scale; v[n++] = (cy + sa * r1) * scale; v[n++] = 0; v[n++] = 0;
        v[n++] = (cx + ca * r0) * scale; v[n++] = (cy + sa * r0) * scale; v[n++] = 0; v[n++] = 0;
    }
    draw(white, v, (seg + 1) * 2, GL_TRIANGLE_STRIP, c);
}

/* arc between two angles (radians from 12 o'clock, clockwise): damage direction indicators */
void hm_hud_arc(float cx, float cy, float r0, float r1, float a0, float a1, const float *c){
    float v[66 * 4]; int i, n = 0, seg = 32;
    for(i = 0; i <= seg; i++){
        float a = -1.5707963f + a0 + (a1 - a0) * i / seg, ca = cosf(a), sa = sinf(a);
        v[n++] = (cx + ca * r1) * scale; v[n++] = (cy + sa * r1) * scale; v[n++] = 0; v[n++] = 0;
        v[n++] = (cx + ca * r0) * scale; v[n++] = (cy + sa * r0) * scale; v[n++] = 0; v[n++] = 0;
    }
    draw(white, v, (seg + 1) * 2, GL_TRIANGLE_STRIP, c);
}
/* a straight line of the given width (hit markers) */
void hm_hud_line(float x0, float y0, float x1, float y1, float w, const float *c){
    float dx = x1 - x0, dy = y1 - y0, l = sqrtf(dx * dx + dy * dy), nx, ny, v[16];
    if(l < 1e-3f) return; nx = -dy / l * w * .5f; ny = dx / l * w * .5f;
    v[0] = (x0 + nx) * scale; v[1] = (y0 + ny) * scale; v[2] = 0; v[3] = 0;
    v[4] = (x0 - nx) * scale; v[5] = (y0 - ny) * scale; v[6] = 0; v[7] = 0;
    v[8] = (x1 + nx) * scale; v[9] = (y1 + ny) * scale; v[10] = 0; v[11] = 0;
    v[12] = (x1 - nx) * scale; v[13] = (y1 - ny) * scale; v[14] = 0; v[15] = 0;
    draw(white, v, 4, GL_TRIANGLE_STRIP, c);
}
