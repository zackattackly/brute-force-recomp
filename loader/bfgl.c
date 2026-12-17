/* bfgl.c - the viewer's GPU renderer (Milestone 79).
 * Reads the command ring the loader fills (bfgl.h) and draws with OpenGL: one frame-buffer object per Xbox
 * surface, textures decoded from the shared Xbox memory, the register combiners in one "uber" fragment shader
 * driven by uniforms. Freestanding C like the rest of the loader: GL functions are loaded by hand. */
#include "bfgl.h"
typedef unsigned int u32; typedef int s32; typedef unsigned short u16; typedef short s16; typedef unsigned char u8; typedef float f32;
typedef int BOOL; typedef void *HANDLE; typedef u32 DWORD;
#define WINAPI __stdcall
#define IMP __declspec(dllimport)
IMP HANDLE WINAPI OpenFileMappingA(DWORD, BOOL, const char *);
IMP void *WINAPI MapViewOfFile(HANDLE, DWORD, DWORD, DWORD, u32);
IMP void *WINAPI GetModuleHandleA(const char *);
IMP void *WINAPI LoadLibraryA(const char *);
IMP void *WINAPI GetProcAddress(void *, const char *);
IMP u32 WINAPI GetModuleFileNameA(void *, char *, u32);
IMP HANDLE WINAPI GetProcessHeap(void);
IMP void *WINAPI HeapAlloc(HANDLE, DWORD, u32);
IMP BOOL WINAPI HeapFree(HANDLE, DWORD, void *);
IMP DWORD WINAPI GetTickCount(void);
IMP DWORD WINAPI GetFileAttributesA(const char *);
static int solo_on(void) { static u32 on, tl; u32 now = GetTickCount(); if (!tl || now - tl > 1000) { tl = now | 1; on = GetFileAttributesA("startalone.txt") != 0xFFFFFFFF; } return on; }   /* Dec 14: start alone is a test aid, not in the download */
IMP BOOL WINAPI ReadFile(HANDLE, void *, DWORD, DWORD *, void *);
IMP BOOL WINAPI QueryPerformanceCounter(long long *);
IMP BOOL WINAPI QueryPerformanceFrequency(long long *);
IMP HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
IMP BOOL WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
IMP BOOL WINAPI CloseHandle(HANDLE);
IMP void *WINAPI GetDC(void *);
IMP BOOL WINAPI GetClientRect(void *, s32 *);
typedef struct { u16 size, ver; u32 flags; u8 type, color, r, rs, g, gs, b, bs, a, as, accum, ar, ag, ab, aa, depth, stencil, aux, layer, res; u32 lmask, vmask, dmask; } PFD;
IMP s32 WINAPI ChoosePixelFormat(void *, const PFD *);
IMP BOOL WINAPI SetPixelFormat(void *, s32, const PFD *);
IMP BOOL WINAPI SwapBuffers(void *);
IMP void *WINAPI wglCreateContext(void *);
IMP BOOL WINAPI wglMakeCurrent(void *, void *);
IMP void *WINAPI wglGetProcAddress(const char *);

/* ---- OpenGL ---- */
#define GLAPI __stdcall
typedef u32 GLenum; typedef s32 GLint; typedef u32 GLuint; typedef s32 GLsizei; typedef f32 GLfloat; typedef char GLchar; typedef long GLsizeiptr; typedef long GLintptr; typedef u8 GLboolean;
IMP void GLAPI glViewport(GLint, GLint, GLsizei, GLsizei);
IMP void GLAPI glScissor(GLint, GLint, GLsizei, GLsizei);
IMP void GLAPI glClear(u32);
IMP void GLAPI glClearColor(f32, f32, f32, f32);
IMP void GLAPI glClearDepth(double);
IMP void GLAPI glClearStencil(GLint);
IMP void GLAPI glEnable(GLenum);
IMP void GLAPI glDisable(GLenum);
IMP void GLAPI glBlendFunc(GLenum, GLenum);
IMP void GLAPI glDepthFunc(GLenum);
IMP void GLAPI glDepthMask(GLboolean);
IMP void GLAPI glColorMask(GLboolean, GLboolean, GLboolean, GLboolean);
IMP void GLAPI glCullFace(GLenum);
IMP void GLAPI glFrontFace(GLenum);
IMP void GLAPI glStencilFunc(GLenum, GLint, GLuint);
IMP void GLAPI glStencilOp(GLenum, GLenum, GLenum);
IMP void GLAPI glStencilMask(GLuint);
IMP void GLAPI glTexImage2D(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
IMP void GLAPI glTexParameteri(GLenum, GLenum, GLint);
IMP void GLAPI glTexParameterf(GLenum, GLenum, float);
IMP void GLAPI glBindTexture(GLenum, GLuint);
IMP void GLAPI glGenTextures(GLsizei, GLuint *);
IMP void GLAPI glDeleteTextures(GLsizei, const GLuint *);
IMP void GLAPI glDrawArrays(GLenum, GLint, GLsizei);
IMP void GLAPI glPixelStorei(GLenum, GLint);
IMP void GLAPI glTexParameterfv(GLenum, GLenum, const GLfloat *);
IMP void GLAPI glReadPixels(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
IMP void GLAPI glFlush(void);
IMP const u8 *GLAPI glGetString(GLenum);
IMP GLenum GLAPI glGetError(void);
IMP void GLAPI glPolygonOffset(f32, f32);
IMP void GLAPI glTexSubImage2D(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
#define GL_FN(ret, name, args) static ret (GLAPI *name) args;
GL_FN(void, glGenQueries, (GLsizei, GLuint *)) GL_FN(void, glBeginQuery, (GLenum, GLuint)) GL_FN(void, glEndQuery, (GLenum)) GL_FN(void, glGetQueryObjectuiv, (GLuint, GLenum, GLuint *))
GL_FN(void, glDeleteBuffers, (GLsizei, const GLuint *)) GL_FN(void, glGetBufferSubData, (GLenum, GLsizeiptr, GLsizeiptr, void *)) GL_FN(void, glGenBuffers, (GLsizei, GLuint *)) GL_FN(void, glBindBuffer, (GLenum, GLuint)) GL_FN(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum))
GL_FN(void, glGenFramebuffers, (GLsizei, GLuint *)) GL_FN(void, glBindFramebuffer, (GLenum, GLuint)) GL_FN(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))
GL_FN(void, glFramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint)) GL_FN(void, glGenRenderbuffers, (GLsizei, GLuint *)) GL_FN(void, glBindRenderbuffer, (GLenum, GLuint))
GL_FN(void, glRenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei)) GL_FN(GLenum, glCheckFramebufferStatus, (GLenum)) GL_FN(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, u32, GLenum))
GL_FN(GLuint, glCreateShader, (GLenum)) GL_FN(void, glShaderSource, (GLuint, GLsizei, const GLchar **, const GLint *)) GL_FN(void, glCompileShader, (GLuint))
GL_FN(void, glGetShaderiv, (GLuint, GLenum, GLint *)) GL_FN(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) GL_FN(GLuint, glCreateProgram, (void))
GL_FN(void, glAttachShader, (GLuint, GLuint)) GL_FN(void, glLinkProgram, (GLuint)) GL_FN(void, glGetProgramiv, (GLuint, GLenum, GLint *)) GL_FN(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *))
GL_FN(void, glBufferSubData_, (GLenum, GLintptr, GLsizeiptr, const void *))   /* optional (Nov 23): loaded with glp, may be 0 */
typedef void *GLsync_;   /* fences (Nov 23, probe readback): optional, loaded with glp */
GL_FN(GLsync_, glFenceSync_, (GLenum, u32)) GL_FN(GLenum, glClientWaitSync_, (GLsync_, u32, unsigned long long)) GL_FN(void, glDeleteSync_, (GLsync_))
GL_FN(void, glBufferStorage_, (GLenum, GLsizeiptr, const void *, u32)) GL_FN(void *, glMapBufferRange_, (GLenum, GLintptr, GLsizeiptr, u32)) GL_FN(void, glBindBufferRange_, (GLenum, GLuint, GLuint, GLintptr, GLsizeiptr))
GL_FN(GLuint, glGetUniformBlockIndex_, (GLuint, const GLchar *)) GL_FN(void, glUniformBlockBinding_, (GLuint, GLuint, GLuint)) GL_FN(void, glBindBufferBase_, (GLenum, GLuint, GLuint))
GL_FN(void, glUseProgram, (GLuint)) GL_FN(GLint, glGetUniformLocation, (GLuint, const GLchar *)) GL_FN(void, glUniform1i, (GLint, GLint)) GL_FN(void, glUniform4fv, (GLint, GLsizei, const GLfloat *))
GL_FN(void, glUniform4iv, (GLint, GLsizei, const GLint *)) GL_FN(void, glUniform2iv, (GLint, GLsizei, const GLint *)) GL_FN(void, glUniform4f, (GLint, f32, f32, f32, f32)) GL_FN(void, glUniform2f, (GLint, f32, f32))
GL_FN(void, glDeleteProgram, (GLuint)) GL_FN(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) GL_FN(void, glEnableVertexAttribArray, (GLuint)) GL_FN(void, glBindAttribLocation, (GLuint, GLuint, const GLchar *))
GL_FN(void, glBlendEquation, (GLenum)) GL_FN(void, glBlendColor, (f32, f32, f32, f32)) GL_FN(void, glActiveTexture, (GLenum)) GL_FN(void, glGenVertexArrays, (GLsizei, GLuint *)) GL_FN(void, glBindVertexArray, (GLuint))
GL_FN(void, glUniform1f, (GLint, f32)) GL_FN(void, glBindFragDataLocation, (GLuint, GLuint, const GLchar *)) GL_FN(void, glGenerateMipmap, (GLenum))

static void *glp(const char *n) { void *p = wglGetProcAddress(n); return (p == 0 || p == (void *)1 || p == (void *)2 || p == (void *)3 || p == (void *)-1) ? 0 : p; }

/* ---- small helpers ---- */
static void cpy(void *d, const void *s, u32 n) { __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory"); }
static void zero(void *d, u32 n) { u8 *a = d; while (n--) *a++ = 0; }
static u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
static void scat(char *d, const char *s) { d += slen(d); while ((*d++ = *s++)) ; }
static void shex(char *d, u32 v) { char b[11]; b[0] = '0'; b[1] = 'x'; for (int i = 0; i < 8; i++) b[2 + i] = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 15]; b[10] = 0; scat(d, b); }
static f32 fl(u32 u) { union { u32 u; f32 f; } x; x.u = u; return x.f; }

static RING *g_r; static u32 *g_rb; static u8 *g_mem; static u32 *g_kel;
#define PHYS(a) (g_mem + ((a) & 0x03FFFFFF))
#define K(m) g_kel[(m) / 4]
static void info(const char *s) { if (slen(g_r->info) + slen(s) < 250) scat(g_r->info, s); }

/* ---- textures: decoded from Xbox memory (the formats of render.c) ---- */
static u32 swz(u32 x, u32 y, u32 w, u32 h) { u32 r = 0, bit = 1; for (u32 i = 1; i < w || i < h; i <<= 1) { if (i < w) { if (x & i) r |= bit; bit <<= 1; } if (i < h) { if (y & i) r |= bit; bit <<= 1; } } return r; }
static u32 c565(u32 p) { u32 r = (p >> 11) & 31, g = (p >> 5) & 63, b = p & 31; return (r << 19 | (r >> 2) << 16) | (g << 10 | (g >> 4) << 8) | (b << 3 | b >> 2); }
typedef struct { u32 off, cf, w, h, pitch, linear, pal, bpp, comp, fmt, rect; } TI;
static int tex_info(u32 i, TI *t) {
    u32 base = 0x1B00 + i * 0x40, fmt = K(base + 4);
    zero(t, sizeof *t);
    t->off = K(base); t->fmt = fmt; t->cf = (fmt >> 8) & 0xFF; t->pal = K(base + 0x20) & ~0x3Fu; t->rect = K(base + 0x1C);
    switch (t->cf) {
    case 0x00: case 0x01: case 0x0B: case 0x19: t->bpp = 1; break;
    case 0x02: case 0x03: case 0x04: case 0x05: case 0x1A: case 0x27: case 0x28: case 0x29: case 0x31: t->bpp = 2; break;
    case 0x06: case 0x07: case 0x3A: case 0x3B: case 0x3C: t->bpp = 4; break;
    case 0x0C: case 0x0E: case 0x0F: t->comp = 1; break;
    case 0x13: case 0x1B: case 0x1F: t->bpp = 1; t->linear = 1; break;
    case 0x10: case 0x11: case 0x1C: case 0x1D: case 0x20: case 0x30: t->bpp = 2; t->linear = 1; break;
    case 0x12: case 0x1E: case 0x2E: case 0x3F: case 0x40: case 0x41: t->bpp = 4; t->linear = 1; break;
    case 0x24: case 0x25: t->bpp = 2; t->linear = 1; break;   /* YUV 4:2:2 (Bink movies) */
    default: return 0;
    }
    if (t->linear) { t->w = t->rect >> 16; t->h = t->rect & 0xFFFF; t->pitch = K(base + 0x10) >> 16; if (!t->w || !t->h || t->w > 4096 || t->h > 4096) return 0; }
    else { t->w = 1u << ((fmt >> 20) & 0xF); t->h = 1u << ((fmt >> 24) & 0xF); if (t->w > 4096 || t->h > 4096) return 0; t->pitch = t->w * t->bpp; }
    return 1;
}
static u32 dxt_texel(TI *t, u32 x, u32 y) {
    u32 bw = (t->w + 3) / 4, bs = t->cf == 0x0C ? 8 : 16;
    u8 *b = PHYS(t->off + ((y / 4) * bw + x / 4) * bs), *cb = bs == 16 ? b + 8 : b;
    u32 c0 = cb[0] | cb[1] << 8, c1 = cb[2] | cb[3] << 8, k = ((cb[4] | cb[5] << 8 | cb[6] << 16 | (u32)cb[7] << 24) >> (((y & 3) * 4 + (x & 3)) * 2)) & 3;
    u32 p0 = c565(c0), p1 = c565(c1), a = 255, col;
    u32 r0 = (p0 >> 16) & 255, g0 = (p0 >> 8) & 255, b0 = p0 & 255, r1 = (p1 >> 16) & 255, g1 = (p1 >> 8) & 255, b1 = p1 & 255;
    if (k == 0) col = p0; else if (k == 1) col = p1;
    else if (c0 > c1 || bs == 16) col = k == 2 ? ((2 * r0 + r1) / 3) << 16 | ((2 * g0 + g1) / 3) << 8 | (2 * b0 + b1) / 3 : ((r0 + 2 * r1) / 3) << 16 | ((g0 + 2 * g1) / 3) << 8 | (b0 + 2 * b1) / 3;
    else if (k == 2) col = ((r0 + r1) / 2) << 16 | ((g0 + g1) / 2) << 8 | (b0 + b1) / 2; else { col = 0; a = 0; }
    if (t->cf == 0x0E) { u32 i = (y & 3) * 4 + (x & 3); a = ((b[i / 2] >> ((i & 1) * 4)) & 15) * 17; }
    else if (t->cf == 0x0F) {
        u32 a0 = b[0], a1 = b[1], bits = b[2] | b[3] << 8 | b[4] << 16, bits2 = b[5] | b[6] << 8 | b[7] << 16, i = (y & 3) * 4 + (x & 3);
        u32 ai = i < 8 ? (bits >> (i * 3)) & 7 : (bits2 >> ((i - 8) * 3)) & 7;
        if (ai == 0) a = a0; else if (ai == 1) a = a1; else if (a0 > a1) a = ((8 - ai) * a0 + (ai - 1) * a1) / 7; else a = ai == 6 ? 0 : ai == 7 ? 255 : ((6 - ai) * a0 + (ai - 1) * a1) / 5;
    }
    return a << 24 | col;
}
static u32 g_ab;   /* abtest.txt (Milestone 96, read every second): 2 = no fog, 3 = A8 textures black (the old decoding) */
static u32 texel(TI *t, u32 x, u32 y) {
    if (t->comp) return dxt_texel(t, x, y);
    u8 *p = PHYS(t->off + (t->linear ? y * t->pitch + x * t->bpp : swz(x, y, t->w, t->h) * t->bpp));
    switch (t->cf) {
    case 0x00: case 0x13: { u32 l = p[0]; return 0xFF000000 | l << 16 | l << 8 | l; }
    case 0x01: case 0x1B: { u32 l = p[0]; return l << 24 | l << 16 | l << 8 | l; }
    case 0x19: case 0x1F: return (u32)p[0] << 24 | (g_ab == 3 ? 0 : 0xFFFFFF);   /* A8: NV2A reads it as white with alpha (as xemu's swizzle 1,1,1,A); black made the radar dots black (Milestone 95) */
    case 0x0B: return *(u32 *)PHYS(t->pal + p[0] * 4);
    case 0x1A: case 0x20: { u32 l = p[0], a = p[1]; return a << 24 | l << 16 | l << 8 | l; }
    case 0x02: case 0x10: { u32 v = *(u16 *)p, r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31; return ((v & 0x8000) ? 0xFF000000 : 0) | (r << 19 | (r >> 2) << 16) | (g << 11 | (g >> 2) << 8) | (b << 3 | b >> 2); }
    case 0x03: case 0x1C: { u32 v = *(u16 *)p, r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31; return 0xFF000000 | (r << 19 | (r >> 2) << 16) | (g << 11 | (g >> 2) << 8) | (b << 3 | b >> 2); }
    case 0x04: case 0x1D: { u32 v = *(u16 *)p; return ((v >> 12) & 15) * 17u << 24 | ((v >> 8) & 15) * 17u << 16 | ((v >> 4) & 15) * 17u << 8 | (v & 15) * 17u; }
    case 0x05: case 0x11: case 0x27: return 0xFF000000 | c565(*(u16 *)p);
    case 0x06: case 0x12: return *(u32 *)p;
    case 0x07: case 0x1E: return 0xFF000000 | *(u32 *)p;
    case 0x3A: case 0x3F: { u32 v = *(u32 *)p; return (v & 0xFF00FF00) | (v & 0xFF) << 16 | ((v >> 16) & 0xFF); }
    case 0x3B: case 0x40: { u32 v = *(u32 *)p; return (v & 0xFF) << 24 | (v >> 8); }
    case 0x3C: case 0x41: { u32 v = *(u32 *)p; return (v >> 24) | (v & 0xFF) << 24 | ((v >> 8) & 0xFF) << 16 | ((v >> 16) & 0xFF) << 8; }
    case 0x28: { u32 v = *(u16 *)p; return 0xFF000000 | (v >> 8) << 8 | (v & 0xFF); }
    case 0x29: { u32 v = *(u16 *)p; return 0xFF000000 | (v >> 8) << 16 | (v & 0xFF); }
    case 0x31: case 0x30: { u32 l = (*(u16 *)p) >> 8; return 0xFF000000 | l << 16 | l << 8 | l; }
    case 0x2E: { u32 l = (*(u32 *)p) >> 24; return 0xFF000000 | l << 16 | l << 8 | l; }
    case 0x24: case 0x25: {   /* 0x24 = Y0 U Y1 V (YUY2), 0x25 = U Y0 V Y1 (UYVY) */
        u8 *q = PHYS(t->off + y * t->pitch + (x & ~1u) * 2); s32 Y, U, V;
        if (t->cf == 0x24) { Y = q[(x & 1) * 2]; U = q[1]; V = q[3]; } else { Y = q[1 + (x & 1) * 2]; U = q[0]; V = q[2]; }
        s32 c = Y - 16, d = U - 128, e = V - 128;
        s32 r = (298 * c + 409 * e + 128) >> 8, g = (298 * c - 100 * d - 208 * e + 128) >> 8, b = (298 * c + 516 * d + 128) >> 8;
        r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
        return 0xFF000000 | (u32)r << 16 | (u32)g << 8 | (u32)b; }
    }
    return 0xFFFF00FF;
}
static u32 tex_bytes(TI *t) { return t->comp ? ((t->w + 3) / 4) * ((t->h + 3) / 4) * (t->cf == 0x0C ? 8 : 16) : t->linear ? t->pitch * t->h : t->w * t->h * t->bpp; }
static u32 tex_hash(TI *t) {   /* a cheap fingerprint: 64 words spread over the data, and the palette */
    u32 n = tex_bytes(t) / 4, h = 2166136261u; u32 *p = (u32 *)PHYS(t->off);
    if ((u32)(t->off & 0x03FFFFFF) + n * 4 > 0x4000000) return 0;
    for (u32 i = 0; i < 64 && n; i++) h = (h ^ p[(u32)((unsigned long long)i * n / 64)]) * 16777619u;
    if (t->cf == 0x0B) for (u32 i = 0; i < 256; i += 8) h = (h ^ *(u32 *)PHYS(t->pal + i * 4)) * 16777619u;
    return h;
}
typedef struct { u32 off, fmt, rect, pal, hash, frame; GLuint tex; u32 w, h, mips; } TCACHE;
#define NTC 1024
static TCACHE g_tc[NTC]; static u32 *g_tbuf; static u32 g_frame;
static u32 g_last_mips;   /* whether the texture tex_get returned has mipmaps */
static void ab_poll(void) {   /* abtest.txt: the first digit; a change re-decodes every texture */
    static u32 tl; u32 now = GetTickCount(); if (now - tl < 1000) return; tl = now; u32 v = 0;
    HANDLE f = CreateFileA("abtest.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f != (HANDLE)-1) { char s[4] = {0}; DWORD n = 0; ReadFile(f, s, 3, &n, 0); CloseHandle(f); if (n && s[0] >= 0x30 && s[0] <= 0x39) v = s[0] - 0x30; }
    if (v != g_ab) { g_ab = v; for (u32 i = 0; i < NTC; i++) g_tc[i].hash ^= 0x5A5A5A5A; } }
IMP BOOL WINAPI CreateDirectoryA(const char *, void *);

/* ---- Milestone 99: button prompts show the keys they are bound to ----
   The game draws its button prompts (A B X Y, the triggers, START, BACK, the black and white buttons, the D-pad arrows) as
   glyphs of one font sheet (128x256, A4R4G4B4, two copies of the icons; content hash 0x8AB7F635). When that sheet is decoded it is
   replaced by a 4x sharper copy whose button cells hold key caps with the bound key's name (keybinds.txt, read every second;
   a change rebuilds it). Texture coordinates are normalised, so the bigger copy is a drop-in. nokeyicons.txt = the Xbox icons. */
#define KEYSHEET_HASH 0x8AB7F635u
IMP void *WINAPI CreateCompatibleDC(void *);
IMP void *WINAPI CreateDIBSection(void *, const void *, u32, void **, void *, u32);
IMP void *WINAPI SelectObject(void *, void *);
IMP void *WINAPI CreateFontA(int, int, int, int, int, u32, u32, u32, u32, u32, u32, u32, u32, const char *);
IMP u32 WINAPI SetTextColor(void *, u32);
IMP int WINAPI SetBkMode(void *, int);
IMP BOOL WINAPI GetTextExtentPoint32A(void *, const char *, int, s32 *);
IMP BOOL WINAPI DeleteObject(void *);
IMP BOOL WINAPI DeleteDC(void *);
IMP BOOL WINAPI TextOutA(void *, int, int, const char *, int);
IMP BOOL WINAPI TextOutW(void *, int, int, const u16 *, int);
IMP BOOL WINAPI GetTextExtentPoint32W(void *, const u16 *, int, s32 *);
static u8 g_kbv[22] = {'W', 'S', 'A', 'D', 0xA0, 0x20, 'V', 'F', 'R', 'Z', 'C', 'Q', 0x01, 0x1B, 0x08, 0x26, 0x28, 0x25, 0x27, '1', '3', 'E'};   /* input.c's defaults */
static u32 g_kb_sig, g_keyicons = 1;
static const char *key_cap(u32 vk, char *b) {   /* a key cap's label: at most 4 characters */
    /* the caps are tiny on screen (~15x19 of 640x480): one big symbol reads far better than three letters.
       \x03-\x07: a drawn mouse (left, right, middle button; wheel up, down); \x10-\x19: symbols (keycap() maps them to Unicode) */
    static const struct { u8 vk; const char *n; } t[] = {{0x01, "\x03"}, {0x02, "\x04"}, {0x04, "\x05"}, {0x05, "M4"}, {0x06, "M5"}, {0x0E, "\x06"}, {0x0F, "\x07"},
        {0x08, "\x14"}, {0x09, "\x13"}, {0x0D, "\x12"}, {0x10, "\x11"}, {0x11, "Ctrl"}, {0x12, "Alt"}, {0x14, "\x15"}, {0x1B, "Esc"}, {0x20, "\x10"},
        {0x21, "PgUp"}, {0x22, "PgDn"}, {0x23, "End"}, {0x24, "Home"}, {0x25, "\x18"}, {0x26, "\x16"}, {0x27, "\x19"}, {0x28, "\x17"}, {0x2D, "Ins"}, {0x2E, "Del"},
        {0xA0, "\x11"}, {0xA1, "\x11"}, {0xA2, "Ctrl"}, {0xA3, "Ctrl"}, {0xA4, "Alt"}, {0xA5, "Alt"},
        {0xBA, ";"}, {0xBB, "="}, {0xBC, ","}, {0xBD, "-"}, {0xBE, "."}, {0xBF, "/"}, {0xC0, "`"}, {0xDB, "["}, {0xDC, "\\"}, {0xDD, "]"}, {0xDE, "'"}};
    for (u32 i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i].vk == vk) return t[i].n;
    if ((vk >= 0x30 && vk <= 0x39) || (vk >= 0x41 && vk <= 0x5A)) { b[0] = (char)vk; b[1] = 0; return b; }
    if (vk >= 0x60 && vk <= 0x69) { b[0] = 'N'; b[1] = (char)('0' + vk - 0x60); b[2] = 0; return b; }
    if (vk >= 0x70 && vk <= 0x7B) { u32 f = vk - 0x6F; b[0] = 'F'; if (f >= 10) { b[1] = '1'; b[2] = (char)('0' + f - 10); b[3] = 0; } else { b[1] = (char)('0' + f); b[2] = 0; } return b; }
    b[0] = '?'; b[1] = 0; return b; }
static u8 g_playout[16] = {0, 1, 2, 3, 5, 4, 9, 7, 8, 6, 10, 11, 12, 13, 14, 15}; static u32 g_pctl, g_pps;   /* the controller (pad.h) */
static void kb_poll(void) {   /* keybinds.txt (input.c writes it; Pause/START is always Esc) and nokeyicons.txt, once a second */
    static u32 tl, pl; u32 now = GetTickCount(), ps = 0;
    u8 lay[16]; for (u32 i = 0; i < 16; i++) lay[i] = (u8)i; lay[4] = 5; lay[5] = 4;   /* Dec 15: the controller's buttons: in play the player's layout, in the menus the usual ones (as padmap.h pm_apply) */
    if (g_r && g_r->ui[222]) { int gl_gameplay(void); if (gl_gameplay()) for (u32 i = 0; i < 16; i++) lay[i] = (u8)(g_r->ui[224 + i / 4] >> (i % 4 * 8)) & 15; ps = 1 | (g_r->ui[220] == 2) << 1; for (u32 i = 0; i < 16; i++) ps = (ps ^ lay[i]) * 16777619u; }
    if (ps == pl && now - tl < 1000) return; tl = now; pl = ps;
    u8 v[22]; for (int i = 0; i < 22; i++) v[i] = g_kbv[i];
    HANDLE f = CreateFileA("keybinds.txt", 0x80000000, 1, 0, 3, 0x80, 0);
    if (f != (HANDLE)-1) { char s[600]; DWORD n = 0; ReadFile(f, s, sizeof s - 1, &n, 0); CloseHandle(f); u32 k = 0, x = 0; int any = 0;
        for (DWORD i = 0; i <= n && k < 22; i++) { char c = i < n ? s[i] : 10; if (c >= '0' && c <= '9') { x = x * 10 + (u32)(c - '0'); any = 1; } else if (c == 10) { if (any && x > 0 && x < 256) v[k] = (u8)x; k++; x = 0; any = 0; } else if (c == '#') { while (i < n && s[i] != 10) i++; i--; } } }
    v[13] = 0x1B;
    u32 on = GetFileAttributesA("nokeyicons.txt") == 0xFFFFFFFF, sig = 2166136261u; for (int i = 0; i < 22; i++) sig = (sig ^ v[i]) * 16777619u; sig ^= on; sig = (sig ^ ps) * 16777619u;
    if (sig != g_kb_sig) { g_kb_sig = sig; for (int i = 0; i < 22; i++) g_kbv[i] = v[i]; g_keyicons = on; g_pctl = ps != 0; g_pps = g_r && g_r->ui[220] == 2; for (u32 i = 0; i < 16; i++) g_playout[i] = lay[i];
        for (u32 i = 0; i < NTC; i++) if (g_tc[i].tex && ((g_tc[i].w == 128 && g_tc[i].h == 256) || (g_tc[i].w == 256 && g_tc[i].h == 512))) g_tc[i].hash ^= 0x13579BDF; } }   /* the sheets are decoded again */
/* the button cells of the sheet (x0, y0, x1, y1 inclusive) and the binding each shows (index into g_kbv) */
static const struct { u8 x0, y0, x1, y1, kb; } g_cells[] = {
    {29, 30, 43, 48, 5}, {46, 30, 60, 48, 6}, {64, 30, 78, 48, 7}, {82, 30, 96, 48, 8},          /* A B X Y */
    {0, 51, 11, 66, 11}, {14, 51, 25, 66, 12}, {29, 51, 52, 66, 13}, {54, 51, 74, 66, 14},       /* L and R triggers, START, BACK */
    {76, 51, 89, 66, 9}, {92, 51, 105, 66, 10},                                                   /* white, black */
    {0, 70, 15, 82, 17}, {34, 68, 47, 83, 16}, {66, 70, 81, 82, 18}, {0, 85, 13, 100, 15},       /* D-pad: left, down, right, up */
    {29, 98, 43, 116, 5}, {46, 98, 60, 116, 6}, {64, 98, 78, 116, 7}, {82, 98, 96, 116, 8},      /* the second copy */
    {0, 119, 11, 134, 11}, {14, 119, 25, 134, 12}, {29, 119, 53, 134, 13}, {55, 119, 75, 134, 14},
    {77, 119, 90, 134, 9}, {93, 119, 106, 134, 10},
    {0, 138, 15, 150, 17}, {34, 136, 47, 151, 16}, {66, 138, 81, 150, 18}, {0, 153, 13, 168, 15} };
#define KS 4   /* the sharper copy's scale */
static u32 g_keysheet[128 * KS * 256 * KS];
static void cap_label(u32 *dst, u32 pitch, u32 w, u32 h, const char *label, f32 size);
static void keycap(u32 *dst, u32 pitch, u32 w, u32 h, const char *label) {   /* a dark rounded key cap with a light rim and the label in white */
    u32 r = (w < h ? w : h) / 4; if (r < 2) r = 2;
    /* Dec 8 (user: "a bit jagged"): the rounded outline and the rim are anti-aliased, 4x4 samples per pixel */
    for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) {
        u32 nout = 0, nin = 0; f32 R = (f32)r, Ri = (f32)r - 2.0f, W = (f32)w, H = (f32)h;
        for (u32 sy_ = 0; sy_ < 4; sy_++) for (u32 sx_ = 0; sx_ < 4; sx_++) {
            f32 fx = (f32)x + ((f32)sx_ + 0.5f) * 0.25f, fy = (f32)y + ((f32)sy_ + 0.5f) * 0.25f;
            f32 dx = R - fx > 0 ? R - fx : fx - (W - R) > 0 ? fx - (W - R) : 0, dy = R - fy > 0 ? R - fy : fy - (H - R) > 0 ? fy - (H - R) : 0;
            if (dx * dx + dy * dy > R * R) continue; nout++;
            f32 ix = fx - 2.0f, iy = fy - 2.0f, IW = W - 4.0f, IH = H - 4.0f;   /* the inside of the rim: 2 px in */
            if (ix < 0 || iy < 0 || ix > IW || iy > IH) continue;
            f32 ex = Ri - ix > 0 ? Ri - ix : ix - (IW - Ri) > 0 ? ix - (IW - Ri) : 0, ey = Ri - iy > 0 ? Ri - iy : iy - (IH - Ri) > 0 ? iy - (IH - Ri) : 0;
            if (ex * ex + ey * ey <= Ri * Ri) nin++; }
        if (!nout) { dst[y * pitch + x] = 0; continue; }
        u32 k = nin * 255 / nout, a = nout * 255 / 16;   /* k: share of the dark face among the covered samples */
        u32 cr = (0xE6 * (255 - k) + 0x14 * k) / 255, cg = (0xE6 * (255 - k) + 0x16 * k) / 255, cb = (0xE6 * (255 - k) + 0x1A * k) / 255;
        dst[y * pitch + x] = a << 24 | cr << 16 | cg << 8 | cb; }
    {   /* a drawn mouse (\x03 left, \x04 right, \x05 middle button, \x06 wheel up, \x07 wheel down): the body outlined, the button filled */
        u8 m = (u8)label[0];
        if (m >= 3 && m <= 7 && !label[1]) {
            u32 bw2 = w * 52 / 100, bh2 = h * 80 / 100, bx = (w - bw2) / 2, by = (h - bh2) / 2, th = (w > 40 ? w / 20 : 2), rr = bw2 / 2, split = by + bh2 * 42 / 100;
            for (u32 y = by; y < by + bh2; y++) for (u32 x = bx; x < bx + bw2; x++) {
                s32 cx = (s32)(x - bx) - (s32)rr, cy = y < by + rr ? (s32)(y - by) - (s32)rr : y >= by + bh2 - rr ? (s32)(y - (by + bh2 - rr)) : 0;
                s32 d2 = cx * cx + cy * cy; if (d2 > (s32)(rr * rr)) continue;   /* outside the rounded body */
                int edge = d2 > (s32)((rr - th) * (rr - th)) || x < bx + th || x >= bx + bw2 - th;
                int top = y < split, left = x < bx + bw2 / 2, line = (top && (x >= bx + bw2 / 2 - th / 2 && x <= bx + bw2 / 2 + th / 2)) || (y >= split - th / 2 && y <= split + th / 2);
                int fill = top && ((m == 3 && left) || (m == 4 && !left));
                u32 wx0 = bx + bw2 / 2 - bw2 / 7, wx1 = bx + bw2 / 2 + bw2 / 7, wy0 = by + bh2 * 10 / 100, wy1 = split - th;   /* the wheel */
                int wheel = x >= wx0 && x <= wx1 && y >= wy0 && y <= wy1;
                if (edge || line || fill || (wheel && m >= 5)) dst[y * pitch + x] = 0xFFFFFFFF; else if (wheel) dst[y * pitch + x] = 0xFF8A8F96; }
            if (m == 6 || m == 7) {   /* the arrow beside the wheel: a filled triangle at the right of the cap */
                u32 ax = bx + bw2 + (w - bx - bw2) / 2, ah = h / 5, ay = m == 6 ? by + bh2 / 4 : by + bh2 * 3 / 4;
                for (u32 k = 0; k < ah; k++) { u32 row = m == 6 ? ay - ah / 2 + k : ay + ah / 2 - k, half = k * (w - bx - bw2) / (2 * ah) + 1; for (u32 x = ax - half; x <= ax + half && x < w; x++) if (row < h) dst[row * pitch + x] = 0xFFFFFFFF; } }
            return; } }
    cap_label(dst, pitch, w, h, label, 0.80f); }
static void cap_label(u32 *dst, u32 pitch, u32 w, u32 h, const char *label, f32 size) {
    /* the label: drawn white on black with GDI into a small bitmap, its brightness used as coverage */
    static void *dc; static u32 *bits; static u32 bw, bh; void *bmp = 0;
    if (!dc) dc = CreateCompatibleDC(0);
    struct { u32 size; s32 w, h; u16 planes, bpp; u32 comp, img, xp, yp, used, imp; } bi = {40, (s32)w, -(s32)h, 1, 32, 0, 0, 0, 0, 0, 0};
    bmp = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0); if (!bmp || !bits) return; bw = w; bh = h;
    void *ob = SelectObject(dc, bmp); for (u32 i = 0; i < w * h; i++) bits[i] = 0;
    static const u16 sym[10] = {0x2423, 0x21E7, 0x21B5, 0x21E5, 0x232B, 0x21EA, 0x2191, 0x2193, 0x2190, 0x2192};   /* space, shift, enter, tab, backspace, caps, up, down, left, right */
    int len = 0, issym = 0; u16 wl[8]; while (label[len] && len < 7) { u8 c = (u8)label[len]; if (c >= 0x10 && c <= 0x19) { wl[len] = sym[c - 0x10]; issym = 1; } else wl[len] = c; len++; }
    const char *face = issym ? "Segoe UI Symbol" : len >= 4 ? "Arial Narrow" : "Arial";   /* symbols; four letters in the narrow face */
    /* the label as large as fits (inside the rim), heavy weight */
    int fh = (int)((size < 0.7f && w < h ? w : h) * size), tw = 0; void *font = 0;
    for (; fh >= 6; fh--) { if (font) DeleteObject(font); font = CreateFontA(-fh, 0, 0, 0, 900, 0, 0, 0, 0, 0, 0, 4 /* ANTIALIASED */, 0, face);
        SelectObject(dc, font); s32 sz[2]; GetTextExtentPoint32W(dc, wl, len, sz); tw = sz[0]; if (sz[0] <= (s32)(w * 0.86f) && sz[1] <= (s32)(h * 1.05f)) break; }
    SetBkMode(dc, 1); SetTextColor(dc, 0x00FFFFFF);
    { s32 sz[2]; GetTextExtentPoint32W(dc, wl, len, sz); TextOutW(dc, ((int)w - sz[0]) / 2, ((int)h - sz[1]) / 2, wl, len); }
    /* a dark outline around the letters (their coverage grown by ~1/16 of the cap), then the letters in pure white */
    {   int o = (int)(h / 16); if (o < 2) o = 2;
        for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { u32 m = 0;
            for (int dy = -o; dy <= o && m < 255; dy++) for (int dx = -o; dx <= o; dx++) { int xx = (int)x + dx, yy = (int)y + dy; if (xx < 0 || yy < 0 || xx >= (int)w || yy >= (int)h) continue; u32 c = bits[yy * w + xx] & 0xFF; if (c > m) m = c; }
            if (m && (dst[y * pitch + x] >> 24)) { u32 *p = &dst[y * pitch + x], q = *p; u32 k = 255 - m * 3 / 4;   /* darken toward black */
                *p = (q & 0xFF000000) | (((q >> 16) & 255) * k / 255) << 16 | (((q >> 8) & 255) * k / 255) << 8 | ((q & 255) * k / 255); } } }
    for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { u32 c = bits[y * w + x] & 0xFF; if (!c) continue; u32 *p = &dst[y * pitch + x], o = *p;
        u32 a = c < 128 ? c * 2 : 255;   /* firmer edges: the coverage doubled */
        u32 rb = ((o >> 16) & 255) * (255 - a) / 255 + a, gb = ((o >> 8) & 255) * (255 - a) / 255 + a, bb = (o & 255) * (255 - a) / 255 + a, al = (o >> 24) > a ? (o >> 24) : a;
        *p = al << 24 | rb << 16 | gb << 8 | bb; }
    SelectObject(dc, ob); DeleteObject(bmp); if (font) DeleteObject(font); (void)tw; (void)bw; (void)bh; }
static f32 ms_sqrt(f32 v);
#include "pad.h"
static void keysheet_build(const u32 *src) {   /* src: the decoded 128x256 sheet */
    for (u32 y = 0; y < 256 * KS; y++) for (u32 x = 0; x < 128 * KS; x++) g_keysheet[y * 128 * KS + x] = src[(y / KS) * 128 + x / KS];
    for (u32 i = 0; i < sizeof g_cells / sizeof g_cells[0]; i++) {
        u32 x0 = g_cells[i].x0, y0 = g_cells[i].y0, w = g_cells[i].x1 - x0 + 1, h = g_cells[i].y1 - y0 + 1; char b[8];
        if (g_pctl) { padcap(&g_keysheet[y0 * KS * 128 * KS + x0 * KS], 128 * KS, w * KS, h * KS, pad_of_kb(g_cells[i].kb)); continue; }   /* the controller plays: its buttons */
        keycap(&g_keysheet[y0 * KS * 128 * KS + x0 * KS], 128 * KS, w * KS, h * KS, key_cap(g_cells[i].kb == 6 ? 0x1B : g_kbv[g_cells[i].kb == 7 ? 21 : g_cells[i].kb], b)); } }   /* B (Back) shows Esc: Esc is Back in the menus (input.c) */

/* the second, bigger button sheet (256x512, content hash 0x255B36DC): the HUD messages ("Y switch to ...") take their icons from it.
   Four sets of A/B/X/Y (two large, two small; found by colour); the other icons are left as they are. Shown at 2x. */
#define KEYSHEET2_HASH 0x255B36DCu
#define KS2 2
static u32 g_keysheet2[256 * KS2 * 512 * KS2];
static const struct { u16 x0, y0, x1, y1; u8 kb; } g_cells2[] = {
    {3, 64, 29, 98, 5}, {36, 64, 62, 98, 6}, {70, 64, 97, 98, 7}, {103, 64, 129, 98, 8},
    {158, 163, 184, 197, 5}, {2, 196, 30, 230, 6}, {36, 196, 64, 230, 7}, {68, 196, 94, 230, 8},
    {44, 366, 58, 391, 5}, {64, 366, 84, 391, 6}, {89, 366, 108, 391, 7}, {114, 366, 130, 391, 8},
    {135, 413, 150, 437, 5}, {154, 413, 174, 437, 6}, {182, 413, 199, 437, 7}, {204, 413, 220, 437, 8} };
static void keysheet2_build(const u32 *src) {
    for (u32 y = 0; y < 512 * KS2; y++) for (u32 x = 0; x < 256 * KS2; x++) g_keysheet2[y * 256 * KS2 + x] = src[(y / KS2) * 256 + x / KS2];
    for (u32 i = 0; i < sizeof g_cells2 / sizeof g_cells2[0]; i++) {
        u32 x0 = g_cells2[i].x0, y0 = g_cells2[i].y0, w = g_cells2[i].x1 - x0 + 1, h = g_cells2[i].y1 - y0 + 1; char b[8]; u32 k = g_cells2[i].kb;
        for (u32 y = 0; y < h * KS2; y++) for (u32 x = 0; x < w * KS2; x++) g_keysheet2[(y0 * KS2 + y) * 256 * KS2 + x0 * KS2 + x] = 0;   /* the icon cleared */
        if (g_pctl) { padcap(&g_keysheet2[y0 * KS2 * 256 * KS2 + x0 * KS2], 256 * KS2, w * KS2, h * KS2, pad_of_kb(k)); continue; }
        keycap(&g_keysheet2[y0 * KS2 * 256 * KS2 + x0 * KS2], 256 * KS2, w * KS2, h * KS2, key_cap(k == 6 ? 0x1B : g_kbv[k == 7 ? 21 : k], b)); } }
/* Dec 8 (user: "the new R prompt looks much better than the other text"): the game's three font sheets (256x512: menu font, the two-size
   font, the title font; hashes from texdump\) are rebuilt at 4x when they load: Catmull-Rom upscaling (separable), then every channel's
   edge steepened x3 around the middle, so the letters keep smooth, sharp outlines when drawn large. Mipmaps on. nofontsharp.txt = off. */
#define FS 4
static u32 g_fontbig[256 * FS * 512 * FS]; static s32 g_fonttmp[512 * 256 * FS * 4];
static int is_font_sheet(u32 h) { return h == 0x4FA6C9A6u || h == 0xE9CD59C5u || h == 0xF16D0ACDu; }
static void font_build(const u32 *src) {
    s32 wt[FS][4]; s32 off[FS];
    for (int p = 0; p < FS; p++) { f32 sx = ((f32)p + 0.5f) / FS - 0.5f; s32 i = sx < 0 ? -1 : 0; f32 t = sx - (f32)i; off[p] = i;
        f32 t2 = t * t, t3 = t2 * t, w[4] = {(-t3 + 2 * t2 - t) * 0.5f, (3 * t3 - 5 * t2 + 2) * 0.5f, (-3 * t3 + 4 * t2 + t) * 0.5f, (t3 - t2) * 0.5f};
        for (int k = 0; k < 4; k++) wt[p][k] = (s32)(w[k] * 1024.0f + (w[k] < 0 ? -0.5f : 0.5f)); }
    const u32 W = 256, H = 512, BW = W * FS;
    for (u32 y = 0; y < H; y++) for (u32 x = 0; x < BW; x++) { u32 p = x % FS; s32 base = (s32)(x / FS) + off[p] - 1;   /* horizontal: x 1024 */
        for (int c = 0; c < 4; c++) { s32 a = 0; for (int k = 0; k < 4; k++) { s32 xx = base + k; if (xx < 0) xx = 0; if (xx >= (s32)W) xx = W - 1; a += wt[p][k] * (s32)((src[y * W + xx] >> (c * 8)) & 255); }
            g_fonttmp[(y * BW + x) * 4 + c] = a; } }   /* value x 1024 */
    for (u32 y = 0; y < H * FS; y++) { u32 p = y % FS; s32 base = (s32)(y / FS) + off[p] - 1;   /* vertical: y 2048, then the steeper edge */
        for (u32 x = 0; x < BW; x++) { u32 o = 0;
            for (int c = 0; c < 4; c++) { s32 a = 0; for (int k = 0; k < 4; k++) { s32 yy = base + k; if (yy < 0) yy = 0; if (yy >= (s32)H) yy = H - 1; a += (wt[p][k] * (g_fonttmp[(yy * BW + x) * 4 + c] >> 4)) >> 6; }
                s32 v = a >> 10; v = (v - 128) * 3 + 128; if (v < 0) v = 0; if (v > 255) v = 255; o |= (u32)v << (c * 8); }
            g_fontbig[y * BW + x] = o; } } }
static GLuint tex_get(TI *t) {
    TCACHE *e = 0, *free_ = 0, *old = &g_tc[0]; ab_poll(); kb_poll();
    for (u32 i = 0; i < NTC; i++) {
        TCACHE *c = &g_tc[i];
        if (!c->tex) { if (!free_) free_ = c; continue; }
        if (c->off == t->off && c->fmt == t->fmt && c->rect == (t->linear ? t->rect : 0) && c->pal == t->pal) { e = c; break; }
        if (c->frame < old->frame) old = c;
    }
    if (e && e->frame == g_frame) { g_last_mips = e->mips; return e->tex; }
    u32 h = tex_hash(t);
    if (e && e->hash == h) { e->frame = g_frame; g_last_mips = e->mips; return e->tex; }
    if (!e) { e = free_ ? free_ : old; if (!e->tex) glGenTextures(1, &e->tex); }
    e->off = t->off; e->fmt = t->fmt; e->rect = t->linear ? t->rect : 0; e->pal = t->pal; e->hash = h; e->frame = g_frame; e->w = t->w; e->h = t->h;
    for (u32 y = 0; y < t->h; y++) for (u32 x = 0; x < t->w; x++) g_tbuf[y * t->w + x] = texel(t, x, y);
    {   /* probe (texdump.txt, Milestone 99): every small texture once, as texdump\<hash>_<w>x<h>.bmp (to find the button icons) */
        static u32 on = 2, n, seen[512], ns; if (on == 2) on = GetFileAttributesA("texdump.txt") != 0xFFFFFFFF;
        if (on && t->w <= 512 && t->h <= 512 && (t->w >= 16 && t->h >= 16) && n < 500) { u32 k = 0; while (k < ns && seen[k] != h) k++;
            if (k == ns && ns < 512) { seen[ns++] = h; n++; CreateDirectoryA("texdump", 0);
                char nm[64]; u32 q = 0; const char *pre = "texdump\\"; while (*pre) nm[q++] = *pre++; for (int s = 28; s >= 0; s -= 4) nm[q++] = "0123456789abcdef"[(h >> s) & 15];
                nm[q++] = '_'; { u32 v = t->w; char d[6]; int z = 0; do d[z++] = (char)('0' + v % 10); while (v /= 10); while (z) nm[q++] = d[--z]; } nm[q++] = 'x'; { u32 v = t->h; char d[6]; int z = 0; do d[z++] = (char)('0' + v % 10); while (v /= 10); while (z) nm[q++] = d[--z]; }
                nm[q++] = '.'; nm[q++] = 'b'; nm[q++] = 'm'; nm[q++] = 'p'; nm[q] = 0;
                HANDLE fh = CreateFileA(nm, 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { u8 hd[54]; zero(hd, 54); u32 sz = t->w * t->h * 4; hd[0] = 'B'; hd[1] = 'M'; *(u32 *)(hd + 2) = 54 + sz; *(u32 *)(hd + 10) = 54; *(u32 *)(hd + 14) = 40;
                    *(s32 *)(hd + 18) = (s32)t->w; *(s32 *)(hd + 22) = -(s32)t->h; *(u16 *)(hd + 26) = 1; *(u16 *)(hd + 28) = 32; *(u32 *)(hd + 34) = sz; DWORD wr; WriteFile(fh, hd, 54, &wr, 0); WriteFile(fh, g_tbuf, sz, &wr, 0); CloseHandle(fh); } } } }
    glBindTexture(0x0DE1, e->tex);
    if (g_keyicons && t->w == 256 && t->h == 512 && h == KEYSHEET2_HASH) {   /* the HUD messages' icons as key caps */
        keysheet2_build(g_tbuf); glTexImage2D(0x0DE1, 0, 0x8058, 256 * KS2, 512 * KS2, 0, 0x80E1, 0x1401, g_keysheet2);
        e->mips = !t->linear && ((t->fmt >> 16) & 0xF) > 1; if (e->mips) glGenerateMipmap(0x0DE1); g_last_mips = e->mips;
        glTexParameterf(0x0DE1, 0x8501, -1.0f); return e->tex; }
    if (g_keyicons && t->w == 128 && t->h == 256 && h == KEYSHEET_HASH) {   /* Milestone 99: the button prompts as key caps */
        keysheet_build(g_tbuf); glTexImage2D(0x0DE1, 0, 0x8058, 128 * KS, 256 * KS, 0, 0x80E1, 0x1401, g_keysheet);
        e->mips = !t->linear && ((t->fmt >> 16) & 0xF) > 1; if (e->mips) glGenerateMipmap(0x0DE1); g_last_mips = e->mips;
        glTexParameterf(0x0DE1, 0x8501 /* TEXTURE_LOD_BIAS */, -1.0f);   /* drawn small: read from the sharper levels (the key caps' letters) */
        return e->tex; }
    { static u32 on = 2, tl; u32 now = GetTickCount(); if (on == 2 || now - tl > 1000) { tl = now; on = GetFileAttributesA("nofontsharp.txt") == 0xFFFFFFFF; }
      if (on && t->w == 256 && t->h == 512 && is_font_sheet(h)) {
        font_build(g_tbuf); glTexImage2D(0x0DE1, 0, 0x8058, 256 * FS, 512 * FS, 0, 0x80E1, 0x1401, g_fontbig);
        e->mips = 1; glGenerateMipmap(0x0DE1); g_last_mips = 1; return e->tex; } }
    glTexImage2D(0x0DE1, 0, 0x8058 /* RGBA8 */, t->w, t->h, 0, 0x80E1 /* BGRA */, 0x1401, g_tbuf);
    /* mipmaps (Milestone 80): generated on the GPU when the Xbox texture has more than one level */
    e->mips = !t->linear && ((t->fmt >> 16) & 0xF) > 1;
    if (e->mips) glGenerateMipmap(0x0DE1);
    g_last_mips = e->mips;
    return e->tex;
}

/* cube maps (Milestone 88): the NV2A stores the 6 faces one after another (+X -X +Y -Y +Z -Z, as Direct3D), each with
   its whole mip chain, padded to 128 bytes. Brute Force lights its characters (and more) with cube maps; texture mode 3
   used to sample black, which left characters dark. */
typedef struct { u32 off, fmt, hash, frame; GLuint tex; int mips; } CCACHE;
static CCACHE g_cc[64];
static GLuint tex_get_cube(TI *t) {
    u32 levels = (t->fmt >> 16) & 0xF; if (!levels) levels = 1;
    u32 face = 0; for (u32 l = 0; l < levels; l++) { TI s = *t; s.w = t->w >> l; s.h = t->h >> l; if (!s.w) s.w = 1; if (!s.h) s.h = 1; face += tex_bytes(&s); }
    face = (face + 127) & ~127u;
    u32 h = 2166136261u; for (u32 f = 0; f < 6; f++) { TI s = *t; s.off = t->off + f * face; h = (h ^ tex_hash(&s)) * 16777619u; }
    CCACHE *e = 0, *old = &g_cc[0];
    for (u32 i = 0; i < 64; i++) { CCACHE *c = &g_cc[i]; if (c->tex && c->off == t->off && c->fmt == t->fmt) { e = c; break; } if (!c->tex) { old = c; break; } if (c->frame < old->frame) old = c; }
    if (e && (e->frame == g_frame || e->hash == h)) { e->frame = g_frame; g_last_mips = e->mips; return e->tex; }
    if (!e) { e = old; if (!e->tex) glGenTextures(1, &e->tex); }
    e->off = t->off; e->fmt = t->fmt; e->hash = h; e->frame = g_frame; e->mips = levels > 1;
    glBindTexture(0x8513 /* CUBE_MAP */, e->tex);
    for (u32 f = 0; f < 6; f++) { TI s = *t; s.off = t->off + f * face;
        for (u32 y = 0; y < t->h; y++) for (u32 x = 0; x < t->w; x++) g_tbuf[y * t->w + x] = texel(&s, x, y);
        glTexImage2D(0x8515 + f, 0, 0x8058, t->w, t->h, 0, 0x80E1, 0x1401, g_tbuf); }
    if (e->mips) glGenerateMipmap(0x8513);
    g_last_mips = e->mips; return e->tex;
}

/* ---- surfaces: one frame-buffer object per (colour address, size) ---- */
typedef struct { u32 coff, zoff, w, h, used, drawn, gpu_frame; GLuint fbo, col, dep; u32 gs; } FB;   /* gs: GPU scale (Milestone 96: internal resolution) */   /* gpu_frame: when it was last drawn on the GPU (ms) */
#define NFB 64
static FB g_fb[NFB];
static u32 g_hs_surf, g_hs_rast, g_hs_tex;
/* depth buffers (Milestone 88): one per (Xbox depth address, size), shared by every colour surface that uses it, as on
   the NV2A. With a private depth buffer per colour surface, the sun's visibility test (drawn with another colour surface
   but the scene's depth buffer) passed everywhere: full glare even behind mountains. */
typedef struct { u32 zoff, w, h, used; GLuint rb, ctex, cfbo; u32 cframe, gs; } DEP;   /* rb is a depth-stencil TEXTURE (Milestone 88: shadow maps read it); gs: its GPU scale */
static DEP g_dep[32];
/* Milestone 96: internal resolution. Every surface (colour and depth) is allocated at g_res x its Xbox size on the GPU; the game's
   own numbers (sizes, texture coordinates, positions) stay as they are: viewports, scissors, read-backs and pixel counts are scaled
   where they meet the GPU. resscale.txt: the factor (1-4, default 2), read once at start. A surface whose scaled size would pass
   4096 stays at 1 (its depth buffer has the same size, so the same scale). */
static u32 g_res;
static u32 res_scale(u32 w, u32 h) {
    if (!g_res) { g_res = 2; HANDLE f = CreateFileA("resscale.txt", 0x80000000, 1, 0, 3, 0x80, 0);
        if (f != (HANDLE)-1) { char t[8] = {0}; DWORD n = 0; ReadFile(f, t, 7, &n, 0); CloseHandle(f); if (n && t[0] >= 0x31 && t[0] <= 0x34) g_res = t[0] - 0x30; } }
    return (w * g_res <= 4096 && h * g_res <= 4096) ? g_res : 1; }
static GLuint dep_get(u32 zoff, u32 w, u32 h, int *fresh) {
    DEP *d = 0; *fresh = 0;
    for (u32 i = 0; i < 32; i++) if (g_dep[i].rb && g_dep[i].zoff == zoff && g_dep[i].w == w && g_dep[i].h == h) { d = &g_dep[i]; break; }
    if (!d) { for (u32 i = 0; i < 32 && !d; i++) if (!g_dep[i].rb) d = &g_dep[i];
        if (!d) { d = &g_dep[0]; for (u32 i = 1; i < 32; i++) if (g_dep[i].used < d->used) d = &g_dep[i]; }
        if (!d->rb) glGenTextures(1, &d->rb);
        d->zoff = zoff; d->w = w; d->h = h; d->gs = res_scale(w, h); glBindTexture(0x0DE1, d->rb);
        glTexImage2D(0x0DE1, 0, 0x88F0 /* DEPTH24_STENCIL8 */, w * d->gs, h * d->gs, 0, 0x84F9 /* DEPTH_STENCIL */, 0x84FA /* UNSIGNED_INT_24_8 */, 0);
        if (d->ctex) { glBindTexture(0x0DE1, d->ctex); glTexImage2D(0x0DE1, 0, 0x8058, w * d->gs, h * d->gs, 0, 0x80E1, 0x1401, 0); glBindTexture(0x0DE1, d->rb); }   /* a reused slot: its colour copy at the new size */
        glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        *fresh = 1; }
    d->used = g_frame; return d->rb;
}
static DEP *dep_by_addr(u32 a) { DEP *b = 0; for (u32 i = 0; i < 32; i++) if (g_dep[i].rb && g_dep[i].zoff == a && (!b || g_dep[i].w * g_dep[i].h > b->w * b->h)) b = &g_dep[i]; return b; }   /* the largest one at that address */
static FB *fb_get(u32 coff, u32 zoff, u32 w, u32 h) {
    FB *f = 0;
    for (u32 i = 0; i < NFB; i++) if (g_fb[i].fbo && g_fb[i].coff == coff && g_fb[i].w == w && g_fb[i].h == h) { f = &g_fb[i]; break; }
    if (!f) {
        for (u32 i = 0; i < NFB && !f; i++) if (!g_fb[i].fbo) f = &g_fb[i];
        if (!f) { f = &g_fb[0]; for (u32 i = 1; i < NFB; i++) if (g_fb[i].used < f->used) f = &g_fb[i]; }
        if (!f->fbo) { glGenFramebuffers(1, &f->fbo); glGenTextures(1, &f->col); }
        f->coff = coff; f->w = w; f->h = h; f->dep = 0; f->gs = res_scale(w, h);
        glBindTexture(0x0DE1, f->col); glTexImage2D(0x0DE1, 0, 0x8058, w * f->gs, h * f->gs, 0, 0x80E1, 0x1401, 0);
        glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601);
        glBindFramebuffer(0x8D40, f->fbo);
        glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, f->col, 0);
        glClearColor(0, 0, 0, 1); glDisable(0x0C11); glColorMask(1, 1, 1, 1); glClear(0x4000);   /* colour only: the depth buffer may be shared */
        g_hs_surf = g_hs_rast = g_hs_tex = 0;   /* this disturbed the cached GL state */
    }
    {   int fresh; GLuint rb = dep_get(zoff, w, h, &fresh);
        if (f->dep != rb || f->zoff != zoff) { f->dep = rb; f->zoff = zoff; glBindFramebuffer(0x8D40, f->fbo); glFramebufferTexture2D(0x8D40, 0x821A /* DEPTH_STENCIL_ATTACHMENT */, 0x0DE1, rb, 0); g_hs_surf = g_hs_rast = g_hs_tex = 0; }
        if (fresh) { glBindFramebuffer(0x8D40, f->fbo); glDisable(0x0C11); glClearDepth(1); glClearStencil(0); glDepthMask(1); glStencilMask(0xFF); glClear(0x0500); g_hs_surf = g_hs_rast = g_hs_tex = 0; } }
    f->used = g_frame;
    return f;
}
static FB *fb_by_color(u32 coff) { FB *b = 0; for (u32 i = 0; i < NFB; i++) if (g_fb[i].fbo && g_fb[i].coff == coff && (!b || g_fb[i].used > b->used)) b = &g_fb[i]; return b; }

/* the current surface, from the registers */
static FB *surface(u32 *W, u32 *H, u32 *zbits) {
    u32 f = K(0x208), hz = K(0x200), vt = K(0x204);
    u32 w = (hz & 0xFFFF) + (hz >> 16), h = (vt & 0xFFFF) + (vt >> 16);
    if (((f >> 8) & 0xF) == 2) { w = 1u << ((f >> 16) & 0xF); h = 1u << ((f >> 24) & 0xF); }
    if (!w || !h || w > 4096 || h > 4096) return 0;
    *W = w; *H = h; *zbits = ((f >> 4) & 0xF) == 1 ? 16 : 24;
    return fb_get(K(0x210), K(0x214), w, h);
}

/* ---- the uber shader ---- */
static const char *g_vs =
"#version 130\n"
"in vec4 a_pos, a_d0, a_d1, a_t0, a_t1, a_t2, a_t3; in float a_fog;\n"
"uniform vec4 u_vp; uniform vec2 u_hud;\n"
"out vec4 v_d0, v_d1, v_t0, v_t1, v_t2, v_t3; out float v_fogc;\n"
"void main() {\n"
"  float w = a_pos.w; if (w == 0.0) w = 1.0;\n"
"  float px = a_pos.x; if (u_hud.x > 0.0 && abs(w - 1.0) <= 1e-5) px = u_hud.y + (px - u_hud.y) * u_hud.x;\n"   /* Milestone 96: the HUD in widescreen */
"  vec3 n = vec3(px * u_vp.x - 1.0, a_pos.y * u_vp.y - 1.0, a_pos.z * u_vp.z - 1.0);\n"
"  gl_Position = vec4(n * w, w);\n"
"  v_d0 = a_d0; v_d1 = a_d1; v_t0 = a_t0; v_t1 = a_t1; v_t2 = a_t2; v_t3 = a_t3; v_fogc = a_fog;\n"
"}\n";
static const char *g_fs =
"#version 130\n"
"in vec4 v_d0, v_d1, v_t0, v_t1, v_t2, v_t3; in float v_fogc;\n"
"uniform sampler2D s0, s1, s2, s3; uniform samplerCube c0, c1, c2, c3; uniform sampler2DShadow d0, d1, d2, d3; uniform ivec4 u_shadow; uniform vec4 u_zscale, u_sbias; uniform vec4 u_fogp; uniform int u_fogon;\n"
"uniform ivec4 u_tmode; uniform vec4 u_tscale[4];\n"
"uniform int u_nst, u_muxmsb;\n"
"uniform ivec4 u_crg[8], u_crep[8], u_cmap[8], u_arg[8], u_aal[8], u_amap[8], u_cdst[8], u_adst[8];\n"
"uniform ivec2 u_op[8];\n"
"uniform vec4 u_f0[8], u_f1[8], u_fog;\n"
"uniform ivec4 u_fa, u_fb, u_frep, u_finv;\n"
"uniform ivec2 u_atest;\n"
"out vec4 o_col;\n"
"vec4 R[16];\n"
"float mapf(float x, int m) { if (m == 0) return max(x, 0.0); if (m == 1) return 1.0 - clamp(x, 0.0, 1.0); if (m == 2) return 2.0 * max(x, 0.0) - 1.0;\n"
"  if (m == 3) return -2.0 * max(x, 0.0) + 1.0; if (m == 4) return max(x, 0.0) - 0.5; if (m == 5) return -max(x, 0.0) + 0.5; if (m == 6) return x; return -x; }\n"
"float opf(float x, int o) { if (o == 1) x -= 0.5; else if (o == 2) x *= 2.0; else if (o == 3) x = 2.0 * (x - 0.5); else if (o == 4) x *= 4.0; else if (o == 6) x *= 0.5; return clamp(x, -1.0, 1.0); }\n"
"vec4 opv(vec4 v, ivec2 o) { return vec4(opf(v.r, o.x), opf(v.g, o.x), opf(v.b, o.x), opf(v.a, o.y)); }\n"
"vec4 fin(int reg, int rep, int inv) { vec4 c = R[reg]; if (rep != 0) c = vec4(c.a); c = clamp(c, 0.0, 1.0); return inv != 0 ? vec4(1.0) - c : c; }\n"
"vec4 tx(sampler2D s, int m, vec4 t, vec4 sc) {\n"
"  if (m == 4) return clamp(t, 0.0, 1.0);\n"
"  if (m != 1 && m != 2) return vec4(0.0);\n"
"  vec2 c = t.xy; if (t.w != 0.0 && t.w != 1.0) c /= t.w;\n"
"  return texture(s, c * sc.xy + sc.zw); }\n"
"void main() {\n"
"  for (int i = 0; i < 16; i++) R[i] = vec4(0.0);\n"
"  R[3] = u_fog; R[4] = clamp(v_d0, 0.0, 1.0); R[5] = clamp(v_d1, 0.0, 1.0);\n"
"  if (u_fogon != 0) { float d = v_fogc; int m = int(u_fogp.w); if (m >= 2) d = abs(d); float f;\n"
"    if (m == 0 || m == 2) f = u_fogp.x + d * u_fogp.y - 1.0; else if (m == 1 || m == 3) f = exp2(-d * u_fogp.y * 1.442695); else f = exp2(-d * d * u_fogp.y * u_fogp.y * 1.442695);\n"
"    R[3].a = clamp(f, 0.0, 1.0); }\n"
"  R[8] = u_tmode.x == 3 ? texture(c0, v_t0.xyz) : tx(s0, u_tmode.x, v_t0, u_tscale[0]); R[9] = u_tmode.y == 3 ? texture(c1, v_t1.xyz) : tx(s1, u_tmode.y, v_t1, u_tscale[1]);\n"
"  R[10] = u_tmode.z == 3 ? texture(c2, v_t2.xyz) : tx(s2, u_tmode.z, v_t2, u_tscale[2]); R[11] = u_tmode.w == 3 ? texture(c3, v_t3.xyz) : tx(s3, u_tmode.w, v_t3, u_tscale[3]);\n"
"  if (u_shadow.x == 1) R[8] = vec4(texture(d0, vec3(v_t0.xy / v_t0.w * u_tscale[0].xy, v_t0.z / v_t0.w / u_zscale.x + u_sbias.x)));\n"
"  if (u_shadow.y == 1) R[9] = vec4(texture(d1, vec3(v_t1.xy / v_t1.w * u_tscale[1].xy, v_t1.z / v_t1.w / u_zscale.y + u_sbias.y)));\n"
"  if (u_shadow.z == 1) R[10] = vec4(texture(d2, vec3(v_t2.xy / v_t2.w * u_tscale[2].xy, v_t2.z / v_t2.w / u_zscale.z + u_sbias.z)));\n"
"  if (u_shadow.w == 1) R[11] = vec4(texture(d3, vec3(v_t3.xy / v_t3.w * u_tscale[3].xy, v_t3.z / v_t3.w / u_zscale.w + u_sbias.w)));\n"
"  if (u_shadow.x == 2) R[8] = vec4(1.0); if (u_shadow.y == 2) R[9] = vec4(1.0); if (u_shadow.z == 2) R[10] = vec4(1.0); if (u_shadow.w == 2) R[11] = vec4(1.0);\n"
"  if (u_shadow.x == 3) R[8] = vec4(0.0); if (u_shadow.y == 3) R[9] = vec4(0.0); if (u_shadow.z == 3) R[10] = vec4(0.0); if (u_shadow.w == 3) R[11] = vec4(0.0);\n"
"  if (u_shadow.x == 4) R[8] = v_t0.z / v_t0.w / u_zscale.x >= 1.0 || v_t0.w <= 0.0 ? vec4(0.0) : vec4(texture(d0, vec3(v_t0.xy / v_t0.w * u_tscale[0].xy, v_t0.z / v_t0.w / u_zscale.x + u_sbias.x)));\n"
"  if (u_shadow.y == 4) R[9] = v_t1.z / v_t1.w / u_zscale.y >= 1.0 || v_t1.w <= 0.0 ? vec4(0.0) : vec4(texture(d1, vec3(v_t1.xy / v_t1.w * u_tscale[1].xy, v_t1.z / v_t1.w / u_zscale.y + u_sbias.y)));\n"
"  if (u_shadow.z == 4) R[10] = v_t2.z / v_t2.w / u_zscale.z >= 1.0 || v_t2.w <= 0.0 ? vec4(0.0) : vec4(texture(d2, vec3(v_t2.xy / v_t2.w * u_tscale[2].xy, v_t2.z / v_t2.w / u_zscale.z + u_sbias.z)));\n"
"  if (u_shadow.w == 4) R[11] = v_t3.z / v_t3.w / u_zscale.w >= 1.0 || v_t3.w <= 0.0 ? vec4(0.0) : vec4(texture(d3, vec3(v_t3.xy / v_t3.w * u_tscale[3].xy, v_t3.z / v_t3.w / u_zscale.w + u_sbias.w)));\n"
"  R[12].a = R[8].a;\n"
"  for (int s = 0; s < u_nst; s++) {\n"
"    R[1] = u_f0[s]; R[2] = u_f1[s];\n"
"    vec4 I[4];\n"
"    for (int j = 0; j < 4; j++) {\n"
"      vec4 c = R[u_crg[s][j]]; vec3 cc = u_crep[s][j] != 0 ? vec3(c.a) : c.rgb;\n"
"      vec4 a = R[u_arg[s][j]]; float aa = u_aal[s][j] != 0 ? a.a : a.b;\n"
"      int cm = u_cmap[s][j];\n"
"      I[j] = vec4(mapf(cc.r, cm), mapf(cc.g, cm), mapf(cc.b, cm), mapf(aa, u_amap[s][j]));\n"
"    }\n"
"    vec4 AB = I[0] * I[1], CD = I[2] * I[3]; int fl = u_cdst[s].w;\n"
"    if ((fl & 1) != 0) AB.rgb = vec3(dot(I[0].rgb, I[1].rgb));\n"
"    if ((fl & 2) != 0) CD.rgb = vec3(dot(I[2].rgb, I[3].rgb));\n"
"    bool sel = u_muxmsb != 0 ? R[12].a >= 0.5 : (int(clamp(R[12].a, 0.0, 1.0) * 255.0 + 0.5) & 1) != 0;\n"
"    vec4 SUM = AB + CD, MX = sel ? CD : AB;\n"
"    if ((fl & 4) != 0) SUM.rgb = MX.rgb; if (u_adst[s].w != 0) SUM.a = MX.a;\n"
"    AB = opv(AB, u_op[s]); CD = opv(CD, u_op[s]); SUM = opv(SUM, u_op[s]);\n"
"    int d = u_cdst[s].x; if (d != 0) { R[d].rgb = AB.rgb; if ((fl & 8) != 0) R[d].a = AB.b; }\n"
"    d = u_cdst[s].y; if (d != 0) { R[d].rgb = CD.rgb; if ((fl & 16) != 0) R[d].a = CD.b; }\n"
"    d = u_cdst[s].z; if (d != 0) R[d].rgb = SUM.rgb;\n"
"    d = u_adst[s].x; if (d != 0) R[d].a = AB.a;\n"
"    d = u_adst[s].y; if (d != 0) R[d].a = CD.a;\n"
"    d = u_adst[s].z; if (d != 0) R[d].a = SUM.a;\n"
"  }\n"
"  vec4 E = fin(u_fb.x, u_frep.y & 1, u_finv.y & 1), F = fin(u_fb.y, (u_frep.y >> 1) & 1, (u_finv.y >> 1) & 1);\n"
"  R[15] = vec4(E.rgb * F.rgb, 1.0);\n"
"  vec4 v1 = clamp(R[5], 0.0, 1.0), r0 = clamp(R[12], 0.0, 1.0);\n"
"  if ((u_fb.w & 2) != 0) v1 = vec4(1.0) - v1; if ((u_fb.w & 4) != 0) r0 = vec4(1.0) - r0;\n"
"  vec4 vr = v1 + r0; if ((u_fb.w & 1) != 0) vr = min(vr, vec4(1.0)); R[14] = vec4(vr.rgb, 1.0);\n"
"  vec4 A = fin(u_fa.x, u_frep.x & 1, u_finv.x & 1), B = fin(u_fa.y, (u_frep.x >> 1) & 1, (u_finv.x >> 1) & 1);\n"
"  vec4 C = fin(u_fa.z, (u_frep.x >> 2) & 1, (u_finv.x >> 2) & 1), D = fin(u_fa.w, (u_frep.x >> 3) & 1, (u_finv.x >> 3) & 1);\n"
"  vec3 rgb = clamp(A.rgb * B.rgb + (vec3(1.0) - A.rgb) * C.rgb + D.rgb, 0.0, 1.0);\n"
"  vec4 g = R[u_fb.z]; float ga = clamp((u_frep.y & 4) != 0 ? g.a : g.b, 0.0, 1.0); if ((u_finv.y & 4) != 0) ga = 1.0 - ga;\n"
"  if (u_atest.x >= 0) { int a8 = int(ga * 255.0 + 0.5), r = u_atest.y; int f = u_atest.x; bool ok = f == 7 || (f == 1 && a8 < r) || (f == 2 && a8 == r) || (f == 3 && a8 <= r) || (f == 4 && a8 > r) || (f == 5 && a8 != r) || (f == 6 && a8 >= r); if (!ok) discard; }\n"
"  o_col = vec4(rgb, ga);\n"
"}\n";
static int g_v2b;   /* see va2_leave */
static GLuint g_prog, g_vbo, g_vao; static GLuint g_ubo; static u32 g_vsh_built;   /* g_vsh_built: vertex programs linked (hitch log) */   /* g_ubo: the constants block (Nov 23), see g_vc */
static GLint u_vp, u_tmode, u_tscale, u_nst, u_muxmsb, u_crg, u_crep, u_cmap, u_arg, u_aal, u_amap, u_cdst, u_adst, u_op, u_f0, u_f1, u_fog, u_fa, u_fb, u_frep, u_finv, u_atest, u_c, u_fogp, u_fogon, u_shadow, u_zscale, u_sbias, u_hud, u_pr, u_pon;
/* one linked program: its uniform locations (copied into the globals above when it is used) */
typedef struct { u32 key, used, cgen, ustate, cok; GLuint id; GLint loc[31]; f32 hud[2]; f32 vp[4]; u32 ptouch; GLuint vs; } PROG;   /* ustate: hash of the state its uniforms were set for */   /* cgen: the constants generation it last got */   /* hud: the u_hud it holds */
#define ULIST(X) X(u_vp) X(u_tmode) X(u_tscale) X(u_nst) X(u_muxmsb) X(u_crg) X(u_crep) X(u_cmap) X(u_arg) X(u_aal) X(u_amap) X(u_cdst) X(u_adst) X(u_op) X(u_f0) X(u_f1) X(u_fog) X(u_fa) X(u_fb) X(u_frep) X(u_finv) X(u_atest) X(u_c) X(u_fogp) X(u_fogon) X(u_shadow) X(u_zscale) X(u_sbias) X(u_hud) X(u_pr) X(u_pon)
/* Milestone 96: the 2D HUD in a widescreen window. Screen-space vertices (w == 1) are squeezed horizontally by u_hud.x (= 4:3 / window
   aspect) about the x u_hud.y: 0, 320 or 640 by the screen third the draw's centre is in, so each piece keeps its shape and its side of
   the screen, and the pieces of one element (the radar and its dots) stay together. 3D vertices are never touched. nohudfix.txt = off. */
static f32 g_hud_k = 1.0f;
static void prog_locs(PROG *p) { u32 i = 0; p->cgen = 0; p->cok = 0; p->ustate = 0;   /* Dec 14: a reused slot is a new program (no constants yet) */
    #define GETL(n) p->loc[i++] = glGetUniformLocation(p->id, #n);
    ULIST(GETL)
    if (g_ubo) { GLuint bi = glGetUniformBlockIndex_(p->id, "CB"); if (bi != 0xFFFFFFFFu) glUniformBlockBinding_(p->id, bi, 0); }   /* constants block (Nov 23) */
    glUseProgram(p->id); { static const char *cn[4] = {"c0", "c1", "c2", "c3"}, *dn[4] = {"d0", "d1", "d2", "d3"}; for (int k = 0; k < 4; k++) { glUniform1i(glGetUniformLocation(p->id, cn[k]), 4 + k); glUniform1i(glGetUniformLocation(p->id, dn[k]), 8 + k); } } glUniform1i(glGetUniformLocation(p->id, "s0"), 0); glUniform1i(glGetUniformLocation(p->id, "s1"), 1); glUniform1i(glGetUniformLocation(p->id, "s2"), 2); glUniform1i(glGetUniformLocation(p->id, "s3"), 3); }
static PROG *g_curp;
static void prog_use(PROG *p) { if (g_curp == p) return; g_curp = p; u32 i = 0;
    #define SETL(n) n = p->loc[i++];
    ULIST(SETL)
    glUseProgram(p->id); }
static void hud_uniform(f32 k, f32 anchor) { if (!g_curp || u_hud < 0) return; if (g_curp->hud[0] != k || g_curp->hud[1] != anchor) { g_curp->hud[0] = k; g_curp->hud[1] = anchor; glUniform2f(u_hud, k, anchor); } }
static PROG g_fixedp;   /* the program for vertices the loader transformed */
static GLuint compile(GLenum type, const char *src) {
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, 0); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, 0x8B81, &ok);
    if (!ok) { char log[200]; GLsizei n = 0; glGetShaderInfoLog(s, 199, &n, log); log[n < 199 ? n : 199] = 0; info(" shader: "); info(log); return 0; }
    return s;
}

/* ---- state for one draw ---- */
static void unpack4(u32 c, f32 *o) { o[0] = ((c >> 16) & 255) / 255.0f; o[1] = ((c >> 8) & 255) / 255.0f; o[2] = (c & 255) / 255.0f; o[3] = (c >> 24) / 255.0f; }
static FB *g_cur_fb; static int g_skip_draw, g_noshadow;   /* g_noshadow: noshadowmap.txt (A/B) */   /* set by apply_state for the A/B test nortt.txt */
/* Milestone 81: each group of state is only re-applied when the registers it depends on changed (hashes) */
static u32 hrange(u32 a, u32 b) { u32 h = 2166136261u; for (u32 m = a; m < b; m += 4) h = (h ^ K(m)) * 16777619u; return h; }
static f32 g_wide_k = 1.0f;   /* Milestone 96: horizontal squeeze of the 3D scene = (4/3) / window aspect (1 for a 4:3 window); set in present_tex */
static GLint g_tmode_c[4], g_shad_c[4]; static f32 g_tsc_c[16], g_zs_c[4], g_sb_c[4];
static void state_cache_reset(void) { g_hs_surf = g_hs_rast = g_hs_tex = 0; }
/* Milestone 89: a depth buffer read as a colour texture (the glow pass reads the scene's depth-stencil buffer as R8G8B8A8:
   its alpha = stencil = the per-object glow threshold). OpenGL keeps depth/stencil on the GPU, so the stencil is copied into
   the alpha of a colour texture (once per frame per buffer). Without it the threshold read 0 and nearly everything glowed (haze). */
static GLuint g_cvprog, g_cvao; static GLint g_cv_st;
/* Milestone 96: RGB = the 24 depth bits too (R = bits 23-16, G = 15-8, B = 7-0, as the R8G8B8A8 read of a Z24S8 word gives them).
   With RGB 0, an effect that reads depth from this texture (in the Rescue Brutus cutscene) saw "all near" and darkened the screen
   for a moment. The depth and stencil views of one texture can't be sampled together: two passes, depth -> RGB, stencil -> A. */
static GLuint g_cvprog_d; static GLint g_cv_dt;
/* dcollog.txt (Milestone 96, checked every second): every draw that reads a depth buffer as colour -> dcol_log.txt (hex):
   frame, stage, texture address/format, buffer size, target width and colour offset, blend enable/funcs, colour mask,
   combiner registers 0x1E60 0x288 0x28C 0x260 0xAC0 0xA60 0xA80 0x1E40 0x1E44, alpha test; and "SHOT n" lines at F12 */
static u32 g_dcol_on = 1;   /* records are kept in a ring (the last 4096 reads) and written to dcol_log.txt at each F12 */
#define DCOL_N 2048
#define DCOL_W 64
static u32 g_dcol_ring[DCOL_N][DCOL_W], g_dcol_w;
static void dcol_line(const u32 *v, int n, const char *tag) {
    if (tag[0] == 'R') { u32 *r = g_dcol_ring[g_dcol_w++ % DCOL_N]; for (int z = 0; z < DCOL_W; z++) r[z] = z < n ? v[z] : 0; return; }
    if (GetFileAttributesA("dcollog.txt") == 0xFFFFFFFF) return;
    HANDLE fh = CreateFileA("dcol_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh == (HANDLE)-1) return;
    static char tx[DCOL_N * (DCOL_W * 9 + 4) + 200]; u32 q = 0;
    u32 first = g_dcol_w > DCOL_N ? g_dcol_w - DCOL_N : 0;
    for (u32 k = first; k < g_dcol_w; k++) { u32 *r = g_dcol_ring[k % DCOL_N]; tx[q++] = 'R';
        for (int z = 0; z < DCOL_W; z++) { tx[q++] = 0x20; for (int s = 28; s >= 0; s -= 4) tx[q++] = "0123456789ABCDEF"[(r[z] >> s) & 15]; } tx[q++] = 13; tx[q++] = 10; }
    for (const char *s = tag; *s; s++) tx[q++] = *s;
    for (int z = 0; z < n; z++) { tx[q++] = 0x20; for (int s = 28; s >= 0; s -= 4) tx[q++] = "0123456789ABCDEF"[(v[z] >> s) & 15]; } tx[q++] = 13; tx[q++] = 10;
    DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); g_dcol_w = 0; }
static int is_depth_fmt(u32 cf) { return cf >= 0x2A && cf <= 0x31; }
static void dep_color(DEP *d) {
    if (d->cframe == g_frame + 1 && g_ab != 6) return; d->cframe = g_frame + 1;   /* abtest.txt 6: copy at every read (test) */
    if (!g_cvprog) {
        GLuint vs = compile(0x8B31, "#version 130\nvoid main() { gl_Position = vec4(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform usampler2D st; out vec4 o;\nvoid main() { uint s = texelFetch(st, ivec2(gl_FragCoord.xy), 0).r; o = vec4(0.0, 0.0, 0.0, float(s) / 255.0); }\n");
        if (!vs || !fs) { g_cvprog = 0xFFFFFFFF; return; }
        g_cvprog = glCreateProgram(); glAttachShader(g_cvprog, vs); glAttachShader(g_cvprog, fs); glBindFragDataLocation(g_cvprog, 0, "o"); glLinkProgram(g_cvprog);
        glGenVertexArrays(1, &g_cvao); g_cv_st = glGetUniformLocation(g_cvprog, "st");
        GLuint fs2 = compile(0x8B30, "#version 130\nuniform sampler2D dt; out vec4 o;\nvoid main() { float d = texelFetch(dt, ivec2(gl_FragCoord.xy), 0).r; uint z = uint(clamp(d, 0.0, 1.0) * 16777215.0 + 0.5);\n"
            "  o = vec4(float((z >> 16u) & 255u) / 255.0, float((z >> 8u) & 255u) / 255.0, float(z & 255u) / 255.0, 0.0); }\n");
        if (fs2) { g_cvprog_d = glCreateProgram(); glAttachShader(g_cvprog_d, vs); glAttachShader(g_cvprog_d, fs2); glBindFragDataLocation(g_cvprog_d, 0, "o"); glLinkProgram(g_cvprog_d); g_cv_dt = glGetUniformLocation(g_cvprog_d, "dt"); } }
    if (g_cvprog == 0xFFFFFFFF) return;
    if (!d->ctex) { glGenTextures(1, &d->ctex); glGenFramebuffers(1, &d->cfbo); }
    glActiveTexture(0x84C0 + 12); glBindTexture(0x0DE1, d->ctex);
    glTexImage2D(0x0DE1, 0, 0x8058, d->w * d->gs, d->h * d->gs, 0, 0x80E1, 0x1401, 0);   /* the same GPU size as the depth buffer it copies */
    glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601);
    glBindFramebuffer(0x8D40, d->cfbo); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, d->ctex, 0);
    glViewport(0, 0, d->w * d->gs, d->h * d->gs); glDisable(0x0C11); glDisable(0x0BE2); glDisable(0x0B71); glDisable(0x0B90); glDisable(0x0B44); glDisable(0x8037);
    glBindTexture(0x0DE1, d->rb); glTexParameteri(0x0DE1, 0x884C, 0);   /* no depth compare (the shadow map code may have left it on) */
    glTexParameteri(0x0DE1, 0x2801, 0x2600); glTexParameteri(0x0DE1, 0x2800, 0x2600);
    if (g_cvprog_d && g_ab != 5) {   /* pass 1: depth -> RGB (abtest.txt 5 = RGB 0 as before) */
        glTexParameteri(0x0DE1, 0x90EA, 0x1902 /* DEPTH_COMPONENT */); glColorMask(1, 1, 1, 0);
        glUseProgram(g_cvprog_d); glUniform1i(g_cv_dt, 12); glBindVertexArray(g_cvao); glDrawArrays(4, 0, 3); glBindVertexArray(g_vao); g_v2b = 0; }
    else { glColorMask(1, 1, 1, 1); glClearColor(0, 0, 0, 0); glClear(0x4000); }
    glTexParameteri(0x0DE1, 0x90EA, 0x1901 /* STENCIL_INDEX */); glColorMask(0, 0, 0, 1);   /* pass 2: stencil -> A */
    glUseProgram(g_cvprog); glUniform1i(g_cv_st, 12); glBindVertexArray(g_cvao); glDrawArrays(4, 0, 3); glBindVertexArray(g_vao); g_v2b = 0;
    glColorMask(1, 1, 1, 1);
    glTexParameteri(0x0DE1, 0x90EA, 0x1902 /* DEPTH_COMPONENT */); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601);
    g_curp = 0; g_hs_surf = g_hs_rast = 0; g_r->pad[48]++;
}
/* ---- specialised pixel shaders (performance) ----
   g_fs emulates every NV2A combiner setting per pixel from uniforms (dynamic register indexing, up to 8 stages): at 1280x960 the GPU
   was ~77% busy in busy scenes (32% at 640x480). Each combination of vertex program and combiner setup now gets its own program whose
   pixel shader has the setup as constants, so the compiler unrolls the stages and drops what is unused. The general shader stays as
   the fallback (compile failure, or nospecfs.txt at start). Values (sv): tmode[4] shadow[4] fogon nst mux crg crep cmap arg aal amap
   cdst adst [8 x 4 each] op[16] fa[4] fb[4] frep[4] finv[4]. */
#define SV_N 299
static int g_spec = -1; static u32 g_spec_fail, g_spec_built;
static char g_fs_head[16384], g_fs_tail[16384], g_fs_post[16384];   /* tail = up to the combiner loop, post = after it */
typedef struct { u32 key; GLuint fs; } FSC;
#define NFSC 512
static FSC g_fsc[NFSC]; static u32 g_nfsc;
typedef struct { PROG *base; u32 vkey, fkey, used; PROG p; } SPC;
#define NSPC 768
static SPC g_spc[NSPC];
static PROG *g_state_q;
static int sp_find(const char *s, const char *pat) { for (int i = 0; s[i]; i++) { int k = 0; while (pat[k] && s[i + k] == pat[k]) k++; if (!pat[k]) return i; } return -1; }
static void sp_remove(char *s, const char *pat) { int i = sp_find(s, pat); if (i < 0) return; int n = 0; while (pat[n]) n++; int j = i; while ((s[j] = s[j + n]) != 0) j++; }
static void spec_init(void) {
    g_spec = GetFileAttributesA("nospecfs.txt") == 0xFFFFFFFF;
    static char t[16384]; int n = 0; while (g_fs[n] && n < (int)sizeof t - 1) { t[n] = g_fs[n]; n++; } t[n] = 0;
    sp_remove(t, " uniform ivec4 u_shadow;"); sp_remove(t, " uniform int u_fogon;"); sp_remove(t, "uniform ivec4 u_tmode; ");
    sp_remove(t, "uniform int u_nst, u_muxmsb;\n"); sp_remove(t, "uniform ivec4 u_crg[8], u_crep[8], u_cmap[8], u_arg[8], u_aal[8], u_amap[8], u_cdst[8], u_adst[8];\n");
    sp_remove(t, "uniform ivec2 u_op[8];\n"); sp_remove(t, "uniform ivec4 u_fa, u_fb, u_frep, u_finv;\n");
    int m = sp_find(t, "out vec4 o_col;\n"); if (m < 0 || n > 16000) { g_spec = 0; return; }
    m += 16; for (int i = 0; i < m; i++) g_fs_head[i] = t[i]; g_fs_head[m] = 0;
    int a = sp_find(t + m, "  for (int s = 0; s < u_nst; s++) {\n"), b = sp_find(t + m, "  vec4 E = fin("); if (a < 0 || b < a) { g_spec = 0; return; }
    for (int k = 0; k < a; k++) g_fs_tail[k] = t[m + k]; g_fs_tail[a] = 0;
    int k = 0; while (t[m + b + k]) { g_fs_post[k] = t[m + b + k]; k++; } g_fs_post[k] = 0; }
static char *sp_s(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static char *sp_i(char *o, s32 v) { if (v < 0) { *o++ = '-'; v = -v; } char d[12]; int z = 0; do d[z++] = (char)('0' + v % 10); while (v /= 10); while (z) *o++ = d[--z]; return o; }
static char *sp_v(char *o, const char *ty, const GLint *v, int n) { o = sp_s(o, ty); *o++ = '('; for (int i = 0; i < n; i++) { if (i) *o++ = ','; o = sp_i(o, v[i]); } *o++ = ')'; return o; }
static char *sp_arr(char *o, const char *name, const GLint *v, int w) {   /* const ivecW name[8] = ivecW[8](...); */
    const char *ty = w == 4 ? "ivec4" : "ivec2"; o = sp_s(o, "const "); o = sp_s(o, ty); *o++ = ' '; o = sp_s(o, name); o = sp_s(o, "[8] = "); o = sp_s(o, ty); o = sp_s(o, "[8](");
    for (int s = 0; s < 8; s++) { if (s) *o++ = ','; o = sp_v(o, ty, v + s * w, w); } return sp_s(o, ");\n"); }
static GLuint fs_spec(const GLint *sv, u32 key) {
    for (u32 i = 0; i < g_nfsc; i++) if (g_fsc[i].key == key) return g_fsc[i].fs;
    static char src[32768]; char *o = src;
    o = sp_s(o, g_fs_head);
    o = sp_s(o, "const ivec4 u_tmode = "); o = sp_v(o, "ivec4", sv, 4); o = sp_s(o, ";\nconst ivec4 u_shadow = "); o = sp_v(o, "ivec4", sv + 4, 4);
    o = sp_s(o, ";\nconst int u_fogon = "); o = sp_i(o, sv[8]); o = sp_s(o, ";\nconst int u_nst = "); o = sp_i(o, sv[9]); o = sp_s(o, ";\nconst int u_muxmsb = "); o = sp_i(o, sv[10]); o = sp_s(o, ";\n");
    o = sp_s(o, "const ivec4 u_fa = "); o = sp_v(o, "ivec4", sv + 283, 4); o = sp_s(o, ";\nconst ivec4 u_fb = "); o = sp_v(o, "ivec4", sv + 287, 4);
    o = sp_s(o, ";\nconst ivec4 u_frep = "); o = sp_v(o, "ivec4", sv + 291, 4); o = sp_s(o, ";\nconst ivec4 u_finv = "); o = sp_v(o, "ivec4", sv + 295, 4); o = sp_s(o, ";\n");
    o = sp_s(o, g_fs_tail);
    {   const GLint *crg = sv + 11, *crep = sv + 43, *cmap = sv + 75, *arg = sv + 107, *aal = sv + 139, *amap = sv + 171, *cdst = sv + 203, *adst = sv + 235, *op = sv + 267;
        for (int st = 0; st < sv[9]; st++) {
            o = sp_s(o, "  { R[1] = u_f0["); o = sp_i(o, st); o = sp_s(o, "]; R[2] = u_f1["); o = sp_i(o, st); o = sp_s(o, "];\n");
            for (int j = 0; j < 4; j++) { int q = st * 4 + j;
                o = sp_s(o, "    vec4 I"); o = sp_i(o, j); o = sp_s(o, "; { vec3 cc = ");
                if (crep[q]) { o = sp_s(o, "vec3(R["); o = sp_i(o, crg[q]); o = sp_s(o, "].a)"); } else { o = sp_s(o, "R["); o = sp_i(o, crg[q]); o = sp_s(o, "].rgb"); }
                o = sp_s(o, "; float aa = R["); o = sp_i(o, arg[q]); o = sp_s(o, aal[q] ? "].a; I" : "].b; I"); o = sp_i(o, j);
                o = sp_s(o, " = vec4(mapf(cc.r, "); o = sp_i(o, cmap[q]); o = sp_s(o, "), mapf(cc.g, "); o = sp_i(o, cmap[q]); o = sp_s(o, "), mapf(cc.b, "); o = sp_i(o, cmap[q]);
                o = sp_s(o, "), mapf(aa, "); o = sp_i(o, amap[q]); o = sp_s(o, ")); }\n"); }
            int fl = cdst[st * 4 + 3];
            o = sp_s(o, "    vec4 AB = I0 * I1, CD = I2 * I3;\n");
            if (fl & 1) o = sp_s(o, "    AB.rgb = vec3(dot(I0.rgb, I1.rgb));\n");
            if (fl & 2) o = sp_s(o, "    CD.rgb = vec3(dot(I2.rgb, I3.rgb));\n");
            o = sp_s(o, "    vec4 SUM = AB + CD;\n");
            if ((fl & 4) || adst[st * 4 + 3]) {
                o = sp_s(o, sv[10] ? "    bool sel = R[12].a >= 0.5;\n" : "    bool sel = (int(clamp(R[12].a, 0.0, 1.0) * 255.0 + 0.5) & 1) != 0;\n");
                o = sp_s(o, "    vec4 MX = sel ? CD : AB;\n");
                if (fl & 4) o = sp_s(o, "    SUM.rgb = MX.rgb;\n");
                if (adst[st * 4 + 3]) o = sp_s(o, "    SUM.a = MX.a;\n"); }
            o = sp_s(o, "    ivec2 OP = ivec2("); o = sp_i(o, op[st * 2]); *o++ = ','; o = sp_i(o, op[st * 2 + 1]); o = sp_s(o, "); AB = opv(AB, OP); CD = opv(CD, OP); SUM = opv(SUM, OP);\n");
            if (cdst[st * 4]) { o = sp_s(o, "    R["); o = sp_i(o, cdst[st * 4]); o = sp_s(o, "].rgb = AB.rgb;\n"); if (fl & 8) { o = sp_s(o, "    R["); o = sp_i(o, cdst[st * 4]); o = sp_s(o, "].a = AB.b;\n"); } }
            if (cdst[st * 4 + 1]) { o = sp_s(o, "    R["); o = sp_i(o, cdst[st * 4 + 1]); o = sp_s(o, "].rgb = CD.rgb;\n"); if (fl & 16) { o = sp_s(o, "    R["); o = sp_i(o, cdst[st * 4 + 1]); o = sp_s(o, "].a = CD.b;\n"); } }
            if (cdst[st * 4 + 2]) { o = sp_s(o, "    R["); o = sp_i(o, cdst[st * 4 + 2]); o = sp_s(o, "].rgb = SUM.rgb;\n"); }
            if (adst[st * 4]) { o = sp_s(o, "    R["); o = sp_i(o, adst[st * 4]); o = sp_s(o, "].a = AB.a;\n"); }
            if (adst[st * 4 + 1]) { o = sp_s(o, "    R["); o = sp_i(o, adst[st * 4 + 1]); o = sp_s(o, "].a = CD.a;\n"); }
            if (adst[st * 4 + 2]) { o = sp_s(o, "    R["); o = sp_i(o, adst[st * 4 + 2]); o = sp_s(o, "].a = SUM.a;\n"); }
            o = sp_s(o, "  }\n"); } }
    o = sp_s(o, g_fs_post); *o = 0;
    GLuint fs = compile(0x8B30, src);
    { static int d; if (!d || !fs) { d = 1; HANDLE fh = CreateFileA(fs ? "spec_fs_sample.txt" : "spec_fs_failed.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; u32 n = 0; while (src[n]) n++; WriteFile(fh, src, n, &w, 0); CloseHandle(fh); } } }
    if (g_nfsc == NFSC) g_nfsc = 0;   /* full: start over (old shader objects stay attached to their programs) */
    g_fsc[g_nfsc].key = key; g_fsc[g_nfsc].fs = fs; g_nfsc++;
    if (!fs) g_spec_fail++;
    return fs; }
static PROG *spec_prog(PROG *P, const GLint *sv) {
    if (g_spec <= 0 || !P->vs) return P;
    u32 fk = 2166136261u; for (int i = 0; i < SV_N; i++) fk = (fk ^ (u32)sv[i]) * 16777619u;
    static u32 clock; clock++;
    SPC *old = &g_spc[0];
    for (u32 i = 0; i < NSPC; i++) { SPC *c = &g_spc[i];
        if (c->p.id && c->base == P && c->vkey == P->key && c->fkey == fk) { c->used = clock; return &c->p; }
        if (!c->p.id) { if (old->p.id) old = c; } else if (old->p.id && c->used < old->used) old = c; }
    GLuint fs = fs_spec(sv, fk); if (!fs) return P;
    SPC *e = old; if (e->p.id) { if (g_curp == &e->p) g_curp = 0; if (g_state_q == &e->p) g_state_q = 0; glDeleteProgram(e->p.id); e->p.id = 0; }
    GLuint id = glCreateProgram(); glAttachShader(id, P->vs); glAttachShader(id, fs);
    if (P == &g_fixedp) { static const char *a8[8] = {"a_pos", "a_d0", "a_d1", "a_t0", "a_t1", "a_t2", "a_t3", "a_fog"}; for (u32 i = 0; i < 8; i++) glBindAttribLocation(id, i, a8[i]); }
    else for (u32 i = 0; i < 16; i++) { char nm[4] = {'v', 0, 0, 0}; if (i >= 10) { nm[1] = '1'; nm[2] = (char)('0' + i - 10); } else nm[1] = (char)('0' + i); glBindAttribLocation(id, i, nm); }
    glBindFragDataLocation(id, 0, "o_col"); glLinkProgram(id);
    GLint ok = 0; glGetProgramiv(id, 0x8B82, &ok); if (!ok) { glDeleteProgram(id); g_spec_fail++; return P; }
    zero(&e->p, sizeof e->p); e->p.id = id; e->p.key = P->key ^ fk; e->p.vs = P->vs; e->base = P; e->vkey = P->key; e->fkey = fk; e->used = clock;
    prog_locs(&e->p); g_curp = 0; g_spec_built++;
    return &e->p; }
static u32 g_state_ok;   /* (defined below) */
static u32 g_dbg;   /* dbg.txt: letters switching drawing rules off (missing-terrain hunt) */
static void dbg_poll(void) { static u32 tl; u32 t = GetTickCount(); if (t - tl < 1000) return; tl = t; u32 f = 0;
    HANDLE h = CreateFileA("dbg.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (h != (HANDLE)-1) { char b[32]; DWORD n = 0; ReadFile(h, b, 31, &n, 0); CloseHandle(h);
        for (DWORD i = 0; i < n; i++) { char c = b[i] | 0x20; if (c >= 'a' && c <= 'z') f |= 1u << (c - 'a'); } }
    if (f != g_dbg) { g_dbg = f; g_state_ok = 0; g_hs_rast = 0; } }
#define DBG(c) (g_dbg & (1u << ((c) - 'a')))
static void dbg_apply(void) { if (!g_dbg) return;
    if (DBG('s')) glDisable(0x0B90); if (DBG('c')) glDisable(0x0B44); if (DBG('z')) glDisable(0x0B71); if (DBG('b')) glDisable(0x0BE2);
    if (DBG('w')) glDepthMask(1); if (DBG('m')) glColorMask(1, 1, 1, 1); }
static int apply_state(PROG *P) {
    {   /* depth buffers read as colour textures: convert before any of this draw's state is set */
        static u32 dc = 2; if (dc == 2) dc = GetFileAttributesA("nodepthcolor.txt") == 0xFFFFFFFF;
        u32 sp0 = K(0x1E70);
        if (dc) for (u32 i = 0; i < 4; i++) { TI t; if (((sp0 >> (i * 5)) & 0x1F) && ((K(0x1B0C + i * 0x40) >> 30) & 1) && tex_info(i, &t) && !is_depth_fmt(t.cf)) { DEP *d = dep_by_addr(t.off); if (d && !fb_by_color(t.off)) dep_color(d); } } }
    u32 W, H, zb; FB *f = surface(&W, &H, &zb); if (!f) return 0;
    g_cur_fb = f; f->drawn = 1; f->gpu_frame = GetTickCount();
    u32 hs = hrange(0x200, 0x218) ^ (u32)f;
    if (hs != g_hs_surf) {
        u32 gs = f->gs ? f->gs : 1; glBindFramebuffer(0x8D40, f->fbo); glViewport(0, 0, W * gs, H * gs);   /* Milestone 96: GPU size */
        u32 hz = K(0x200), vt = K(0x204);
        glEnable(0x0C11); glScissor((hz & 0xFFFF) * gs, (vt & 0xFFFF) * gs, (hz >> 16) * gs, (vt >> 16) * gs);
        g_hs_surf = hs;
    }
    f32 zmax = zb == 16 ? 65535.0f : 16777215.0f;
    prog_use(P);
    u32 hr = hrange(0x300, 0x3A4);
    if (hr != g_hs_rast) { g_hs_rast = hr;
    /* blending, depth, stencil, culling: NV2A uses OpenGL's own enum values */
    if (K(0x304)) { glEnable(0x0BE2); glBlendFunc(K(0x344), K(0x348)); glBlendEquation(K(0x350) ? K(0x350) : 0x8006); f32 bc[4]; unpack4(K(0x34C), bc); glBlendColor(bc[0], bc[1], bc[2], bc[3]); } else glDisable(0x0BE2);
    if (K(0x30C)) { glEnable(0x0B71); glDepthFunc(K(0x354)); } else glDisable(0x0B71);
    glDepthMask(K(0x35C) ? 1 : 0);
    u32 cm = K(0x358); glColorMask((cm >> 16) & 1, (cm >> 8) & 1, cm & 1, (cm >> 24) & 1);
    if (K(0x32C)) { glEnable(0x0B90); glStencilFunc(K(0x364), K(0x368) & 0xFF, K(0x36C) & 0xFF); glStencilOp(K(0x370), K(0x374), K(0x378)); glStencilMask(K(0x360) & 0xFF); } else glDisable(0x0B90);
    {   /* Milestone 89: polygon offset (NV2A 0x320 fill enable, 0x384 scale, 0x388 bias as floats); the shadow-map pass uses it, without it the character showed self-shadow lines */
        u32 sf = K(0x384), sb = K(0x388); f32 fs = *(f32 *)&sf, fb = *(f32 *)&sb;
        if (K(0x320)) { glEnable(0x8037); glPolygonOffset(fs, fb); } else glDisable(0x8037); }
    if (K(0x308)) { glEnable(0x0B44); glCullFace(K(0x39C)); glFrontFace(K(0x3A0) == 0x900 ? 0x0901 : 0x0900); } else glDisable(0x0B44);   /* y is mirrored: CW on the Xbox is CCW here */
    }
    /* textures */
    GLint *tmode = g_tmode_c; f32 *tsc = g_tsc_c;
    u32 sp = K(0x1E70), ht = hrange(0x1B00, 0x1C00) ^ sp ^ (g_frame * 2654435761u);
    if (ht != g_hs_tex) { g_hs_tex = ht; g_skip_draw = 0;
    for (u32 i = 0; i < 4; i++) {
        tmode[i] = (sp >> (i * 5)) & 0x1F; g_shad_c[i] = 0; g_zs_c[i] = 1; g_sb_c[i] = 0; tsc[i * 4] = tsc[i * 4 + 1] = 1; tsc[i * 4 + 2] = tsc[i * 4 + 3] = 0;
        {   /* modelog.txt: how often each texture shader mode is used (per stage), written once after 60 s to mode_log.txt */
            static u32 on = 2, cnt[4][32], t0, done; if (on == 2) on = GetFileAttributesA("modelog.txt") != 0xFFFFFFFF;
            if (on && !done) { if (!t0) t0 = GetTickCount(); cnt[i][tmode[i]]++;
                if (GetTickCount() - t0 > 60000) { done = 1; char tx[2000]; u32 q = 0;
                    for (u32 s = 0; s < 4; s++) for (u32 m = 0; m < 32; m++) if (cnt[s][m]) { u32 vv[3] = {s, m, cnt[s][m]}; for (int k = 0; k < 3; k++) { u32 v = vv[k]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) tx[q++] = d[--z]; tx[q++] = k < 2 ? 0x3A : 0x20; } }
                    HANDLE fh = CreateFileA("mode_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } }
        glActiveTexture(0x84C0 + i);
        TI t; GLuint tex = 0; int dcol_used = 0;
        if (tmode[i] && ((K(0x1B0C + i * 0x40) >> 30) & 1) && tex_info(i, &t)) {
            FB *rt = fb_by_color(t.off); u32 sub_x = 0, sub_y = 0;
            if (!rt && t.linear && t.bpp == 4 && g_ab != 8) {   /* Milestone 96: a texture that starts inside a drawn surface (the cutscene depth-of-field reads its
                                                                  first blur level at row 34 of the 320x240 glow surface): that surface, shifted. abtest.txt 8 = off */
                u32 a = t.off & 0x03FFFFFF;
                for (u32 k = 0; k < NFB; k++) { FB *f = &g_fb[k]; u32 pitch = f->w * 4;
                    if (f->fbo && f->drawn && a > f->coff && a < f->coff + pitch * f->h && (!rt || f->used > rt->used)) { rt = f; sub_x = (a - f->coff) % pitch / 4; sub_y = (a - f->coff) / pitch; } } }
            g_last_mips = 0;
            DEP *dcol = (!rt && !is_depth_fmt(t.cf)) ? dep_by_addr(t.off) : 0; if (dcol && !dcol->ctex) dcol = 0;
            if (rt && rt->drawn && GetTickCount() - rt->gpu_frame > 100 && g_ab != 4) { rt = 0; g_r->pad[44]++; }   /* abtest.txt 4: keep old surfaces (Milestone 96 test) */   /* Milestone 87: a surface drawn long ago is no longer what that memory holds (textures streamed into it) */
            {   static u32 nr = 2; if (nr == 2) nr = GetFileAttributesA("nortt.txt") != 0xFFFFFFFF;   /* A/B: skip draws that read rendered surfaces */
                if (nr && rt && rt->drawn) g_skip_draw = 1; }
            if (rt && rt->drawn) {   /* rttlog.txt: details of draws that read rendered surfaces */
                static u32 on3 = 2, nl3, t3; if (on3 == 2) on3 = GetFileAttributesA("rttlog.txt") != 0xFFFFFFFF; if (on3 && !t3) t3 = GetTickCount();
                if (on3 && nl3 < 60 && GetTickCount() - t3 > 60000) { nl3++; u32 vals[14] = {i, t.off, rt->w, rt->h, t.w, t.h, t.linear, tmode[i], K(0x304), K(0x344), K(0x348), g_cur_fb ? g_cur_fb->coff : 0, g_cur_fb ? g_cur_fb->w : 0, K(0x1B0C + i * 0x40)};
                    char tx[300]; u32 q = 0; for (int k = 0; k < 14; k++) { u32 v = vals[k]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) tx[q++] = d[--z]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
                    HANDLE fh = CreateFileA("rtt_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } }
                {   /* glowlog.txt: combiner registers of draws reading rendered surfaces, once per distinct state -> glow_log.txt (hex) */
                    static u32 on4, seen4[16], ns4, tl4; { u32 now = GetTickCount(); if (now - tl4 > 1000) { tl4 = now; u32 was = on4; on4 = GetFileAttributesA("glowlog.txt") != 0xFFFFFFFF; if (on4 && !was) ns4 = 0; } }
                    u32 hh = hrange(0x260, 0x290) ^ hrange(0xA60, 0xAE0) * 7 ^ hrange(0xAE0, 0xB00) * 3 ^ hrange(0x1E40, 0x1E64) * 13 ^ K(0x288) * 5 ^ K(0x28C) * 11 ^ (g_cur_fb ? g_cur_fb->w : 0) ^ K(0x304) * 17 ^ K(0x344) * 19 ^ K(0x348) * 23;
                    if (on4 && ns4 < 16) { u32 k = 0; while (k < ns4 && seen4[k] != hh) k++; if (k == ns4) { seen4[ns4++] = hh;
                        static const u32 regs[] = {0x1E60, 0x288, 0x28C, 0x304, 0x344, 0x348, 0x350, 0x1E70, 0x358,
                            0xAC0, 0x1E40, 0x260, 0xAA0, 0xA60, 0xA80,  0xAC4, 0x1E44, 0x264, 0xAA4, 0xA64, 0xA84,  0xAC8, 0x1E48, 0x268, 0xAA8, 0xA68, 0xA88,
                            0xACC, 0x1E4C, 0x26C, 0xAAC, 0xA6C, 0xA8C,  0xAD0, 0x1E50, 0x270, 0xAB0, 0xA70, 0xA90,  0xAD4, 0x1E54, 0x274, 0xAB4, 0xA74, 0xA94};
                        char tx[1000]; u32 q = 0; u32 lead[3] = {g_cur_fb ? g_cur_fb->w : 0, rt->w, i};
                        for (int z2 = 0; z2 < 3 + (int)(sizeof regs / 4); z2++) { u32 v = z2 < 3 ? lead[z2] : K(regs[z2 - 3]); for (int s = 28; s >= 0; s -= 4) tx[q++] = "0123456789ABCDEF"[(v >> s) & 15]; tx[q++] = 0x20; }
                        for (u32 s5 = 0; s5 < 4; s5++) { TI t5; u32 v5[6] = {0, 0, 0, 0, 0, 0}; if (((K(0x1B0C + s5 * 0x40) >> 30) & 1) && tex_info(s5, &t5)) { FB *r5 = fb_by_color(t5.off);
                                v5[0] = t5.off; v5[1] = t5.cf; v5[2] = t5.w | (t5.h << 16); v5[3] = r5 ? 0xFFFFFFFF : texel(&t5, 0, 0); v5[4] = r5 ? 0 : texel(&t5, t5.w / 2, t5.h / 2); v5[5] = r5 ? 0 : texel(&t5, t5.w - 1, t5.h - 1); }
                            tx[q++] = 0x7C; for (int z5 = 0; z5 < 6; z5++) { u32 v = v5[z5]; for (int s = 28; s >= 0; s -= 4) tx[q++] = "0123456789ABCDEF"[(v >> s) & 15]; tx[q++] = 0x20; } }
                        tx[q - 1] = 0x20; tx[q++] = 0x0D; tx[q++] = 0x0A;
                        HANDLE fh = CreateFileA("glow_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } }
                {   /* glowmode.txt (read every second, A/B while running): 1 = clear a small render target (w < 640) before its first draw of each frame */
                    static u32 tl, md, cf[8], cfr[8]; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; md = 0; HANDLE fh = CreateFileA("glowmode.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                        if (fh != (HANDLE)-1) { char b[4] = {0}; DWORD n = 0; ReadFile(fh, b, 3, &n, 0); CloseHandle(fh); if (n && b[0] >= 0x30 && b[0] <= 0x39) md = b[0] - 0x30; } }
                    if (md == 1 && g_cur_fb && g_cur_fb->w < 640) { u32 k = 0; while (k < 8 && cf[k] && cf[k] != g_cur_fb->coff) k++;
                        if (k < 8 && (cf[k] != g_cur_fb->coff || cfr[k] != g_frame)) { cf[k] = g_cur_fb->coff; cfr[k] = g_frame;
                            glDisable(0x0C11); glColorMask(1, 1, 1, 1); glClearColor(0, 0, 0, 0); glClear(0x4000);
                            u32 cm = K(0x358); glColorMask((cm >> 16) & 1, (cm >> 8) & 1, cm & 1, (cm >> 24) & 1);
                            u32 hz = K(0x200), vt = K(0x204), gs = g_cur_fb->gs ? g_cur_fb->gs : 1; glEnable(0x0C11); glScissor((hz & 0xFFFF) * gs, (vt & 0xFFFF) * gs, (hz >> 16) * gs, (vt >> 16) * gs); g_r->pad[47]++; } } }
                g_r->pad[40]++; if (rt == g_cur_fb) g_r->pad[41]++; { u32 nsame = 0; for (u32 q = 0; q < NFB; q++) if (g_fb[q].fbo && g_fb[q].coff == rt->coff) nsame++; if (nsame > 1) g_r->pad[42]++; }
                tex = rt->col; if (t.linear) { tsc[i * 4] = 1.0f / rt->w; tsc[i * 4 + 1] = 1.0f / rt->h; } else { tsc[i * 4] = (f32)t.w / rt->w; tsc[i * 4 + 1] = (f32)t.h / rt->h; }
                tsc[i * 4 + 2] = (f32)sub_x / rt->w; tsc[i * 4 + 3] = (f32)sub_y / rt->h; }   /* the shift of a texture inside the surface */
            else if (dcol) { tex = dcol->ctex; dcol_used = 1; tsc[i * 4] = t.linear ? 1.0f / dcol->w : (f32)t.w / dcol->w; tsc[i * 4 + 1] = t.linear ? 1.0f / dcol->h : (f32)t.h / dcol->h; g_r->pad[49]++;
                { u32 v[DCOL_W] = {g_frame, i, t.off, t.cf, dcol->w, g_cur_fb ? g_cur_fb->w : 0, g_cur_fb ? g_cur_fb->coff : 0, K(0x304), K(0x344), K(0x348), K(0x358),
                      K(0x1E60), K(0x288), K(0x28C), K(0x1E70), K(0x300) | K(0x33C) << 8 | K(0x340) << 16};
                  int z = 16; for (u32 s = 0; s < 4; s++) { v[z++] = K(0x1B00 + s * 0x40); v[z++] = K(0x1B04 + s * 0x40); v[z++] = K(0x1B0C + s * 0x40); }   /* 16..27: each stage's address, format, enable */
                  for (u32 c = 0; c < 4; c++) { v[z++] = K(0x260 + c * 4); v[z++] = K(0xAC0 + c * 4); v[z++] = K(0xA60 + c * 4); v[z++] = K(0xA80 + c * 4); }   /* 28..43: combiner stages 0-3: rgb in, rgb out, alpha in, alpha out */
                  for (u32 c = 0; c < 4; c++) v[z++] = K(0xAA0 + c * 4);   /* 44..47 */
                  v[z++] = K(0x1E40); v[z++] = K(0x1E44); v[z++] = K(0x1E48); v[z++] = K(0x1E4C);   /* 48..51: combiner constants */
                  for (u32 s = 1; s < 4; s++) {   /* 52..; per stage 1-3: exact surface (w | h << 16, age ms), and a surface containing the address (its coff, w | h << 16) */
                      u32 a = K(0x1B00 + s * 0x40) & 0x03FFFFFF; FB *ex = fb_by_color(a); FB *in = 0;
                      for (u32 k = 0; k < NFB; k++) { FB *f = &g_fb[k]; if (f->fbo && a > f->coff && a < f->coff + f->w * 4 * f->h && (!in || f->used > in->used)) in = f; }
                      v[z++] = ex ? ex->w | ex->h << 16 : 0; v[z++] = ex ? GetTickCount() - ex->gpu_frame : 0xFFFFFFFF; v[z++] = in ? in->coff : 0; v[z++] = in ? in->w | in->h << 16 : 0; }
                  dcol_line(v, z, "R"); } }
            else if (tmode[i] == 2 && t.cf >= 0x2A && t.cf <= 0x31 && (g_noshadow ? g_noshadow : (g_noshadow = GetFileAttributesA("noshadowmap.txt") != 0xFFFFFFFF ? 1 : 2)) == 2) {
                /* Milestone 89: shadow map. NV2A PROJECT3D on a depth-format texture compares r/q against the stored depth
                   (SET_SHADOW_COMPARE_FUNC 0x1E6C). The map is a depth buffer the game rendered: use that GL depth texture */
                DEP *d = dep_by_addr(t.off);
                if (d) { glActiveTexture(0x84C0 + 8 + i); glBindTexture(0x0DE1, d->rb);
                    glTexParameteri(0x0DE1, 0x884C, 0x884E); { static const u32 sw[8] = {0, 4, 2, 6, 1, 5, 3, 7}; glTexParameteri(0x0DE1, 0x884D, 0x0200 + sw[K(0x1E6C) & 7]); }   /* NV2A compares stored depth OP r; OpenGL r OP stored: swap the direction */
                    glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601);
                    g_shad_c[i] = 1; g_zs_c[i] = (t.cf == 0x2C || t.cf == 0x2D || t.cf == 0x30 || t.cf == 0x31) ? 65535.0f : 16777215.0f;
                    {   /* bias the compare toward "lit" (shadowbias.txt = value x 1e-5, default 300): removes self-shadow lines */
                        static f32 eps = -1; if (eps < 0) { eps = 0.003f; HANDLE fh = CreateFileA("shadowbias.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                            if (fh != (HANDLE)-1) { char b[16] = {0}; DWORD n = 0; ReadFile(fh, b, 15, &n, 0); CloseHandle(fh); u32 v = 0; for (DWORD k = 0; k < n && b[k] >= 0x30 && b[k] <= 0x39; k++) v = v * 10 + (b[k] - 0x30); eps = v * 1e-5f; } }
                        u32 fn = K(0x1E6C) & 7; g_sb_c[i] = (fn == 4 || fn == 6) ? -eps : (fn == 1 || fn == 3) ? eps : 0;
                        {   /* shadowmode.txt (read every second, A/B while running): 0 normal, 1 bias sign flipped, 2 result 1, 3 result 0, 4 normal + beyond far/behind = 0, 5 flipped + beyond far = 0 */
                            static u32 tl, md; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; md = 0; HANDLE fh = CreateFileA("shadowmode.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                                if (fh != (HANDLE)-1) { char b[4] = {0}; DWORD n = 0; ReadFile(fh, b, 3, &n, 0); CloseHandle(fh); if (n && b[0] >= 0x30 && b[0] <= 0x35) md = b[0] - 0x30; } }
                            if (md == 1 || md == 5) g_sb_c[i] = -g_sb_c[i]; if (md == 2) g_shad_c[i] = 2; if (md == 3) g_shad_c[i] = 3; if (md >= 4) g_shad_c[i] = 4; }
                        static u32 logged; if (!logged) { logged = 1; u32 vals[5] = {fn, K(0x320), K(0x384), K(0x388), t.cf}; char tx[120]; u32 q = 0;
                            for (int z2 = 0; z2 < 5; z2++) { u32 v = vals[z2]; char dd[12]; int z = 0; do dd[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) tx[q++] = dd[--z]; tx[q++] = 0x20; }
                            HANDLE fh = CreateFileA("shadow_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } }
                    tsc[i * 4] = t.linear ? 1.0f / d->w : 1.0f; tsc[i * 4 + 1] = t.linear ? 1.0f / d->h : 1.0f; g_r->pad[45]++; }
                else { g_shad_c[i] = 2; g_r->pad[46]++; }   /* not rendered here: treat as lit */
                glActiveTexture(0x84C0 + i); glBindTexture(0x0DE1, 0); continue; }
            else if (tmode[i] == 3 && !t.linear) {   /* cube map: unit 4 + i (samplerCube c0..c3) */
                GLuint ct = tex_get_cube(&t);
                {   /* cubelog.txt: each distinct cube texture once (address, size, format, levels, matched surface, mean colour of face 0) */
                    static u32 on = 2, seen[64], ns; if (on == 2) on = GetFileAttributesA("cubelog.txt") != 0xFFFFFFFF;
                    static u32 tl; u32 tnow = GetTickCount(); int again = t.cf == 0 && tnow - tl > 10000; if (again) tl = tnow;
                    if (on && ns < 64) { u32 k = 0; for (; k < ns && seen[k] != t.off; k++) ; if (k == ns || again) { if (k == ns) seen[ns++] = t.off;
                        u32 levels2 = (t.fmt >> 16) & 0xF; if (!levels2) levels2 = 1; u32 facesz = 0; for (u32 l = 0; l < levels2; l++) { TI s2 = t; s2.w = t.w >> l; s2.h = t.h >> l; if (!s2.w) s2.w = 1; if (!s2.h) s2.h = 1; facesz += tex_bytes(&s2); } facesz = (facesz + 127) & ~127u;
                        u32 fmax = 0; for (u32 f = 0; f < 6; f++) { TI s3 = t; s3.off = t.off + f * facesz; for (u32 y = 0; y < t.h; y += 4) for (u32 x = 0; x < t.w; x += 4) { u32 c = texel(&s3, x, y) & 255; if (c > fmax) fmax = c; } }
                        u32 sr = 0, sg = 0, sb = 0, nn = 0; for (u32 y = 0; y < t.h; y += t.h / 8 ? t.h / 8 : 1) for (u32 x = 0; x < t.w; x += t.w / 8 ? t.w / 8 : 1) { u32 c = texel(&t, x, y); sr += (c >> 16) & 255; sg += (c >> 8) & 255; sb += c & 255; nn++; }
                        FB *m = fb_by_color(t.off); u32 vals[10] = {t.off, t.w, t.h, t.cf, (t.fmt >> 16) & 0xF, m ? 1u : 0u, nn ? sr / nn : 0, nn ? sg / nn : 0, nn ? sb / nn : 0, fmax};
                        char tx[220]; u32 q = 0; for (int z2 = 0; z2 < 10; z2++) { u32 v = vals[z2]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) tx[q++] = d[--z]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
                        HANDLE fh = CreateFileA("cube_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } } glActiveTexture(0x84C0 + 4 + i); glBindTexture(0x8513, ct);
                glTexParameteri(0x8513, 0x2802, 0x812F); glTexParameteri(0x8513, 0x2803, 0x812F); glTexParameteri(0x8513, 0x8072, 0x812F);
                glTexParameteri(0x8513, 0x2800, 0x2601); glTexParameteri(0x8513, 0x2801, g_last_mips ? 0x2703 : 0x2601);
                glActiveTexture(0x84C0 + i); glBindTexture(0x0DE1, 0); continue; }
            else { tex = tex_get(&t); if (t.linear) { tsc[i * 4] = 1.0f / t.w; tsc[i * 4 + 1] = 1.0f / t.h; }
                if (tmode[i] == 2) {   /* vol3log.txt: each distinct texture used in mode 2 (3D): stage, address, w, h, depth (log2), format, levels, dims field */
                    static u32 on = 2, seen[32], ns; if (on == 2) on = GetFileAttributesA("vol3log.txt") != 0xFFFFFFFF;
                    if (on && ns < 32) { u32 k = 0; for (; k < ns && seen[k] != t.off; k++) ; if (k == ns) { seen[ns++] = t.off;
                        u32 vals[8] = {i, t.off, t.w, t.h, (t.fmt >> 28) & 0xF, t.cf, (t.fmt >> 16) & 0xF, (t.fmt >> 4) & 0xF};
                        char tx[200]; u32 q = 0; for (int z2 = 0; z2 < 8; z2++) { u32 v = vals[z2]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) tx[q++] = d[--z]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
                        HANDLE fh = CreateFileA("vol3_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } } }
            glBindTexture(0x0DE1, tex);
            if (dcol_used) {   /* Milestone 96: the copy holds R = depth 23-16, G = 15-8, B = 7-0, A = stencil; each format sees the Z24S8 word
                                  (depth << 8 | stencil) in its own byte order: 0x12/0x06/0x07/0x1E (A8R8G8B8): A = depth hi, R = mid, G = lo,
                                  B = stencil; 0x41/0x3C and the rest: A = stencil, R = lo, G = mid, B = hi (the glow pass, Milestone 89) */
                int argb = t.cf == 0x12 || t.cf == 0x06 || t.cf == 0x07 || t.cf == 0x1E;
                static const GLint sw_argb[4] = {0x1904, 0x1905, 0x1906, 0x1903}, sw_abgr[4] = {0x1905, 0x1904, 0x1903, 0x1906};
                const GLint *sw = (argb && g_ab != 7) ? sw_argb : sw_abgr;   /* abtest.txt 7: the old layout for every format */
                glTexParameteri(0x0DE1, 0x8E42, sw[0]); glTexParameteri(0x0DE1, 0x8E43, sw[1]); glTexParameteri(0x0DE1, 0x8E44, sw[2]); glTexParameteri(0x0DE1, 0x8E45, sw[3]); }
            u32 ad = K(0x1B08 + i * 0x40), fi = K(0x1B14 + i * 0x40);
            static const GLint wrap[8] = {0x2901, 0x2901, 0x8370, 0x812F, 0x812D, 0x812F, 0x2901, 0x2901};
            glTexParameteri(0x0DE1, 0x2802, wrap[ad & 7]); glTexParameteri(0x0DE1, 0x2803, wrap[(ad >> 8) & 7]);
            {   /* border colour (Milestone 88): NV2A SET_TEXTURE_BORDER_COLOR (0x1B24 + i x 0x40, ARGB). Without it OpenGL used
                   black, and the character's projected shadow darkened everything its projector covered (a large dark
                   wedge following the character) */
                u32 bc = K(0x1B24 + i * 0x40); GLfloat col[4] = {((bc >> 16) & 255) / 255.0f, ((bc >> 8) & 255) / 255.0f, (bc & 255) / 255.0f, (bc >> 24) / 255.0f};
                glTexParameterfv(0x0DE1, 0x1004 /* TEXTURE_BORDER_COLOR */, col); }
            GLint mag = ((fi >> 24) & 0xF) == 1 ? 0x2600 : 0x2601, min;
            switch ((fi >> 16) & 0xFF) {   /* NV2A minification: 1 box, 2 tent (level 0); 3..6 with mipmaps */
            case 1: min = 0x2600; break; case 3: min = g_last_mips ? 0x2700 : 0x2600; break; case 4: min = g_last_mips ? 0x2701 : 0x2601; break;
            case 5: min = g_last_mips ? 0x2702 : 0x2600; break; case 6: min = g_last_mips ? 0x2703 : 0x2601; break; default: min = 0x2601; }
            glTexParameteri(0x0DE1, 0x2800, mag); glTexParameteri(0x0DE1, 0x2801, min);
        } else { tmode[i] = 0; glBindTexture(0x0DE1, 0); }
    }
    }
    /* the program's uniforms */
    u32 hu = hs ^ (ht * 31) ^ hrange(0x260, 0x290) ^ (hrange(0xA60, 0xAE0) * 7) ^ (hrange(0x1E40, 0x1E64) * 13) ^ K(0x2A8) ^ (K(0x300) * 3) ^ (K(0x33C) * 5) ^ (K(0x340) * 11) ^ (K(0x29C) * 17) ^ (K(0x2A4) * 19) ^ (hrange(0x9C0, 0x9CC) * 23) ^ (g_ab * 0x9E3779B1u);
    f32 wk = (W * 3 == H * 4) ? g_wide_k : 0.0f;   /* Milestone 96: widescreen squeeze on every 4:3 target (the screen and the copies of it the effects draw at
                                                     320x240, 160x120, 80x60; squeezing only the screen doubled the depth-of-field image), not on square shadow maps */
    hu ^= *(u32 *)&wk * 0x85EBCA6Bu; hu ^= g_dbg * 0x27D4EB2Fu;
    /* register combiners (computed first: the specialised program depends on them) */
    u32 ctl = K(0x1E60), ns = ctl & 0xFF; if (ns > 8) ns = 8; if (!ns) ns = 1;
    GLint sv[SV_N]; f32 f0[32], f1[32];
    GLint *crg = sv + 11, *crep = sv + 43, *cmap = sv + 75, *arg = sv + 107, *aal = sv + 139, *amap = sv + 171, *cdst = sv + 203, *adst = sv + 235, *op = sv + 267;
    for (u32 i = 0; i < 4; i++) { sv[i] = tmode[i]; sv[4 + i] = g_shad_c[i]; }
    sv[8] = K(0x2A4) && g_ab != 2 ? 1 : 0; sv[9] = (GLint)ns; sv[10] = (GLint)((ctl >> 8) & 1);
    for (u32 s = 0; s < 8; s++) {
        u32 ci = K(0xAC0 + s * 4), ai = K(0x260 + s * 4), co = K(0x1E40 + s * 4), ao = K(0xAA0 + s * 4);
        for (u32 j = 0; j < 4; j++) {
            u32 cb = (ci >> (24 - 8 * j)) & 0xFF, ab = (ai >> (24 - 8 * j)) & 0xFF;
            crg[s * 4 + j] = cb & 15; crep[s * 4 + j] = (cb >> 4) & 1; cmap[s * 4 + j] = (cb >> 5) & 7;
            arg[s * 4 + j] = ab & 15; aal[s * 4 + j] = (ab >> 4) & 1; amap[s * 4 + j] = (ab >> 5) & 7;
        }
        cdst[s * 4] = (co >> 4) & 15; cdst[s * 4 + 1] = co & 15; cdst[s * 4 + 2] = (co >> 8) & 15;
        cdst[s * 4 + 3] = ((co >> 13) & 1) | ((co >> 12) & 1) << 1 | ((co >> 14) & 1) << 2 | ((co >> 19) & 1) << 3 | ((co >> 18) & 1) << 4;
        adst[s * 4] = (ao >> 4) & 15; adst[s * 4 + 1] = ao & 15; adst[s * 4 + 2] = (ao >> 8) & 15; adst[s * 4 + 3] = (ao >> 14) & 1;
        op[s * 2] = (co >> 15) & 7; op[s * 2 + 1] = (ao >> 15) & 7;
        unpack4(K(0xA60 + ((ctl & 0x1000) ? s : 0) * 4), &f0[s * 4]); unpack4(K(0xA80 + ((ctl & 0x10000) ? s : 0) * 4), &f1[s * 4]);
    }
    u32 c0 = K(0x288), c1 = K(0x28C), b[7] = {c0 >> 24, (c0 >> 16) & 0xFF, (c0 >> 8) & 0xFF, c0 & 0xFF, c1 >> 24, (c1 >> 16) & 0xFF, (c1 >> 8) & 0xFF};
    GLint *fa = sv + 283, *fbv = sv + 287, *frep = sv + 291, *finv = sv + 295;
    fa[0] = b[0] & 15; fa[1] = b[1] & 15; fa[2] = b[2] & 15; fa[3] = b[3] & 15;
    fbv[0] = b[4] & 15; fbv[1] = b[5] & 15; fbv[2] = b[6] & 15; fbv[3] = ((c1 >> 7) & 1) | ((c1 >> 6) & 1) << 1 | ((c1 >> 5) & 1) << 2;
    for (u32 j = 0; j < 4; j++) { frep[j] = 0; finv[j] = 0; }
    for (u32 j = 0; j < 4; j++) { frep[0] |= ((b[j] >> 4) & 1) << j; finv[0] |= ((b[j] >> 5) & 1) << j; }
    for (u32 j = 4; j < 7; j++) { frep[1] |= ((b[j] >> 4) & 1) << (j - 4); finv[1] |= ((b[j] >> 5) & 1) << (j - 4); }
    PROG *Q = spec_prog(P, sv); prog_use(Q); g_state_q = Q;
    if (Q->ustate == hu) return 1;
    Q->ustate = hu;
    glUniform4f(u_vp, 2.0f / W, 2.0f / H, 2.0f / zmax, wk); Q->vp[0] = 2.0f / W; Q->vp[1] = 2.0f / H; Q->vp[2] = 2.0f / zmax; Q->vp[3] = wk;
    glUniform4iv(u_tmode, 1, tmode); glUniform4fv(u_tscale, 4, tsc); glUniform4iv(u_shadow, 1, g_shad_c); glUniform4fv(u_zscale, 1, g_zs_c); glUniform4fv(u_sbias, 1, g_sb_c);
    glUniform1i(u_nst, ns); glUniform1i(u_muxmsb, (ctl >> 8) & 1);
    glUniform4iv(u_crg, 8, crg); glUniform4iv(u_crep, 8, crep); glUniform4iv(u_cmap, 8, cmap); glUniform4iv(u_arg, 8, arg); glUniform4iv(u_aal, 8, aal); glUniform4iv(u_amap, 8, amap);
    glUniform4iv(u_cdst, 8, cdst); glUniform4iv(u_adst, 8, adst); glUniform2iv(u_op, 8, op); glUniform4fv(u_f0, 8, f0); glUniform4fv(u_f1, 8, f1);
    f32 fog[4]; unpack4(K(0x2A8), fog); fog[3] = 1; glUniform4fv(u_fog, 1, fog);   /* fog not applied yet */
    glUniform4iv(u_fa, 1, fa); glUniform4iv(u_fb, 1, fbv); glUniform4iv(u_frep, 1, frep); glUniform4iv(u_finv, 1, finv);
    GLint at[2] = {K(0x300) && !DBG('a') ? (GLint)(K(0x33C) & 7) : -1, (GLint)(K(0x340) & 0xFF)}; glUniform2iv(u_atest, 1, at);
    {   /* fog (Milestone 82): 0x29C mode, 0x2A4 enable, 0x9C0 parameters */
        u32 fm = K(0x29C); f32 mode = fm == 0x2601 ? 0 : fm == 0x800 ? 1 : fm == 0x804 ? 2 : fm == 0x802 ? 3 : fm == 0x801 || fm == 0x803 ? 4 : 0;
        glUniform4f(u_fogp, fl(K(0x9C0)), fl(K(0x9C4)), fl(K(0x9C8)), mode); glUniform1i(u_fogon, K(0x2A4) && g_ab != 2 ? 1 : 0); }
    return 1;
}

/* ---- vertex programs on the GPU (Milestone 81): NV2A microcode -> GLSL ---- */
static u32 g_vprog[136][4], g_vstart, g_vdirty = 1, g_vcgen = 1; static f32 g_vc[192][4];
/* Dec 14 (user: "bad frames"): the busy jungle sent all 192 constants (3 KB) with almost every draw, ~190 MB/s through glUniform4fv, while each
   change is ~350 bytes. g_cl remembers the range of the last 64 changes; a program that is a few changes behind gets only their union.
   olddraw.txt (read every second) = the full upload, and the immediate draws' per-draw attribute pointers. */
static struct { u32 gen; u8 lo, hi; } g_cl[64];
static int olddraw(void) { static u32 tl, on; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; on = GetFileAttributesA("olddraw.txt") != 0xFFFFFFFF; } return on; }   /* g_vcgen: bumped when constants change */
/* constants block (Nov 23): every vertex program re-uploaded all 192 constants (3 KB) whenever any changed - ~80,000 times a second in a
   busy mission. Now all programs read one uniform buffer (binding 0) and only the changed slots are written to it before a draw.
   Opt-in: g_ubo is set only if constbuffer.txt exists at start (it caused stalls, see the init) and the driver accepts the block. */
/* Nov 23, second design (constring): the uniform buffer is a 32 MB ring, persistently mapped (glBufferStorage). Each time the constants
   changed, the full 3 KB set is copied to a FRESH place in the ring and bound there with glBindBufferRange - nothing the GPU may still read
   is ever overwritten (the first design's glBufferSubData into one buffer made the driver stall), and the driver copies nothing. The ring
   is 4 segments of 8 MB, each closed with a fence; a segment is reused only after its fence passed (normally long ago).
   OPT-IN: constring.txt (at start; needs GL 4.4 buffer storage). Drew correctly, no measurable gain in busy scenes. */
#define CR_SEG (8u << 20)
#define CR_NSEG 4
static u8 *g_cr_map; static u32 g_cr_off, g_cr_seg, g_cbgen; static void *g_cr_fence[CR_NSEG];
static u32 cr_put(const void *src) {   /* copies 3 KB of constants into the ring, binds them, returns the offset */
    u32 o = (g_cr_off + 255) & ~255u;
    if (o + 3072 > (g_cr_seg + 1) * CR_SEG) {   /* segment full: fence it, move to the next (waiting for its old fence if needed) */
        g_cr_fence[g_cr_seg] = glFenceSync_(0x9117, 0); g_cr_seg = (g_cr_seg + 1) % CR_NSEG; o = g_cr_seg * CR_SEG;
        if (g_cr_fence[g_cr_seg]) { glClientWaitSync_(g_cr_fence[g_cr_seg], 1 /* FLUSH */, 1000000000ull); glDeleteSync_(g_cr_fence[g_cr_seg]); g_cr_fence[g_cr_seg] = 0; } }
    cpy(g_cr_map + o, src, 3072); glBindBufferRange_(0x8A11, 0, g_ubo, o, 3072); g_cr_off = o + 3072; return o; }
static u32 g_cd_lo = 0, g_cd_hi = 192;   /* changed slots not yet in the buffer */
static void ubo_sync(void) { if (g_cr_map) { if (g_cbgen != g_vcgen) { cr_put(g_vc); g_cbgen = g_vcgen; } return; } if (g_cd_hi > g_cd_lo) { glBindBuffer(0x8A11, g_ubo); glBufferSubData_(0x8A11, g_cd_lo * 16, (g_cd_hi - g_cd_lo) * 16, &g_vc[g_cd_lo][0]); g_cd_lo = 192; g_cd_hi = 0; } }
static GLuint g_fsobj, g_vao2, g_vbo2, g_ibo;
/* Dec 16: indexed draws set all 16 attributes (~35 GL calls) every time; the driver's own thread was the limit at 3,000 draws a frame. Now only
   what differs from the last indexed draw is set. g_va2 = what g_vao2 holds, g_va2s: 0 unknown, 1 array, 2 constant; g_v2b: g_vao2 is the bound
   one (gl_pump goes back to g_vao before other commands); g_v2ibo: its index buffer. oldattribs.txt (read every second) = set everything. */
typedef struct { GLuint buf, type; GLint size, norm, stride; u32 off; f32 c[4]; } VA2;
static VA2 g_va2[16]; static u8 g_va2s[16]; static GLuint g_v2ibo;
static void va2_forget(void) { for (u32 i = 0; i < 16; i++) g_va2s[i] = 0; g_v2ibo = 0; }
static void va2_leave(void) { if (g_v2b) { g_v2b = 0; glBindVertexArray(g_vao); } }
static char g_src[65536]; static u32 g_srcn;
static void ap(const char *s) { while (*s && g_srcn < sizeof g_src - 1) g_src[g_srcn++] = *s++; g_src[g_srcn] = 0; }
static void apd(u32 v) { char b[12]; int i = 11; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); ap(b + i); }
#define FB_(w, i, s, l) (((w)[i] >> (s)) & ((1u << (l)) - 1))
static const char *g_mask[16] = {"", ".w", ".z", ".zw", ".y", ".yw", ".yz", ".yzw", ".x", ".xw", ".xz", ".xzw", ".xy", ".xyw", ".xyz", ""};
static void src_op(const u32 *w, int p) {
    u32 mux, reg, neg, sw[4];
    if (p == 0) { mux = FB_(w, 2, 26, 2); reg = FB_(w, 2, 28, 4); neg = FB_(w, 1, 8, 1); sw[0] = FB_(w, 1, 6, 2); sw[1] = FB_(w, 1, 4, 2); sw[2] = FB_(w, 1, 2, 2); sw[3] = FB_(w, 1, 0, 2); }
    else if (p == 1) { mux = FB_(w, 2, 11, 2); reg = FB_(w, 2, 13, 4); neg = FB_(w, 2, 25, 1); sw[0] = FB_(w, 2, 23, 2); sw[1] = FB_(w, 2, 21, 2); sw[2] = FB_(w, 2, 19, 2); sw[3] = FB_(w, 2, 17, 2); }
    else { mux = FB_(w, 3, 28, 2); reg = (FB_(w, 2, 0, 2) << 2) | FB_(w, 3, 30, 2); neg = FB_(w, 2, 10, 1); sw[0] = FB_(w, 2, 8, 2); sw[1] = FB_(w, 2, 6, 2); sw[2] = FB_(w, 2, 4, 2); sw[3] = FB_(w, 2, 2, 2); }
    if (neg) ap("-");
    if (mux == 1) { if (reg == 12) ap("o0"); else { ap("r"); apd(reg & 15); } }
    else if (mux == 2) { ap("v"); apd(FB_(w, 1, 9, 4)); }
    else if (mux == 3) { if (FB_(w, 3, 1, 1)) { ap("u_c[clamp(a0+"); apd(FB_(w, 1, 13, 8)); ap(",0,191)]"); } else { ap("u_c["); apd(FB_(w, 1, 13, 8)); ap("]"); } }
    else ap("vec4(0.0)");
    if (!(sw[0] == 0 && sw[1] == 1 && sw[2] == 2 && sw[3] == 3)) { ap("."); for (int i = 0; i < 4; i++) { char ch[2] = {"xyzw"[sw[i]], 0}; ap(ch); } }
}
static void wr(const char *dst, u32 mask, const char *val) { if (!mask) return; ap(dst); ap(g_mask[mask]); ap(" = "); ap(val); ap(g_mask[mask]); ap(";\n"); }
static int gen_vsh(void) {
    g_srcn = 0;
    ap(g_ubo ? "#version 130\n#extension GL_ARB_uniform_buffer_object : require\nlayout(std140) uniform CB { vec4 u_c[192]; };\n" : "#version 130\nuniform vec4 u_c[192];\n");   /* constants block (Nov 23) */
    ap("in vec4 v0,v1,v2,v3,v4,v5,v6,v7,v8,v9,v10,v11,v12,v13,v14,v15;\nuniform vec4 u_vp; uniform vec2 u_hud; uniform vec4 u_pr[4]; uniform vec4 u_pon;\nout vec4 v_d0, v_d1, v_t0, v_t1, v_t2, v_t3; out float v_fogc;\n");
    ap("void main() {\nvec4 r0=vec4(0.0),r1=r0,r2=r0,r3=r0,r4=r0,r5=r0,r6=r0,r7=r0,r8=r0,r9=r0,r10=r0,r11=r0,r12=r0,r13=r0,r14=r0,r15=r0;\n");
    ap("vec4 o0=vec4(0,0,0,1),o1=o0,o2=o0,o3=o0,o4=o0,o5=o0,o6=o0,o7=o0,o8=o0,o9=o0,o10=o0,o11=o0,o12=o0,o13=o0,o14=o0,o15=o0; int a0=0; vec4 A,B,C,m,l; float s;\n");
    static const u8 macneed[16] = {0, 1, 3, 5, 7, 3, 3, 3, 3, 3, 3, 3, 3, 1, 0, 0};
    u32 n = 0;
    for (u32 pc = g_vstart; pc < 136; pc++, n++) {
        const u32 *w = g_vprog[pc];
        u32 mac = FB_(w, 1, 21, 4), ilu = FB_(w, 1, 25, 3), need = macneed[mac] | (ilu ? 4 : 0);
        if (need & 1) { ap("A = "); src_op(w, 0); ap(";\n"); }
        if (need & 2) { ap("B = "); src_op(w, 1); ap(";\n"); }
        if (need & 4) { ap("C = "); src_op(w, 2); ap(";\n"); }
        switch (mac) {
        case 1: ap("m = A;\n"); break; case 2: ap("m = A*B;\n"); break; case 3: ap("m = A+C;\n"); break; case 4: ap("m = A*B+C;\n"); break;
        case 5: ap("m = vec4(dot(A.xyz,B.xyz));\n"); break; case 6: ap("m = vec4(dot(A.xyz,B.xyz)+B.w);\n"); break; case 7: ap("m = vec4(dot(A,B));\n"); break;
        case 8: ap("m = vec4(1.0, A.y*B.y, A.z, B.w);\n"); break; case 9: ap("m = min(A,B);\n"); break; case 10: ap("m = max(A,B);\n"); break;
        case 11: ap("m = vec4(lessThan(A,B));\n"); break; case 12: ap("m = vec4(greaterThanEqual(A,B));\n"); break;
        case 13: ap("a0 = int(floor(A.x));\n"); break;
        }
        switch (ilu) {
        case 1: ap("l = C;\n"); break;
        case 2: ap("s = C.x; l = vec4(s == 0.0 ? 1e30 : 1.0/s);\n"); break;
        case 3: ap("s = C.x; s = s == 0.0 ? 1e30 : 1.0/s; s = sign(s)*clamp(abs(s), 5.42101e-20, 1.884467e19); l = vec4(s);\n"); break;
        case 4: ap("s = abs(C.x); l = vec4(s == 0.0 ? 1e30 : inversesqrt(s));\n"); break;
        case 5: ap("s = C.x; l = vec4(exp2(floor(s)), s - floor(s), exp2(s), 1.0);\n"); break;
        case 6: ap("s = abs(C.x); l = s == 0.0 ? vec4(-1e30, 1.0, -1e30, 1.0) : vec4(floor(log2(s)), s/exp2(floor(log2(s))), log2(s), 1.0);\n"); break;
        case 7: ap("l = vec4(1.0, max(C.x,0.0), (C.x > 0.0 && C.y > 0.0) ? pow(C.y, clamp(C.w,-127.9961,127.9961)) : 0.0, 1.0);\n"); break;
        }
        char d[8];
        if (mac && mac != 13) { d[0] = 'r'; d[1] = 0; ap(""); char t[8]; t[0] = 'r'; u32 k = FB_(w, 3, 20, 4) & 15; if (k >= 10) { t[1] = '1'; t[2] = '0' + k - 10; t[3] = 0; } else { t[1] = '0' + k; t[2] = 0; } wr(t, FB_(w, 3, 24, 4), "m"); }
        if (ilu) { char t[8]; t[0] = 'r'; u32 k = mac ? 1 : (FB_(w, 3, 20, 4) & 15); if (k >= 10) { t[1] = '1'; t[2] = '0' + k - 10; t[3] = 0; } else { t[1] = '0' + k; t[2] = 0; } wr(t, FB_(w, 3, 16, 4), "l"); }
        u32 om = FB_(w, 3, 12, 4);
        if (om && FB_(w, 3, 11, 1)) { char t[8]; t[0] = 'o'; u32 k = FB_(w, 3, 3, 8) & 15; if (k >= 10) { t[1] = '1'; t[2] = '0' + k - 10; t[3] = 0; } else { t[1] = '0' + k; t[2] = 0; } wr(t, om, FB_(w, 3, 2, 1) ? "l" : "m"); }
        (void)d;
        if (FB_(w, 3, 0, 1)) break;
    }
    ap("float w = o0.w; if (w == 0.0) w = 1.0;\n");
    /* Milestone 96 widescreen: u_vp.w > 0 squeezes perspective (3D) vertices horizontally about the centre, so the 4:3 frame shown
       stretched in a wide window has the right shape and a wider view; screen-space draws (w == 1: the HUD, effect quads) are left alone */
    ap("float kx = (u_vp.w > 0.0 && abs(w - 1.0) > 1e-5) ? u_vp.w : 1.0;\n");
    ap("float hx = o0.x; if (u_hud.x > 0.0 && abs(w - 1.0) <= 1e-5) hx = u_hud.y + (hx - u_hud.y) * u_hud.x;\n");   /* Milestone 96: the HUD in widescreen (screen-space vertices only) */
    ap("gl_Position = vec4(vec3((hx*u_vp.x-1.0)*kx, o0.y*u_vp.y-1.0, o0.z*u_vp.z-1.0)*w, w);\n");
    /* Milestone 102: the camera-collision probe (u_pon.x = 1): (gl_x w, gl_y w, w, 1) of the frame's own camera -> the probe's clip space
       (input.c cam_probe_send builds u_pr); screen-space vertices (w == 1: HUD, effect quads) are put outside the view */
    ap("if (u_pon.x > 0.5) { vec4 pin = vec4((o0.x*u_vp.x-1.0)*w, (o0.y*u_vp.y-1.0)*w, w, 1.0);\n"
       "  gl_Position = abs(w - 1.0) <= 1e-5 ? vec4(2.0, 2.0, 2.0, 1.0) : vec4(dot(u_pr[0], pin), dot(u_pr[1], pin), dot(u_pr[2], pin), dot(u_pr[3], pin)); }\n");
    ap("v_d0 = o3; v_d1 = o4; v_t0 = o9; v_t1 = o10; v_t2 = o11; v_t3 = o12; v_fogc = o5.x;\n}\n");
    return n;
}
#define NPROG 256
static PROG g_vp[NPROG];
static PROG *vsh_program(void) {
    u32 h = 2166136261u ^ g_vstart;
    for (u32 pc = g_vstart; pc < 136; pc++) { for (u32 k = 0; k < 4; k++) h = (h ^ g_vprog[pc][k]) * 16777619u; if (FB_(g_vprog[pc], 3, 0, 1)) break; }
    PROG *free_ = 0, *old = &g_vp[0];
    for (u32 i = 0; i < NPROG; i++) { if (g_vp[i].id && g_vp[i].key == h) { g_vp[i].used = g_frame; return &g_vp[i]; } if (!g_vp[i].id && !free_) free_ = &g_vp[i]; if (g_vp[i].used < old->used) old = &g_vp[i]; }
    PROG *p = free_ ? free_ : old;
    gen_vsh();
    GLuint vs = compile(0x8B31, g_src); if (!vs) return 0;
    GLuint id = glCreateProgram(); glAttachShader(id, vs); glAttachShader(id, g_fsobj);
    for (u32 i = 0; i < 16; i++) { char nm[4] = {'v', 0, 0, 0}; if (i >= 10) { nm[1] = '1'; nm[2] = '0' + i - 10; } else nm[1] = '0' + i; glBindAttribLocation(id, i, nm); }
    glBindFragDataLocation(id, 0, "o_col"); glLinkProgram(id);
    GLint ok = 0; glGetProgramiv(id, 0x8B82, &ok); g_vsh_built++; if (!ok) { info(" vsh link failed"); return 0; }
    p->id = id; p->key = h; p->used = g_frame; p->vs = vs; prog_locs(p); g_curp = 0;
    return p;
}
/* one attribute of vertex `idx` from its array, as 4 floats (the formats of render.c) */
static void fetch(u32 i, u32 idx, f32 *c) {
    u32 f = K(0x1760 + i * 4), type = f & 0xF, size = (f >> 4) & 0xF, stride = (f >> 8) & 0xFF;
    u8 *p = PHYS(K(0x1720 + i * 4) + idx * stride);
    c[0] = c[1] = c[2] = 0; c[3] = 1;
    switch (type) {
    case 0: if (size >= 4) { c[0] = p[2] / 255.0f; c[1] = p[1] / 255.0f; c[2] = p[0] / 255.0f; c[3] = p[3] / 255.0f; } else for (u32 k = 0; k < size; k++) c[k] = p[k] / 255.0f; break;
    case 4: for (u32 k = 0; k < size && k < 4; k++) c[k] = p[k] / 255.0f; break;
    case 1: for (u32 k = 0; k < size && k < 4; k++) c[k] = ((s16 *)p)[k] / 32767.0f; break;
    case 5: for (u32 k = 0; k < size && k < 4; k++) c[k] = ((s16 *)p)[k]; break;
    case 2: for (u32 k = 0; k < size && k < 4; k++) c[k] = ((f32 *)p)[k]; break;
    case 6: { u32 v = *(u32 *)p; c[0] = ((s32)(v << 21) >> 21) / 1023.0f; c[1] = ((s32)(v << 10) >> 21) / 1023.0f; c[2] = ((s32)v >> 22) / 511.0f; break; }
    }
}
static long long g_pr_t[28], g_pmk; static u32 g_pr_n[28], g_pr_w[28];
/* GPU time per command type (perf panel on): every 64th command of a type is wrapped in a GL_TIME_ELAPSED query; results are
   collected later (never waited for) and scaled by 64. */
#define GQN 256
static GLuint g_gq[GQN]; static u8 g_gq_type[GQN]; static u32 g_gq_head, g_gq_tail, g_gq_cnt[16]; static unsigned long long g_gpu_ns[16];
/* Dec 16: these clock reads (about 25 per draw) and the GPU timers below cost ~9% of the viewer's time in busy scenes: the detailed slots are
   measured only in every 8th frame (g_prof, set after a flip) and scaled by 8 in prof_report. */
static int g_prof;
#define PMS { if (g_prof) QueryPerformanceCounter(&g_pmk); }
#define PM(slot) { if (g_prof) { long long t_; QueryPerformanceCounter(&t_); g_pr_t[slot] += (t_ - g_pmk) * 8; g_pr_n[slot] += 8; g_pmk = t_; } }
#define PT0 long long pt0_ = 0; if (g_prof) QueryPerformanceCounter(&pt0_);
#define PT1(slot) { if (g_prof) { long long pt1_; QueryPerformanceCounter(&pt1_); g_pr_t[slot] += (pt1_ - pt0_) * 8; g_pr_n[slot] += 8; } }
static f32 *g_stage; static u32 *g_idxb;
/* vertex data cache (Milestone 81): one GL buffer per Xbox memory range, re-uploaded only when its contents change
   (fingerprint: 128 sampled words and both ends) */
typedef struct { u32 lo, hi, hash, used, checked, stable; GLuint buf; } VCACHE;
static u32 g_draw_seq;   /* bumped at every flip: a range is re-hashed once per game frame */
#define NVC 4096   /* Dec 16: was 1024, searched from the start at every draw */
#define VHN 4096
static u16 g_vhead[VHN], g_vnext[NVC], g_nhead[VHN], g_nnext[NVC]; static u32 g_vcount, g_ncount;   /* chains of entry + 1 */
static u32 vhx(u32 a, u32 b) { u32 h = (a * 2654435761u) ^ (b * 2246822519u); return (h ^ (h >> 15)) % VHN; }
static void vunlink(u16 *head, u16 *next, u32 k) { for (u16 *p = head; *p; p = &next[*p - 1]) if (*p == k + 1) { *p = next[k]; return; } }
static VCACHE g_vcache[NVC];
static int g_hashall;   /* hashall.txt (at start): check every range every frame, as before */
static u32 vhash_old(u32 lo, u32 hi);
static u32 vhash(u32 lo, u32 hi) {   /* performance: 2 x 64-bit lanes, rotate + add (the full map's terrain is hashed every frame) */
    static int old = -1; if (old < 0) { old = GetFileAttributesA("oldhash.txt") != 0xFFFFFFFF; g_hashall = GetFileAttributesA("hashall.txt") != 0xFFFFFFFF; } if (old) return vhash_old(lo, hi);
    u32 n = (hi - lo) / 8; const unsigned long long *p = (const unsigned long long *)PHYS(lo); unsigned long long a = 0x9E3779B97F4A7C15ull, b = 0xC2B2AE3D27D4EB4Full; u32 i = 0;
    for (; i + 2 <= n; i += 2) { a = ((a << 7) | (a >> 57)) + (p[i] ^ b); b = ((b << 11) | (b >> 53)) + (p[i + 1] ^ a); }
    for (; i < n; i++) a = ((a << 7) | (a >> 57)) + p[i];
    const u8 *t = (const u8 *)PHYS(lo) + n * 8; for (u32 k = n * 8; k < hi - lo; k++) a = a * 31 + *t++;
    unsigned long long h = a ^ (b * 3) ^ n; return (u32)h ^ (u32)(h >> 32); }
static u32 vhash_old(u32 lo, u32 hi) {   /* Milestone 87: the whole range (a 128-word sample missed terrain rewrites: holes, floating slabs) */
    u32 n = (hi - lo) / 4; const u32 *p = (const u32 *)PHYS(lo); u32 a = 2166136261u, b = 0x9E3779B9u, c = 0x85EBCA6Bu, d = 0xC2B2AE35u, i = 0;
    for (; i + 4 <= n; i += 4) { a = (a ^ p[i]) * 16777619u; b = (b ^ p[i + 1]) * 2246822519u; c = (c ^ p[i + 2]) * 3266489917u; d = (d ^ p[i + 3]) * 668265263u; }
    for (; i < n; i++) a = (a ^ p[i]) * 16777619u;
    return a ^ (b * 3) ^ (c * 5) ^ (d * 7) ^ n;
}
/* streaming rings (Nov 23): busy missions send ~1,500 indexed draws a frame; a glBufferData per draw for the indices (and per
   immediate draw for its vertices) made the driver hand out fresh storage each time, ~4 us a draw, and the viewer hit 100% busy
   (~43 fps). Now each kind writes into one 8 MB buffer at a moving offset and the buffer is only renewed (orphaned) when full.
   oldupload.txt (read every second) = the old per-draw glBufferData. */
#define SRING_SZ (8u << 20)
/* Dec 16: with GL 4.4 the rings are persistently mapped: the data is copied straight into them (glBufferSubData cost ~9% of the viewer's time at
   2,700 draws a frame). 3 segments of 8 MB; a segment is written again only after the fence set behind its last draw has passed.
   noringmap.txt (at start) = glBufferSubData. */
typedef struct { GLuint buf; u32 off; u8 *map; u32 seg; void *fence[3]; } SRING;
static SRING g_sr_idx, g_sr_imm;
static int sring_on(void) { static u32 tl, old; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; old = GetFileAttributesA("oldupload.txt") != 0xFFFFFFFF; } return !old && glBufferSubData_; }
static u32 sring_put(SRING *r, GLenum target, u32 size, const void *data) {   /* returns the offset; the buffer is bound to target only without the mapping */
    if (!r->buf) { glGenBuffers(1, &r->buf); glBindBuffer(target, r->buf); r->off = 0;
        if (glBufferStorage_ && glMapBufferRange_ && glFenceSync_ && glClientWaitSync_ && glDeleteSync_ && GetFileAttributesA("noringmap.txt") == 0xFFFFFFFF) {
            glBufferStorage_(target, SRING_SZ * 3, 0, 0x2 | 0x40 | 0x80 /* WRITE | PERSISTENT | COHERENT */); r->map = glMapBufferRange_(target, 0, SRING_SZ * 3, 0x2 | 0x40 | 0x80);
            if (!r->map) { glDeleteBuffers(1, &r->buf); glGenBuffers(1, &r->buf); glBindBuffer(target, r->buf); } }
        if (!r->map) glBufferData(target, SRING_SZ, 0, 0x88E0); }
    else if (!r->map) glBindBuffer(target, r->buf);
    u32 o = (r->off + 63) & ~63u;
    if (r->map) {
        if (o + size > (r->seg + 1) * SRING_SZ) { if (r->fence[r->seg]) glDeleteSync_(r->fence[r->seg]); r->fence[r->seg] = glFenceSync_(0x9117, 0); r->seg = (r->seg + 1) % 3; o = r->seg * SRING_SZ;
            if (r->fence[r->seg]) { glClientWaitSync_(r->fence[r->seg], 1 /* FLUSH */, 1000000000ull); glDeleteSync_(r->fence[r->seg]); r->fence[r->seg] = 0; } }
        cpy(r->map + o, data, size); r->off = o + size; return o; }
    if (o + size > SRING_SZ) { glBufferData(target, SRING_SZ, 0, 0x88E0); o = 0; }   /* full: fresh storage; the GPU keeps reading the old */
    glBufferSubData_(target, o, size, data); r->off = o + size; return o; }
static GLuint vbuf_get(u32 lo, u32 hi) {
    VCACHE *e = 0; u32 hb = vhx(lo, hi);
    for (u32 k = g_vhead[hb]; k; k = g_vnext[k - 1]) { VCACHE *c = &g_vcache[k - 1]; if (c->lo == lo && c->hi == hi) { e = c; break; } }
    if (e && e->used == g_frame && e->checked == g_draw_seq) return e->buf;   /* already checked since the last game flip */
    /* performance: data unchanged for 30 checks is checked every 8th frame (staggered by address); a change brings it back to every frame */
    if (e && e->stable >= 30 && ((g_draw_seq + (lo >> 8)) & 7) && !g_hashall) { e->used = g_frame; e->checked = g_draw_seq; return e->buf; }
    u32 h = vhash(lo, hi);
    if (e && e->hash == h) { e->used = g_frame; e->checked = g_draw_seq; if (e->stable < 1000) e->stable++; return e->buf; }
    if (!e) { u32 k = 0; if (g_vcount < NVC) k = g_vcount++; else { for (u32 i = 1; i < NVC; i++) if (g_vcache[i].used < g_vcache[k].used) k = i; vunlink(&g_vhead[vhx(g_vcache[k].lo, g_vcache[k].hi)], g_vnext, k); }
        e = &g_vcache[k]; if (!e->buf) glGenBuffers(1, &e->buf); e->lo = lo; e->hi = hi; g_vnext[k] = g_vhead[hb]; g_vhead[hb] = (u16)(k + 1); }
    e->hash = h; e->used = g_frame; e->checked = g_draw_seq; e->stable = 0;
    glBindBuffer(0x8892, e->buf); glBufferData(0x8892, hi - lo, PHYS(lo), 0x88E4 /* STATIC_DRAW */);
    return e->buf;
}
static void fetch(u32 i, u32 idx, f32 *c);
typedef struct { u32 src, end, stride, nv, hash, used, checked, stable; GLuint buf; } NCACHE;
#define NCC 4096   /* Dec 16: was 512; a view with more meshes than that threw out and unpacked normals again at every draw */
static NCACHE g_ncache[NCC];
static GLuint cmp_get(u32 attr, u32 src, u32 end, u32 stride, u32 nv, u32 mn) {
    NCACHE *e = 0; u32 hb = vhx(src, end ^ nv);
    for (u32 k = g_nhead[hb]; k; k = g_nnext[k - 1]) { NCACHE *c = &g_ncache[k - 1]; if (c->src == src && c->end == end && c->stride == stride && c->nv == nv) { e = c; break; } }
    if (e && e->used == g_frame && e->checked == g_draw_seq) return e->buf;
    if (e && e->stable >= 30 && ((g_draw_seq + (src >> 8)) & 7) && !g_hashall) { e->used = g_frame; e->checked = g_draw_seq; return e->buf; }
    u32 h = vhash(src & ~3u, (end + 3) & ~3u);
    if (e && e->hash == h) { e->used = g_frame; e->checked = g_draw_seq; if (e->stable < 1000) e->stable++; return e->buf; }
    if (!e) { u32 k = 0; if (g_ncount < NCC) k = g_ncount++; else { for (u32 i = 1; i < NCC; i++) if (g_ncache[i].used < g_ncache[k].used) k = i; vunlink(&g_nhead[vhx(g_ncache[k].src, g_ncache[k].end ^ g_ncache[k].nv)], g_nnext, k); }
        e = &g_ncache[k]; if (!e->buf) glGenBuffers(1, &e->buf); e->src = src; e->end = end; e->stride = stride; e->nv = nv; g_nnext[k] = g_nhead[hb]; g_nhead[hb] = (u16)(k + 1); }
    e->hash = h; e->used = g_frame; e->checked = g_draw_seq; e->stable = 0;
    f32 *t = g_stage; if (nv > 262144) nv = 262144; for (u32 v = 0; v < nv; v++) fetch(attr, mn + v, t + v * 4);
    glBindBuffer(0x8892, e->buf); glBufferData(0x8892, nv * 16, t, 0x88E4 /* STATIC_DRAW */);
    return e->buf; }
GL_FN(void, glVertexAttrib4fv, (GLuint, const GLfloat *)) GL_FN(void, glDisableVertexAttribArray, (GLuint))
IMP void GLAPI glDrawElements(GLenum, GLsizei, GLenum, const void *);
static PROG *g_state_prog;
static u32 g_state_ok;
static int vsh_setup(PROG **pp) {
    PROG *p = vsh_program(); if (!p) return 0;
    dbg_poll(); if (!g_state_ok || g_state_prog != p) { if (!apply_state(p)) return 0; g_state_ok = 1; g_state_prog = p; } dbg_apply();
    if (g_state_q) { p = g_state_q; if (g_curp != p) prog_use(p); }   /* the specialised program apply_state chose */
    if (g_ubo) ubo_sync();   /* constants block (Nov 23): only the changed slots, shared by every program */
    else if (p->cgen != g_vcgen) {   /* only when they changed (Milestone 81); only the changed slots (Dec 14) */
        u32 lo = 192, hi = 0, d = g_vcgen - p->cgen;
        if (!p->cok) {   /* the array's element locations must follow one another (GL 4.3 says so; checked once per program) */
            p->cok = 1; if (u_c < 0) p->cok = 2; else for (u32 i = 1; i < 192; i += 7) { char nm[12] = "u_c["; u32 q = 4; if (i >= 100) nm[q++] = (char)('0' + i / 100); if (i >= 10) nm[q++] = (char)('0' + i / 10 % 10); nm[q++] = (char)('0' + i % 10); nm[q++] = ']'; nm[q] = 0;
                GLint l = glGetUniformLocation(p->id, nm); if (l != -1 && l != u_c + (GLint)i) { p->cok = 2; break; } } }
        if (p->cok == 1 && p->cgen && d < 64 && !olddraw()) for (u32 g = p->cgen + 1; g != g_vcgen + 1; g++) { if (g_cl[g & 63].gen != g) { lo = 0; hi = 192; break; } if (g_cl[g & 63].lo < lo) lo = g_cl[g & 63].lo; if (g_cl[g & 63].hi > hi) hi = g_cl[g & 63].hi; }
        else { lo = 0; hi = 192; }
        if (hi > lo) glUniform4fv(u_c + (GLint)lo, (GLsizei)(hi - lo), &g_vc[lo][0]); p->cgen = g_vcgen; }
    *pp = p; return 1;
}
static int g_zon, g_zrun;
static u32 g_zdraws, g_zverts, g_zdep, g_zfunc, g_zcmask, g_zw, g_zh, g_zprim;   /* what was drawn while counting (report probe) */
/* frame capture (capframe.txt): every draw of the next frame -> frame_capture.txt: number, kind (I indexed, M immediate, F fixed),
   primitive, indices/vertices, vertex range size, vertex address, attribute 0 format, texture 0 address, vertex program start,
   colour mask, depth test/func, target size, any pixel passed (ANY_SAMPLES_PASSED query around the draw). The missing-terrain hunt. */
#define CAPN 4096
IMP BOOL WINAPI DeleteFileA(const char *);
static int g_cap; static u32 g_capn; static GLuint g_capq[CAPN]; static int g_capopen; static u32 (*g_caprow)[12]; static char g_capkind[CAPN];
static void cap_poll(void) { static u32 tl; u32 t = GetTickCount(); if (t - tl < 500) return; tl = t;
    if (!g_cap && GetFileAttributesA("capframe.txt") != 0xFFFFFFFF) { DeleteFileA("capframe.txt"); g_cap = 1; g_capn = 0; } }
static void cap_draw(char kind, u32 mode, u32 n, u32 nv) {
    if (g_cap != 2) return;
    if (g_capopen) { glEndQuery(0x8C2F); g_capopen = 0; }
    if (g_capn >= CAPN) return;
    if (!g_caprow) g_caprow = HeapAlloc(GetProcessHeap(), 0, CAPN * sizeof *g_caprow);
    if (!g_caprow) return;
    u32 i = g_capn++; if (!g_capq[i]) glGenQueries(1, &g_capq[i]);
    u32 *r = g_caprow[i]; g_capkind[i] = kind;
    r[0] = mode; r[1] = n; r[2] = nv; r[3] = K(0x1720) & 0x03FFFFFF; r[4] = K(0x1760); r[5] = K(0x1B00) & 0x03FFFFFF; r[6] = g_vstart;
    r[7] = K(0x358); r[8] = K(0x30C) ? K(0x354) : 0; r[9] = g_cur_fb ? g_cur_fb->w * 10000 + g_cur_fb->h : 0; r[10] = g_frame;
    glBeginQuery(0x8C2F /* ANY_SAMPLES_PASSED */, g_capq[i]); g_capopen = 1; }
static void cap_flip(void) {
    if (g_cap == 1) { g_cap = 2; g_capn = 0; return; }   /* start with the next frame */
    if (g_cap != 2) return;
    if (g_capopen) { glEndQuery(0x8C2F); g_capopen = 0; }
    static char buf[CAPN * 110]; u32 q = 0;
    for (u32 i = 0; i < g_capn; i++) { GLuint any = 0; glGetQueryObjectuiv(g_capq[i], 0x8866 /* RESULT (waits) */, &any);
        buf[q++] = g_capkind[i]; buf[q++] = ' '; u32 vals[12]; for (int k = 0; k < 11; k++) vals[k] = g_caprow[i][k]; vals[11] = any;
        for (int k = 0; k < 12; k++) { u32 v = vals[k]; char d[12]; int z = 0; do d[z++] = (char)('0' + v % 10); while (v /= 10); while (z) buf[q++] = d[--z]; buf[q++] = ' '; }
        buf[q++] = 13; buf[q++] = 10; }
    HANDLE fh = CreateFileA("frame_capture.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, buf, q, &w, 0); CloseHandle(fh); }
    g_cap = 0; }
static void zcount_draw(u32 mode, u32 n) { (void)0; if (g_zrun) { g_zdraws++; g_zverts += n; g_zdep = K(0x30C); g_zfunc = K(0x354); g_zcmask = K(0x358); g_zprim = mode; if (g_cur_fb) { g_zw = g_cur_fb->w; g_zh = g_cur_fb->h; } } }
/* Milestone 95: the Razorback (razorback.stl, binary STL) drawn in place of the MK-ASLT's mesh (954 indices / 399 vertices;
   its small part 28 / 12 is hidden). The model is centred, its longest side laid along the barrel axis Z (1.0 m long like the
   MK-ASLT), the next along Y; razorflip.txt "<z> <y>" (1 = flip) turns it. Positions + normals as floats, the texture
   coordinate fixed at the MK-ASLT's mean one (its colour). */
IMP u32 WINAPI GetFileSize(HANDLE, u32 *); IMP void *WINAPI VirtualAlloc(void *, u32, u32, u32); IMP int WINAPI VirtualFree(void *, u32, u32);
IMP void GLAPI glGetIntegerv(GLenum, GLint *);
static GLuint g_rz_vbo, g_rz_tex; static u32 g_rz_n; static s32 g_rz_fit[3] = {95, 140, -16}; static int g_rz_state; static u32 g_rz_flip; static s32 g_rz_rot[3];
static void razor_load(void) {
    if (g_rz_state) return; g_rz_state = -1; HANDLE f = CreateFileA("razorback.stl", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    DWORD sz = GetFileSize(f, 0), rd = 0; if (sz < 84 || sz > 64 * 1024 * 1024) { CloseHandle(f); return; }
    u8 *buf = (u8 *)VirtualAlloc(0, sz, 0x3000, 4); if (!buf) { CloseHandle(f); return; } ReadFile(f, buf, sz, &rd, 0); CloseHandle(f);
    u32 nt = *(u32 *)(buf + 80); if (84 + nt * 50 > rd) { VirtualFree(buf, 0, 0x8000); return; }
    f32 lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (u32 t = 0; t < nt; t++) { f32 *p = (f32 *)(buf + 84 + t * 50 + 12); for (int v = 0; v < 3; v++) for (int k = 0; k < 3; k++) { f32 x = p[v * 3 + k]; if (x < lo[k]) lo[k] = x; if (x > hi[k]) hi[k] = x; } }
    int ax[3] = {0, 1, 2}; f32 ext[3] = {hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]};
    for (int i = 0; i < 3; i++) for (int j = i + 1; j < 3; j++) if (ext[ax[j]] > ext[ax[i]]) { int s = ax[i]; ax[i] = ax[j]; ax[j] = s; }   /* ax[0] longest -> Z, ax[1] -> Y, ax[2] -> X */
    f32 sc = ext[ax[0]] > 0 ? 1.0f / ext[ax[0]] : 1.0f, ctr[3] = {(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f};
    u32 nv = nt * 3; f32 *vb = (f32 *)VirtualAlloc(0, nv * 32, 0x3000, 4); if (!vb) { VirtualFree(buf, 0, 0x8000); return; }
    f32 fz = (g_rz_flip & 1) ? -1.0f : 1.0f, fy = (g_rz_flip & 2) ? -1.0f : 1.0f;
    for (u32 t = 0; t < nt; t++) { f32 *rec = (f32 *)(buf + 84 + t * 50), *nr = rec, *p = rec + 3;
        f32 n3[3] = {nr[ax[2]], nr[ax[1]] * fy, nr[ax[0]] * fz};
        for (int v = 0; v < 3; v++) { int vv = (fz * fy < 0) ? 2 - v : v; f32 *o = vb + (t * 3 + v) * 8, *q = p + vv * 3;   /* a mirror flips the winding */
            o[0] = (q[ax[2]] - ctr[ax[2]]) * sc; o[1] = (q[ax[1]] - ctr[ax[1]]) * sc * fy; o[2] = (q[ax[0]] - ctr[ax[0]]) * sc * fz; o[3] = n3[0]; o[4] = n3[1]; o[5] = n3[2];
            for (int a = 0; a < 3; a++) if (g_rz_rot[a]) { f32 ang = g_rz_rot[a] * 0.0174533f, c, s; __asm__("fcos" : "=t"(c) : "0"(ang)); __asm__("fsin" : "=t"(s) : "0"(ang)); int i1 = (a + 1) % 3, i2 = (a + 2) % 3;   /* razorrot.txt: about X, then Y, then Z */
                for (int w2 = 0; w2 < 2; w2++) { f32 *u = o + w2 * 3, x1 = u[i1], x2 = u[i2]; u[i1] = x1 * c - x2 * s; u[i2] = x1 * s + x2 * c; } } } }
    {   /* texture coordinates: the gunsmith picture projected from the side (muzzle at -Z on the left, +Y up) */
        f32 zl = 1e30f, zh = -1e30f, yl = 1e30f, yh = -1e30f; for (u32 i = 0; i < nv; i++) { f32 *o = vb + i * 8; if (o[2] < zl) zl = o[2]; if (o[2] > zh) zh = o[2]; if (o[1] < yl) yl = o[1]; if (o[1] > yh) yh = o[1]; }
        for (u32 i = 0; i < nv; i++) { f32 *o = vb + i * 8; o[6] = (o[2] - zl) / (zh - zl); o[7] = (yh - o[1]) / (yh - yl); } }
    {   /* fit in the hands (razorfit.txt "<scale %> <back mm> <up mm>", read every second): scaled about the centre, moved toward the stock (+Z) and up */
        f32 s = g_rz_fit[0] / 100.0f, dz = g_rz_fit[1] / 1000.0f, dy = g_rz_fit[2] / 1000.0f;
        for (u32 i = 0; i < nv; i++) { f32 *o = vb + i * 8; o[0] *= s; o[1] = o[1] * s + dy; o[2] = o[2] * s + dz; } }
    glGenBuffers(1, &g_rz_vbo); glBindBuffer(0x8892, g_rz_vbo); glBufferData(0x8892, nv * 32, vb, 0x88E4 /* STATIC_DRAW */);
    VirtualFree(vb, 0, 0x8000); VirtualFree(buf, 0, 0x8000); g_rz_n = nv; g_rz_state = 1;
    if (!g_rz_tex) {   /* razorback_tex.raw: 'RZTX', width, height, RGBA rows (top first) */
        HANDLE tf = CreateFileA("razorback_tex.raw", 0x80000000, 1, 0, 3, 0x80, 0);
        if (tf != (HANDLE)-1) { DWORD ts = GetFileSize(tf, 0), r2 = 0; u8 *tb = ts > 12 ? (u8 *)VirtualAlloc(0, ts, 0x3000, 4) : 0;
            if (tb) { ReadFile(tf, tb, ts, &r2, 0); u32 tw = *(u32 *)(tb + 4), th = *(u32 *)(tb + 8);
                if (tb[0] == 'R' && tb[1] == 'Z' && 12 + tw * th * 4 <= r2) { glGenTextures(1, &g_rz_tex); glActiveTexture(0x84C0); glBindTexture(0x0DE1, g_rz_tex);
                    glTexImage2D(0x0DE1, 0, 0x8058, tw, th, 0, 0x1908 /* RGBA */, 0x1401, tb + 12); glGenerateMipmap(0x0DE1);
                    glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2703); glBindTexture(0x0DE1, 0); }
                VirtualFree(tb, 0, 0x8000); }
            CloseHandle(tf); } } }
static int razor_draw(u32 mode, u32 n, u32 nv, u32 mn, u32 mx, f32 *inl) {   /* 1 = handled (drawn or hidden) */
    static u32 off = 2, tl, cur; if (off == 2) off = GetFileAttributesA("razorback.txt") == 0xFFFFFFFF; if (off) return 0;
    if (n == 28 && nv == 12) return 1;   /* the MK-ASLT's small part */
    if (!(n == 954 && nv == 399)) return 0;
    { u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; u32 fl = 1; HANDLE f = CreateFileA("razorflip.txt", 0x80000000, 1, 0, 3, 0x80, 0);
        if (f != (HANDLE)-1) { char s[16] = {0}; DWORD r = 0; ReadFile(f, s, 15, &r, 0); CloseHandle(f); int k = 0; for (DWORD i = 0; i < r; i++) if (s[i] == 0x30 || s[i] == 0x31) { if (s[i] == 0x31) fl |= 1u << k; k++; } }
        s32 rt[3] = {0, 0, 0}; f = CreateFileA("razorrot.txt", 0x80000000, 1, 0, 3, 0x80, 0);
        if (f != (HANDLE)-1) { char s[32] = {0}; DWORD r = 0; ReadFile(f, s, 31, &r, 0); CloseHandle(f); int k = 0, ng = 0, an = 0; s32 v = 0; for (DWORD i = 0; i <= r && k < 3; i++) { char ch = i < r ? s[i] : 0x20; if (ch == 0x2D) ng = 1; else if (ch >= 0x30 && ch <= 0x39) { v = v * 10 + (ch - 0x30); an = 1; } else if (an) { rt[k++] = ng ? -v : v; v = 0; an = 0; ng = 0; } } }
        s32 ft[3] = {95, 140, -16};   /* tuned with the user: 95%, 14 cm back, 1.6 cm down */ f = CreateFileA("razorfit.txt", 0x80000000, 1, 0, 3, 0x80, 0);
        if (f != (HANDLE)-1) { char s[48] = {0}; DWORD r = 0; ReadFile(f, s, 47, &r, 0); CloseHandle(f); int k = 0, ng = 0, an = 0; s32 v = 0; for (DWORD i = 0; i <= r && k < 3; i++) { char ch = i < r ? s[i] : 0x20; if (ch == 0x2D) ng = 1; else if (ch >= 0x30 && ch <= 0x39) { v = v * 10 + (ch - 0x30); an = 1; } else if (an) { ft[k++] = ng ? -v : v; v = 0; an = 0; ng = 0; } } }
        if (ft[0] != g_rz_fit[0] || ft[1] != g_rz_fit[1] || ft[2] != g_rz_fit[2]) { g_rz_fit[0] = ft[0]; g_rz_fit[1] = ft[1]; g_rz_fit[2] = ft[2]; if (g_rz_vbo) { GLuint b = g_rz_vbo; glDeleteBuffers(1, &b); g_rz_vbo = 0; } g_rz_state = 0; }
        if (fl != g_rz_flip || rt[0] != g_rz_rot[0] || rt[1] != g_rz_rot[1] || rt[2] != g_rz_rot[2]) { g_rz_flip = fl; g_rz_rot[0] = rt[0]; g_rz_rot[1] = rt[1]; g_rz_rot[2] = rt[2]; if (g_rz_vbo) { GLuint b = g_rz_vbo; glDeleteBuffers(1, &b); g_rz_vbo = 0; } g_rz_state = 0; } } }
    razor_load(); if (g_rz_state != 1) return 0;
    /* the MK-ASLT's mean texture coordinate (attribute 9, float2 at its vertex offset) */
    f32 uv[4] = {0, 0, 0, 1}; { u32 f9 = K(0x1760 + 9 * 4), st9 = (f9 >> 8) & 0xFF, a9 = K(0x1720 + 9 * 4) & 0x03FFFFFF; if ((f9 & 0xF) == 2 && st9) { for (u32 v = mn; v <= mx; v++) { f32 *t = (f32 *)(g_mem + a9 + v * st9); uv[0] += t[0]; uv[1] += t[1]; } uv[0] /= (f32)(mx - mn + 1); uv[1] /= (f32)(mx - mn + 1); } }
    (void)mode; (void)cur;
    glBindVertexArray(g_vao2);
    for (u32 i = 0; i < 16; i++) { glDisableVertexAttribArray(i); glVertexAttrib4fv(i, inl + i * 4); }
    static u32 notex = 2; if (notex == 2) notex = GetFileAttributesA("norazortex.txt") != 0xFFFFFFFF;
    int tx = g_rz_tex && !notex; GLint was = 0;
    glBindBuffer(0x8892, g_rz_vbo); glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, 0x1406, 0, 32, (void *)0);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 3, 0x1406, 0, 32, (void *)12);
    if (tx) { glEnableVertexAttribArray(9); glVertexAttribPointer(9, 2, 0x1406, 0, 32, (void *)24); glActiveTexture(0x84C0); glGetIntegerv(0x8069 /* TEXTURE_BINDING_2D */, &was); glBindTexture(0x0DE1, g_rz_tex); }
    else glVertexAttrib4fv(9, uv);
    glDrawArrays(4 /* TRIANGLES */, 0, g_rz_n);
    if (tx) { glBindTexture(0x0DE1, (GLuint)was); glDisableVertexAttribArray(9); }
    glBindVertexArray(g_vao); g_v2b = 0; va2_forget(); g_r->draws++; return 1; }
/* ---- Milestone 102: the camera-collision probe ----
   The loader (input.c cam_probe_send) puts a matrix in RING pad[64..79] each frame: a small view (16x16, 10 degrees) from the
   player's pivot toward where the camera wants to be. Every solid 3D draw on the 640x480 screen (depth test and depth writes on,
   no blending: not smoke, particles or the HUD) is drawn a second time into that view's depth buffer, with back-face culling
   off (a one-sided wall the camera is behind still counts). At the flip the depth is read through two pixel-pack buffers (one
   frame late, no stall); the nearest distance goes to pad[80], pad[81] counts the readings. */
static GLuint g_pfbo, g_ptex[2], g_ppbo[3]; static u32 g_pon, g_pseq, g_pdrawn, g_ppi, g_ppend[3]; static f32 g_pm[16], g_pnf[2], g_pnf_at[3][2];
/* Performance: redrawing every 3D object into the probe switched render targets twice per object (~60,000 times a second in a busy
   scene) and held busy scenes at ~37 fps (60 with the probe off). The objects are now split into g_pN groups by their vertex
   address; one group per frame is drawn into the probe, whose depth is read back once a whole cycle is drawn (every g_pN frames).
   probeevery.txt = the number of groups (default 1 since the probe is batched, below). */
static u32 g_pN = 1, g_pphase;
/* Performance (batched probe): each eligible draw is RECORDED (program, its viewport uniform, the vertex constants, the vertex
   attribute setup, the indices or the immediate vertices) and all are drawn into the probe in one go at the flip (probe_replay):
   one render-target switch per frame instead of two per draw. */
typedef struct { GLuint buf; u32 off, stride; s32 size; u32 type; u8 on, norm; f32 c[4]; } PVA;
typedef struct { PROG *p; u32 key, mode, n, ioff, cidx, imm, voff; f32 vp[4]; PVA a[16]; } PREC;
#define PREC_N 4096
#define PIDX_N (4u << 20)
#define PVTX_N (8u << 20)
#define PCON_N 1024
static PREC *g_prec; static u32 *g_pidx; static u8 *g_pvtx; static f32 (*g_pcon)[192][4]; static u32 g_nprec, g_npidx, g_npvtx, g_npcon, g_pcon_gen;
static PVA g_va[16];   /* the attribute setup of the indexed draw being made (probe_attrs) */
static GLuint g_pibo, g_pvbo;
static void probe_attrs(const u32 *lo, const u32 *glo, const u32 *grp, const GLuint *gbuf, const f32 *inl) {   /* mirrors do_draw_idx's attribute loop */
    for (u32 i = 0; i < 16; i++) {
        u32 f = K(0x1760 + i * 4), type = f & 0xF, size = (f >> 4) & 0xF, stride = (f >> 8) & 0xFF; PVA *a = &g_va[i];
        a->on = 0; a->c[0] = inl[i * 4]; a->c[1] = inl[i * 4 + 1]; a->c[2] = inl[i * 4 + 2]; a->c[3] = inl[i * 4 + 3];
        if (size && type == 6) { a->c[0] = 0; a->c[1] = 0; a->c[2] = 1; a->c[3] = 0; continue; }   /* CMP normals: lighting only */
        if (!size || grp[i] == 0xFFFFFFFF) continue;
        a->buf = gbuf[grp[i]]; a->off = lo[i] - glo[grp[i]]; a->stride = stride; a->on = 1; a->norm = 0;
        switch (type) {
        case 0: a->size = size == 4 ? 0x80E1 : (s32)size; a->type = 0x1401; a->norm = 1; break;
        case 4: a->size = size; a->type = 0x1401; a->norm = 1; break;
        case 1: a->size = size; a->type = 0x1402; a->norm = 1; break;
        case 5: a->size = size; a->type = 0x1402; break;
        case 2: a->size = size; a->type = 0x1406; break;
        default: a->on = 0; break;
        } } }
static void probe_draw(int indexed, u32 mode, u32 n, const f32 *imm) {
    if (!g_pon || !g_pfbo || !g_cur_fb || g_cur_fb->w != 640 || g_cur_fb->h != 480 || !K(0x30C) || !K(0x35C) || K(0x304) || u_pr < 0 || !g_curp) return;
    if (g_pN > 1) {   /* group of this object: Nov 23 - by its own vertex range (cached buffer) and index count, not the vertex address alone
                         (most of the world shares one vertex buffer, so nearly everything fell into one group and groups saved nothing) */
        u32 key = indexed ? (u32)g_va[0].buf * 0x9E3779B1u ^ n * 0x85EBCA77u ^ g_va[0].off : (K(0x1720) & 0x03FFFFFF) ^ n * 0x85EBCA77u;
        key ^= key >> 15; key *= 0x2C1B3C6Du; key ^= key >> 12;
        if (key % g_pN != g_pphase) return; }
    if (!g_prec) { HANDLE hp = GetProcessHeap(); g_prec = HeapAlloc(hp, 0, PREC_N * sizeof(PREC)); g_pidx = HeapAlloc(hp, 0, PIDX_N * 4); g_pvtx = HeapAlloc(hp, 0, PVTX_N); g_pcon = HeapAlloc(hp, 0, PCON_N * sizeof *g_pcon);
        if (!g_prec || !g_pidx || !g_pvtx || !g_pcon) { g_prec = 0; return; } }
    if (g_nprec >= PREC_N) return;
    if (indexed ? g_npidx + n > PIDX_N : g_npvtx + n * 256 > PVTX_N) return;
    if (g_npcon == 0 || g_pcon_gen != g_vcgen) { if (g_npcon >= PCON_N) return; cpy(g_pcon[g_npcon], g_vc, sizeof g_vc); g_npcon++; g_pcon_gen = g_vcgen; }
    PREC *r = &g_prec[g_nprec++]; r->p = g_curp; r->key = g_curp->key; r->mode = mode; r->n = n; r->cidx = g_npcon - 1;
    r->vp[0] = g_curp->vp[0]; r->vp[1] = g_curp->vp[1]; r->vp[2] = g_curp->vp[2]; r->vp[3] = g_curp->vp[3];
    if (indexed) { r->imm = 0; r->ioff = g_npidx; cpy(g_pidx + g_npidx, g_idxb, n * 4); g_npidx += n; cpy(r->a, g_va, sizeof g_va); }
    else { r->imm = 1; r->voff = g_npvtx; cpy(g_pvtx + g_npvtx, imm, n * 256); g_npvtx += n * 256; } }
static void zq_stop(void); static void zq_start(void);
static long long g_pk_t; static u32 g_pk_n;   /* replay time and replays this second (automatic groups, probe_flip) */
static void probe_replay_(void);
static u32 g_bj_n, g_bj_clean, g_bj_addr, g_bj_reg[0x800];   /* batching survey (gl_pump); g_bj_reg: changes per register */
static u32 g_pk_recs, g_pk_frames; static long long g_pk_t5, g_pk_rp;   /* g_pk_rp: time in the probe's glReadPixels */   /* for the profile line (5 s): records replayed, replays, replay time */
static void probe_replay(void) { long long a, b; g_pk_recs += g_nprec; g_pk_frames++; QueryPerformanceCounter(&a); probe_replay_(); QueryPerformanceCounter(&b); g_pk_t += b - a; g_pk_t5 += b - a; g_pk_n++; }
static void probe_replay_(void) {   /* at the flip: every recorded draw into the probe, one render-target switch */
    if (!g_nprec) return;
    int zr = g_zrun; if (zr) zq_stop();   /* not counted in the game's pixel counts (they decide what the game draws) */
    if (!g_pibo) { glGenBuffers(1, &g_pibo); glGenBuffers(1, &g_pvbo); }
    glBindFramebuffer(0x8D40, g_pfbo); glViewport(0, 0, 16, 16);
    glDisable(0x0C11); glDisable(0x0B90); glDisable(0x0B44); glDisable(0x0BE2); glEnable(0x0B71); glDepthFunc(0x0201 /* LESS */); glDepthMask(1); glColorMask(0, 0, 0, 0);
    glBindVertexArray(g_vao2);
    if (g_npidx) { glBindBuffer(0x8893, g_pibo); glBufferData(0x8893, g_npidx * 4, g_pidx, 0x88E0); }
    if (g_npvtx) { glBindBuffer(0x8892, g_pvbo); glBufferData(0x8892, g_npvtx, g_pvtx, 0x88E0); }
    PROG *lastp = 0; u32 lastc = 0xFFFFFFFF; static PROG *touched[2048]; u32 ntouch = 0;
    /* Performance (Nov 23): the replay set all 16 attributes (~35 GL calls) for every recorded draw, ~255 ms a second in a busy
       mission. Now only what differs from the previous draw is set; immediate draws share one layout and start at their vertex
       (voff is a multiple of 256 = one vertex). oldprobereplay.txt (read every second) = the old way. */
    static u32 tlo, oldr; { u32 now = GetTickCount(); if (now - tlo > 1000) { tlo = now; oldr = GetFileAttributesA("oldprobereplay.txt") != 0xFFFFFFFF; } }
    PVA cur[16]; u8 st[16]; for (u32 i = 0; i < 16; i++) st[i] = 0;   /* st: 0 unknown, 1 array (cur), 2 constant (cur.c), 3 immediate layout */
    GLuint abuf = 0xFFFFFFFF;
    if (g_npidx) glBindBuffer(0x8893, g_pibo);   /* element buffer = VAO state: bound once */
    for (u32 k = 0; k < g_nprec; k++) {
        PREC *r = &g_prec[k]; if (!r->p->id || r->p->key != r->key) continue;   /* the program was replaced since */
        if (r->p != lastp) { g_curp = 0; prog_use(r->p); lastp = r->p; lastc = 0xFFFFFFFF; if (!r->p->ptouch && ntouch < 2048) touched[ntouch++] = r->p; r->p->ptouch = 1;
            glUniform4fv(u_pr, 4, g_pm); glUniform4f(u_pon, 1, 0, 0, 0); }
        glUniform4fv(u_vp, 1, r->vp);
        if (r->cidx != lastc) { if (g_cr_map) { cr_put(&g_pcon[r->cidx][0][0]); g_cbgen = 0; }   /* ring: the next game draw binds the live set again */
            else if (g_ubo) { glBindBuffer(0x8A11, g_ubo); glBufferSubData_(0x8A11, 0, 192 * 16, &g_pcon[r->cidx][0][0]); g_cd_lo = 0; g_cd_hi = 192; }   /* the live constants go back before the next game draw */
            else glUniform4fv(u_c, 192, &g_pcon[r->cidx][0][0]); lastc = r->cidx; }
        if (oldr) {
            if (r->imm) { glBindBuffer(0x8892, g_pvbo); for (u32 i = 0; i < 16; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, 0x1406, 0, 256, (void *)(r->voff + i * 16)); }
                glDrawArrays(r->mode - 1, 0, r->n); }
            else { for (u32 i = 0; i < 16; i++) { PVA *a = &r->a[i];
                    if (a->on) { glBindBuffer(0x8892, a->buf); glEnableVertexAttribArray(i); glVertexAttribPointer(i, a->size, a->type, a->norm, a->stride, (void *)a->off); }
                    else { glDisableVertexAttribArray(i); glVertexAttrib4fv(i, a->c); } }
                glBindBuffer(0x8893, g_pibo); glDrawElements(r->mode - 1, r->n, 0x1405, (void *)(r->ioff * 4)); }
            for (u32 i = 0; i < 16; i++) st[i] = 0; abuf = 0xFFFFFFFF; continue; }
        if (r->imm) {
            for (u32 i = 0; i < 16; i++) if (st[i] != 3) { if (abuf != g_pvbo) { glBindBuffer(0x8892, g_pvbo); abuf = g_pvbo; }
                if (st[i] != 1) glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, 0x1406, 0, 256, (void *)(i * 16)); st[i] = 3; }
            glDrawArrays(r->mode - 1, (GLint)(r->voff / 256), r->n); }
        else {
            for (u32 i = 0; i < 16; i++) { PVA *a = &r->a[i], *c = &cur[i];
                if (a->on) {
                    if (st[i] == 1 && c->buf == a->buf && c->off == a->off && c->stride == a->stride && c->size == a->size && c->type == a->type && c->norm == a->norm) continue;
                    if (abuf != a->buf) { glBindBuffer(0x8892, a->buf); abuf = a->buf; }
                    if (st[i] != 1 && st[i] != 3) glEnableVertexAttribArray(i);
                    glVertexAttribPointer(i, a->size, a->type, a->norm, a->stride, (void *)a->off); *c = *a; st[i] = 1; }
                else {
                    const u32 *x = (const u32 *)a->c, *y = (const u32 *)c->c;
                    if (st[i] == 2 && x[0] == y[0] && x[1] == y[1] && x[2] == y[2] && x[3] == y[3]) continue;
                    if (st[i] != 2) glDisableVertexAttribArray(i);
                    glVertexAttrib4fv(i, a->c); c->c[0] = a->c[0]; c->c[1] = a->c[1]; c->c[2] = a->c[2]; c->c[3] = a->c[3]; st[i] = 2; } }
            glDrawElements(r->mode - 1, r->n, 0x1405, (void *)(r->ioff * 4)); } }
    for (u32 i = 0; i < ntouch; i++) { PROG *q = touched[i]; q->ptouch = 0; g_curp = 0; prog_use(q); glUniform4f(u_pon, 0, 0, 0, 0); q->ustate = 0; q->cgen = 0; }
    g_curp = 0; glBindVertexArray(g_vao); glColorMask(1, 1, 1, 1);
    g_nprec = 0; g_npidx = 0; g_npvtx = 0; g_npcon = 0; g_pdrawn = 1;
    g_state_ok = 0; state_cache_reset(); if (zr) zq_start(); }
static void probe_flip(void) {
    {   static u32 tl, off; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; off = GetFileAttributesA("nocamcollide.txt") != 0xFFFFFFFF;
            /* Nov 23: automatic groups by cost - the replay took ~480 ms a second with 2,000-3,800 draws a frame (Return to Osiris).
               Average replay over the last second above 2.5 ms a frame -> one more group (up to 4); below 0.8 ms (as if with one group
               fewer: x N / (N-1)) -> one fewer. Collision then updates every N frames in busy scenes only. probeevery.txt (a number)
               overrides; probefull.txt = always 1 group. */
            static long long pqf; if (!pqf) QueryPerformanceFrequency(&pqf);
            u32 v = g_pN; if (g_pk_n) { f32 ms = (f32)g_pk_t * 1000.0f / (f32)pqf / (f32)g_pk_n;
                if (ms > 2.5f && v < 4) v++; else if (v > 1 && ms * (f32)v / (f32)(v - 1) < 0.8f) v--; }
            g_pk_t = 0; g_pk_n = 0;
            if (GetFileAttributesA("probefull.txt") != 0xFFFFFFFF) v = 1;
            HANDLE fh = CreateFileA("probeevery.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (fh != (HANDLE)-1) { char b[8] = {0}; DWORD nr = 0; ReadFile(fh, b, 7, &nr, 0); CloseHandle(fh); u32 x = 0; int any = 0; for (DWORD k = 0; k < nr; k++) if (b[k] >= 0x30 && b[k] <= 0x39) { x = x * 10 + b[k] - 0x30; any = 1; } if (any && x >= 1 && x <= 8) v = x; }
            if (v != g_pN) { g_pN = v; g_pphase = 0; } }
        u32 s = g_r->pad[60]; if (!(s & 1) && s != g_pseq) { g_pseq = s; for (int k = 0; k < 16; k++) g_pm[k] = *(f32 *)&g_r->pad[64 + k]; g_pnf[0] = *(f32 *)&g_r->pad[62]; g_pnf[1] = *(f32 *)&g_r->pad[63]; }
        g_pon = !off && g_r->pad[61] && g_pseq; }
    if (!g_pon && !g_pfbo) return;
    if (!g_pfbo) {
        glGenTextures(2, g_ptex);
        glBindTexture(0x0DE1, g_ptex[0]); glTexImage2D(0x0DE1, 0, 0x8058, 16, 16, 0, 0x1908, 0x1401, 0); glTexParameteri(0x0DE1, 0x2800, 0x2600); glTexParameteri(0x0DE1, 0x2801, 0x2600);
        /* Nov 23: 32-bit float depth, read back as floats with no conversion, so the pixel-pack copy can run in the background. With
           DEPTH_COMPONENT24 read as GL_FLOAT the driver seemed to convert at once, waiting for the GPU to finish the frame (~450 ms a
           second in busy scenes). OPT-IN: probedepth32.txt (at start); no measurable gain, the wait was elsewhere. */
        if (GetFileAttributesA("probedepth32.txt") != 0xFFFFFFFF) {   /* opt-in: made no measurable difference (Nov 23) */ glBindTexture(0x0DE1, g_ptex[1]); glTexImage2D(0x0DE1, 0, 0x8CAC /* DEPTH_COMPONENT32F */, 16, 16, 0, 0x1902, 0x1406, 0); }
        else { glBindTexture(0x0DE1, g_ptex[1]); glTexImage2D(0x0DE1, 0, 0x81A6 /* DEPTH_COMPONENT24 */, 16, 16, 0, 0x1902, 0x1405, 0); } glTexParameteri(0x0DE1, 0x2800, 0x2600); glTexParameteri(0x0DE1, 0x2801, 0x2600);
        glBindTexture(0x0DE1, 0);
        glGenFramebuffers(1, &g_pfbo); glBindFramebuffer(0x8D40, g_pfbo); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, g_ptex[0], 0); glFramebufferTexture2D(0x8D40, 0x8D00 /* DEPTH */, 0x0DE1, g_ptex[1], 0);
        glGenBuffers(3, g_ppbo); for (int k = 0; k < 3; k++) { glBindBuffer(0x88EB, g_ppbo[k]); glBufferData(0x88EB, 16 * 16 * 4, 0, 0x88E1); } glBindBuffer(0x88EB, 0);
        g_pdrawn = 1; }   /* (cleared below) */
    if (g_pon && g_pfbo) probe_replay(); else { g_nprec = 0; g_npidx = 0; g_npvtx = 0; g_npcon = 0; }
    {   u32 ph = g_pphase; g_pphase = (g_pphase + 1) % g_pN; if (ph != g_pN - 1) return; }   /* mid-cycle: the probe's depth keeps accumulating */
    if (g_pdrawn) {   /* this cycle's probe -> a pixel-pack buffer; last cycle's -> the nearest distance */
        { long long ra, rb; QueryPerformanceCounter(&ra);
          /* Nov 23: the depth readback itself made the driver wait for the GPU (256-362 ms a second in busy scenes, even with float
             depth). A tiny pass copies the 16x16 depth into an R32F colour texture (unit 15) and that is read back instead: colour
             pixel-pack copies run in the background. OPT-IN: probecolor.txt (at start); no measurable gain, the wait was elsewhere. */
          static GLuint cprog, cfbo, ctex, cvao; static int cok = -1;
          if (cok < 0) { cok = 0;
              if (GetFileAttributesA("probecolor.txt") != 0xFFFFFFFF) {   /* opt-in: made no measurable difference (Nov 23) */
                  GLuint vs = compile(0x8B31, "#version 130\nvoid main() { gl_Position = vec4(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1), 0.0, 1.0); }\n");
                  GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D d; out vec4 o;\nvoid main() { o = vec4(texelFetch(d, ivec2(gl_FragCoord.xy), 0).r); }\n");
                  if (vs && fs) { cprog = glCreateProgram(); glAttachShader(cprog, vs); glAttachShader(cprog, fs); glBindFragDataLocation(cprog, 0, "o"); glLinkProgram(cprog);
                      GLint ok = 0; glGetProgramiv(cprog, 0x8B82, &ok);
                      if (ok) { glUseProgram(cprog); glUniform1i(glGetUniformLocation(cprog, "d"), 15); g_curp = 0;
                          glGenTextures(1, &ctex); glBindTexture(0x0DE1, ctex); glTexImage2D(0x0DE1, 0, 0x822E /* R32F */, 16, 16, 0, 0x1903 /* RED */, 0x1406, 0);
                          glTexParameteri(0x0DE1, 0x2800, 0x2600); glTexParameteri(0x0DE1, 0x2801, 0x2600); glBindTexture(0x0DE1, 0);
                          glGenFramebuffers(1, &cfbo); glBindFramebuffer(0x8D40, cfbo); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, ctex, 0);
                          glGenVertexArrays(1, &cvao); cok = 1; } } } }
          if (cok == 1) {
              glBindFramebuffer(0x8D40, cfbo); glViewport(0, 0, 16, 16);
              glDisable(0x0B71); glDisable(0x0BE2); glDisable(0x0B44); glDisable(0x0C11); glDisable(0x0B90); glColorMask(1, 1, 1, 1);
              glUseProgram(cprog); g_curp = 0; glActiveTexture(0x84CF /* unit 15 */); glBindTexture(0x0DE1, g_ptex[1]);
              glBindVertexArray(cvao); glDrawArrays(4 /* TRIANGLES */, 0, 3); glBindVertexArray(g_vao);
              glBindTexture(0x0DE1, 0); glActiveTexture(0x84C0);
              glBindFramebuffer(0x8CA8, cfbo); glBindBuffer(0x88EB, g_ppbo[g_ppi]); glReadPixels(0, 0, 16, 16, 0x1903 /* RED */, 0x1406, 0); }
          else { glBindFramebuffer(0x8CA8, g_pfbo); glBindBuffer(0x88EB, g_ppbo[g_ppi]); glReadPixels(0, 0, 16, 16, 0x1902, 0x1406, 0); }
          QueryPerformanceCounter(&rb); g_pk_rp += rb - ra; }
        g_ppend[g_ppi] = 1; g_pnf_at[g_ppi][0] = g_pnf[0]; g_pnf_at[g_ppi][1] = g_pnf[1];
        /* Nov 23: a fence per readback. In busy scenes the GPU ran more than two frames behind and glGetBufferSubData below waited for
           it, ~450 ms a second (the replay itself is ~0.4 ms a frame). Now the oldest readback is read only once its fence has passed;
           otherwise it is skipped (collision uses the last distance a little longer). probesync.txt (at start) = the old waiting read. */
        static int pold = -1; if (pold < 0) pold = !(glFenceSync_ && glClientWaitSync_ && glDeleteSync_) || GetFileAttributesA("probesync.txt") != 0xFFFFFFFF;
        static GLsync_ psync[3];
        if (!pold) { if (psync[g_ppi]) glDeleteSync_(psync[g_ppi]); psync[g_ppi] = glFenceSync_(0x9117 /* GPU_COMMANDS_COMPLETE */, 0); }
        u32 o = (g_ppi + 1) % 3;   /* the oldest: read two cycles later, so the GPU is long done (performance) */
        int ready = 1; if (!pold && g_ppend[o] && psync[o]) { GLenum st = glClientWaitSync_(psync[o], 0, 0); ready = st == 0x911A /* ALREADY_SIGNALED */ || st == 0x911C /* CONDITION_SATISFIED */; }
        if (g_ppend[o] && ready) { static f32 d[256]; glBindBuffer(0x88EB, g_ppbo[o]); glGetBufferSubData(0x88EB, 0, sizeof d, d); g_ppend[o] = 0;
            f32 mn = 1.0f; for (int k = 0; k < 256; k++) if (d[k] < mn) mn = d[k];
            f32 n = g_pnf_at[o][0], fa = g_pnf_at[o][1], dist = 1e9f;
            if (mn < 0.99999f && fa > n) { f32 z = mn * 2.0f - 1.0f; dist = 2.0f * fa * n / (fa + n - z * (fa - n)); }
            g_r->pad[80] = *(u32 *)&dist; __sync_synchronize(); g_r->pad[81]++; }
        glBindBuffer(0x88EB, 0); g_ppi = (g_ppi + 1) % 3;
        glBindFramebuffer(0x8D40, g_pfbo); glDisable(0x0C11); glDepthMask(1); glClearDepth(1.0); glClear(0x0100); g_pdrawn = 0;
        g_state_ok = 0; state_cache_reset(); } }
static void do_draw_idx(u32 mode, u32 n, u32 mn, u32 mx, f32 *inl, u32 *idx) {
    zcount_draw(mode, n); cap_draw('I', mode, n, mx - mn + 1);
    PROG *p; if (mode < 1 || mode > 10 || mx < mn || mx - mn >= 262144) { g_r->pad[0]++; return; }
    { PT0 int ok_ = vsh_setup(&p); PT1(12) if (!ok_) { g_r->pad[1]++; return; } }
    if (g_skip_draw) return;
    u32 nv = mx - mn + 1; if (g_cur_fb) g_cur_fb->gpu_frame = GetTickCount();
    PMS
    hud_uniform(1.0f, 0.0f);   /* Milestone 96: indexed draws are 3D: no HUD squeeze (the uniform may hold a 2D draw's) */
    if (razor_draw(mode, n, nv, mn, mx, inl)) return;
    {   /* Milestone 95: meshlog.txt -> mesh_log.txt (each distinct mesh: vertex address, indices, vertices, texture, draws, over 10 s);
           hidemesh.txt: vertex addresses (decimal, one per line) whose draws are skipped. Both read every second. */
        static u32 tl, on, hide[256], nh; u32 now = GetTickCount(); u32 vaddr = K(0x1720) & 0x03FFFFFF;
        if (now - tl > 1000) { tl = now; on = GetFileAttributesA("meshlog.txt") != 0xFFFFFFFF; nh = 0; HANDLE f = CreateFileA("hidemesh.txt", 0x80000000, 1, 0, 3, 0x80, 0);
            if (f != (HANDLE)-1) { static char s[4096]; DWORD n = 0; ReadFile(f, s, 4095, &n, 0); CloseHandle(f); u32 v = 0; int any = 0; for (DWORD i = 0; i <= n && nh < 256; i++) { char ch = i < n ? s[i] : 0x0A; if (ch >= 0x30 && ch <= 0x39) { v = v * 10 + (ch - 0x30); any = 1; } else { if (any) hide[nh++] = v; v = 0; any = 0; } } } }
        for (u32 k = 0; k < nh; k++) if (hide[k] == vaddr) return;
        if ((n == 954 && nv == 399) || (n == 28 && nv == 12)) {   /* Milestone 95: the MK-ASLT's meshes: log their vertex layout and position bounds once */
            static u32 logged[2]; int wi = n == 28; if (!logged[wi]) { logged[wi] = 1; char tx[1500]; u32 q = 0;
                #define PUTN(v) { u32 vv = (u32)(v); char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; tx[q++] = 0x20; }
                PUTN(n) PUTN(nv) PUTN(vaddr) tx[q++] = 0x7C;
                for (u32 i = 0; i < 16; i++) { u32 f = K(0x1760 + i * 4); if (!((f >> 4) & 0xF)) continue; PUTN(i) PUTN(f & 0xF) PUTN((f >> 4) & 0xF) PUTN((f >> 8) & 0xFF) PUTN(K(0x1720 + i * 4) & 0x03FFFFFF) tx[q++] = 0x7C; }
                u32 f0 = K(0x1760), st0 = (f0 >> 8) & 0xFF, ao = K(0x1720) & 0x03FFFFFF;
                if ((f0 & 0xF) == 2 && st0) { f32 lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f}; for (u32 v = mn; v <= mx; v++) { f32 *p = (f32 *)(g_mem + ao + v * st0); for (int k = 0; k < 3; k++) { if (p[k] < lo[k]) lo[k] = p[k]; if (p[k] > hi[k]) hi[k] = p[k]; } }
                    for (int k = 0; k < 3; k++) { PUTN((s32)(lo[k] * 1000) + 100000) PUTN((s32)(hi[k] * 1000) + 100000) } }
                tx[q++] = 0x0D; tx[q++] = 0x0A; HANDLE fh = CreateFileA("razor_mesh_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); }
                #undef PUTN
            } }
        static u32 ma[512], mi[512], mv[512], mt[512], mc[512], nm, t0, written;
        if (on && !written) { if (!t0) t0 = now; u32 k = 0; while (k < nm && ma[k] != vaddr) k++; if (k == nm && nm < 512) { TI t; ma[k] = vaddr; mi[k] = n; mv[k] = nv; mt[k] = ((K(0x1B0C) >> 30) & 1) && tex_info(0, &t) ? t.off : 0; mc[k] = 0; nm++; } if (k < nm) mc[k]++;
            if (now - t0 > 10000) { written = 1; HANDLE f = CreateFileA("mesh_log.txt", 0x40000000, 0, 0, 2, 0x80, 0);
                if (f != (HANDLE)-1) { for (u32 j = 0; j < nm; j++) { u32 vals[5] = {ma[j], mi[j], mv[j], mt[j], mc[j]}; char tx[80]; u32 q = 0;
                        for (int z = 0; z < 5; z++) { u32 vv = vals[z]; char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A; DWORD w; WriteFile(f, tx, q, &w, 0); } CloseHandle(f); } } } }
    {   /* hudlog.txt: small array draws (<= 8 vertices) whose raw positions lie near the screen centre -> hud_log.txt */
        static u32 on, tl, seen[64], ns; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; on = GetFileAttributesA("hudlog.txt") != 0xFFFFFFFF; }
        u32 f0 = K(0x1760), ty = f0 & 0xF, sz = (f0 >> 4) & 0xF, st = (f0 >> 8) & 0xFF, ao = K(0x1720) & 0x03FFFFFF;
        if (on && nv <= 8 && ns < 64 && ty == 2 && sz >= 2 && ao + (mx + 1) * st < 0x4000000) { f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
            for (u32 k = mn; k <= mx; k++) { f32 *q = (f32 *)(g_mem + ao + k * st); if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
            f32 cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
            if (x1 - x0 < 200 && y1 - y0 < 200 && cx > 200 && cx < 440 && cy > 100 && cy < 300) { TI t; u32 toff = ((K(0x1B0C) >> 30) & 1) && tex_info(0, &t) ? t.off : 0;
                u32 key = toff ^ ((u32)x0 << 20) ^ ((u32)y0 << 10) ^ (u32)(x1 - x0) * 7; u32 k = 0; while (k < ns && seen[k] != key) k++;
                if (k == ns) { seen[ns++] = key; u32 vals[11] = {2000 + mode, nv, (u32)x0, (u32)y0, (u32)x1, (u32)y1, toff, g_cur_fb ? g_cur_fb->w : 0, g_frame, ao, g_vstart}; char tx[220]; u32 q = 0;
                    for (int z = 0; z < 11; z++) { u32 vv = vals[z]; char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
                    HANDLE fh = CreateFileA("hud_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } } }
    PM(16)
    if (!g_v2b) { glBindVertexArray(g_vao2); g_v2b = 1; }
    /* attributes with arrays (Milestone 81): the raw Xbox bytes are uploaded and OpenGL reads the formats itself;
       ranges that overlap or lie close together (interleaved buffers) are uploaded once. CMP normals are converted. */
    u32 lo[16], hi[16], grp[16], ng = 0, glo[16], ghi[16], gpos[16], tot = 0, cmpbase = 0;
    for (u32 i = 0; i < 16; i++) {
        u32 f = K(0x1760 + i * 4), type = f & 0xF, size = (f >> 4) & 0xF, stride = (f >> 8) & 0xFF;
        grp[i] = 0xFFFFFFFF; if (!size || type == 6) continue;
        u32 eb = type == 2 ? size * 4 : (type == 1 || type == 5) ? size * 2 : size;
        lo[i] = (K(0x1720 + i * 4) & 0x03FFFFFF) + mn * stride; hi[i] = lo[i] + (nv - 1) * stride + eb;
        if (hi[i] > 0x4000000) continue;
        u32 gi = 0; for (; gi < ng; gi++) if (lo[i] < ghi[gi] + 65536 && hi[i] + 65536 > glo[gi]) { if (lo[i] < glo[gi]) glo[gi] = lo[i]; if (hi[i] > ghi[gi]) ghi[gi] = hi[i]; break; }
        if (gi == ng) { glo[ng] = lo[i]; ghi[ng] = hi[i]; ng++; }
        grp[i] = gi;
    }
    PM(22)
    GLuint gbuf[16]; { PT0 for (u32 gi = 0; gi < ng; gi++) gbuf[gi] = vbuf_get(glo[gi], ghi[gi]); PT1(13) }
    PMS
    /* CMP normals: unpacked into a GL buffer cached per source range (performance: re-unpacking every vertex of every draw cost
       ~160 ms a second with the whole map drawn); the source is hashed once per game frame like the vertex cache. oldcmp.txt = old way */
    GLuint cbuf[16]; u32 cpos = 0, ncmp = 0; u8 *st = (u8 *)g_stage;
    {   static int oldc = -1; if (oldc < 0) oldc = GetFileAttributesA("oldcmp.txt") != 0xFFFFFFFF;
        for (u32 i = 0; i < 16; i++) { u32 f = K(0x1760 + i * 4); if (!(((f >> 4) & 0xF) && (f & 0xF) == 6)) continue;
            u32 stride = (f >> 8) & 0xFF, src = (K(0x1720 + i * 4) & 0x03FFFFFF) + mn * stride, end = src + (nv - 1) * stride + 4;
            if (!oldc && stride && end <= 0x4000000) { cbuf[i] = cmp_get(i, src, end, stride, nv, mn); lo[i] = 0; ncmp++; continue; }
            if (cpos + nv * 16 > 16 * 262144 * 16) break; lo[i] = cpos; cbuf[i] = g_vbo2; for (u32 v = 0; v < nv; v++) fetch(i, mn + v, (f32 *)(st + cpos + v * 16)); cpos += nv * 16; ncmp++; } }
    if (cpos) { glBindBuffer(0x8892, g_vbo2); glBufferData(0x8892, cpos, st, 0x88E0); }
    PM(17)
    GLuint abuf = 0xFFFFFFFF; static u32 all, tla; { u32 now = GetTickCount(); if (now - tla > 1000) { tla = now; all = GetFileAttributesA("oldattribs.txt") != 0xFFFFFFFF; } }
    for (u32 i = 0; i < 16; i++) {
        u32 f = K(0x1760 + i * 4), type = f & 0xF, size = (f >> 4) & 0xF, stride = (f >> 8) & 0xFF;
        GLuint b = 0, gt = 0x1406; GLint sz = (GLint)size, nrm = 0, str = (GLint)stride; u32 off = 0; VA2 *c = &g_va2[i];
        if (size && type == 6) { b = cbuf[i]; sz = 4; str = 16; off = lo[i]; }
        else if (size && grp[i] != 0xFFFFFFFF) { b = gbuf[grp[i]]; off = lo[i] - glo[grp[i]];
            switch (type) {
            case 0: gt = 0x1401; nrm = 1; if (size == 4) sz = 0x80E1 /* GL_BGRA */; break;
            case 4: gt = 0x1401; nrm = 1; break;
            case 1: gt = 0x1402 /* SHORT */; nrm = 1; break;
            case 5: gt = 0x1402; break;
            case 2: break;
            default: b = 0; break; } }
        if (!b) { const u32 *x = inl ? (const u32 *)(inl + i * 4) : 0, *y = (const u32 *)c->c;
            if (g_va2s[i] == 2 && !all && x[0] == y[0] && x[1] == y[1] && x[2] == y[2] && x[3] == y[3]) continue;
            if (g_va2s[i] != 2 || all) glDisableVertexAttribArray(i);
            glVertexAttrib4fv(i, inl + i * 4); for (int k = 0; k < 4; k++) c->c[k] = inl[i * 4 + k]; g_va2s[i] = 2; continue; }
        if (g_va2s[i] == 1 && !all && c->buf == b && c->off == off && c->stride == str && c->size == sz && c->type == gt && c->norm == nrm) continue;
        if (abuf != b) { glBindBuffer(0x8892, b); abuf = b; }
        if (g_va2s[i] != 1 || all) glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, sz, gt, nrm, str, (void *)off); g_va2s[i] = 1; c->buf = b; c->off = off; c->stride = str; c->size = sz; c->type = gt; c->norm = nrm;
    }    PM(18) { PT0 for (u32 k = 0; k < n; k++) g_idxb[k] = idx[k] - mn;
    u32 ioff = 0;
    if (n * 4 <= SRING_SZ && sring_on()) { ioff = sring_put(&g_sr_idx, 0x8893, n * 4, g_idxb); if (g_v2ibo != g_sr_idx.buf) { g_v2ibo = g_sr_idx.buf; glBindBuffer(0x8893, g_v2ibo); } }
    else { g_v2ibo = 0; glBindBuffer(0x8893, g_ibo); glBufferData(0x8893, n * 4, g_idxb, 0x88E0); }
    glDrawElements(mode - 1, n, 0x1405 /* UNSIGNED_INT */, (void *)ioff); PT1(14) }
    { PT0 probe_attrs(lo, glo, grp, gbuf, inl); probe_draw(1, mode, n, 0); PT1(15) }   /* Milestone 102 */
    PMS g_r->draws++; PM(23)
}
static void hud_move(f32 *v, u32 n, u32 stride, u32 mode);
static u32 g_hud_corner;   /* set by hud_move: this draw is the radar or the health bar */
/* Milestone 96: u_hud for this 2D draw (the program is bound). Narrowed around the screen centre (menus: a line of text comes in several
   draws, and anchoring each to its own screen third tore words apart); the radar and health bar (moved into the left corners) keep the left edge. */
static void hud_squeeze(f32 *v, u32 n, u32 stride) {
    static u32 tl, off; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; off = GetFileAttributesA("nohudfix.txt") != 0xFFFFFFFF; }
    f32 k = 1.0f, anchor = 0;
    if (!off && g_hud_k < 0.999f && n && g_cur_fb && (g_cur_fb->w == 640 || (g_cur_fb->w == 320 && g_cur_fb->h == 240))) {
        f32 W = (f32)g_cur_fb->w, x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (u32 i = 0; i < n; i++) { f32 x = v[i * stride], y = v[i * stride + 1]; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
        if (!(x1 - x0 > W * 0.94f && y1 - y0 > W * 0.7f)) {   /* never a full-screen pass */
            k = g_hud_k; anchor = g_hud_corner ? 0 : W / 2; } }
    hud_uniform(k, anchor); }
/* ---- Milestone 103: clicking menu options ----
   Menu text is drawn a letter at a time (quads) with the 256x512 fonts; an option the cursor is not on is drawn in 30,110,150,
   the selected option in 215,236,251 (plus a fainter glow and echo, which are ignored), other text in other colours. Each frame
   the letters of these two colours are grouped into lines; at the flip, lines that touch vertically (an option on two lines)
   become one option, sorted top to bottom. A click on an option presses down / up one step at a time until the game shows that
   option selected, then A; a right click is B. The keys are private codes the loader adds to the controller (input.c). */
typedef struct { f32 x0, y0, x1, y1; int sel; } MOPT;
#define NMO 48
static MOPT g_mcur[NMO], g_mo[NMO]; static u32 g_mcurn, g_mon, g_mo_frame, g_mo_tick; static s32 g_scr[6];   /* the frame's place in the window: dx, dy (from the bottom), dw, dh, cw, ch */
static void menu_glyph(u32 mode, u32 n, f32 *v) {
    if (mode != 8 || n != 4 || !((K(0x1B0C) >> 30) & 1)) return; TI t; if (!tex_info(0, &t) || t.w != 256 || t.h != 512) return;
    f32 *c = v + 3 * 4; s32 r = (s32)(c[0] * 255), g = (s32)(c[1] * 255), b = (s32)(c[2] * 255), a = (s32)(c[3] * 255); if (a < 200) return;
    int cls = (r > 18 && r < 42 && g > 98 && g < 122 && b > 138 && b < 162) ? 1 : (r > 203 && g > 224 && b > 239) ? 2 : 0; if (!cls) return;
    f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < 4; k++) { f32 *q = v + k * 64; if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
    if (x0 >= 640 || x1 <= 0) return;   /* off the screen: the menus of the players on other PCs (2048 px to the right) are not this player's options */
    for (u32 i = 0; i < g_mcurn; i++) { MOPT *L = &g_mcur[i];
        if (!(y1 < L->y0 + 4 || y0 > L->y1 - 4) && x0 <= L->x1 + 14 && x1 >= L->x0 - 14) { if (x0 < L->x0) L->x0 = x0; if (x1 > L->x1) L->x1 = x1; if (y0 < L->y0) L->y0 = y0; if (y1 > L->y1) L->y1 = y1; if (cls == 2) L->sel = 1; return; } }
    if (g_mcurn < NMO) { MOPT *L = &g_mcur[g_mcurn++]; L->x0 = x0; L->y0 = y0; L->x1 = x1; L->y1 = y1; L->sel = cls == 2; } }
static void menu_flip(void) {   /* this frame's lines -> options (two touching lines = one option), top to bottom */
    MOPT o[NMO]; u32 n = 0;
    for (u32 i = 0; i < g_mcurn; i++) { MOPT L = g_mcur[i]; u32 j = 0;
        for (; j < n; j++) { MOPT *P = &o[j]; f32 gap = L.y0 > P->y1 ? L.y0 - P->y1 : P->y0 > L.y1 ? P->y0 - L.y1 : 0;
            if (gap <= 1 && L.x0 <= P->x1 && L.x1 >= P->x0) {   /* the two halves of a two-line option overlap (SQUAD / DEATHMATCH: -1 px); separate options in a list can be 3 px apart */ if (L.x0 < P->x0) P->x0 = L.x0; if (L.x1 > P->x1) P->x1 = L.x1; if (L.y0 < P->y0) P->y0 = L.y0; if (L.y1 > P->y1) P->y1 = L.y1; P->sel |= L.sel; break; } }
        if (j == n) o[n++] = L; }
    for (u32 i = 1; i < n; i++) { MOPT k = o[i]; s32 j = (s32)i - 1; while (j >= 0 && (o[j].y0 > k.y0 + 4 || (o[j].y0 > k.y0 - 4 && o[j].x0 > k.x0))) { o[j + 1] = o[j]; j--; } o[j + 1] = k; }
    for (u32 i = 0; i < n; i++) g_mo[i] = o[i]; g_mon = n; g_mo_frame++; if (n) g_mo_tick = GetTickCount(); g_mcurn = 0;
    {   /* the selection is "steady" once the same option (and the same number of options) shows selected two frames running:
           while the game animates a change, two options can look selected for a moment (the stepping bounced on that) */
        extern s32 g_sel_now; extern u32 g_sel_steady; static u32 lastn; s32 sel = -1, nsel = 0; for (u32 i = 0; i < n; i++) if (g_mo[i].sel) { sel = (s32)i; nsel++; }
        if (nsel != 1) sel = -1;
        if (sel == g_sel_now && n == lastn) g_sel_steady++; else g_sel_steady = 0; g_sel_now = sel; lastn = n; } }
s32 g_sel_now = -1; u32 g_sel_steady;
int gl_gameplay(void) { return g_r && g_r->pad[55] && (s32)(GetTickCount() - g_r->pad[55]) < 400; }
int gl_menu_up(void) { return g_mon > 0 && GetTickCount() - g_mo_tick < 400; }   /* options on the screen just now */
/* the mouse in the menus: hovering an option moves the game's selection there (one step at a time, each only once the menu
   shows the last one steadily); a left click presses A once the option under the arrow is the selected one; a right click is B */
static struct { s32 x, y, hover, have; int pend_a, pend_b, pressing, key; u32 ta, tp, tr, fr, steps; } g_mm;
static void menu_mouse_pos(s32 cx, s32 cy) {   /* window client coordinates (top-left origin) -> the 640x480 frame */
    s32 *s = g_scr; if (s[2] <= 0 || s[3] <= 0) return;
    f32 fx = (f32)(cx - s[0]) * 640.0f / s[2];   /* (2D text is narrowed about the centre by g_hud_k in a wide window: undo it) */
    g_mm.x = (s32)(320.0f + (fx - 320.0f) / (g_hud_k > 0.1f ? g_hud_k : 1.0f)); g_mm.y = (cy - (s[5] - s[1] - s[3])) * 480 / s[3]; g_mm.have = 1; }
void gl_menu_hover(s32 cx, s32 cy) { s32 ox = g_mm.x, oy = g_mm.y; menu_mouse_pos(cx, cy); if (g_mm.x != ox || g_mm.y != oy) { g_mm.hover = 1; g_mm.steps = 0; } }
void gl_menu_click(s32 cx, s32 cy, int btn) {
    menu_mouse_pos(cx, cy); if (btn == 2) g_mm.pend_b = 1; else { g_mm.pend_a = 1; g_mm.hover = 1; g_mm.steps = 0; g_mm.ta = GetTickCount(); } }
static s32 menu_under_mouse(void) {
    /* the option whose centre line is nearest the arrow (in its column: the text widened by 60 px; at most 40 px above or below
       its centre). The selected option is drawn larger, so its box grows when it becomes selected; boxes would hand the arrow back
       and forth near a border (the highlight jumped). Centres with a 6 px margin keep the current one until another is clearly nearer. */
    static s32 cur = -1; static u32 curn;
    if (!g_mm.have) return -1; s32 best = -1; f32 bd = 1e9f, dcur = 1e9f;
    if (curn != g_mon) { cur = -1; curn = g_mon; }
    for (u32 i = 0; i < g_mon; i++) { MOPT *o = &g_mo[i]; if (g_mm.x < o->x0 - 60 || g_mm.x > o->x1 + 60) continue;
        f32 c = (o->y0 + o->y1) * 0.5f, d = g_mm.y > c ? g_mm.y - c : c - g_mm.y; if (d > 40) continue;
        if ((s32)i == cur) dcur = d; if (d < bd) { bd = d; best = (s32)i; } }
    if (best < 0) { cur = -1; return -1; }
    if (cur >= 0 && dcur < 1e8f && bd > dcur - 6) return cur;   /* keep the current one unless another is clearly nearer */
    cur = best; return best; }
void gl_menu_keys(u8 *keys) {   /* called by bfview.exe's loop: sets the private keys 0x88 up, 0x89 down, 0x8A A, 0x8B B */
    /* pacing: the loader passes the open menu's busy flag (pad[57]: 0 none, 1 ready, 2 animating a move). A press is held until the
       menu turns busy (it took it) or 60 ms; the next one goes as soon as it is ready again. Where the selection is going is kept
       here (g_mm.exp), so a step does not wait for the highlight's fade to show; the screen corrects it whenever it is steady. */
    static s32 exp = -1; static u32 seen_busy;
    { int gl_ms_open(void), gl_gt_open(void); if (gl_gt_open()) { keys[0x88] = keys[0x89] = keys[0x8A] = keys[0x8B] = 0; g_mm.pend_a = g_mm.pend_b = g_mm.hover = 0; g_mm.pressing = 0; exp = -1; return; } if (gl_ms_open()) { keys[0x88] = keys[0x89] = keys[0x8A] = keys[0x8B] = 0; g_mm.pend_a = g_mm.pend_b = g_mm.hover = 0; g_mm.pressing = 0; exp = -1; return; } }   /* Dec 2: the sensitivity screen has its own mouse (gl_ms_mouse) */
    u32 now = GetTickCount(); keys[0x88] = keys[0x89] = keys[0x8A] = keys[0x8B] = 0; u32 st = g_r ? g_r->pad[57] : 0;
    if (g_mm.pressing) { if (st == 2) seen_busy = 1; if (now - g_mm.tp < 60 && !seen_busy) { keys[g_mm.key] = 1; return; } if (now - g_mm.tp < 30) { keys[g_mm.key] = 1; return; }
        g_mm.pressing = 0; g_mm.tr = now; g_mm.fr = g_mo_frame; return; }
    if (g_mm.tr && now - g_mm.tr < 400 && (st == 2 || now - g_mm.tr < 90)) return;   /* still animating the last move (the busy flag did not show on every menu: at least 90 ms) */
    if (g_mm.tr && (g_mm.key == 0x8A || g_mm.key == 0x8B) && now - g_mm.tr < 600) return;   /* after A / B: let the next screen come up */
    if (g_sel_now >= 0 && g_sel_steady >= 1 && (!g_mm.tr || now - g_mm.tr > 150)) exp = g_sel_now;   /* the screen, when it is settled */
    if (exp >= (s32)g_mon) exp = -1;
    int key = 0;
    if (g_mm.pend_b) { g_mm.pend_b = 0; key = 0x8B; }
    else {
        if (g_mm.pend_a && now - g_mm.ta > 2500) g_mm.pend_a = 0;
        s32 tgt = menu_under_mouse(), sel = exp >= 0 ? exp : g_sel_now;
        if (tgt < 0) { g_mm.pend_a = 0; g_mm.hover = 0; return; }   /* not on an option: nothing to follow */
        if (sel < 0) return;
        if (tgt != sel && g_mm.hover) { if (++g_mm.steps > g_mon + 3) { g_mm.hover = 0; g_mm.pend_a = 0; return; } key = tgt > sel ? 0x89 : 0x88; exp = sel + (tgt > sel ? 1 : -1); }   /* (a menu this misreads: give up) */
        else if (tgt == sel) { if (g_mm.pend_a && g_sel_now == sel && g_sel_steady >= 1) { g_mm.pend_a = 0; g_mm.hover = 0; key = 0x8A; } else if (!g_mm.pend_a) g_mm.hover = 0; }
        else return; }
    if (key) { g_mm.key = key; g_mm.pressing = 1; g_mm.tp = now; seen_busy = 0; keys[key] = 1; }
    {   /* menulog.txt: every decision -> menu_mouse_log.txt (time, options, under the arrow, selected on screen, steady, expected, busy, key) */
        static u32 on, tl, lastsig; if (now - tl > 1000) { tl = now; on = GetFileAttributesA("menulog.txt") != 0xFFFFFFFF; }
        s32 tgt = menu_under_mouse(); u32 sig = (u32)tgt * 7 + (u32)g_sel_now * 131 + (u32)exp * 1009 + st * 5 + key * 31 + g_mon * 7919;
        if (on && sig != lastsig) { lastsig = sig; s32 vals[10] = {(s32)(now % 100000), (s32)g_mon, tgt, g_sel_now, (s32)g_sel_steady, exp, (s32)st, key, g_mm.x, g_mm.y}; char tx[160]; u32 q = 0;
            for (int z = 0; z < 10; z++) { s32 vv = vals[z]; if (vv < 0) { tx[q++] = '-'; vv = -vv; } char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
            HANDLE fh = CreateFileA("menu_mouse_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } }
/* Dec 2: the pause menu has seven entries (kbmenu_patch.py) but its panel's pictures were made for five: header (192, 113), middle
   (192, 145)-(448, 285), footer (192, 285)-(472, 317). The middle is drawn 50 px taller and the footer 50 px lower. */
static void pause_panel(u32 mode, u32 n, f32 *v) {
    if (mode != 8 || n != 4) return;
    f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < 4; k++) { f32 *q = v + k * 64; if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
    #define NEAR_(a, b) ((a) > (b) - 1.6f && (a) < (b) + 1.6f)
    int mid = NEAR_(x0, 192) && NEAR_(x1, 448) && NEAR_(y0, 145) && NEAR_(y1, 285), foot = NEAR_(x0, 192) && NEAR_(x1, 472) && NEAR_(y0, 285) && NEAR_(y1, 317);
    #undef NEAR_
    if (mid || foot) for (u32 k = 0; k < 4; k++) if (foot || v[k * 64 + 1] > 200) v[k * 64 + 1] += 50; }
static void do_draw_imm(u32 mode, u32 n, f32 *v) {
    pause_panel(mode, n, v);
    menu_glyph(mode, n, v);
    if (n == 4 && g_r->pad[54]) {   /* Milestone 90: the reticle (a 64x64 quad centred at 320, 192) is scaled about its centre by pad[54] / 1000 (hip fire large, aiming small) */
        f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < 4; k++) { f32 *q = v + k * 64; if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
        f32 cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f, w = x1 - x0, h = y1 - y0;
        if (w > 16 && w < 160 && h > 16 && h < 160 && (w - h < 6 && h - w < 6) && cx > 312 && cx < 328 && cy > 182 && cy < 202) { f32 s = g_r->pad[54] / 1000.0f;   /* any square quad centred on the reticle: the game changes its size and texture (e.g. after a kill) */
            for (u32 k = 0; k < 4; k++) { f32 *q = v + k * 64; q[0] = cx + (q[0] - cx) * s; q[1] = cy + (q[1] - cy) * s; } } }
    {   /* hudlog.txt: small draws near the centre (attribute 0 = position before the vertex program) -> hud_log.txt */
        static u32 on, tl, seen[48], ns; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; on = GetFileAttributesA("hudlog.txt") != 0xFFFFFFFF; }
        if (on && n && ns < 48) { f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < n; k++) { f32 *q = v + k * 64; if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
            f32 cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
            if (x1 - x0 < 200 && y1 - y0 < 200 && cx > 120 && cx < 520 && cy > 60 && cy < 420) { TI t; u32 toff = ((K(0x1B0C) >> 30) & 1) && tex_info(0, &t) ? t.off : 0;
                u32 key = toff ^ ((u32)x0 << 20) ^ ((u32)y0 << 10) ^ (u32)(x1 - x0) * 7 ^ n * 131; u32 k = 0; while (k < ns && seen[k] != key) k++;
                if (k == ns) { seen[ns++] = key; u32 vals[10] = {1000 + mode, n, (u32)x0, (u32)y0, (u32)x1, (u32)y1, toff, g_cur_fb ? g_cur_fb->w : 0, g_frame, (u32)(v[2] * 1000)}; char tx[200]; u32 q = 0;
                    for (int z = 0; z < 10; z++) { u32 vv = vals[z]; char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
                    HANDLE fh = CreateFileA("hud_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } } }
    {   /* Milestone 95: radarlog.txt -> radar_log.txt: distinct draws in the radar's corner (x 40..200, y 280..450): mode, count, bbox,
           stage-0 texture (address, format, size, centre texel), shader stage modes, combiner registers, and every vertex attribute of
           vertex 0 that is not 0 0 0 1 (hex floats) */
        static u32 on, tl, seen[40], ns; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; on = GetFileAttributesA("radarlog.txt") != 0xFFFFFFFF; }
        if (on && n && ns < 40) { f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < n; k++) { f32 *q = v + k * 64; if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
            f32 cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
            if (x1 - x0 < 170 && y1 - y0 < 170 && cx > 40 && cx < 200 && cy > 280 && cy < 450) { TI t; int ht = ((K(0x1B0C) >> 30) & 1) && tex_info(0, &t);
                u32 key = (ht ? t.off * 3 + t.cf : 0) ^ n * 131 ^ mode * 7919 ^ hrange(0x260, 0x290) ^ hrange(0xA60, 0xAE0) * 7 ^ (u32)(x1 - x0) * 31; u32 k = 0; while (k < ns && seen[k] != key) k++;
                if (k == ns) { seen[ns++] = key; char tx[1400]; u32 q = 0;
                    #define HX(val_) { u32 vv_ = (val_); for (int s_ = 28; s_ >= 0; s_ -= 4) tx[q++] = "0123456789ABCDEF"[(vv_ >> s_) & 15]; tx[q++] = 0x20; }
                    HX(mode) HX(n) HX((u32)x0) HX((u32)y0) HX((u32)x1) HX((u32)y1) tx[q++] = 0x7C; tx[q++] = 0x20;
                    if (ht) { HX(t.off) HX(t.cf) HX(t.w) HX(t.h) HX(texel(&t, t.w / 2, t.h / 2)) } else { HX(0) }
                    tx[q++] = 0x7C; tx[q++] = 0x20; HX(K(0x1E70)) HX(K(0x1E60)) HX(K(0x288)) HX(K(0x28C)) HX(K(0x260)) HX(K(0xAC0)) HX(K(0xA60)) HX(K(0xA80)) HX(K(0x1E40)) HX(K(0xAA0))
                    tx[q++] = 0x7C;
                    for (u32 a = 0; a < 16; a++) { f32 *at = v + a * 4; if (at[0] == 0 && at[1] == 0 && at[2] == 0 && (at[3] == 1 || at[3] == 0)) continue; tx[q++] = 0x20; tx[q++] = 0x61; tx[q++] = (char)(0x30 + a / 10); tx[q++] = (char)(0x30 + a % 10); tx[q++] = 0x3A;
                        for (int c4 = 0; c4 < 4; c4++) { union { f32 f; u32 u; } cv; cv.f = at[c4]; HX(cv.u) } }
                    #undef HX
                    tx[q++] = 0x0D; tx[q++] = 0x0A;
                    HANDLE fh = CreateFileA("radar_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } } }
    {   /* probe (menutext.txt): draws with the 128x256 font sheet: bounding box, vertices, the diffuse colour (attribute 3) -> menu_text_log.txt, one frame every 2 s */
        static u32 on, tl, tlog, frame_tag; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; on = GetFileAttributesA("menutext.txt") != 0xFFFFFFFF; }
        TI t; if (on && n >= 4 && ((K(0x1B0C) >> 30) & 1) && tex_info(0, &t)) {
            if (now - tlog > 2000) { tlog = now; frame_tag = g_frame; }
            if (g_frame == frame_tag) { f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < n; k++) { f32 *q = v + k * 64; if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
                f32 *c = v + 3 * 4; u32 vals[13] = {g_frame, mode, n, (u32)x0, (u32)y0, (u32)x1, (u32)y1, (u32)(c[0] * 255), (u32)(c[1] * 255), (u32)(c[2] * 255), t.w, t.h, t.off}; char tx[240]; u32 q = 0;
                for (int z = 0; z < 13; z++) { u32 vv = vals[z]; char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; tx[q++] = 0x20; }
                { u32 vv = (u32)(c[3] * 255); char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; } tx[q++] = 0x0D; tx[q++] = 0x0A;
                HANDLE fh = CreateFileA("menu_text_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } }
    hud_move(v, n, 64, mode);
    zcount_draw(mode, n); cap_draw('M', mode, n, n);
    PROG *p; if (mode < 1 || mode > 10 || !vsh_setup(&p)) { g_r->pad[1]++; return; }
    if (g_skip_draw) return;
    hud_squeeze(v, n, 64);
    if (g_cur_fb) g_cur_fb->gpu_frame = GetTickCount();
    static GLuint vao_imm; static u32 imm_buf;   /* Dec 14: the ring with fixed attribute pointers; each draw starts on a 256-byte vertex (first = offset / 256) */
    if (n * 256 + 256 <= SRING_SZ && sring_on() && !olddraw()) { g_sr_imm.off = (g_sr_imm.off + 255) & ~255u; u32 o = sring_put(&g_sr_imm, 0x8892, n * 256, v);
        if (!vao_imm || imm_buf != g_sr_imm.buf) { if (!vao_imm) glGenVertexArrays(1, &vao_imm); imm_buf = g_sr_imm.buf; glBindVertexArray(vao_imm); glBindBuffer(0x8892, imm_buf);
            for (u32 i = 0; i < 16; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, 0x1406, 0, 256, (void *)(i * 16)); } }
        glBindVertexArray(vao_imm); glDrawArrays(mode - 1, o / 256, n); probe_draw(0, mode, n, v); glBindVertexArray(g_vao); g_r->draws++; return; }
    glBindVertexArray(g_vao2); va2_forget(); u32 voff = 0;
    if (n * 256 <= SRING_SZ && sring_on()) { voff = sring_put(&g_sr_imm, 0x8892, n * 256, v); glBindBuffer(0x8892, g_sr_imm.buf); }   /* streaming ring (Nov 23) */
    else { glBindBuffer(0x8892, g_vbo2); glBufferData(0x8892, n * 256, v, 0x88E0); }
    for (u32 i = 0; i < 16; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, 0x1406, 0, 256, (void *)(voff + i * 16)); }
    glDrawArrays(mode - 1, 0, n);
    probe_draw(0, mode, n, v);   /* Milestone 102 */
    glBindVertexArray(g_vao); g_r->draws++;
}
/* Milestone 96: HUD layout. Screen-space draws (both 2D paths) lying wholly inside the radar's area or the health bars' area move
   further into their corners. Only on the 640x480 screen surface. nohudmove.txt = the game's layout. stride: floats per vertex */
static void hud_move(f32 *v, u32 n, u32 stride, u32 mode) {
    g_hud_corner = 0;
    {   static u32 tl, off; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; off = GetFileAttributesA("nohudmove.txt") != 0xFFFFFFFF; }
        /* gameplay (the loader's camera code ran just now): menus have text in these areas. Signed: the stamp can be 1 ms ahead of
           this clock (it is tick | 1), and an unsigned difference then read as "long ago" for that frame (the HUD flickered back). */
        s32 age = (s32)(GetTickCount() - g_r->pad[55]);
        u32 play = g_r->pad[55] && age < 1500;
        if (!off && play && n && g_cur_fb && (g_cur_fb->w == 640 || (g_cur_fb->w == 320 && g_cur_fb->h == 240))) {   /* the screen, and the half-size glow buffer (the HUD's glowing parts are drawn there too) */
            #define HV(k, c) v[(k) * stride + (c)]
            f32 hs = g_cur_fb->w == 320 ? 2.0f : 1.0f;   /* positions on the glow buffer x 2 = screen positions */
            f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < n; k++) { f32 qx = HV(k, 0) * hs, qy = HV(k, 1) * hs; if (qx < x0) x0 = qx; if (qx > x1) x1 = qx; if (qy < y0) y0 = qy; if (qy > y1) y1 = qy; }
            f32 dx = 0, dy = 0;
            if (x0 >= 40 && x1 <= 205 && y0 >= 280 && y1 <= 452) { dx = -45; dy = 38; }        /* radar (x 55-185, y 300-430): into the bottom-left corner */
            else if (x0 >= 40 && x1 <= 310 && y0 >= 25 && y1 <= 99) { dx = -50; dy = -28; }    /* health / energy bars and their frame (x 63-275, y 38-80; the end cap's quad reaches past x 300): into the top-left corner */
            if (x1 - x0 > 600 && y1 - y0 > 450) dx = dy = 0;   /* never a full-screen pass */
            if ((dx != 0 || dy != 0) && n == 4 && ((K(0x1B0C) >> 30) & 1)) {   /* text stays (Dec 2): the SQUAD KILLED screen keeps the camera running, and its letters in the radar's area were moved ("DNA Se|quences"). The radar and the health bars hold no letters (256x512 fonts); a button icon (128x256 sheet) stays when letters are in that area too */
                static u32 tlet; TI ft; if (tex_info(0, &ft)) {
                    if (ft.w == 256 && ft.h == 512) { tlet = GetTickCount() | 1; dx = dy = 0; }
                    else if (ft.w == 128 && ft.h == 256 && tlet && (s32)(GetTickCount() - tlet) < 200) dx = dy = 0; } }
            g_hud_corner = dx != 0 || dy != 0;   /* radar / health: pinned to the left edge by hud_squeeze */
            if (dx != 0 || dy != 0) for (u32 k = 0; k < n; k++) { HV(k, 0) += dx / hs; HV(k, 1) += dy / hs; }
            (void)mode;
            #undef HV
        } } }

/* ---- commands ---- */
static void do_draw(u32 mode, u32 n, u32 *v) {
    cap_poll(); zcount_draw(mode, n); cap_draw('F', mode, n, n);
    dbg_poll(); if (!g_state_ok || g_state_prog != &g_fixedp) { if (!apply_state(&g_fixedp)) return; g_state_ok = 1; g_state_prog = &g_fixedp; } dbg_apply();
    if (g_state_q && g_curp != g_state_q) prog_use(g_state_q);
    if (g_skip_draw) return;
    if (g_cur_fb) g_cur_fb->gpu_frame = GetTickCount();
    if (mode < 1 || mode > 10) return;
    {   /* hudlog.txt (checked every second): small screen-space draws near the centre (the reticle): texture, bbox -> hud_log.txt */
        static u32 on, tl, seen[48], ns; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; on = GetFileAttributesA("hudlog.txt") != 0xFFFFFFFF; }
        if (on && n && ns < 48) { f32 x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f; for (u32 k = 0; k < n; k++) { f32 *q = v + k * VTX_WORDS; if (q[0] < x0) x0 = q[0]; if (q[0] > x1) x1 = q[0]; if (q[1] < y0) y0 = q[1]; if (q[1] > y1) y1 = q[1]; }
            f32 cx = (x0 + x1) * 0.5f, cy = (y0 + y1) * 0.5f;
            if (x1 - x0 < 200 && y1 - y0 < 200 && cx > 120 && cx < 520 && cy > 60 && cy < 420) { TI t; u32 toff = ((K(0x1B0C) >> 30) & 1) && tex_info(0, &t) ? t.off : 0;
                u32 key = toff ^ ((u32)x0 << 20) ^ ((u32)y0 << 10) ^ (u32)(x1 - x0) * 7 ^ n * 131; u32 k = 0; while (k < ns && seen[k] != key) k++;
                if (k == ns) { seen[ns++] = key; u32 vals[9] = {mode, n, (u32)x0, (u32)y0, (u32)x1, (u32)y1, toff, g_cur_fb ? g_cur_fb->w : 0, g_frame}; char tx[200]; u32 q = 0;
                    for (int z = 0; z < 9; z++) { u32 vv = vals[z]; char d[12]; int zz = 0; do d[zz++] = (char)(0x30 + vv % 10); while (vv /= 10); while (zz) tx[q++] = d[--zz]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
                    HANDLE fh = CreateFileA("hud_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } } }
    hud_move((f32 *)v, n, VTX_WORDS, mode);   /* Milestone 96: the HUD layout on this 2D path too */
    hud_squeeze((f32 *)v, n, VTX_WORDS);
    glBindBuffer(0x8892, g_vbo); glBufferData(0x8892, n * VTX_WORDS * 4, v, 0x88E0 /* STREAM_DRAW */);
    glDrawArrays(mode - 1, 0, n);   /* NV2A's primitive numbers are OpenGL's + 1 */
    g_r->draws++;
}
static void do_clear(u32 flags) {
    u32 W, H, zb; FB *f = surface(&W, &H, &zb); if (!f) return;
    f->drawn = 1; g_state_ok = 0; state_cache_reset();
    u32 gs = f->gs ? f->gs : 1; glBindFramebuffer(0x8D40, f->fbo); glViewport(0, 0, W * gs, H * gs);   /* Milestone 96: GPU size */
    u32 x0 = K(0x1D98) & 0xFFFF, x1 = K(0x1D98) >> 16, y0 = K(0x1D9C) & 0xFFFF, y1 = K(0x1D9C) >> 16;
    glEnable(0x0C11); glScissor(x0 * gs, y0 * gs, (x1 - x0 + 1) * gs, (y1 - y0 + 1) * gs);
    f32 c[4]; unpack4(K(0x1D90), c); glClearColor(c[0], c[1], c[2], c[3]);
    u32 zv = K(0x1D8C); glClearDepth(zb == 16 ? (zv & 0xFFFF) / 65535.0 : (zv >> 8) / 16777215.0); glClearStencil(zv & 0xFF);
    glColorMask((flags >> 4) & 1, (flags >> 5) & 1, (flags >> 6) & 1, (flags >> 7) & 1); glDepthMask(flags & 1); glStencilMask((flags & 2) ? 0xFF : 0);
    glClear(((flags & 0xF0) ? 0x4000 : 0) | ((flags & 1) ? 0x100 : 0) | ((flags & 2) ? 0x400 : 0));
    {   /* clearlog.txt: clears after 60 s (surface address, w, flags, colour, frame) -> clear_log.txt */
        static u32 on = 2, n, t0; if (on == 2) on = GetFileAttributesA("clearlog.txt") != 0xFFFFFFFF; if (on && !t0) t0 = GetTickCount();
        if (on && n < 200 && GetTickCount() - t0 > 60000) { n++; u32 vals[5] = {f->coff, f->w, flags, K(0x1D90), g_frame}; char tx[120]; u32 q = 0;
            for (int k = 0; k < 5; k++) { u32 v = vals[k]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) tx[q++] = d[--z]; tx[q++] = 0x20; } tx[q++] = 0x0D; tx[q++] = 0x0A;
            HANDLE fh = CreateFileA("clear_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } }
}
static void *g_dc; static void *g_wnd;
static u32 g_last_save;
/* F12 in the window (Milestone 87): the next presented picture is also saved as shotN.bmp */
volatile int g_shot_req, g_win_shot; static u32 g_shot_n;
static const char *g_save_name = "frame.bmp";
static void save_frame(FB *f) {
    static u32 px[640 * 480]; static u8 h[54];
    if (f->w > 640 || f->h > 480) return;
    if (f->gs > 1) {   /* Milestone 96: a scaled surface is scaled down to its Xbox size first (into a 640x480 helper) */
        static GLuint sfbo, stex; if (!sfbo) { glGenTextures(1, &stex); glBindTexture(0x0DE1, stex); glTexImage2D(0x0DE1, 0, 0x8058, 640, 480, 0, 0x80E1, 0x1401, 0);
            glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601); glGenFramebuffers(1, &sfbo); glBindFramebuffer(0x8D40, sfbo); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, stex, 0); }
        glBindFramebuffer(0x8CA8, f->fbo); glBindFramebuffer(0x8CA9, sfbo); glDisable(0x0C11);
        glBlitFramebuffer(0, 0, f->w * f->gs, f->h * f->gs, 0, 0, f->w, f->h, 0x4000, 0x2601);
        glBindFramebuffer(0x8CA8, sfbo); glReadPixels(0, 0, f->w, f->h, 0x80E1, 0x1401, px); g_hs_surf = 0; }
    else { glBindFramebuffer(0x8CA8 /* READ */, f->fbo); glReadPixels(0, 0, f->w, f->h, 0x80E1, 0x1401, px); }
    u32 n = f->w * f->h * 4;
    zero(h, 54); h[0] = 'B'; h[1] = 'M'; *(u32 *)(h + 2) = 54 + n; *(u32 *)(h + 10) = 54; *(u32 *)(h + 14) = 40;
    *(s32 *)(h + 18) = f->w; *(s32 *)(h + 22) = -(s32)f->h; *(u16 *)(h + 26) = 1; *(u16 *)(h + 28) = 32; *(u32 *)(h + 34) = n;
    HANDLE fh = CreateFileA(g_save_name, 0x40000000, 1, 0, 2, 0x80, 0); if (fh == (HANDLE)-1) return;
    DWORD w; WriteFile(fh, h, 54, &w, 0); WriteFile(fh, px, n, &w, 0); CloseHandle(fh);
}
/* a surface the CPU wrote (Bink movies): shown from Xbox memory (Milestone 80) */
static GLuint g_memtex, g_memfbo;
/* Milestone 96: the picture goes to the window through a shader pass: the 4:3 image is kept at its shape, centred with black bars
   (a widescreen window used to stretch it), and FXAA smooths the jagged edges (the game has no anti-aliasing at 640x480).
   stretch.txt = fill the window as before; noaa.txt = no FXAA (both read every second). */
static GLuint g_pprog, g_pvao; static GLint g_p_tex, g_p_rcp; static u32 g_present_movie;
/* ---- the performance panel (F3; perf.txt = shown from the start) ----
   Once a second: the viewer's own numbers (screen frames, frame times, draw calls, its busy time, the command backlog, sound
   gaps) and the loader's (RING pad[84..93], gpu.c perf_sample: game frames, CPU, network) are drawn as text with GDI into a
   small picture, which present_tex lays over the top-left corner. While shown, each second is also a line of perf_log.csv. */
IMP BOOL WINAPI GdiFlush(void);
typedef struct { u32 size; s32 w, h; u16 planes, bpp; u32 compr, img, xppm, yppm, used, important; } PF_BMIH;
volatile int g_perf_toggle; static int g_perf_on = -1; static GLuint g_pf_tex, g_pf_prog; static GLint g_pf_r, g_pf_t; static u32 g_pf_w, g_pf_h;
static long long g_pf_qf, g_pf_last, g_pf_t0; static u32 g_pf_n, g_pf_worst, g_pf_sum, g_pf_draws0, g_pf_busy0, g_pf_gap0, g_pf_seen;
static HANDLE g_pf_csv = (HANDLE)-1;
static char *pf_num(char *o, u32 v) { char d[12]; int i = 11; d[i] = 0; do { d[--i] = (char)('0' + v % 10); v /= 10; } while (v); for (; d[i]; i++) *o++ = d[i]; return o; }
static char *pf_dec1(char *o, u32 v) { o = pf_num(o, v / 10); *o++ = '.'; *o++ = (char)('0' + v % 10); return o; }   /* tenths */
static char *pf_str(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static void perf_render(const u32 *v) {   /* v: the numbers of this second (see perf_present) */
    enum { PW = 470, LH = 19, NL = 11 }; u32 PH = NL * LH + 10;
    static void *dc, *bm, *font; static u32 *bits;
    if (!dc) { dc = CreateCompatibleDC(0); PF_BMIH bi = {sizeof bi, PW, -(s32)PH, 1, 32, 0, 0, 0, 0, 0, 0}; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0);
        font = CreateFontA(-16, 0, 0, 0, 600, 0, 0, 0, 0, 0, 0, 4 /* ANTIALIASED_QUALITY */, 0x31, "Consolas"); SelectObject(dc, bm); SelectObject(dc, font); SetBkMode(dc, 1); }
    if (!bits) return;
    for (u32 i = 0; i < PW * PH; i++) bits[i] = 0;
    const u32 W = 0xEEEEEE, G = 0x60E070, Y = 0x40D8F0, R = 0x5050FF, GR = 0xA0A0A0;   /* GDI colours are 0x00BBGGRR */
    char t[96], *o; u32 y = 5, c;
#define LINE(col) { SetTextColor(dc, col); TextOutA(dc, 8, y, t, (int)(o - t)); y += LH; }
    o = pf_str(t, "PERFORMANCE   (F3 hides, log: perf_log.csv)"); LINE(GR)
    c = v[0] >= 55 ? G : v[0] >= 30 ? Y : R;
    o = pf_str(t, "Screen   "); o = pf_num(o, v[0]); o = pf_str(o, " fps   avg "); o = pf_dec1(o, v[1]); o = pf_str(o, " ms   worst "); o = pf_dec1(o, v[2]); o = pf_str(o, " ms"); LINE(c)
    c = !v[4] ? GR : v[4] >= 55 ? G : v[4] >= 30 ? Y : R;
    o = pf_str(t, "Game     "); o = pf_num(o, v[4]); o = pf_str(o, " frames/s   slowest "); o = pf_dec1(o, v[5]); o = pf_str(o, " ms"); LINE(c)
    o = pf_str(t, "Drawing  "); o = pf_num(o, v[3]); o = pf_str(o, " draw calls/frame   viewer busy "); o = pf_num(o, v[8]); o = pf_str(o, "%"); LINE(v[8] > 85 ? Y : W)
    o = pf_str(t, "Backlog  "); o = pf_num(o, v[9]); o = pf_str(o, " KB of drawing waiting"); LINE(v[9] > 4096 ? Y : W)
    c = v[7] > 900 ? R : v[7] > 700 ? Y : W;
    o = pf_str(t, "CPU      game "); o = pf_dec1(o, v[6]); o = pf_str(o, "%   whole PC "); o = pf_dec1(o, v[7]); o = pf_str(o, "%"); LINE(c)
    o = pf_str(t, "Sound    "); o = pf_num(o, v[10]); o = pf_str(o, v[10] ? " ms of gaps this second" : " ms of gaps (smooth)"); LINE(v[10] ? R : G)
    {   u32 st = v[11], pg = v[12];
        if (st == 0) { o = pf_str(t, "Online   off"); LINE(GR) }
        else if (st == 1) { o = pf_str(t, "Online   relay NOT connected"); LINE(R) }
        else if (st == 2) { o = pf_str(t, "Online   relay connected   ping "); o = pf_num(o, pg); o = pf_str(o, " ms"); LINE(pg > 200 ? R : pg > 100 ? Y : G) }
        else if (pg) { o = pf_str(t, "Online   DIRECT to the other PC   ping "); o = pf_num(o, pg); o = pf_str(o, " ms"); LINE(pg > 200 ? R : pg > 100 ? Y : G) }   /* (relay helper hole punch, punch.h) */
        else { o = pf_str(t, "Online   direct (host / join)"); LINE(W) } }
    o = pf_str(t, "Network  sent "); o = pf_num(o, v[13]); o = pf_str(o, "/s   received "); o = pf_num(o, v[14]); o = pf_str(o, "/s   lost "); o = pf_num(o, v[15]); o = pf_str(o, "/s"); LINE(v[15] ? Y : W)
    o = pf_str(t, v[16] ? "Game numbers live" : "Game numbers not arriving (loader busy?)"); LINE(v[16] ? GR : Y)
#undef LINE
    GdiFlush();
    if (!g_pf_tex) { glGenTextures(1, &g_pf_tex); glBindTexture(0x0DE1, g_pf_tex); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F); }
    glBindTexture(0x0DE1, g_pf_tex); glTexImage2D(0x0DE1, 0, 0x8058, PW, PH, 0, 0x80E1 /* BGRA */, 0x1401, bits); g_pf_w = PW; g_pf_h = PH;
}
static void perf_csv(const u32 *v) {
    if (g_pf_csv == (HANDLE)-1) { int fresh = GetFileAttributesA("perf_log.csv") == 0xFFFFFFFF;
        g_pf_csv = CreateFileA("perf_log.csv", 0x4 /* FILE_APPEND_DATA */, 1, 0, 4 /* OPEN_ALWAYS */, 0x80, 0); if (g_pf_csv == (HANDLE)-1) return;
        const char *h = fresh ? "seconds,screen_fps,avg_ms,worst_ms,game_fps,game_slowest_ms,draws_per_frame,game_cpu_pct,pc_cpu_pct,viewer_busy_pct,backlog_kb,sound_gap_ms,online,ping_ms,net_sent_s,net_received_s,net_lost_s\r\n" : "new session\r\n";
        DWORD wr; u32 n = 0; while (h[n]) n++; WriteFile(g_pf_csv, h, n, &wr, 0); }
    static const char *const ons[4] = {"off", "relay-down", "relay", "direct"};
    char t[200], *o = t; long long now; QueryPerformanceCounter(&now);
    o = pf_num(o, (u32)((now - g_pf_t0) / g_pf_qf)); *o++ = ',';
    o = pf_num(o, v[0]); *o++ = ','; o = pf_dec1(o, v[1]); *o++ = ','; o = pf_dec1(o, v[2]); *o++ = ',';
    o = pf_num(o, v[4]); *o++ = ','; o = pf_dec1(o, v[5]); *o++ = ','; o = pf_num(o, v[3]); *o++ = ',';
    o = pf_dec1(o, v[6]); *o++ = ','; o = pf_dec1(o, v[7]); *o++ = ','; o = pf_num(o, v[8]); *o++ = ','; o = pf_num(o, v[9]); *o++ = ',';
    o = pf_num(o, v[10]); *o++ = ','; o = pf_str(o, ons[v[11] & 3]); *o++ = ','; o = pf_num(o, v[12]); *o++ = ',';
    o = pf_num(o, v[13]); *o++ = ','; o = pf_num(o, v[14]); *o++ = ','; o = pf_num(o, v[15]); *o++ = '\r'; *o++ = '\n';
    DWORD wr; WriteFile(g_pf_csv, t, (DWORD)(o - t), &wr, 0); }
/* vsync (read every second, so it can be compared while playing): plain vsync by default - no tearing; a frame that misses a refresh
   waits for the next one. adaptivevsync.txt = adaptive vsync (-1: a late frame is shown at once, which tears; it kept busy scenes
   from halving to 30 fps before the speed fixes). novsyncpresent.txt = no vsync. A driver without adaptive vsync gets plain. */
static s32 (GLAPI *g_swapint)(s32); static int g_vmode = -9;
static void vsync_apply(int now) {
    static u32 tl; u32 t = GetTickCount(); if (!now && t - tl < 1000) return; tl = t; if (!g_swapint) return;
    int m = GetFileAttributesA("plainvsync.txt") != 0xFFFFFFFF ? 1 : GetFileAttributesA("adaptivevsync.txt") != 0xFFFFFFFF ? -1 : 0;   /* default 0: the compositor paces (bfview.c keeps the window composited) */
    if (m == g_vmode) return; g_vmode = m; if (!g_swapint(m) && m == -1) g_swapint(1); }
static void perf_present(void) {   /* after each SwapBuffers */
    vsync_apply(0);
    long long t; if (!g_pf_qf) QueryPerformanceFrequency(&g_pf_qf); QueryPerformanceCounter(&t); if (!g_pf_t0) g_pf_t0 = t;
    if (g_perf_on < 0) g_perf_on = GetFileAttributesA("perf.txt") != 0xFFFFFFFF;
    if (g_perf_toggle) { g_perf_toggle = 0; g_perf_on = !g_perf_on; g_pf_seen = 0; }
    if (g_pf_last) { u32 d = (u32)((t - g_pf_last) * 10000 / g_pf_qf); g_pf_sum += d; if (d > g_pf_worst) g_pf_worst = d; g_pf_n++; }   /* 0.1 ms */
    g_pf_last = t;
    static long long ts; if (!ts) { ts = t; g_pf_draws0 = g_r->draws; g_pf_busy0 = g_r->pad[2]; g_pf_gap0 = g_r->pad[10]; }
    u32 ms = (u32)((t - ts) * 1000 / g_pf_qf); if (ms < 1000) return;
    ts = t;
    u32 v[17]; u32 n = g_pf_n ? g_pf_n : 1;
    v[0] = (g_pf_n * 1000 + ms / 2) / ms; v[1] = g_pf_sum / n; v[2] = g_pf_worst;   /* tenths of a ms */
    v[3] = (g_r->draws - g_pf_draws0) / n;
    u32 *p = g_r->pad; static u32 lastupd, stale;
    if (p[92] != lastupd) { lastupd = p[92]; stale = 0; } else stale++;
    v[4] = p[84]; v[5] = p[85]; v[6] = p[86]; v[7] = p[87];
    v[8] = (p[2] - g_pf_busy0) * 100 / ms; if (v[8] > 100) v[8] = 100;
    v[9] = ((g_r->wpos - g_r->rpos) & (RING_WORDS - 1)) * 4 / 1024;
    v[10] = (p[10] - g_pf_gap0) / 48;   /* silent frames at 48 kHz -> ms */
    v[11] = p[90]; v[12] = p[91]; v[13] = p[88]; v[14] = p[89]; v[15] = p[93]; v[16] = stale < 3;
    g_pf_n = 0; g_pf_sum = 0; g_pf_worst = 0; g_pf_draws0 = g_r->draws; g_pf_busy0 = p[2]; g_pf_gap0 = p[10];
    if (g_perf_on) { perf_render(v); if (g_pf_seen++ > 0) perf_csv(v); }   /* (the first second after showing it is partial: not logged) */
}
static void perf_draw(s32 cw, s32 ch) {   /* the panel in the top-left corner (inside present_tex, default framebuffer bound) */
    if (g_perf_on <= 0 || !g_pf_tex) return;
    if (!g_pf_prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\nvoid main() { vec3 c = texture(t, uv).rgb; o = vec4(c, max(0.62, max(c.r, max(c.g, c.b)))); }\n");
        if (!vs || !fs) { g_pf_prog = 0xFFFFFFFF; return; }
        g_pf_prog = glCreateProgram(); glAttachShader(g_pf_prog, vs); glAttachShader(g_pf_prog, fs); glBindFragDataLocation(g_pf_prog, 0, "o"); glLinkProgram(g_pf_prog);
        g_pf_r = glGetUniformLocation(g_pf_prog, "r"); g_pf_t = glGetUniformLocation(g_pf_prog, "t"); }
    if (g_pf_prog == 0xFFFFFFFF) return;
    f32 k = ch >= 1400 ? 2.0f : 1.0f, x0 = 12, y1 = ch - 12.0f, y0 = y1 - g_pf_h * k, x1 = x0 + g_pf_w * k;
    glViewport(0, 0, cw, ch); glUseProgram(g_pf_prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303);
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, g_pf_tex); glUniform1i(g_pf_t, 0);
    glUniform4f(g_pf_r, x0 / cw * 2.0f - 1.0f, y0 / ch * 2.0f - 1.0f, x1 / cw * 2.0f - 1.0f, y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }

/* ---- the sliders of the pause menu's MOUSE SENSITIVITY screen (Dec 2) ----
   The panel and its labels are the game's (tools\kbmenu_patch.py); the values and the keys are input.c's (ms_screen, the RING slots are
   described there). Here: three sliders painted into a picture at the window's own resolution (again only when something changed) and
   laid over the panel, and the mouse. Positions are in the 640x480 frame: panel (85, 60), rows 55 apart, the track from MS_X0 to MS_X1. */
#define MS_BX 95.0f
#define MS_BY 122.0f
#define MS_BW 450.0f
#define MS_BH 200.0f
#define MS_X0 225.0f
#define MS_X1 480.0f
#define MS_ROW(i) (142.0f + 26.0f * (i) + ((i) > 2 ? 30.0f : 0.0f))   /* Dec 15: 0..2 the mouse, 3..5 the controller */    /* the middle of row i */
int gl_paused(void) { u32 t = g_r ? g_r->pad[126] : 0; s32 age = (s32)(GetTickCount() - t); return t && age < 300; }   /* the pause menu is up (input.c ms_screen) */
int gl_ms_open(void) { u32 t = g_r ? g_r->pad[121] : 0; s32 age = (s32)(GetTickCount() - t); return t && age < 300; }
static void ms_send(u32 row, u32 val) { static u32 n; if (!n) n = g_r->pad[120] >> 16; n = (n + 1) & 0xFFFF; g_r->pad[120] = n << 16 | row << 8 | val; }
int gl_ms_mouse(u32 m, u32 wp, s32 cx, s32 cy) {   /* a mouse message while the screen is open: 1 = used */
    static int drag = -1; if (!gl_ms_open()) { drag = -1; return 0; }
    if (m != 0x0200 && m != 0x0201 && m != 0x0202 && m != 0x0204) return 0;
    if (g_scr[2] <= 0 || g_scr[3] <= 0) return 1; f32 x = (cx - g_scr[0]) * 640.0f / g_scr[2], y = (cy - (g_scr[5] - g_scr[1] - g_scr[3])) * 480.0f / g_scr[3]; int row = -1;
    for (int i = 0; i < 6; i++) if (x >= MS_BX && x <= MS_BX + MS_BW && y >= MS_ROW(i) - 13 && y < MS_ROW(i) + 13) row = i;
    if (m == 0x0202 || (m == 0x0200 && !(wp & 1))) drag = -1;
    if (m == 0x0204) { ms_send(255, 0); return 1; }                                           /* right click: back */
    if (m == 0x0201) { if (x >= 85 && x <= 225 && y >= 386 && y <= 418) { ms_send(255, 0); return 1; }   /* the Accept hint */
        if (row >= 0) { drag = x >= MS_X0 - 14 ? row : -1; if (drag < 0) ms_send((u32)row, 0); } }
    if (drag >= 0 && m != 0x0202) { f32 v = 1.0f + (x - MS_X0) * 99.0f / (MS_X1 - MS_X0) + 0.5f; if (v < 1) v = 1; if (v > 100) v = 100; ms_send((u32)drag, (u32)v); }
    else if (m == 0x0200 && row >= 0 && row != (int)g_r->pad[122]) ms_send((u32)row, 0);      /* the arrow on a row chooses it */
    return 1; }
static f32 ms_sqrt(f32 v) { __asm__ volatile("sqrtss %0, %0" : "+x"(v)); return v; }
static void ms_blend(f32 *d, f32 r, f32 g, f32 b, f32 a) {   /* straight-alpha "over" on one pixel (0..1) */
    if (a <= 0) return; if (a > 1) a = 1; f32 oa = a + d[3] * (1 - a); f32 k = d[3] * (1 - a); d[0] = (r * a + d[0] * k) / oa; d[1] = (g * a + d[1] * k) / oa; d[2] = (b * a + d[2] * k) / oa; d[3] = oa; }
/* ---- the zoom hint (Dec 6, user): "Press <key> to zoom" when Flint gets a scoped gun (input.c zoom_hint: RING pad[112] = start tick | 1,
   pad[113] = the key's virtual-key code). Shown 3.5 s at the lower middle, faded in and out; drawn with GDI at the window's resolution. */
IMP u32 WINAPI MapVirtualKeyA(u32, u32); IMP int WINAPI GetKeyNameTextA(s32, char *, int);
static void hint_draw(s32 cw, s32 ch) {
    u32 t0 = g_r->pad[112]; if (!t0) return; u32 now = GetTickCount(); s32 age = (s32)(now - t0); if (age < 0 || age >= 3500) return;
    static GLuint prog, tex; static GLint u_r, u_t, u_a; static u32 built_t; static s32 built_h, TW, TH; static void *dc, *bm, *font; static u32 *bits;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; uniform float a; in vec2 uv; out vec4 o;\nvoid main() { vec4 c = texture(t, uv); o = vec4(c.rgb, c.a * a); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog);
        u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); u_a = glGetUniformLocation(prog, "a"); }
    if (prog == 0xFFFFFFFF) return;
    if (built_t != t0 || built_h != ch) { built_t = t0; built_h = ch;
        char nm[40] = {0}; u32 vk = g_r->pad[113] & 0xFF;
        const char *mn = vk == 1 ? "LEFT MOUSE" : vk == 2 ? "RIGHT MOUSE" : vk == 4 ? "MIDDLE MOUSE" : vk == 5 ? "MOUSE 4" : vk == 6 ? "MOUSE 5" : 0;
        if (mn) { int i = 0; while (mn[i] && i < 39) { nm[i] = mn[i]; i++; } }
        else { u32 sc = MapVirtualKeyA(vk, 0); s32 ext = (vk >= 0x21 && vk <= 0x28) || vk == 0x2D || vk == 0x2E ? 1 << 24 : 0;
            if (!sc || GetKeyNameTextA((s32)(sc << 16) | ext, nm, 39) <= 0) { nm[0] = 'K'; nm[1] = 'E'; nm[2] = 'Y'; nm[3] = ' '; u32 v = vk, n = 4; char d[4]; int k = 0; do { d[k++] = (char)('0' + v % 10); v /= 10; } while (v && k < 3); while (k) nm[n++] = d[--k]; nm[n] = 0; } }
        for (int i = 0; nm[i]; i++) if (nm[i] >= 'a' && nm[i] <= 'z') nm[i] -= 32;
        char txt[80]; int L = 0; const char *p1 = "Press ", *p2 = " to zoom"; for (int i = 0; p1[i]; i++) txt[L++] = p1[i]; for (int i = 0; nm[i] && L < 60; i++) txt[L++] = nm[i]; for (int i = 0; p2[i]; i++) txt[L++] = p2[i]; txt[L] = 0;
        s32 fh = ch / 24; if (fh < 14) fh = 14;
        if (!dc) dc = CreateCompatibleDC(0); if (font) DeleteObject(font); font = CreateFontA(-fh, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4 /* ANTIALIASED */, 0, "Arial"); SelectObject(dc, font);
        s32 sz[2] = {0, 0}; GetTextExtentPoint32A(dc, txt, L, sz); TW = sz[0] + fh * 2; TH = sz[1] + fh;
        if (bm) DeleteObject(bm); PF_BMIH bi = {sizeof bi, TW, -TH, 1, 32, 0, 0, 0, 0, 0, 0}; bits = 0; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0); if (!bm || !bits) return;
        SelectObject(dc, bm); for (s32 i = 0; i < TW * TH; i++) bits[i] = 0; SetBkMode(dc, 1); SetTextColor(dc, 0x00FFFFFF); TextOutA(dc, fh, fh / 2, txt, L);
        for (s32 i = 0; i < TW * TH; i++) { u32 c = bits[i] & 0xFF; u32 v = 24 + (255 - 24) * c / 255, al = 150 + (255 - 150) * c / 255; bits[i] = al << 24 | v << 16 | v << 8 | v; }   /* white on a dark box */
        if (!tex) { glGenTextures(1, &tex); glBindTexture(0x0DE1, tex); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F); }
        glBindTexture(0x0DE1, tex); glTexImage2D(0x0DE1, 0, 0x8058, TW, TH, 0, 0x80E1 /* BGRA */, 0x1401, bits); }
    if (!tex || TW <= 0) return;
    f32 a = age < 200 ? age / 200.0f : age > 3000 ? (3500 - age) / 500.0f : 1.0f;
    f32 x0 = (cw - TW) * 0.5f, x1 = x0 + TW, yc = TH * 0.5f + ch * 0.04f, y0 = yc - TH * 0.5f, y1 = y0 + TH;
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303);
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex); glUniform1i(u_t, 0); glUniform1f(u_a, a);
    glUniform4f(u_r, x0 / cw * 2.0f - 1.0f, y0 / ch * 2.0f - 1.0f, x1 / cw * 2.0f - 1.0f, y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }
/* ---- name tags (Dec 14, user: "add friendly gamer tags over their heads"): the other players' gamer tags over their heads online (input.c / netsync.h tags_send:
   RING ui[160..]). Green with a dark outline, a little smaller and fainter far away; grey for a dead one. One picture per tag, remade when its name or the window changes. */
static void tags_draw(s32 cw, s32 ch) {
    u32 t0 = g_r->ui[160]; if (!t0 || (s32)(GetTickCount() - t0) > 250 || g_scr[2] <= 0 || g_scr[3] <= 0) return; u32 n = g_r->ui[161]; if (n > 7) n = 7; if (!n) return;
    static GLuint prog, tex[7]; static GLint u_r, u_t, u_a; static u32 sig[7]; static s32 TW[7], TH[7]; static void *dc, *font; static s32 fh_was;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; uniform float a; in vec2 uv; out vec4 o;\nvoid main() { vec4 c = texture(t, uv); o = vec4(c.rgb, c.a * a); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog);
        u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); u_a = glGetUniformLocation(prog, "a"); }
    if (prog == 0xFFFFFFFF) return;
    s32 fh = g_scr[3] / 34; if (fh < 13) fh = 13;
    if (!dc) dc = CreateCompatibleDC(0); if (fh != fh_was) { fh_was = fh; if (font) DeleteObject(font); font = CreateFontA(-fh, 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4 /* ANTIALIASED */, 0, "Arial"); for (int i = 0; i < 7; i++) sig[i] = 0; }
    f32 sx = g_scr[2] / 640.0f, sy = g_scr[3] / 480.0f;
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); glActiveTexture(0x84C0); glUniform1i(u_t, 0);
    for (u32 i = 0; i < n; i++) { u32 *w = g_r->ui + 164 + i * 8; char txt[17]; int L = 0; for (int k = 0; k < 16; k++) { char c = (char)(w[4 + k / 4] >> (k % 4 * 8)); if (!c) break; txt[L++] = c; } txt[L] = 0; if (!L) continue;
        u32 dead = w[2] & 1, s = 2166136261u; for (int k = 0; k < L; k++) s = (s ^ (u8)txt[k]) * 16777619u; s ^= dead * 7919u + 1;
        if (s != sig[i]) { sig[i] = s; SelectObject(dc, font); s32 sz[2] = {0, 0}; GetTextExtentPoint32A(dc, txt, L, sz); s32 o = fh / 8 + 1, W = sz[0] + o * 2 + 4, H = sz[1] + o * 2 + 2; u32 *bits = 0;
            PF_BMIH bi = {sizeof bi, W, -H, 1, 32, 0, 0, 0, 0, 0, 0}; void *bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0); if (!bm || !bits) { sig[i] = 0; continue; }
            void *ob = SelectObject(dc, bm); for (s32 k = 0; k < W * H; k++) bits[k] = 0; SetBkMode(dc, 1); SetTextColor(dc, 0x00FFFFFF); TextOutA(dc, o + 2, o + 1, txt, L);
            static u8 cov[4096 * 4]; if (W * H > (s32)sizeof cov) { SelectObject(dc, ob); DeleteObject(bm); continue; } for (s32 k = 0; k < W * H; k++) cov[k] = (u8)(bits[k] & 0xFF);
            u32 fr = dead ? 170 : 120, fg = dead ? 170 : 255, fb = dead ? 170 : 140;   /* friendly green */
            for (s32 y = 0; y < H; y++) for (s32 x = 0; x < W; x++) { u32 f = cov[y * W + x], e = 0; for (s32 dy = -o; dy <= o; dy++) for (s32 dx = -o; dx <= o; dx++) { s32 X = x + dx, Y = y + dy; if (X >= 0 && Y >= 0 && X < W && Y < H && cov[Y * W + X] > e) e = cov[Y * W + X]; }
                u32 al = f > e ? f : e; al = al * 230 / 255; if (f > al) al = f; bits[y * W + x] = al << 24 | (fr * f / 255) << 16 | (fg * f / 255) << 8 | (fb * f / 255); }
            if (!tex[i]) { glGenTextures(1, &tex[i]); glBindTexture(0x0DE1, tex[i]); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F); }
            glBindTexture(0x0DE1, tex[i]); glTexImage2D(0x0DE1, 0, 0x8058, W, H, 0, 0x80E1 /* BGRA */, 0x1401, bits); TW[i] = W; TH[i] = H; SelectObject(dc, ob); DeleteObject(bm); }
        if (!tex[i] || TW[i] <= 0) continue;
        s32 gx = (s32)(w[0] >> 16) - 40, gy = (s32)(w[0] & 0xFFFF) - 20; f32 d = w[1] / 100.0f, k = d < 8 ? 1.0f : 8.0f / d; if (k < 0.6f) k = 0.6f; f32 a = d < 60 ? 1.0f : d > 120 ? 0.35f : 1.0f - (d - 60) / 60 * 0.65f;
        f32 x = g_scr[0] + gx * sx, yb = g_scr[1] + g_scr[3] - gy * sy, ww = TW[i] * k, hh = TH[i] * k, x0 = x - ww * 0.5f, y0 = yb, x1 = x0 + ww, y1 = y0 + hh;
        glBindTexture(0x0DE1, tex[i]); glUniform1f(u_a, a); glUniform4f(u_r, x0 / cw * 2.0f - 1.0f, y0 / ch * 2.0f - 1.0f, x1 / cw * 2.0f - 1.0f, y1 / ch * 2.0f - 1.0f);
        glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); }
    glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }
static void ms_draw(s32 cw, s32 ch) {   /* (inside present_tex, default framebuffer bound) */
    static GLuint prog, tex; static GLint u_r, u_t; static u32 sig; static s32 W, H; static u32 *bits; static u8 *px; static void *dc, *bm, *font;
    if (!gl_ms_open() || g_scr[2] <= 0 || g_scr[3] <= 0) return;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\nvoid main() { o = texture(t, uv); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog); u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); }
    if (prog == 0xFFFFFFFF) return;
    f32 sy = g_scr[3] / 480.0f, sx = g_scr[2] / 640.0f, u = sx / sy;   /* the menus fill the window's width; u keeps the knobs round */
    f32 X0 = g_scr[0] + MS_BX * sx, Y1 = g_scr[1] + g_scr[3] - MS_BY * sy;   /* the picture's left edge and its top (from the window's bottom) */
    s32 w = (s32)(MS_BW * sx + 0.5f), h = (s32)(MS_BH * sy + 0.5f); if (w < 60 || h < 20 || w > 4000 || h > 2000) return;
    if (w != W || h != H) {   /* the window changed: new pictures */
        if (dc) DeleteDC(dc); if (font) DeleteObject(font); if (bm) DeleteObject(bm);
        W = w; H = h; sig = 0; bits = 0; dc = CreateCompatibleDC(0); PF_BMIH bi = {sizeof bi, w, -h, 1, 32, 0, 0, 0, 0, 0, 0}; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0);
        font = CreateFontA(-(s32)(16 * sy), 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4 /* ANTIALIASED_QUALITY */, 0, "Arial"); if (bm) SelectObject(dc, bm); SelectObject(dc, font); SetBkMode(dc, 1); SetTextColor(dc, 0xFFFFFF);
        if (px) VirtualFree(px, 0, 0x8000); px = VirtualAlloc(0, (u32)w * (u32)h * 4, 0x3000, 4); }
    if (!bits || !px) return;
    u32 cur = g_r->pad[122], val[6]; u32 s = cur + 1; for (int i = 0; i < 6; i++) { val[i] = i < 3 ? g_r->pad[123 + i] : g_r->ui[225 + i]; s = s * 2003 + val[i]; }
    if (!tex) { glGenTextures(1, &tex); sig = 0; }
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex);
    if (s != sig) { sig = s;
        for (s32 i = 0; i < W * H; i++) bits[i] = 0;
        for (u32 i = 0; i < 6; i++) { char t[12], *o = pf_num(t, val[i]); TextOutA(dc, (s32)((MS_X1 + 18 - MS_BX) * sx), (s32)((MS_ROW(i) - MS_BY - 9) * sy), t, (int)(o - t)); }
        GdiFlush();
        for (s32 y = 0; y < H; y++) for (s32 x = 0; x < W; x++) {
            f32 fx = MS_BX + (x + 0.5f) / sx, fy = MS_BY + (y + 0.5f) / sy; s32 i = 0; for (int j = 1; j < 6; j++) if (fy > MS_ROW(j) - 13) i = j;
            f32 dy = fy - MS_ROW(i), p[4] = {0, 0, 0, 0}; int on = (u32)i == cur;
            if (on && dy > -12 && dy < 12) ms_blend(p, 0.35f, 0.65f, 0.95f, 0.16f);                        /* the chosen row */
            f32 v = val[i] > 100 ? 100 : val[i] < 1 ? 1 : (f32)val[i], kx = MS_X0 + (v - 1) * (MS_X1 - MS_X0) / 99.0f;
            f32 nx = fx < MS_X0 ? MS_X0 : fx > MS_X1 ? MS_X1 : fx, d = ms_sqrt((fx - nx) * (fx - nx) * u * u + dy * dy);   /* distance to the track's line */
            ms_blend(p, 0.45f, 0.68f, 0.85f, (5.0f - d) * sy + 0.5f);                                      /* the track: outline, dark inside, filled up to the knob */
            f32 in = (4.0f - d) * sy + 0.5f; ms_blend(p, 0.02f, 0.08f, 0.13f, in);
            if (fx < kx) { f32 sh = 1.0f - (dy + 5.0f) * 0.045f; if (on) ms_blend(p, 0.42f * sh, 0.76f * sh, 1.0f * sh, in); else ms_blend(p, 0.12f * sh, 0.43f * sh, 0.59f * sh, in); }
            f32 kd = ms_sqrt((fx - kx) * (fx - kx) * u * u + dy * dy), ks = 0.95f - (dy + 10) * 0.018f;             /* the knob */
            ms_blend(p, 0, 0, 0, ((10.0f - kd) * sy + 0.5f) * 0.6f); ms_blend(p, ks * (on ? 0.95f : 0.6f), ks * (on ? 0.99f : 0.75f), ks * (on ? 1.05f : 0.85f), (8.5f - kd) * sy + 0.5f);
            { u32 c = bits[y * W + x] >> 8 & 255; if (c) ms_blend(p, on ? 0.84f : 0.6f, on ? 0.93f : 0.82f, 0.98f, c / 255.0f); }
            u8 *q = px + (y * W + x) * 4; for (int k = 0; k < 4; k++) { f32 z = p[k] > 1 ? 1 : p[k] < 0 ? 0 : p[k]; q[k] = (u8)(z * 255.0f + 0.5f); } }
        glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        glTexImage2D(0x0DE1, 0, 0x8058, W, H, 0, 0x1908, 0x1401, px); }
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); glUniform1i(u_t, 0);
    X0 = (f32)(s32)X0; Y1 = (f32)(s32)Y1;   /* on whole pixels: sharp */
    glUniform4f(u_r, X0 / cw * 2.0f - 1.0f, (Y1 - H) / ch * 2.0f - 1.0f, (X0 + W) / cw * 2.0f - 1.0f, Y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }

/* Dec 6: the GAMER TAG screen's name box (input.c gt_screen: ui[0] = tick | 1 while open, ui[1] = length, ui[2..5] = the
   characters). Frame position: the panel at (85, 60), the box at (115, 205), 410 x 46, under the first line of text. */
int gl_gt_open(void) { u32 t = g_r ? g_r->ui[0] : 0; s32 age = (s32)(GetTickCount() - t); return t && age < 300; }
#define GT_BX 115.0f
#define GT_BY 205.0f
#define GT_BW 410.0f
#define GT_BH 46.0f
static void gt_draw(s32 cw, s32 ch) {
    static GLuint prog, tex; static GLint u_r, u_t; static u32 sig; static s32 W, H; static u32 *bits; static u8 *px; static void *dc, *bm, *font;
    if (!gl_gt_open() || g_scr[2] <= 0 || g_scr[3] <= 0) return;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\nvoid main() { o = texture(t, uv); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog); u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); }
    if (prog == 0xFFFFFFFF) return;
    f32 sy = g_scr[3] / 480.0f, sx = g_scr[2] / 640.0f;
    f32 X0 = g_scr[0] + GT_BX * sx, Y1 = g_scr[1] + g_scr[3] - GT_BY * sy;
    s32 w = (s32)(GT_BW * sx + 0.5f), h = (s32)(GT_BH * sy + 0.5f); if (w < 60 || h < 12 || w > 4000 || h > 2000) return;
    if (w != W || h != H) {
        if (dc) DeleteDC(dc); if (font) DeleteObject(font); if (bm) DeleteObject(bm);
        W = w; H = h; sig = 0; bits = 0; dc = CreateCompatibleDC(0); PF_BMIH bi = {sizeof bi, w, -h, 1, 32, 0, 0, 0, 0, 0, 0}; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0);
        font = CreateFontA(-(s32)(26 * sy), 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4 /* ANTIALIASED_QUALITY */, 0, "Arial"); if (bm) SelectObject(dc, bm); SelectObject(dc, font); SetBkMode(dc, 1); SetTextColor(dc, 0xFFFFFF);
        if (px) VirtualFree(px, 0, 0x8000); px = VirtualAlloc(0, (u32)w * (u32)h * 4, 0x3000, 4); }
    if (!bits || !px) return;
    char t[20]; u32 n = g_r->ui[1]; if (n > 15) n = 15; for (u32 i = 0; i < n; i++) t[i] = (char)(g_r->ui[2 + i / 4] >> (i % 4 * 8));
    u32 blink = (GetTickCount() / 500) & 1; u32 sg = n + 1 + blink * 977; for (u32 i = 0; i < n; i++) sg = sg * 131 + (u8)t[i];
    if (!tex) { glGenTextures(1, &tex); sig = 0; }
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex);
    if (sg != sig) { sig = sg;
        for (s32 i = 0; i < W * H; i++) bits[i] = 0;
        u32 L = n; if (!blink) t[L++] = '_'; s32 tx = (s32)(14 * sx);
        if (L) TextOutA(dc, tx, (s32)((GT_BH - 30) * 0.5f * sy), t, (int)L);
        GdiFlush();
        f32 bw = 2.0f * sy; if (bw < 1.0f) bw = 1.0f;
        for (s32 y = 0; y < H; y++) for (s32 x = 0; x < W; x++) {
            f32 e = (f32)x; if (W - 1 - x < e) e = (f32)(W - 1 - x); if (y < e) e = (f32)y; if (H - 1 - y < e) e = (f32)(H - 1 - y);   /* distance to the edge */
            f32 r = 0.02f, g = 0.08f, b = 0.13f, a = 0.85f;
            if (e < bw) { r = 0.45f; g = 0.68f; b = 0.85f; a = 1.0f; }
            u32 c = bits[y * W + x] >> 8 & 255; if (c) { f32 k = c / 255.0f; r += (0.92f - r) * k; g += (0.97f - g) * k; b += (1.0f - b) * k; a += (1.0f - a) * k; }
            u8 *q = px + (y * W + x) * 4; q[0] = (u8)(r * 255); q[1] = (u8)(g * 255); q[2] = (u8)(b * 255); q[3] = (u8)(a * 255); }
        glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        glTexImage2D(0x0DE1, 0, 0x8058, W, H, 0, 0x1908, 0x1401, px); }
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); glUniform1i(u_t, 0);
    X0 = (f32)(s32)X0; Y1 = (f32)(s32)Y1;
    glUniform4f(u_r, X0 / cw * 2.0f - 1.0f, (Y1 - H) / ch * 2.0f - 1.0f, (X0 + W) / cw * 2.0f - 1.0f, Y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }

/* Dec 7: the lobby's lab scene (stage 2 of the lobby redesign), in the left part of the game's blue lobby panel while the lobby is open
   (RING ui[16], input.c lobby_feed). A room drawn by one fragment shader (floor grid, wall panels, light strips), four podiums, and on
   them the players' characters: this PC's player on the front podium, the others behind. The characters are the game's own models
   with their idle animation baked by tools\lobby_chars.py (loader\lobby\char0..3.bin = Tex, Brutus, Hawk, Flint). When a player's
   character appears or changes, it spawns in: a beam of light, the body built up from the feet with a glowing edge, a hologram
   that settles. A podium's ring is green when its player is ready (Accept), blue otherwise. nolab.txt = off. */
#define LAB_BX 0.0f
#define LAB_BY 0.0f
#define LAB_BW 420.0f
#define LAB_BH 402.0f
static f32 lab_sin(f32 a) { f32 r; __asm__("fsin" : "=t"(r) : "0"(a)); return r; }
static f32 lab_cos(f32 a) { f32 r; __asm__("fcos" : "=t"(r) : "0"(a)); return r; }
typedef struct { int state; GLuint vf, vu, ib, tex[4]; u32 ntex, nprim, nv, nfr, prim[8][3]; f32 fps, height; u32 nhand; f32 *hand; } LabChar;
static LabChar g_lc[8];   /* 0-3: the heroes holding their game slot 1 gun (Sc_w1_idle_general), 4-7: slot 2 (Sc_w2_idle_general, char<k>_w2.bin) */
static void lab_load(int k) {
    LabChar *c = &g_lc[k]; if (c->state) return; c->state = -1;
    char nm[32] = "lobby\\char0.bin"; nm[10] = (char)('0' + (k & 3)); if (k >= 4) { const char *w = "_w2.bin"; for (int i = 0; w[i]; i++) nm[11 + i] = w[i]; nm[18] = 0; }
    HANDLE f = CreateFileA(nm, 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) { info(" [lab] no "); info(nm); return; }
    DWORD sz = GetFileSize(f, 0), rd = 0; u8 *b = sz > 32 && sz < 200u * 1024 * 1024 ? (u8 *)VirtualAlloc(0, sz, 0x3000, 4) : 0; if (!b) { CloseHandle(f); return; }
    ReadFile(f, b, sz, &rd, 0); CloseHandle(f);
    if (rd != sz || b[0] != 'B' || b[1] != 'F' || b[2] != 'L' || b[3] != '2') { VirtualFree(b, 0, 0x8000); return; }
    u32 *h = (u32 *)(b + 4); c->ntex = h[0]; c->nprim = h[1]; c->nv = h[2]; c->nfr = h[3]; c->fps = ((f32 *)h)[4]; c->height = ((f32 *)h)[5];
    if (c->ntex > 4 || c->nprim > 8 || !c->nfr) { VirtualFree(b, 0, 0x8000); return; }
    u8 *p = b + 28;
    glActiveTexture(0x84C0);
    for (u32 t = 0; t < c->ntex; t++) { u32 w = ((u32 *)p)[0], hh = ((u32 *)p)[1]; p += 8;
        glGenTextures(1, &c->tex[t]); glBindTexture(0x0DE1, c->tex[t]); glPixelStorei(0x0CF5, 1);
        glTexImage2D(0x0DE1, 0, 0x8058, w, hh, 0, 0x1908, 0x1401, p); glGenerateMipmap(0x0DE1);
        glTexParameteri(0x0DE1, 0x2801, 0x2703); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x2901); glTexParameteri(0x0DE1, 0x2803, 0x2901);
        p += w * hh * 4; }
    for (u32 i = 0; i < c->nprim; i++) { c->prim[i][0] = ((u32 *)p)[0]; c->prim[i][1] = ((u32 *)p)[1]; c->prim[i][2] = ((u32 *)p)[2]; p += 12; }
    u32 ni = *(u32 *)p; p += 4;
    glGenBuffers(1, &c->ib); glBindBuffer(0x8893, c->ib); glBufferData(0x8893, ni * 4, p, 0x88E4); p += ni * 4;
    glGenBuffers(1, &c->vu); glBindBuffer(0x8892, c->vu); glBufferData(0x8892, c->nv * 8, p, 0x88E4); p += c->nv * 8;
    glGenBuffers(1, &c->vf); glBindBuffer(0x8892, c->vf); glBufferData(0x8892, c->nfr * c->nv * 16, p, 0x88E4);
    VirtualFree(b, 0, 0x8000); c->state = 1; info(" [lab] loaded "); info(nm);
    /* Dec 8: the right hand's matrix in each frame (tools\lobby_chars.py --hands): 3 x 4 rows + the left palm, 15 f32 */
    char hn[40] = "lobby\\char0_hand.bin"; hn[10] = (char)('0' + (k & 3)); if (k >= 4) { const char *w = "_w2_hand.bin"; for (int i = 0; w[i]; i++) hn[11 + i] = w[i]; hn[23] = 0; }
    f = CreateFileA(hn, 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) return;
    sz = GetFileSize(f, 0); u8 *hb = sz > 36 && sz < 1u << 20 ? (u8 *)VirtualAlloc(0, sz, 0x3000, 4) : 0;
    if (hb) { ReadFile(f, hb, sz, &rd, 0); u32 n = ((u32 *)hb)[1]; if (rd == sz && hb[0] == 'B' && hb[3] == '2' && n && 36 + n * 60 <= sz) { c->nhand = n; c->hand = (f32 *)(hb + 36); } else VirtualFree(hb, 0, 0x8000); }
    CloseHandle(f); }
/* Dec 8: the 27 player guns (tools\lobby_weapons.py -> lobby\weapons.bin; order of input.c g_wpn_name). The hero on the front podium holds the
   primary chosen in EDIT CLASS (RING ui[23]); the others hold their usual one. */
static GLint lu_bg[8], lu_m[12], lu_c[2];
static void lab_attr(GLuint vb, u32 oa, u32 ob, u32 stride, GLuint vu);
typedef struct { u32 nv, ni; GLuint tex, ib, vu, vf[4]; f32 grip[3], fwd, gq[4]; f32 *pos; signed char *nrm; } LabGun;
static LabGun g_lg[27]; static int g_lg_state; static f32 g_sock[4][2][12];   /* lobby\sockets.bin (tools\lobby_sockets.py, measured in the game) */
static void lab_guns(void) {
    if (g_lg_state) return; g_lg_state = -1;
    HANDLE f = CreateFileA("lobby\\weapons.bin", 0x80000000, 1, 0, 3, 0x80, 0); if (f == (HANDLE)-1) { info(" [lab] no lobby\\weapons.bin"); return; }
    DWORD sz = GetFileSize(f, 0), rd = 0; u8 *b = sz > 8 && sz < 64u << 20 ? (u8 *)VirtualAlloc(0, sz, 0x3000, 4) : 0; if (!b) { CloseHandle(f); return; }
    ReadFile(f, b, sz, &rd, 0); CloseHandle(f);
    if (rd != sz || b[0] != 'B' || b[1] != 'F' || b[2] != 'W' || b[3] != '1') { VirtualFree(b, 0, 0x8000); return; }
    u32 n = *(u32 *)(b + 4); u8 *p = b + 8, *e = b + sz; if (n > 27) n = 27;
    for (u32 i = 0; i < n; i++) { LabGun *g = &g_lg[i]; if (p + 48 > e) break;
        u32 nv = ((u32 *)p)[0], ni = ((u32 *)p)[1], tw = ((u32 *)p)[2], th = ((u32 *)p)[3]; f32 *gf = (f32 *)(p + 16); p += 48;
        if (p + tw * th * 4 + nv * 24 + ni * 4 > e) break;
        g->grip[0] = gf[0]; g->grip[1] = gf[1]; g->grip[2] = gf[2]; g->fwd = gf[3]; for (int q = 0; q < 4; q++) g->gq[q] = gf[4 + q];
        if (tw && th) { glActiveTexture(0x84C0); glGenTextures(1, &g->tex); glBindTexture(0x0DE1, g->tex); glPixelStorei(0x0CF5, 1);
            glTexImage2D(0x0DE1, 0, 0x8058, tw, th, 0, 0x1908, 0x1401, p); glGenerateMipmap(0x0DE1);
            glTexParameteri(0x0DE1, 0x2801, 0x2703); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x2901); glTexParameteri(0x0DE1, 0x2803, 0x2901); }
        p += tw * th * 4;
        if (nv && ni) {
            g->pos = (f32 *)VirtualAlloc(0, nv * 16, 0x3000, 4); g->nrm = (signed char *)VirtualAlloc(0, nv * 4, 0x3000, 4); f32 *uv = (f32 *)VirtualAlloc(0, nv * 8, 0x3000, 4);
            if (!g->pos || !g->nrm || !uv) break;
            for (u32 v = 0; v < nv; v++) { u8 *q = p + v * 24; f32 *fp = (f32 *)q; g->pos[v * 3] = fp[0]; g->pos[v * 3 + 1] = fp[1]; g->pos[v * 3 + 2] = fp[2];
                g->nrm[v * 4] = (signed char)q[12]; g->nrm[v * 4 + 1] = (signed char)q[13]; g->nrm[v * 4 + 2] = (signed char)q[14]; g->nrm[v * 4 + 3] = 0;
                uv[v * 2] = ((f32 *)(q + 16))[0]; uv[v * 2 + 1] = ((f32 *)(q + 16))[1]; }
            glGenBuffers(1, &g->vu); glBindBuffer(0x8892, g->vu); glBufferData(0x8892, nv * 8, uv, 0x88E4); VirtualFree(uv, 0, 0x8000);
            glGenBuffers(1, &g->ib); glBindBuffer(0x8893, g->ib); glBufferData(0x8893, ni * 4, p + nv * 24, 0x88E4); glBindBuffer(0x8893, 0);
            glGenBuffers(4, g->vf); g->nv = nv; g->ni = ni; }
        p += nv * 24 + ni * 4; }
    f = CreateFileA("lobby\\sockets.bin", 0x80000000, 1, 0, 3, 0x80, 0);
    if (f != (HANDLE)-1) { u8 sb[4 + sizeof g_sock]; DWORD r2 = 0; ReadFile(f, sb, sizeof sb, &r2, 0); CloseHandle(f);
        if (r2 == sizeof sb && sb[0] == 'B' && sb[3] == '1') { u8 *d = (u8 *)g_sock; for (u32 i = 0; i < sizeof g_sock; i++) d[i] = sb[4 + i]; g_lg_state = 1; } }
    if (g_lg_state == 1) info(" [lab] guns loaded"); else info(" [lab] no lobby\\sockets.bin"); }
/* the gun in the hands of the hero on podium s, frame fa..fb (lf): vertices into the hero's own model space, drawn with its uniforms */
static void lab_gun_draw(int s, LabChar *c, int gi, u32 fa, u32 fb, f32 lf) {
    if (g_lg_state != 1 || gi < 0 || gi >= 27 || !c->nhand) return; LabGun *g = &g_lg[gi]; if (!g->nv) return;
    /* gun = hand * socket * grip^-1 (the game's own hold, measured: tools\lobby_sockets.py); the hand matrix blended between two frames */
    f32 *A = c->hand + (fa % c->nhand) * 15, *B = c->hand + (fb % c->nhand) * 15, H[12]; for (int i = 0; i < 12; i++) H[i] = A[i] + (B[i] - A[i]) * lf;
    int hero = (int)(c - g_lc) & 3; if (c < g_lc || c >= g_lc + 8) return; f32 *so = g_sock[hero][gi < 6 ? 1 : 0];
    f32 w = g->gq[0], x = g->gq[1], y = g->gq[2], z = g->gq[3];
    f32 RG[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y), 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x), 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)};
    f32 M[12];   /* M = H * S * G^-1 as one 3 x 4: rotation H.R * S.R * RG^T, position H.R * (S.p - S.R * RG^T * grip) + H.p */
    f32 SG[9]; for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) SG[i * 3 + j] = so[i * 3] * RG[j * 3] + so[i * 3 + 1] * RG[j * 3 + 1] + so[i * 3 + 2] * RG[j * 3 + 2];
    f32 sp[3]; for (int i = 0; i < 3; i++) sp[i] = so[9 + i] - (SG[i * 3] * g->grip[0] + SG[i * 3 + 1] * g->grip[1] + SG[i * 3 + 2] * g->grip[2]);
    for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) M[i * 4 + j] = H[i * 4] * SG[j] + H[i * 4 + 1] * SG[3 + j] + H[i * 4 + 2] * SG[6 + j];
        M[i * 4 + 3] = H[i * 4] * sp[0] + H[i * 4 + 1] * sp[1] + H[i * 4 + 2] * sp[2] + H[i * 4 + 3]; }
    static u8 *buf; static u32 cap; u32 need = g->nv * 16; if (need > cap) { if (buf) VirtualFree(buf, 0, 0x8000); buf = (u8 *)VirtualAlloc(0, need, 0x3000, 4); cap = buf ? need : 0; } if (!buf) return;
    for (u32 v = 0; v < g->nv; v++) { f32 *q = g->pos + v * 3, *o = (f32 *)(buf + v * 16);
        for (int i = 0; i < 3; i++) o[i] = M[i * 4] * q[0] + M[i * 4 + 1] * q[1] + M[i * 4 + 2] * q[2] + M[i * 4 + 3];
        signed char *nn = g->nrm + v * 4, *on = (signed char *)(o + 3);
        for (int i = 0; i < 3; i++) on[i] = (signed char)(M[i * 4] * nn[0] + M[i * 4 + 1] * nn[1] + M[i * 4 + 2] * nn[2]); on[3] = 0; }
    glBindBuffer(0x8892, g->vf[s & 3]); glBufferData(0x8892, need, buf, 0x88E0);
    glUniform1f(lu_m[6], 0); lab_attr(g->vf[s & 3], 0, 0, 16, g->vu); glBindBuffer(0x8893, g->ib);
    if (g->tex) glBindTexture(0x0DE1, g->tex); glDrawElements(4, g->ni, 0x1405, 0); }
static GLuint g_lab_fbo, g_lab_col, g_lab_dep, g_lab_bg, g_lab_mesh, g_lab_comp, g_lab_vao, g_lab_pod, g_lab_beam; static s32 g_lab_w, g_lab_h; static u32 g_lab_npod, g_lab_nbeam;
static void lab_cyl(f32 *o, u32 *n, f32 r0, f32 r1, f32 y0, f32 y1, f32 part, int cap) {   /* a triangle list: pos3 f32 + normal s8x4 (as one f32) + uv2 f32 = 24 bytes */
    for (int i = 0; i < 48; i++) { f32 a0 = i * 6.2831853f / 48, a1 = (i + 1) * 6.2831853f / 48, c0 = lab_cos(a0), s0 = lab_sin(a0), c1 = lab_cos(a1), s1 = lab_sin(a1);
        f32 q[6][5] = {{c0 * r0, y0, s0 * r0, 0, 0}, {c1 * r0, y0, s1 * r0, 0, 0}, {c1 * r1, y1, s1 * r1, 1, 0}, {c0 * r0, y0, s0 * r0, 0, 0}, {c1 * r1, y1, s1 * r1, 1, 0}, {c0 * r1, y1, s0 * r1, 1, 0}};
        for (int v = 0; v < 6; v++) { f32 *d = o + (*n) * 6; int ix = (v == 1 || v == 2 || v == 4) ? 1 : 0; f32 cc = ix ? c1 : c0, ss = ix ? s1 : s0;
            d[0] = q[v][0]; d[1] = q[v][1]; d[2] = q[v][2]; signed char *nn = (signed char *)&d[3]; nn[0] = (signed char)(cc * 127); nn[1] = 0; nn[2] = (signed char)(ss * 127); nn[3] = 0; d[4] = q[v][3]; d[5] = part; (*n)++; }
        if (cap) { f32 t[3][3] = {{0, y1, 0}, {c1 * r1, y1, s1 * r1}, {c0 * r1, y1, s0 * r1}}; f32 rr[3] = {0, 1, 1};
            for (int v = 0; v < 3; v++) { f32 *d = o + (*n) * 6; d[0] = t[v][0]; d[1] = t[v][1]; d[2] = t[v][2]; signed char *nn = (signed char *)&d[3]; nn[0] = 0; nn[1] = 127; nn[2] = 0; nn[3] = 0; d[4] = rr[v]; d[5] = part + 1; (*n)++; } } } }
static GLuint lab_compile(GLenum type, const char *src) {   /* like compile(), the error into lab_log.txt (info() holds 250 characters) */
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, 0); glCompileShader(s); GLint ok = 0; glGetShaderiv(s, 0x8B81, &ok); if (ok) return s;
    char log[2000]; GLsizei n = 0; glGetShaderInfoLog(s, 1999, &n, log); HANDLE fh = CreateFileA("lab_log.txt", 0x40000000, 1, 0, 4, 0x80, 0);
    if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, log, n, &w, 0); WriteFile(fh, "\r\n----\r\n", 8, &w, 0); CloseHandle(fh); } return 0; }
static int lab_init(void) {
    static int st; if (st) return st > 0; st = -1;
    static const char *vbg = "#version 130\nout vec2 q;\nvoid main() { vec2 v = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); q = v * 2.0 - 1.0; gl_Position = vec4(q, 0.0, 1.0); }\n";
    static const char *fbg =
        "#version 130\nin vec2 q; out vec4 o; uniform vec4 eye4, fw4, rt4, up4; uniform vec4 pr; uniform vec4 pc[4]; uniform vec4 pp[4]; uniform float tm;\n"
        "float ln(float x, float w) { float d = abs(fract(x) - 0.5); return 1.0 - smoothstep(0.5 - w, 0.5, d); }\n"
        "void main() { vec3 eye = eye4.xyz, fw = fw4.xyz, rt = rt4.xyz, up = up4.xyz; vec3 d = normalize(fw * pr.x + rt * q.x * pr.y + up * q.y); float t = 1e4; int s = 0; float tt;\n"
        "  if (d.y < 0.0) { tt = -eye.y / d.y; if (tt < t) { t = tt; s = 1; } }\n"
        "  if (d.y > 0.0) { tt = (4.2 - eye.y) / d.y; if (tt < t) { t = tt; s = 2; } }\n"
        "  if (d.z < 0.0) { tt = (-5.0 - eye.z) / d.z; if (tt < t) { t = tt; s = 3; } }\n"
        "  if (d.x != 0.0) { tt = (sign(d.x) * 5.5 - eye.x) / d.x; if (tt > 0.0 && tt < t) { t = tt; s = 4; } }\n"
        "  vec3 p = eye + d * t; vec3 c;\n"
        "  if (s == 1) { c = vec3(0.025, 0.04, 0.07) + vec3(0.02, 0.03, 0.05) * smoothstep(8.0, 0.0, length(p.xz));\n"
        "    float g = max(ln(p.x * 1.0, 0.02), ln(p.z * 1.0, 0.02)); c += vec3(0.05, 0.16, 0.26) * g * smoothstep(9.0, 2.0, t);\n"
        "    for (int i = 0; i < 4; i++) { float r = length(p.xz - pp[i].xy); c += pc[i].rgb * pc[i].a * (0.55 * exp(-r * r * 3.0) + 0.9 * smoothstep(0.05, 0.0, abs(r - 0.78))); } }\n"
        "  else if (s == 3 || s == 4) { float u = s == 3 ? p.x : p.z; c = mix(vec3(0.05, 0.08, 0.13), vec3(0.09, 0.13, 0.2), smoothstep(0.0, 3.0, p.y));\n"
        "    float seam = ln(u / 1.4 + 0.5, 0.012) + ln(p.y / 1.3, 0.008); c *= 1.0 - 0.45 * clamp(seam, 0.0, 1.0);\n"
        "    c += vec3(0.25, 0.65, 1.0) * (smoothstep(3.25, 3.2, abs(p.y - 3.0) + 3.0) * 0.0 + (1.0 - smoothstep(0.0, 0.06, abs(p.y - 3.1))) * 1.1);\n"
        "    c += vec3(0.2, 0.55, 0.9) * (1.0 - smoothstep(0.0, 0.03, abs(p.y - 0.12))) * 0.8;\n"
        "    if (s == 3) { float r = length(vec2(p.x, p.y - 2.0)); c += vec3(0.15, 0.5, 0.9) * (1.0 - smoothstep(0.0, 0.04, abs(r - 1.2))) * (0.6 + 0.4 * sin(tm * 1.5));\n"
        "      c += vec3(0.1, 0.35, 0.7) * (1.0 - smoothstep(0.0, 0.02, abs(r - 0.9))) * 0.6; c += vec3(0.08, 0.25, 0.5) * smoothstep(1.2, 0.0, r) * 0.25; } }\n"
        "  else { c = vec3(0.03, 0.05, 0.08); float l = ln(p.x / 2.0, 0.1) * ln(p.z / 2.5, 0.15); c += vec3(0.5, 0.8, 1.0) * l * 0.35; }\n"
        "  c = mix(c, vec3(0.02, 0.06, 0.12), clamp(t / 16.0, 0.0, 0.7)); o = vec4(c, 1.0); }\n";
    static const char *vm =
        "#version 130\nin vec3 pa; in vec4 na; in vec3 pb; in vec4 nb; in vec2 tc; uniform vec4 r0, r1, r2, r3, ob, ob2; uniform float lf;\n"
        "out vec3 wp; out vec3 wn; out vec2 uv;\n"
        "void main() { vec3 p = mix(pa, pb, lf) * ob.w; vec3 n = mix(na.xyz, nb.xyz, lf); float c = cos(ob.z), s = sin(ob.z);\n"
        "  wp = vec3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z) + vec3(ob.x, ob2.x, ob.y); wn = vec3(c * n.x + s * n.z, n.y, -s * n.x + c * n.z); uv = tc;\n"
        "  vec4 h = vec4(wp, 1.0); gl_Position = vec4(dot(r0, h), dot(r1, h), dot(r2, h), dot(r3, h)); }\n";
    static const char *fm =
        "#version 130\nin vec3 wp; in vec3 wn; in vec2 uv; out vec4 o; uniform sampler2D t; uniform vec4 ob2, col; uniform vec4 eye4; uniform float tm; uniform int mode;\n"
        "void main() { vec3 eye = eye4.xyz; vec3 n = normalize(wn + vec3(1e-5)); vec3 v = normalize(eye - wp); float fr = pow(1.0 - abs(dot(n, v)), 2.5);\n"
        "  if (mode == 0) { vec4 tx = texture(t, uv); if (wp.y > ob2.y) discard;\n"
        "    vec3 L = normalize(vec3(-0.35, 0.75, 0.6)); float df = max(dot(n, L), 0.0) * 0.85 + 0.3 + 0.25 * max(dot(n, normalize(vec3(0.6, 0.3, 0.7))), 0.0);\n"
        "    vec3 c = tx.rgb * df + vec3(0.3, 0.65, 1.0) * fr * 0.7;\n"
        "    float e = 1.0 - smoothstep(0.0, 0.12, ob2.y - wp.y); c += vec3(0.45, 0.9, 1.0) * e * 2.2;\n"
        "    vec3 hc = vec3(0.3, 0.8, 1.0) * (0.55 + 0.45 * sin(wp.y * 140.0 - tm * 12.0)) + fr * vec3(0.5, 0.9, 1.0);\n"
        "    o = vec4(mix(c, hc, ob2.z * 0.85), 1.0); }\n"
        "  else if (mode == 1) { float top = step(0.5, uv.y); vec3 base = vec3(0.07, 0.09, 0.13) * (0.4 + 0.6 * max(dot(n, normalize(vec3(-0.35, 0.75, 0.6))), 0.0)) + vec3(0.1, 0.18, 0.3) * fr;\n"
        "    float rr = uv.x; float ring = top * ((1.0 - smoothstep(0.0, 0.03, abs(rr - 0.9))) + 0.5 * (1.0 - smoothstep(0.0, 0.02, abs(rr - 0.6))));\n"
        "    float band = (1.0 - top) * (1.0 - smoothstep(0.0, 0.12, abs(uv.x - 0.75)));\n"
        "    o = vec4(base + col.rgb * col.a * (ring * 1.6 + band * 1.2 + top * 0.08), 1.0); }\n"
        "  else { float a = col.a * (1.0 - uv.x) * (0.35 + 0.65 * fr) * (0.75 + 0.25 * sin(uv.x * 30.0 - tm * 9.0)); o = vec4(col.rgb * a, a); } }\n";
    static const char *fc = "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\n"
        "void main() { vec4 c = texture(t, uv); float a = smoothstep(0.0, 0.06, 1.0 - uv.x) * smoothstep(0.0, 0.05, uv.y); o = vec4(c.rgb, a); }\n";
    static const char *vc = "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = q; gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n";
    GLuint a = lab_compile(0x8B31, vbg), b2 = lab_compile(0x8B30, fbg), c2 = lab_compile(0x8B31, vm), d2 = lab_compile(0x8B30, fm), e2 = lab_compile(0x8B31, vc), f2 = lab_compile(0x8B30, fc);
    if (!a || !b2 || !c2 || !d2 || !e2 || !f2) { info(" [lab] shader failed"); return 0; }
    g_lab_bg = glCreateProgram(); glAttachShader(g_lab_bg, a); glAttachShader(g_lab_bg, b2); glBindFragDataLocation(g_lab_bg, 0, "o"); glLinkProgram(g_lab_bg);
    g_lab_mesh = glCreateProgram(); glAttachShader(g_lab_mesh, c2); glAttachShader(g_lab_mesh, d2); glBindFragDataLocation(g_lab_mesh, 0, "o");
    glBindAttribLocation(g_lab_mesh, 0, "pa"); glBindAttribLocation(g_lab_mesh, 1, "na"); glBindAttribLocation(g_lab_mesh, 3, "pb"); glBindAttribLocation(g_lab_mesh, 4, "nb"); glBindAttribLocation(g_lab_mesh, 2, "tc"); glLinkProgram(g_lab_mesh);
    g_lab_comp = glCreateProgram(); glAttachShader(g_lab_comp, e2); glAttachShader(g_lab_comp, f2); glBindFragDataLocation(g_lab_comp, 0, "o"); glLinkProgram(g_lab_comp);
    static const char *nb[8] = {"eye4", "fw4", "rt4", "up4", "pr", "pc", "pp", "tm"}; for (int i = 0; i < 8; i++) lu_bg[i] = glGetUniformLocation(g_lab_bg, nb[i]);
    static const char *nmn[12] = {"r0", "r1", "r2", "r3", "ob", "ob2", "lf", "t", "col", "eye4", "tm", "mode"}; for (int i = 0; i < 12; i++) lu_m[i] = glGetUniformLocation(g_lab_mesh, nmn[i]);
    lu_c[0] = glGetUniformLocation(g_lab_comp, "r"); lu_c[1] = glGetUniformLocation(g_lab_comp, "t");
    glGenVertexArrays(1, &g_lab_vao);
    f32 *buf = (f32 *)VirtualAlloc(0, 48 * 9 * 6 * 4 * 4, 0x3000, 4); u32 n = 0; if (!buf) return 0;
    lab_cyl(buf, &n, 0.66f, 0.62f, 0.0f, 0.26f, 0.0f, 1); g_lab_npod = n;
    glGenBuffers(1, &g_lab_pod); glBindBuffer(0x8892, g_lab_pod); glBufferData(0x8892, n * 24, buf, 0x88E4);
    n = 0; lab_cyl(buf, &n, 0.52f, 0.52f, 0.0f, 2.8f, 0.0f, 0); g_lab_nbeam = n;
    for (u32 i = 0; i < n; i++) buf[i * 6 + 4] = buf[i * 6 + 1] / 2.8f;
    glGenBuffers(1, &g_lab_beam); glBindBuffer(0x8892, g_lab_beam); glBufferData(0x8892, n * 24, buf, 0x88E4);
    VirtualFree(buf, 0, 0x8000); st = 1; info(" [lab] ready"); return 1; }
static void lab_attr(GLuint vb, u32 oa, u32 ob, u32 stride, GLuint vu) {   /* attributes 0/1 = frame A, 3/4 = frame B, 2 = uv */
    glBindBuffer(0x8892, vb);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, 0x1406, 0, stride, (void *)oa); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, 0x1400, 1, stride, (void *)(oa + 12));
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 3, 0x1406, 0, stride, (void *)ob); glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, 0x1400, 1, stride, (void *)(ob + 12));
    glEnableVertexAttribArray(2); if (vu) { glBindBuffer(0x8892, vu); glVertexAttribPointer(2, 2, 0x1406, 0, 8, (void *)0); } else glVertexAttribPointer(2, 2, 0x1406, 0, stride, (void *)(oa + 16)); }
static int lobby_join(void) { u32 t = g_r->ui[100]; return t && (s32)(GetTickCount() - t) < 400; }   /* Dec 14: the loader passes the game's JOIN CAMPAIGN screen (lobby.h): the lobby stays in view */
static void lab_draw(s32 cw, s32 ch) {
    if (g_r && g_scr[2] > 0 && g_scr[3] > 0 && lobby_join()) { glBindFramebuffer(0x8D40, 0); glEnable(0x0C11); glScissor((s32)g_scr[0], (s32)g_scr[1], (s32)g_scr[2], (s32)g_scr[3]); glColorMask(1, 1, 1, 1); glClearColor(0.01f, 0.03f, 0.07f, 1); glClear(0x4000); glDisable(0x0C11); }   /* over the game's screen */
    static int off = -1; static u32 toff; u32 now = GetTickCount(); if (off < 0 || now - toff > 1000) { toff = now; off = GetFileAttributesA("nolab.txt") != 0xFFFFFFFF; }
    if (off || !g_r || g_scr[2] <= 0 || g_scr[3] <= 0) return; u32 t0 = g_r->ui[16]; if (!t0 || (s32)(now - t0) > 400) return;
    if (g_r->ui[18] && g_r->ui[18] != 0xE3366B5Du && !lobby_join()) return;   /* another menu on top of the lobby (the character picker): the game's own screen shows */
    if (!lab_init()) return;
    f32 sy = g_scr[3] / 480.0f, sx = g_scr[2] / 640.0f;
    s32 X0 = (s32)(g_scr[0] + LAB_BX * sx), Y0 = (s32)(g_scr[1] + g_scr[3] - (LAB_BY + LAB_BH) * sy), w = (s32)(LAB_BW * sx), h = (s32)(LAB_BH * sy);
    if (w < 32 || h < 32 || w > 4096 || h > 4096) return;
    if (w != g_lab_w || h != g_lab_h) { g_lab_w = w; g_lab_h = h;
        if (!g_lab_fbo) { glGenFramebuffers(1, &g_lab_fbo); glGenTextures(1, &g_lab_col); glGenRenderbuffers(1, &g_lab_dep); }
        glActiveTexture(0x84C0); glBindTexture(0x0DE1, g_lab_col); glTexImage2D(0x0DE1, 0, 0x8058, w, h, 0, 0x1908, 0x1401, 0);
        glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        glBindRenderbuffer(0x8D41, g_lab_dep); glRenderbufferStorage(0x8D41, 0x81A6, w, h);
        glBindFramebuffer(0x8D40, g_lab_fbo); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, g_lab_col, 0); glFramebufferRenderbuffer(0x8D40, 0x8D00, 0x8D41, g_lab_dep); }
    /* who stands where: podium 0 (front) = this PC's player, 1..3 = the others */
    static const f32 PX[4] = {0.0f, -1.45f, 0.95f, 1.75f}, PZ[4] = {1.0f, -0.6f, -1.6f, 0.2f};   /* Dec 8 (user): the back podium moved right of centre, it was hidden behind the front hero */
    static int sh[4] = {-1, -1, -1, -1}; static u32 st0[4]; static u32 tstart;
    int who[4] = {-1, -1, -1, -1}, pchar[4] = {-1, -1, -1, -1}, prdy[4] = {0, 0, 0, 0}, np = 1;
    for (int i = 0; i < 8; i++) { u32 f = g_r->ui[32 + i * 8]; if (!(f & 1)) continue; int slot;
        if ((f & 0x100) && who[0] < 0) slot = 0; else if (np < 4) slot = np++; else continue;
        who[slot] = i; u32 cc = g_r->ui[32 + i * 8 + 2]; pchar[slot] = cc < 4 ? (int)cc : -1; prdy[slot] = (f & 0x20) != 0; }
    if (!tstart) tstart = now; f32 tm = (now - tstart) / 1000.0f;
    { u32 tp = g_r->ui[20], tq = g_r->ui[27]; if (((tp && (s32)(now - tp) < 400) || (tq && (s32)(now - tq) < 400)) && g_r->ui[21] < 4 && who[0] >= 0) pchar[0] = (int)g_r->ui[21]; }   /* Dec 8: EDIT CLASS shows the hero being edited */
    for (int s = 0; s < 4; s++) if (pchar[s] != sh[s]) { sh[s] = pchar[s]; st0[s] = now; if (pchar[s] >= 0) lab_load(pchar[s]); }
    /* camera */
    f32 eye[3] = {0.0f, 1.55f, 6.2f}, tg[3] = {0.0f, 1.0f, -0.2f}, fw[3] = {tg[0] - eye[0], tg[1] - eye[1], tg[2] - eye[2]};
    f32 l = ms_sqrt(fw[0] * fw[0] + fw[1] * fw[1] + fw[2] * fw[2]); fw[0] /= l; fw[1] /= l; fw[2] /= l;
    f32 rt[3] = {-fw[2], 0.0f, fw[0]}; l = ms_sqrt(rt[0] * rt[0] + rt[2] * rt[2]); rt[0] /= l; rt[2] /= l;
    f32 up[3] = {rt[1] * fw[2] - rt[2] * fw[1], rt[2] * fw[0] - rt[0] * fw[2], rt[0] * fw[1] - rt[1] * fw[0]};
    f32 asp = (f32)w / (f32)h, fy = 3.2f, k = fy / asp, nr = 0.1f, fr = 60.0f, A = (fr + nr) / (nr - fr), B = 2 * fr * nr / (nr - fr);
    f32 de = -(rt[0] * eye[0] + rt[1] * eye[1] + rt[2] * eye[2]), du = -(up[0] * eye[0] + up[1] * eye[1] + up[2] * eye[2]), df = fw[0] * eye[0] + fw[1] * eye[1] + fw[2] * eye[2];
    f32 R0[4] = {rt[0] * k, rt[1] * k, rt[2] * k, de * k}, R1[4] = {up[0] * fy, up[1] * fy, up[2] * fy, du * fy};
    f32 R2[4] = {-fw[0] * A, -fw[1] * A, -fw[2] * A, df * A + B}, R3[4] = {fw[0], fw[1], fw[2], -df};
    /* podium colours: green = ready, blue = not ready, dim = empty; brighter while spawning */
    f32 pc[16], pp[16];
    for (int s = 0; s < 4; s++) { f32 e = (now - st0[s]) / 1000.0f; f32 boost = (pchar[s] >= 0 && e < 1.6f) ? 1.0f + (1.6f - e) : 1.0f;
        if (who[s] < 0) { pc[s * 4] = 0.15f; pc[s * 4 + 1] = 0.35f; pc[s * 4 + 2] = 0.6f; pc[s * 4 + 3] = 0.35f + 0.15f * lab_sin(tm * 2.0f + s); }
        else if (prdy[s]) { pc[s * 4] = 0.25f; pc[s * 4 + 1] = 1.0f; pc[s * 4 + 2] = 0.45f; pc[s * 4 + 3] = boost; }
        else { pc[s * 4] = 0.25f; pc[s * 4 + 1] = 0.7f; pc[s * 4 + 2] = 1.0f; pc[s * 4 + 3] = boost; }
        pp[s * 4] = PX[s]; pp[s * 4 + 1] = PZ[s]; pp[s * 4 + 2] = pp[s * 4 + 3] = 0; }
    glBindFramebuffer(0x8D40, g_lab_fbo); glViewport(0, 0, w, h); glDisable(0x0C11); glDisable(0x0BE2); glDisable(0x0B44); glDisable(0x0B90);
    glColorMask(1, 1, 1, 1); glDepthMask(1); glClearDepth(1); glClear(0x0100); glDisable(0x0B71);
    glBindVertexArray(g_lab_vao);
    glUseProgram(g_lab_bg);
    {   /* the room */
        glUniform4f(lu_bg[0], eye[0], eye[1], eye[2], 1); glUniform4f(lu_bg[1], fw[0], fw[1], fw[2], 0); glUniform4f(lu_bg[2], rt[0], rt[1], rt[2], 0); glUniform4f(lu_bg[3], up[0], up[1], up[2], 0);
        glUniform4f(lu_bg[4], fy, asp, 0, 0); glUniform4fv(lu_bg[5], 4, pc); glUniform4fv(lu_bg[6], 4, pp); glUniform1f(lu_bg[7], tm);
        glDrawArrays(5, 0, 4);
        glEnable(0x0B71); glDepthFunc(0x0203);
        glUseProgram(g_lab_mesh); glUniform4fv(lu_m[0], 1, R0); glUniform4fv(lu_m[1], 1, R1); glUniform4fv(lu_m[2], 1, R2); glUniform4fv(lu_m[3], 1, R3);
        glUniform4f(lu_m[9], eye[0], eye[1], eye[2], 1); glUniform1f(lu_m[10], tm); glUniform1i(lu_m[7], 0); glActiveTexture(0x84C0);
        /* podiums */
        glUniform1i(lu_m[11], 1); glUniform1f(lu_m[6], 0); lab_attr(g_lab_pod, 0, 0, 24, 0);
        for (int s = 0; s < 4; s++) { glUniform4f(lu_m[4], PX[s], PZ[s], 0, 1); glUniform4f(lu_m[5], 0, 100, 0, 0); glUniform4fv(lu_m[8], 1, pc + s * 4); glDrawArrays(4, 0, g_lab_npod); }
        /* characters */
        glUniform1i(lu_m[11], 0);
        for (int s = 0; s < 4; s++) { if (pchar[s] < 0) continue;
            /* the gun shown, and the pose of its game slot (Dec 8, user: Hawk held her rifle like a pistol - her slot 1 is the pistol) */
            static const int defgun[4] = {10, 7, 10, 14};   /* Tex Confed LZR-23, Brutus Feral Cutter, Hawk Confed LZR-23 (her rifle is shown as primary), Flint L-Shot-50 */
            int gi = defgun[pchar[s]], row = 0, ed = s == 0 && g_r->ui[21] == (u32)pchar[s];
            if (ed && g_r->ui[23] < 27) gi = (int)g_r->ui[23];
            if (ed && g_r->ui[20] && (s32)(now - g_r->ui[20]) < 400 && g_r->ui[22] == 1 && g_r->ui[24] < 27) { gi = (int)g_r->ui[24]; row = 1; }   /* EDIT CLASS on SECONDARY: hold that one */
            int slot = pchar[s] == 2 ? row ^ 1 : row, ci = pchar[s] + (slot ? 4 : 0);
            if (!g_lc[ci].state) lab_load(ci); if (g_lc[ci].state != 1) ci = pchar[s];
            LabChar *c = &g_lc[ci]; if (c->state != 1) continue;
            f32 e = (now - st0[s]) / 1000.0f, rv = e < 1.4f ? e / 1.4f : 1.0f; rv = rv * rv * (3 - 2 * rv);
            f32 holo = e < 1.2f ? 1.0f : e < 2.2f ? 1.0f - (e - 1.2f) : 0.0f;
            f32 ft = tm * c->fps; u32 fa = (u32)ft % c->nfr, fb = (fa + 1) % c->nfr; f32 lf = ft - (f32)(u32)ft;
            f32 sc = c->height > 2.05f ? 1.85f / c->height : 1.0f;   /* a model taller than 2 m carries something above the head */
            f32 yaw = s == 0 ? 0.35f * lab_sin(tm * 0.45f) : (PX[s] < 0 ? 0.35f : PX[s] > 0 ? -0.35f : 0.0f);
            glUniform4f(lu_m[4], PX[s], PZ[s], yaw, sc); glUniform4f(lu_m[5], 0.26f, 0.26f - 0.15f + rv * (c->height * sc + 0.3f), holo, 0); glUniform1f(lu_m[6], lf);
            lab_attr(c->vf, fa * c->nv * 16, fb * c->nv * 16, 16, c->vu); glBindBuffer(0x8893, c->ib);
            for (u32 i = 0; i < c->nprim; i++) { if (c->prim[i][0] < c->ntex) glBindTexture(0x0DE1, c->tex[c->prim[i][0]]); glDrawElements(4, c->prim[i][2], 0x1405, (void *)(c->prim[i][1] * 4)); }
            lab_guns(); lab_gun_draw(s, c, gi, fa, fb, lf); }
        /* beams while spawning */
        glEnable(0x0BE2); glBlendFunc(1, 1); glDepthMask(0); glUniform1i(lu_m[11], 2); glUniform1f(lu_m[6], 0); lab_attr(g_lab_beam, 0, 0, 24, 0);
        for (int s = 0; s < 4; s++) { if (pchar[s] < 0) continue; f32 e = (now - st0[s]) / 1000.0f; if (e > 2.2f) continue;
            f32 a = e < 0.25f ? e / 0.25f : e < 1.4f ? 1.0f : 1.0f - (e - 1.4f) / 0.8f; f32 cc[4] = {0.35f, 0.8f, 1.0f, a * 0.9f};
            glUniform4f(lu_m[4], PX[s], PZ[s], 0, 1); glUniform4f(lu_m[5], 0.26f, 100, 0, 0); glUniform4fv(lu_m[8], 1, cc); glDrawArrays(4, 0, g_lab_nbeam); }
        glDepthMask(1); glDisable(0x0BE2); glDisable(0x0B71); }
    glBindBuffer(0x8893, 0);
    /* onto the screen, edges faded into the panel */
    glBindFramebuffer(0x8D40, 0); glViewport(0, 0, cw, ch); glUseProgram(g_lab_comp); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303);
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, g_lab_col); glUniform1i(lu_c[1], 0);
    glUniform4f(lu_c[0], (f32)X0 / cw * 2 - 1, (f32)Y0 / ch * 2 - 1, (f32)(X0 + w) / cw * 2 - 1, (f32)(Y0 + h) / ch * 2 - 1);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }

/* Dec 7: the lobby roster (input.c lobby_feed: RING ui[16] = tick | 1 while the lobby is open, 8 words a player from ui[32]). It sits in the
   right part of the game's own blue lobby panel (the Xbox consoles are moved off the screen by kbmenu_patch.py): SQUAD, four slots - a
   joined player's card (name, character, HOST / YOU, READY green or NOT READY amber; ready = the game's Accept), an empty one "Searching
   for players..." until someone joins - and "N of M ready" under them. */
#define RO_BX 426.0f
#define RO_BY 24.0f
#define RO_BW 204.0f
#define RO_BH 378.0f
static void ro_fill(u8 *px, s32 W, s32 H, s32 x0, s32 y0, s32 x1, s32 y1, f32 r, f32 g, f32 b, f32 a) {   /* blend a rectangle over RGBA bytes */
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > W) x1 = W; if (y1 > H) y1 = H;
    for (s32 y = y0; y < y1; y++) for (s32 x = x0; x < x1; x++) { u8 *q = px + (y * W + x) * 4; f32 da = q[3] / 255.0f, oa = a + da * (1 - a); if (oa <= 0) continue;
        q[0] = (u8)((r * a + q[0] / 255.0f * da * (1 - a)) / oa * 255); q[1] = (u8)((g * a + q[1] / 255.0f * da * (1 - a)) / oa * 255); q[2] = (u8)((b * a + q[2] / 255.0f * da * (1 - a)) / oa * 255); q[3] = (u8)(oa * 255); } }
static void ro_box(u8 *px, s32 W, s32 H, s32 x0, s32 y0, s32 x1, s32 y1, f32 r, f32 g, f32 b, f32 a) {   /* a 1 px outline */
    ro_fill(px, W, H, x0, y0, x1, y0 + 1, r, g, b, a); ro_fill(px, W, H, x0, y1 - 1, x1, y1, r, g, b, a);
    ro_fill(px, W, H, x0, y0 + 1, x0 + 1, y1 - 1, r, g, b, a); ro_fill(px, W, H, x1 - 1, y0 + 1, x1, y1 - 1, r, g, b, a); }
typedef struct { s32 x0, y0, x1, y1; f32 r, g, b; } RoInk;
static void ro_text(void *dc, void *font, RoInk *ink, int *ni, s32 x, s32 y, s32 h, const char *t, f32 r, f32 g, f32 b) {
    int n = 0; while (t[n]) n++; SelectObject(dc, font); TextOutA(dc, x, y, t, n);
    if (*ni < 24) { RoInk *k = ink + (*ni)++; k->x0 = x - 2; k->y0 = y - 1; k->x1 = 100000; k->y1 = y + h + 2; k->r = r; k->g = g; k->b = b; } }
/* Dec 15 (user: "show button options for controllers too"): a row of controller buttons with their words, under the keyboard's row while a controller is connected
   (also before it is touched). ro_pad puts the words down and notes the icon, ro_pad_blit draws the icons into the finished panel. */
typedef struct { s32 x, y; u32 b; } RoPad;
static s32 ro_pad(void *dc, void *font, RoInk *ink, int *ni, RoPad *pd, int *np, s32 x, s32 y, s32 h, s32 ic, u32 b, const char *t) {
    if (*np < 8) { RoPad *p = pd + (*np)++; p->x = x; p->y = y + h / 2 - ic / 2 + 1; p->b = b; } x += ic + ic / 5; if (!t) return x;
    ro_text(dc, font, ink, ni, x, y, h, t, 0.62f, 0.82f, 1.0f); s32 sz[2] = {0, 0}; int n = 0; while (t[n]) n++; GetTextExtentPoint32A(dc, t, n, sz); return x + sz[0] + ic * 3 / 5; }
static void ro_pad_blit(u8 *px, s32 W, s32 H, const RoPad *pd, int np, s32 ic) {
    static u32 c[96 * 96]; if (ic > 96 || ic < 6) return; g_pps = g_r->ui[220] == 2;
    for (int i = 0; i < np; i++) { padcap(c, (u32)ic, (u32)ic, (u32)ic, pd[i].b);
        for (s32 y = 0; y < ic; y++) for (s32 x = 0; x < ic; x++) { s32 X = pd[i].x + x, Y = pd[i].y + y; u32 v = c[y * ic + x]; f32 a = (v >> 24) / 255.0f; if (a <= 0 || X < 0 || Y < 0 || X >= W || Y >= H) continue;
            u8 *q = px + (Y * W + X) * 4; for (int k = 0; k < 3; k++) q[k] = (u8)((v >> (16 - k * 8) & 255) * a + q[k] * (1 - a)); q[3] = (u8)(255 * a + q[3] * (1 - a)); } } }
static void roster_draw(s32 cw, s32 ch) {
    static GLuint prog, tex; static GLint u_r, u_t; static u32 sig; static s32 W, H; static u32 *bits; static u8 *px; static void *dc, *bm, *fbig, *fmid, *fsmall;
    if (!g_r || g_scr[2] <= 0 || g_scr[3] <= 0) return; u32 t0 = g_r->ui[16]; if (!t0 || (s32)(GetTickCount() - t0) > 400) return; if (g_r->ui[18] && g_r->ui[18] != 0xE3366B5Du && !lobby_join()) return;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\nvoid main() { o = texture(t, uv); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog); u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); }
    if (prog == 0xFFFFFFFF) return;
    f32 sy = g_scr[3] / 480.0f, sx = g_scr[2] / 640.0f;
    f32 X0 = g_scr[0] + RO_BX * sx, Y1 = g_scr[1] + g_scr[3] - RO_BY * sy;
    s32 w = (s32)(RO_BW * sx + 0.5f), h = (s32)(RO_BH * sy + 0.5f); if (w < 60 || h < 40 || w > 4000 || h > 3000) return;
    if (w != W || h != H) {
        if (dc) DeleteDC(dc); if (fbig) DeleteObject(fbig); if (fmid) DeleteObject(fmid); if (fsmall) DeleteObject(fsmall); if (bm) DeleteObject(bm);
        W = w; H = h; sig = 0; bits = 0; dc = CreateCompatibleDC(0); PF_BMIH bi = {sizeof bi, w, -h, 1, 32, 0, 0, 0, 0, 0, 0}; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0);
        fbig = CreateFontA(-(s32)(18 * sy), 0, 0, 0, 800, 0, 0, 0, 0, 0, 0, 4, 0, "Arial"); fmid = CreateFontA(-(s32)(15 * sy), 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4, 0, "Arial");
        fsmall = CreateFontA(-(s32)(11 * sy), 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4, 0, "Arial");
        if (bm) SelectObject(dc, bm); SetBkMode(dc, 1); SetTextColor(dc, 0xFFFFFF);
        if (px) VirtualFree(px, 0, 0x8000); px = VirtualAlloc(0, (u32)w * (u32)h * 4, 0x3000, 4); }
    if (!bits || !px) return;
    int slot[4], ns = 0; u32 nready = 0, njoined = 0;
    for (int i = 0; i < 8; i++) { u32 f = g_r->ui[32 + i * 8]; if (!(f & 1)) continue; njoined++; if (f & 0x20) nready++; if (ns < 4) slot[ns++] = i; }
    u32 phase = ns < 4 ? GetTickCount() / 450 % 4 : 0;
    u32 pkind = g_r->ui[220], sg = 7 + pkind * 5501 + phase * 977 + g_r->ui[19] * 7919 + g_r->ui[101] * 104729; for (int i = 0; i < 64; i++) sg = sg * 31 + g_r->ui[32 + i];   /* ui[19]: the hero prompt (input.c class_screen) */
    if (!tex) { glGenTextures(1, &tex); sig = 0; }
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex);
    if (sg != sig) { sig = sg;
        static const char *const cn[5] = {"Tex", "Brutus", "Hawk", "Flint", "Choosing..."};
        RoPad pd[8]; int np = 0; s32 ic = (s32)(14 * sy); RoInk ink[24]; int ni = 0; s32 namew[4] = {0, 0, 0, 0};
        for (s32 i = 0; i < W * H; i++) bits[i] = 0;
        s32 top = (s32)(40 * sy), cardh = (s32)(64 * sy), gap = (s32)(9 * sy), pad = (s32)(10 * sx), tx = pad + (s32)(12 * sx);
        ro_text(dc, fbig, ink, &ni, pad, (s32)(10 * sy), (s32)(18 * sy), "SQUAD", 0.80f, 0.93f, 1.0f);
        for (int r = 0; r < 4; r++) { s32 y = top + r * (cardh + gap);
            if (r >= ns) { char t[32] = "Searching for players"; int q = 21; for (u32 k = 0; k < phase; k++) t[q++] = '.'; t[q] = 0;
                ro_text(dc, fsmall, ink, &ni, tx, y + (cardh - (s32)(11 * sy)) / 2, (s32)(11 * sy), t, 0.55f, 0.72f, 0.90f); continue; }
            u32 *pw = g_r->ui + 32 + slot[r] * 8;
            char nm[17]; for (int k = 0; k < 16; k++) nm[k] = (char)(pw[3 + k / 4] >> (k % 4 * 8)); nm[16] = 0;
            ro_text(dc, fmid, ink, &ni, tx, y + (s32)(8 * sy), (s32)(15 * sy), nm, 1.0f, 1.0f, 1.0f); { s32 sz[2] = {0, 0}; int nl = 0; while (nm[nl]) nl++; GetTextExtentPoint32A(dc, nm, nl, sz); namew[r] = sz[0]; }
            char sub[48]; int q = 0; const char *c = cn[pw[2] < 4 ? pw[2] : 4]; while (*c) sub[q++] = *c++;
            if (pw[0] & 0x200) { const char *h2 = "  |  HOST"; while (*h2) sub[q++] = *h2++; }
            if (pw[0] & 0x100) { const char *h2 = "  |  YOU"; while (*h2) sub[q++] = *h2++; }
            sub[q] = 0; ro_text(dc, fsmall, ink, &ni, tx, y + (s32)(28 * sy), (s32)(11 * sy), sub, 0.62f, 0.82f, 1.0f);
            int rd = (pw[0] & 0x20) != 0;
            ro_text(dc, fsmall, ink, &ni, tx, y + (s32)(44 * sy), (s32)(11 * sy), rd ? "READY" : "NOT READY", rd ? 0.45f : 1.0f, rd ? 1.0f : 0.76f, rd ? 0.50f : 0.22f); }
        { char f[32]; int q = 0; f[q++] = (char)('0' + nready); const char *a2 = " of "; while (*a2) f[q++] = *a2++; f[q++] = (char)('0' + njoined); a2 = " ready"; while (*a2) f[q++] = *a2++; f[q] = 0;
          u32 hp = g_r->ui[19]; int fl = (hp & 0x100) != 0; s32 yc = H - (s32)((pkind ? 52 : 40) * sy);   /* Dec 9: ready waits for a hero (fl: a ready press was just held back); the prompt takes the count's line */
          if (g_r->ui[101]) ro_text(dc, fsmall, ink, &ni, pad, yc, (s32)(11 * sy), "Everyone is ready - starting...", 0.45f, 1.0f, 0.50f);
          else if ((hp & 4) && njoined == 1 && solo_on()) ro_text(dc, fsmall, ink, &ni, pad, yc, (s32)(11 * sy), "Press S to start alone", 0.45f, 1.0f, 0.50f);
          else if (!(hp & 3)) ro_text(dc, fsmall, ink, &ni, pad, yc, (s32)(11 * sy), f, 0.80f, 0.93f, 1.0f);
          else ro_text(dc, fsmall, ink, &ni, pad, yc, (s32)(11 * sy), (hp & 3) == 2 ? "Hero taken - pick another" : "Pick a hero to ready up",
                              1.0f, fl ? 0.35f : 0.76f, fl ? 0.30f : 0.22f);
          ro_text(dc, fsmall, ink, &ni, pad, H - (s32)((pkind ? 36 : 24) * sy), (s32)(11 * sy), hp & 4 ? "Enter: not ready   H: hero   C: loadout" : "H: hero   C: edit loadout   Enter: ready", 0.62f, 0.82f, 1.0f);
          if (pkind) { s32 x = pad, y = H - (s32)(19 * sy), th = (s32)(11 * sy); x = ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, 3, "Hero"); x = ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, 2, "Loadout"); ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, 0, hp & 4 ? "Not ready" : "Ready"); } }
        GdiFlush();
        for (s32 i = 0; i < W * H * 4; i++) px[i] = 0;
        ro_fill(px, W, H, 0, 0, W, H, 0.015f, 0.04f, 0.09f, 0.88f);                                           /* the panel */
        ro_box(px, W, H, 0, 0, W, H, 0.35f, 0.65f, 0.95f, 0.55f); ro_fill(px, W, H, 0, 0, W, (s32)(2 * sy) + 1, 0.35f, 0.75f, 1.0f, 1.0f);   /* its edge, a bright top */
        ro_fill(px, W, H, pad, (s32)(33 * sy), W - pad, (s32)(33 * sy) + (s32)(1.5f * sy) + 1, 0.45f, 0.75f, 1.0f, 0.8f);   /* under SQUAD */
        for (int r = 0; r < 4; r++) { s32 y = top + r * (cardh + gap);
            if (r >= ns) { ro_fill(px, W, H, pad, y, W - pad, y + cardh, 0.02f, 0.07f, 0.20f, 0.45f); ro_box(px, W, H, pad, y, W - pad, y + cardh, 0.40f, 0.60f, 0.85f, 0.35f); continue; }
            u32 f = g_r->ui[32 + slot[r] * 8]; int rd = (f & 0x20) != 0, me = (f & 0x100) != 0;
            ro_fill(px, W, H, pad, y, W - pad, y + cardh, 0.04f, me ? 0.22f : 0.16f, me ? 0.50f : 0.40f, 0.78f);
            ro_box(px, W, H, pad, y, W - pad, y + cardh, 0.50f, 0.80f, 1.0f, me ? 0.9f : 0.6f);
            ro_fill(px, W, H, pad + 1, y + 1, pad + (s32)(4 * sx) + 1, y + cardh - 1, rd ? 0.25f : 0.95f, rd ? 0.85f : 0.65f, rd ? 0.35f : 0.15f, 1.0f);
            if (rd) {   /* Dec 14 (user): a green check mark beside the gamer tag; two thick lines, smooth edges */
                f32 sz = 15 * sy, cx = tx + namew[r] + 7 * sx, cy = y + 8 * sy; if (cx + sz > W - pad - 2) cx = W - pad - 2 - sz;
                f32 ax = cx + 0.10f * sz, ay = cy + 0.55f * sz, bx = cx + 0.38f * sz, by = cy + 0.85f * sz, ex = cx + 0.95f * sz, ey = cy + 0.15f * sz, th = 0.11f * sz;
                for (s32 yy = (s32)cy - 2; yy < (s32)(cy + sz) + 3; yy++) for (s32 xx = (s32)cx - 2; xx < (s32)(cx + sz) + 3; xx++) { f32 d2 = 1e9f;
                    for (int k = 0; k < 2; k++) { f32 x0 = k ? bx : ax, y0 = k ? by : ay, vx = (k ? ex : bx) - x0, vy = (k ? ey : by) - y0, q = ((xx + 0.5f - x0) * vx + (yy + 0.5f - y0) * vy) / (vx * vx + vy * vy); if (q < 0) q = 0; if (q > 1) q = 1;
                        f32 dx = xx + 0.5f - x0 - q * vx, dy = yy + 0.5f - y0 - q * vy, dd = dx * dx + dy * dy; if (dd < d2) d2 = dd; }
                    f32 al = th + 0.5f - ms_sqrt(d2); if (al > 1) al = 1; if (al > 0) ro_fill(px, W, H, xx, yy, xx + 1, yy + 1, 0.25f, 1.0f, 0.35f, al); } } }
        for (s32 y = 0; y < H; y++) for (s32 x = 0; x < W; x++) {   /* the text, coloured by line */
            u32 c = bits[y * W + x] >> 8 & 255; if (!c) continue; f32 k = c / 255.0f, r = 1, g = 1, b = 1;
            for (int j = 0; j < ni; j++) if (y >= ink[j].y0 && y < ink[j].y1 && x >= ink[j].x0) { r = ink[j].r; g = ink[j].g; b = ink[j].b; break; }
            u8 *q = px + (y * W + x) * 4; f32 da = q[3] / 255.0f;
            q[0] = (u8)((r * k + q[0] / 255.0f * (1 - k)) * 255); q[1] = (u8)((g * k + q[1] / 255.0f * (1 - k)) * 255); q[2] = (u8)((b * k + q[2] / 255.0f * (1 - k)) * 255); q[3] = (u8)((k + da * (1 - k)) * 255); }
        ro_pad_blit(px, W, H, pd, np, ic);
        glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        glTexImage2D(0x0DE1, 0, 0x8058, W, H, 0, 0x1908, 0x1401, px); }
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); glUniform1i(u_t, 0);
    X0 = (f32)(s32)X0; Y1 = (f32)(s32)Y1;
    glUniform4f(u_r, X0 / cw * 2.0f - 1.0f, (Y1 - H) / ch * 2.0f - 1.0f, (X0 + W) / cw * 2.0f - 1.0f, Y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }

/* Dec 8: the EDIT CLASS panel over the lab (input.c class_screen: RING ui[20] = tick | 1 while open, ui[21] hero, ui[22] selected slot,
   ui[23] / ui[24] the two weapons, ui[25] online). */
/* Dec 8 (user): the PROFILES screen's "R  Rename" hint, beside the game's Select / Back hints (RING ui[39] = tick while that screen is open) */
static void rn_hint_draw(s32 cw, s32 ch) {
    if (!g_r || g_scr[2] <= 0 || g_scr[3] <= 0) return; u32 t0 = g_r->ui[39]; if (!t0 || (s32)(GetTickCount() - t0) > 400) return;
    static GLuint prog, tex; static GLint u_r, u_t; static s32 built_h, TW, TH; static void *dc, *bm, *font; static u32 *bits;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\nvoid main() { o = texture(t, uv); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog); u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); }
    if (prog == 0xFFFFFFFF) return;
    f32 sy = g_scr[3] / 480.0f, sx = g_scr[2] / 640.0f;
    if (built_h != g_scr[3]) { built_h = g_scr[3];
        /* Dec 8 (user): an R key cap like the game's Esc / E icons (15x16 game px), then "Rename"; where the game's "New Profile" hint was (312, 410) */
        const char *txt = "Rename"; int L = 6; s32 fh = (s32)(17 * sy); if (fh < 10) fh = 10; s32 KW = (s32)(15 * sx + 0.5f), KH = (s32)(16 * sy + 0.5f), GAP = (s32)(4 * sx + 0.5f);
        if (!dc) dc = CreateCompatibleDC(0); if (font) DeleteObject(font); font = CreateFontA(-fh, 0, 0, 0, 800, 0, 0, 0, 0, 0, 0, 4, 0, "Arial"); SelectObject(dc, font);
        s32 sz[2] = {0, 0}; GetTextExtentPoint32A(dc, txt, L, sz); TW = KW + GAP + sz[0] + 4; TH = (sz[1] > KH ? sz[1] : KH) + 4;
        if (bm) DeleteObject(bm); PF_BMIH bi = {sizeof bi, TW, -TH, 1, 32, 0, 0, 0, 0, 0, 0}; bits = 0; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0); if (!bm || !bits) return;
        SelectObject(dc, bm); for (s32 i = 0; i < TW * TH; i++) bits[i] = 0; SetBkMode(dc, 1); SetTextColor(dc, 0x00FFFFFF); TextOutA(dc, KW + GAP, (TH - sz[1]) / 2, txt, L); GdiFlush();
        for (s32 i = 0; i < TW * TH; i++) { u32 c = bits[i] & 0xFF; bits[i] = c << 24 | 0x8F << 16 | 0xD4 << 8 | 0xFF; }   /* the game's hint blue (BGRA) */
        { char kb[8]; keycap(bits + ((TH - KH) / 2) * TW, (u32)TW, (u32)KW, (u32)KH, key_cap(0x52, kb)); }
        if (!tex) { glGenTextures(1, &tex); glBindTexture(0x0DE1, tex); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F); }
        glBindTexture(0x0DE1, tex); glTexImage2D(0x0DE1, 0, 0x8058, TW, TH, 0, 0x80E1, 0x1401, bits); }
    if (!tex || TW <= 0) return;
    f32 X0 = (f32)(s32)(g_scr[0] + 312.0f * sx), Y1 = (f32)(s32)(g_scr[1] + g_scr[3] - 408.0f * sy);
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex); glUniform1i(u_t, 0);
    glUniform4f(u_r, X0 / cw * 2.0f - 1.0f, (Y1 - TH) / ch * 2.0f - 1.0f, (X0 + TW) / cw * 2.0f - 1.0f, Y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }
static void class_draw(s32 cw, s32 ch) {
    static GLuint prog, tex; static GLint u_r, u_t; static u32 sig; static s32 W, H; static u32 *bits; static u8 *px; static void *dc, *bm, *fbig, *fmid, *fsmall;
    if (!g_r || g_scr[2] <= 0 || g_scr[3] <= 0) return; u32 t0 = g_r->ui[20], tp = g_r->ui[27], tr = g_r->ui[28]; int pk = tp && (s32)(GetTickCount() - tp) < 400, rn = tr && (s32)(GetTickCount() - tr) < 400;   /* rn: RENAME PROFILE (input.c rn_screen) */
    if (rn) pk = 0; if (!pk && !rn && (!t0 || (s32)(GetTickCount() - t0) > 400)) return;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\nvoid main() { o = texture(t, uv); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog); u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); }
    if (prog == 0xFFFFFFFF) return;
    f32 sy = g_scr[3] / 480.0f, sx = g_scr[2] / 640.0f;
    f32 X0 = g_scr[0] + 24.0f * sx, Y1 = g_scr[1] + g_scr[3] - 268.0f * sy;
    s32 w = (s32)(372 * sx + 0.5f), h = (s32)(126 * sy + 0.5f); if (w < 60 || h < 40 || w > 4000 || h > 3000) return;
    if (w != W || h != H) {
        if (dc) DeleteDC(dc); if (fbig) DeleteObject(fbig); if (fmid) DeleteObject(fmid); if (fsmall) DeleteObject(fsmall); if (bm) DeleteObject(bm);
        W = w; H = h; sig = 0; bits = 0; dc = CreateCompatibleDC(0); PF_BMIH bi = {sizeof bi, w, -h, 1, 32, 0, 0, 0, 0, 0, 0}; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0);
        fbig = CreateFontA(-(s32)(16 * sy), 0, 0, 0, 800, 0, 0, 0, 0, 0, 0, 4, 0, "Arial"); fmid = CreateFontA(-(s32)(14 * sy), 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4, 0, "Arial");
        fsmall = CreateFontA(-(s32)(11 * sy), 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4, 0, "Arial");
        if (bm) SelectObject(dc, bm); SetBkMode(dc, 1); SetTextColor(dc, 0xFFFFFF);
        if (px) VirtualFree(px, 0, 0x8000); px = VirtualAlloc(0, (u32)w * (u32)h * 4, 0x3000, 4); }
    if (!bits || !px) return;
    u32 hero = g_r->ui[21] & 3, sel = g_r->ui[22] & 1, wa = g_r->ui[23], wb = g_r->ui[24], onl = g_r->ui[25];
    u32 pkind = g_r->ui[220], sg = 11 + pkind * 5501 + hero * 7 + sel * 131 + wa * 1009 + wb * 30011 + onl * 7 + (u32)pk * 900001;
    char rold[17], rnew[17]; u32 rinfo = g_r->ui[29]; for (int i = 0; i < 16; i++) { rold[i] = (char)(g_r->ui[30 + i / 4] >> (i % 4 * 8)); rnew[i] = (char)(g_r->ui[34 + i / 4] >> (i % 4 * 8)); } rold[16] = rnew[16] = 0;
    if (rn) { sg = 77 + rinfo * 31; for (int i = 0; i < 16; i++) sg = sg * 131 + (u8)rold[i] * 7 + (u8)rnew[i]; sg = (sg | 1) + ((GetTickCount() / 400) & 1) * 2; }
    if (!tex) { glGenTextures(1, &tex); sig = 0; }
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex);
    if (sg != sig) { sig = sg;
        static const char *const hn[4] = {"TEX", "BRUTUS", "HAWK", "FLINT"};
        static const char *const wn[27] = {"MNR-7 Bio", "Confed LZR-10", "Saryl-23", "Jax-iP", "Foley 356 Tact", "Kman Auto", "A10 Bioreactive", "Feral Cutter", "Ion Beamer", "iKhan-GPL", "Confed LZR-23", "Saryl-45", "Rail RVR", "Jax-iR", "L-Shot-50", "Bower 20", "MK-ASLT", "L-Shot-75", "A50 Bioreactive", "Confed LZR-50", "Sweeper V", "Saryl-99", "Rail CLVR", "Jax-iC", "RVG50 Minigun", "PU Cutter", "Therm Sweeper"};
        static u32 trz; static int rz; if (GetTickCount() - trz > 2000) { trz = GetTickCount(); rz = GetFileAttributesA("razorback.txt") != 0xFFFFFFFF; }   /* the Razorback replaces the MK-ASLT */
        RoPad pd[8]; int np = 0; s32 ic = (s32)(14 * sy); RoInk ink[24]; int ni = 0; for (s32 i = 0; i < W * H; i++) bits[i] = 0;
        s32 pad = (s32)(12 * sx), rowh = (s32)(26 * sy), r0 = (s32)(32 * sy);
        char t[48] = "EDIT LOADOUT  -  "; int q = 17; if (pk) { const char *h0 = "CHOOSE HERO  -  < "; q = 0; while (*h0) t[q++] = *h0++; } for (const char *c = hn[hero]; *c; c++) t[q++] = *c; if (pk) { t[q++] = ' '; t[q++] = '>'; } t[q] = 0;
        if (rn) { q = 0; const char *h0 = "RENAME PROFILE"; while (*h0) t[q++] = *h0++; t[q] = 0; }
        ro_text(dc, fbig, ink, &ni, pad, (s32)(7 * sy), (s32)(16 * sy), t, 0.80f, 0.93f, 1.0f);
        if (rn) { char v[40]; int j = 0; const char *a = "<   "; if ((rinfo >> 8 & 255) > 1) while (*a) v[j++] = *a++; for (const char *c = rold; *c; c++) v[j++] = *c; a = "   >"; if ((rinfo >> 8 & 255) > 1) while (*a) v[j++] = *a++; v[j] = 0;
            char v2[24]; j = 0; for (const char *c = rnew; *c; c++) v2[j++] = *c; if ((GetTickCount() / 400) & 1) v2[j++] = '_'; v2[j] = 0;
            for (int r = 0; r < 2; r++) { s32 y = r0 + r * (rowh + (s32)(4 * sy));
                ro_text(dc, fsmall, ink, &ni, pad + (s32)(6 * sx), y + (s32)(7 * sy), (s32)(11 * sy), r ? "NEW NAME" : "PROFILE", 0.62f, 0.82f, 1.0f);
                ro_text(dc, fmid, ink, &ni, pad + (s32)(110 * sx), y + (s32)(5 * sy), (s32)(14 * sy), r ? v2 : v, 1.0f, 1.0f, 1.0f); } }
        else if (pk) { static const char *const carry[4][2] = {{"Rifle or cannon", "Rifle or cannon"}, {"Rifle", "Rifle or cannon"}, {"Rifle", "Pistol"}, {"Rifle", "Pistol"}};
            for (int r = 0; r < 2; r++) { s32 y = r0 + r * (rowh + (s32)(4 * sy));
                ro_text(dc, fsmall, ink, &ni, pad + (s32)(6 * sx), y + (s32)(7 * sy), (s32)(11 * sy), r ? "SECONDARY" : "PRIMARY", 0.62f, 0.82f, 1.0f);
                ro_text(dc, fmid, ink, &ni, pad + (s32)(110 * sx), y + (s32)(5 * sy), (s32)(14 * sy), carry[hero][r], 0.85f, 0.9f, 1.0f); } }
        else for (int r = 0; r < 2; r++) { s32 y = r0 + r * (rowh + (s32)(4 * sy));
            ro_text(dc, fsmall, ink, &ni, pad + (s32)(6 * sx), y + (s32)(7 * sy), (s32)(11 * sy), r ? "SECONDARY" : "PRIMARY", 0.62f, 0.82f, 1.0f);
            u32 k = r ? wb : wa; char wt[40]; int j = 0; const char *a = "<   "; while (*a) wt[j++] = *a++; for (const char *c = k == 16 && rz ? "Razorback" : k < 27 ? wn[k] : "?"; *c; c++) wt[j++] = *c; a = "   >"; while (*a) wt[j++] = *a++; wt[j] = 0;
            ro_text(dc, fmid, ink, &ni, pad + (s32)(110 * sx), y + (s32)(5 * sy), (s32)(14 * sy), wt, r == (int)sel ? 1.0f : 0.85f, r == (int)sel ? 1.0f : 0.9f, 1.0f); }
        if (pkind && !rn) { s32 x = pad, y = H - (s32)(18 * sy), th = (s32)(11 * sy);
            x = ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, pk ? 12 : 10, 0); x = ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, pk ? 13 : 11, pk ? "Switch hero" : "Slot");
            if (!pk) { x = ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, 12, 0); x = ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, 13, "Weapon"); }
            x = ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, 0, pk ? "Confirm" : "Done"); if (pk) ro_pad(dc, fsmall, ink, &ni, pd, &np, x, y, th, ic, 1, "Cancel"); }
        ro_text(dc, fsmall, ink, &ni, pad, H - (s32)((pkind && !rn ? 34 : 18) * sy), (s32)(11 * sy), rn ? ((rinfo >> 16 & 255) == 1 ? "That name is already used - type another" : (rinfo >> 16 & 255) == 2 ? "Type a name first" : "Left/Right: profile    Enter: save    Esc: cancel") : pk ? "A/D: switch hero        Space: confirm        Esc: cancel" : onl ? "Online: not sent to other players yet - usual weapons" : "Up/Down: slot    Left/Right: weapon    C: done",
            onl ? 1.0f : 0.62f, onl ? 0.76f : 0.82f, onl ? 0.22f : 1.0f);
        GdiFlush();
        for (s32 i = 0; i < W * H * 4; i++) px[i] = 0;
        ro_fill(px, W, H, 0, 0, W, H, 0.015f, 0.04f, 0.09f, 0.90f); ro_box(px, W, H, 0, 0, W, H, 0.35f, 0.65f, 0.95f, 0.6f); ro_fill(px, W, H, 0, 0, W, (s32)(2 * sy) + 1, 0.35f, 0.75f, 1.0f, 1.0f);
        for (int r = 0; r < 2; r++) { s32 y = r0 + r * (rowh + (s32)(4 * sy)); int on = rn ? r == 1 : !pk && r == (int)sel;
            ro_fill(px, W, H, pad, y, W - pad, y + rowh, 0.04f, on ? 0.22f : 0.12f, on ? 0.50f : 0.28f, on ? 0.85f : 0.6f); if (on) ro_box(px, W, H, pad, y, W - pad, y + rowh, 0.5f, 0.8f, 1.0f, 0.9f); }
        for (s32 y = 0; y < H; y++) for (s32 x = 0; x < W; x++) {
            u32 c = bits[y * W + x] >> 8 & 255; if (!c) continue; f32 k = c / 255.0f, r = 1, g = 1, b = 1;
            for (int j = 0; j < ni; j++) if (y >= ink[j].y0 && y < ink[j].y1 && x >= ink[j].x0) { r = ink[j].r; g = ink[j].g; b = ink[j].b; }
            u8 *q2 = px + (y * W + x) * 4; f32 da = q2[3] / 255.0f;
            q2[0] = (u8)((r * k + q2[0] / 255.0f * (1 - k)) * 255); q2[1] = (u8)((g * k + q2[1] / 255.0f * (1 - k)) * 255); q2[2] = (u8)((b * k + q2[2] / 255.0f * (1 - k)) * 255); q2[3] = (u8)((k + da * (1 - k)) * 255); }
        ro_pad_blit(px, W, H, pd, np, ic);
        glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        glTexImage2D(0x0DE1, 0, 0x8058, W, H, 0, 0x1908, 0x1401, px); }
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); glUniform1i(u_t, 0);
    X0 = (f32)(s32)X0; Y1 = (f32)(s32)Y1;
    glUniform4f(u_r, X0 / cw * 2.0f - 1.0f, (Y1 - H) / ch * 2.0f - 1.0f, (X0 + W) / cw * 2.0f - 1.0f, Y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }

/* ---- Dec 15: the update box of the menus (update.h, input.c upd_poll): ui[237] = tick while a menu shows it, ui[232] 1 newest / 2 newer one there / 3 could not ask,
   ui[234..235] its number; a click on the green button counts up ui[236]; ui[238] 1 = the game is closing for it, 2 = not an installed copy. */
#include "version.h"
#define UP_BX 474.0f
#define UP_BY 18.0f
#define UP_BW 148.0f
#define UP_BH 46.0f
static int g_upd_hover;
static int upd_shown(void) { u32 t = g_r ? g_r->ui[237] : 0; return t && (s32)(GetTickCount() - t) < 400; }
int gl_upd_mouse(u32 m, s32 cx, s32 cy) {   /* 1 = the arrow is on the button */
    if (!upd_shown() || g_present_movie || g_scr[2] <= 0 || g_scr[3] <= 0) { g_upd_hover = 0; return 0; }
    f32 x = (cx - g_scr[0]) * 640.0f / g_scr[2], y = (cy - (g_scr[5] - g_scr[1] - g_scr[3])) * 480.0f / g_scr[3];
    int on = x >= UP_BX && x <= UP_BX + UP_BW && y >= UP_BY + 20 && y <= UP_BY + UP_BH; g_upd_hover = on; if (on && m == 0x0201 && g_r->ui[232] == 2) g_r->ui[236]++;
    return on; }
static void upd_draw(s32 cw, s32 ch) {
    static GLuint prog, tex; static GLint u_r, u_t; static u32 sig; static s32 W, H; static u32 *bits; static void *dc, *bm, *fa, *fb;
    if (!upd_shown() || g_scr[2] <= 0 || g_scr[3] <= 0) return;
    if (!prog) {
        GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; in vec2 uv; out vec4 o;\nvoid main() { o = texture(t, uv); }\n");
        if (!vs || !fs) { prog = 0xFFFFFFFF; return; }
        prog = glCreateProgram(); glAttachShader(prog, vs); glAttachShader(prog, fs); glBindFragDataLocation(prog, 0, "o"); glLinkProgram(prog); u_r = glGetUniformLocation(prog, "r"); u_t = glGetUniformLocation(prog, "t"); }
    if (prog == 0xFFFFFFFF) return;
    f32 sy = g_scr[3] / 480.0f, sx = g_scr[2] / 640.0f; s32 w = (s32)(UP_BW * sx + 0.5f), h = (s32)(UP_BH * sy + 0.5f); if (w < 40 || h < 20 || w > 2000 || h > 1000) return;
    if (w != W || h != H) { if (dc) DeleteDC(dc); if (fa) DeleteObject(fa); if (fb) DeleteObject(fb); if (bm) DeleteObject(bm);
        W = w; H = h; sig = 0; bits = 0; dc = CreateCompatibleDC(0); PF_BMIH bi = {sizeof bi, w, -h, 1, 32, 0, 0, 0, 0, 0, 0}; bm = CreateDIBSection(dc, &bi, 0, (void **)&bits, 0, 0); if (bm) SelectObject(dc, bm);
        fa = CreateFontA(-(s32)(11.5f * sy), 0, 0, 0, 700, 0, 0, 0, 0, 0, 0, 4, 0, "Arial"); fb = CreateFontA(-(s32)(14 * sy), 0, 0, 0, 800, 0, 0, 0, 0, 0, 0, 4, 0, "Arial"); SetBkMode(dc, 1); SetTextColor(dc, 0xFFFFFF); }
    if (!bits) return; u32 st = g_r->ui[232], bz = g_r->ui[238]; int hov = g_upd_hover && st == 2; if (!tex) { glGenTextures(1, &tex); sig = 0; }
    u32 s = 1 + st * 7 + bz * 31 + (u32)hov * 101 + g_r->ui[234] * 13 + g_r->ui[235] * 17 + g_pctl * 1009 + g_pps * 2003; if (!s) s = 1;
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex);
    if (s != sig) { sig = s; char t[64]; int n = 0; const char *a = bz == 1 ? "Closing the game to update" : bz == 2 ? "Only in an installed copy" : st == 2 ? "Update available: v" : st == 1 ? "Up to date: v" : st == 3 ? "No update info: v" : "Checking: v"; while (*a) t[n++] = *a++;
        if (!bz) { if (st == 2) for (int i = 0; i < 8; i++) { char c = (char)(g_r->ui[234 + i / 4] >> (i % 4 * 8)); if (c) t[n++] = c; } if (st != 2) for (a = BF_VER_STR; *a; a++) t[n++] = *a; }
        const char *b = st == 2 && g_pctl ? (g_pps ? "UPDATE NOW (hold Share)" : "UPDATE NOW (hold View)") : "UPDATE NOW"; int L = 0; while (b[L]) L++;
        for (s32 i = 0; i < W * H; i++) bits[i] = 0; s32 sz[2], by = (s32)(20 * sy);
        SelectObject(dc, fa); GetTextExtentPoint32A(dc, t, n, sz); TextOutA(dc, (W - sz[0]) / 2, (by - sz[1]) / 2, t, n);
        SelectObject(dc, st == 2 && g_pctl ? fa : fb); GetTextExtentPoint32A(dc, b, L, sz); TextOutA(dc, (W - sz[0]) / 2, by + (H - by - sz[1]) / 2, b, L); GdiFlush();
        f32 R = 5 * sy; u32 fr = st == 2 ? (hov ? 48 : 30) : 84, fg = st == 2 ? (hov ? 190 : 158) : 88, fb_ = st == 2 ? (hov ? 84 : 62) : 94, ink = st == 2 ? 255 : 168;
        for (s32 y = 0; y < H; y++) for (s32 x = 0; x < W; x++) { u32 c = bits[y * W + x] >> 8 & 255; u32 o;
            if (y < by) { u32 bg = 130, al = bg + (255 - bg) * c / 255, v = 255 * c / 255, vr = st == 2 ? v * 150 / 255 : v * 200 / 255, vg = st == 2 ? v : v * 205 / 255, vb = st == 2 ? v * 165 / 255 : v * 212 / 255; o = al << 24 | vr << 16 | vg << 8 | vb; }   /* the line above: a dark strip */
            else { f32 fx = x + 0.5f, fy = y - by + 0.5f, BH = (f32)(H - by), dx = fx < R ? R - fx : fx > W - R ? fx - (W - R) : 0, dy = fy < R ? R - fy : fy > BH - R ? fy - (BH - R) : 0, d = R - ms_sqrt(dx * dx + dy * dy) + 0.5f; u32 al = d <= 0 ? 0 : d >= 1 ? 255 : (u32)(d * 255);
                f32 sh = 1.12f - 0.28f * fy / BH; u32 r = (u32)(fr * sh), g = (u32)(fg * sh), b2 = (u32)(fb_ * sh); r += (ink - r) * c / 255; g += (ink - g) * c / 255; b2 += (ink - b2) * c / 255; if (c == 0 && (r > 255 || g > 255)) { r &= 255; g = 255; } o = al << 24 | (r & 255) << 16 | (g > 255 ? 255 : g) << 8 | (b2 & 255); }
            bits[y * W + x] = o; }
        glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
        glTexImage2D(0x0DE1, 0, 0x8058, W, H, 0, 0x80E1, 0x1401, bits); }
    f32 X0 = (f32)(s32)(g_scr[0] + UP_BX * sx), Y1 = (f32)(s32)(g_scr[1] + g_scr[3] - UP_BY * sy);
    glViewport(0, 0, cw, ch); glUseProgram(prog); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303); glUniform1i(u_t, 0);
    glUniform4f(u_r, X0 / cw * 2.0f - 1.0f, (Y1 - H) / ch * 2.0f - 1.0f, (X0 + W) / cw * 2.0f - 1.0f, Y1 / ch * 2.0f - 1.0f);
    glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; }
static void win_shot(s32 cw, s32 ch) {   /* test: winshot.txt = F12 also writes the whole window, our own screens included, to win.bmp */
    extern volatile int g_win_shot; if (!g_win_shot) return; g_win_shot = 0; if (GetFileAttributesA("winshot.txt") == 0xFFFFFFFF) return;
    u32 st = ((u32)cw * 3 + 3) & ~3u, sz = st * (u32)ch; u8 *b = VirtualAlloc(0, sz, 0x3000, 4); if (!b) return; glBindFramebuffer(0x8CA8, 0); glBindBuffer(0x88EB, 0); glReadPixels(0, 0, cw, ch, 0x80E0 /* BGR */, 0x1401, b);
    u8 hd[54]; zero(hd, 54); hd[0] = 'B'; hd[1] = 'M'; *(u32 *)(hd + 2) = 54 + sz; *(u32 *)(hd + 10) = 54; *(u32 *)(hd + 14) = 40; *(s32 *)(hd + 18) = cw; *(s32 *)(hd + 22) = ch; *(u16 *)(hd + 26) = 1; *(u16 *)(hd + 28) = 24; *(u32 *)(hd + 34) = sz;
    HANDLE f = CreateFileA("win.bmp", 0x40000000, 0, 0, 2, 0x80, 0); if (f != (HANDLE)-1) { DWORD w; WriteFile(f, hd, 54, &w, 0); WriteFile(f, b, sz, &w, 0); CloseHandle(f); } VirtualFree(b, 0, 0x8000); }
static void present_tex(GLuint tex, u32 w, u32 h) {
    static u32 tl, stretch, noaa; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; stretch = GetFileAttributesA("pillarbox.txt") != 0xFFFFFFFF; noaa = GetFileAttributesA("noaa.txt") != 0xFFFFFFFF; }
    if (!g_pprog) {
        GLuint vs = compile(0x8B31, "#version 130\nout vec2 uv;\nvoid main() { vec2 p = vec2(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1)); uv = vec2(p.x * 0.5 + 0.5, 0.5 - p.y * 0.5); gl_Position = vec4(p, 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30,   /* FXAA (after Timothy Lottes' FXAA 3, the short console form); uv.y runs down: the Xbox's row 0 is at the top */
            "#version 130\nuniform sampler2D t; uniform vec4 rcp; in vec2 uv; out vec4 o;\n"
            "void main() {\n"
            "  vec2 c = uv; vec3 m = texture(t, c).rgb;\n"
            /* Nov 28, movies (rcp.z = 2): every Bink movie is 640x480; bilinear stretching to a PC screen looked low-res. Catmull-Rom bicubic
               (16 taps at texel centres), clamped to the 2x2 nearest texels (no halos), then light contrast-adaptive sharpening (rcp.w) */
            "  if (rcp.z > 1.5) {\n"
            "    vec2 ts = 1.0 / rcp.xy, p = c * ts - 0.5, f = fract(p), i = floor(p);\n"
            "    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);\n"
            "    vec3 s = vec3(0.0), mn = vec3(1.0), mx = vec3(0.0);\n"
            "    for (int y = 0; y < 4; y++) { float wy = y == 0 ? w0.y : y == 1 ? w1.y : y == 2 ? w2.y : w3.y;\n"
            "      for (int x = 0; x < 4; x++) { float wx = x == 0 ? w0.x : x == 1 ? w1.x : x == 2 ? w2.x : w3.x;\n"
            "        vec3 v = texture(t, (i + vec2(float(x), float(y)) - 0.5) * rcp.xy).rgb;   /* texels i-1 .. i+2 (centres at index + 0.5) */ s += v * wx * wy;\n"
            "        if ((x == 1 || x == 2) && (y == 1 || y == 2)) { mn = min(mn, v); mx = max(mx, v); } } }\n"
            "    vec3 b = clamp(s, mn, mx);\n"
            "    float lmn = dot(mn, vec3(0.299, 0.587, 0.114)), lmx = dot(mx, vec3(0.299, 0.587, 0.114));\n"
            "    float amp = sqrt(clamp(min(lmn, 1.0 - lmx) / max(lmx, 1e-4), 0.0, 1.0));\n"
            "    vec3 n4 = texture(t, c + vec2(0.0, -rcp.y)).rgb + texture(t, c + vec2(0.0, rcp.y)).rgb + texture(t, c + vec2(-rcp.x, 0.0)).rgb + texture(t, c + vec2(rcp.x, 0.0)).rgb;\n"
            "    o = vec4(clamp(b + (b - n4 * 0.25) * rcp.w * amp, 0.0, 1.0), 1.0); return; }\n"
            "  if (rcp.z > 0.5) {\n"   /* no FXAA: sharpening only */
            "    vec3 q4 = texture(t, c + vec2(0.0, -rcp.y)).rgb + texture(t, c + vec2(0.0, rcp.y)).rgb + texture(t, c + vec2(-rcp.x, 0.0)).rgb + texture(t, c + vec2(rcp.x, 0.0)).rgb;\n"
            "    o = vec4(clamp(m + (m - q4 * 0.25) * rcp.w, 0.0, 1.0), 1.0); return; }\n"
            "  vec3 L = vec3(0.299, 0.587, 0.114);\n"
            "  float nw = dot(texture(t, c + vec2(-1.0, -1.0) * rcp.xy).rgb, L), ne = dot(texture(t, c + vec2(1.0, -1.0) * rcp.xy).rgb, L);\n"
            "  float sw = dot(texture(t, c + vec2(-1.0, 1.0) * rcp.xy).rgb, L), se = dot(texture(t, c + vec2(1.0, 1.0) * rcp.xy).rgb, L), lm = dot(m, L);\n"
            "  float lmin = min(lm, min(min(nw, ne), min(sw, se))), lmax = max(lm, max(max(nw, ne), max(sw, se)));\n"
            "  vec2 d = vec2(-((nw + ne) - (sw + se)), (nw + sw) - (ne + se));\n"
            "  float dr = max((nw + ne + sw + se) * 0.25 * 0.125, 1.0 / 128.0), rc = 1.0 / (min(abs(d.x), abs(d.y)) + dr);\n"
            "  d = clamp(d * rc, vec2(-8.0), vec2(8.0)) * rcp.xy;\n"
            "  vec3 a = 0.5 * (texture(t, c + d * (1.0 / 3.0 - 0.5)).rgb + texture(t, c + d * (2.0 / 3.0 - 0.5)).rgb);\n"
            "  vec3 b = a * 0.5 + 0.25 * (texture(t, c - d * 0.5).rgb + texture(t, c + d * 0.5).rgb);\n"
            "  float lb = dot(b, L); vec3 f = (lb < lmin || lb > lmax) ? a : b;\n"
            /* sharpening (contrast-adaptive, after AMD's CAS idea): the 640x480 frame is enlarged 2-3x on a PC screen and looked soft; detail is lifted
               where the local contrast is low, less on strong edges (no halos); rcp.w = strength (sharpen.txt, percent; default 60) */
            "  vec3 n4 = texture(t, c + vec2(0.0, -rcp.y)).rgb + texture(t, c + vec2(0.0, rcp.y)).rgb + texture(t, c + vec2(-rcp.x, 0.0)).rgb + texture(t, c + vec2(rcp.x, 0.0)).rgb;\n"
            "  float amp = clamp(min(lmin, 1.0 - lmax) / max(lmax, 1e-4), 0.0, 1.0);\n"
            "  o = vec4(clamp(f + (f - n4 * 0.25) * rcp.w * sqrt(amp) * 2.0, 0.0, 1.0), 1.0); }\n");
        if (!vs || !fs) { g_pprog = 0xFFFFFFFF; }
        else { g_pprog = glCreateProgram(); glAttachShader(g_pprog, vs); glAttachShader(g_pprog, fs); glBindFragDataLocation(g_pprog, 0, "o"); glLinkProgram(g_pprog);
            g_p_tex = glGetUniformLocation(g_pprog, "t"); g_p_rcp = glGetUniformLocation(g_pprog, "rcp"); glGenVertexArrays(1, &g_pvao); } }
    s32 rc[4]; GetClientRect(g_wnd, rc); s32 cw = rc[2], ch = rc[3]; if (cw <= 0 || ch <= 0) return;
    s32 dw = cw, dh = ch, dx = 0, dy = 0;
    {   /* the squeeze in the shaders is off: it left the game's own 4:3 view filling only the middle of the screen (its culling
           is 4:3). Widescreen is done in the game's camera instead (input.c cam_widen). shaderwide.txt = this squeeze again. */
        /* Milestone 99: on again by default - the game now widens only its culling (input.c), its projection stays 4:3 */
        static u32 tw, sw; if (now - tw > 1000) { tw = now; sw = GetFileAttributesA("wide.txt") != 0xFFFFFFFF && GetFileAttributesA("noshaderwide.txt") == 0xFFFFFFFF; }   /* only with the culling-only widening (wide.txt) */
        g_wide_k = (sw && !stretch && cw * 3 > ch * 4) ? (4.0f * ch) / (3.0f * cw) : 1.0f;
        g_hud_k = (!stretch && cw * 3 > ch * 4) ? (4.0f * ch) / (3.0f * cw) : 1.0f; }   /* the HUD squeeze: how much the window stretches the 4:3 frame */
    if (stretch) { if (cw * 3 > ch * 4) { dw = ch * 4 / 3; dx = (cw - dw) / 2; } else { dh = cw * 3 / 4; dy = (ch - dh) / 2; } }   /* pillarbox.txt: 4:3 with bars (the user wants none: widescreen is drawn wider instead) */
    glBindFramebuffer(0x8D40, 0); glDisable(0x0C11); glColorMask(1, 1, 1, 1);
    glViewport(0, 0, cw, ch); glClearColor(0, 0, 0, 1); glClear(0x4000);
    if (g_pprog == 0xFFFFFFFF) {   /* no shader: the old blit, into the 4:3 area */
        glBlitFramebuffer(0, 0, w, h, dx, dy + dh, dx + dw, dy, 0x4000, 0x2601); return; }
    glDisable(0x0B71); glDisable(0x0BE2); glDisable(0x0B44); glDisable(0x0B90); glDisable(0x0BC0); glDisable(0x8037);   /* depth, blend, cull, stencil, alpha test, polygon offset */
    glBlendEquation(0x8006);   /* ADD, for the overlays below: the game's last draw can leave "reverse subtract" (the performance text turned black) */
    if (!g_present_movie) { g_scr[0] = dx; g_scr[1] = dy; g_scr[2] = dw; g_scr[3] = dh; g_scr[4] = cw; g_scr[5] = ch; }   /* Milestone 103: for mouse clicks */
    glViewport(dx, dy, dw, dh); glUseProgram(g_pprog);
    glActiveTexture(0x84C0); glBindTexture(0x0DE1, tex); glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601);
    glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F);
    static f32 sharp = -1; static u32 tsh; if (sharp < 0 || now - tsh > 1000) { tsh = now; sharp = 0.6f; HANDLE fh = CreateFileA("sharpen.txt", 0x80000000, 1, 0, 3, 0x80, 0);   /* sharpen.txt: strength in percent (0 = off) */
        if (fh != (HANDLE)-1) { char sb[8] = {0}; DWORD nr = 0; ReadFile(fh, sb, 7, &nr, 0); CloseHandle(fh); u32 sv = 0; int any = 0; for (DWORD k = 0; k < nr; k++) if (sb[k] >= 0x30 && sb[k] <= 0x39) { sv = sv * 10 + sb[k] - 0x30; any = 1; } if (any) sharp = sv / 100.0f; } }
    static u32 tmv, oldmv; if (now - tmv > 1000) { tmv = now; oldmv = GetFileAttributesA("oldmovie.txt") != 0xFFFFFFFF; }   /* oldmovie.txt (live): movies bilinear again */
    glUniform1i(g_p_tex, 0); glUniform4f(g_p_rcp, 1.0f / w, 1.0f / h, g_present_movie ? (oldmv ? 1.0f : 2.0f) : noaa ? 1.0f : 0.0f, g_present_movie ? sharp * 0.5f : sharp);   /* movies: no FXAA (it softened them); bicubic + light sharpening */
    glBindVertexArray(g_pvao); glDrawArrays(4, 0, 3); glBindVertexArray(g_vao); g_curp = 0;
    perf_draw(cw, ch);
    if (!g_present_movie) ms_draw(cw, ch);   /* Dec 2: the mouse sensitivity sliders */
    if (!g_present_movie) gt_draw(cw, ch);   /* Dec 6: the gamer tag name box */
    if (!g_present_movie) lab_draw(cw, ch);   /* Dec 7: the lobby's lab scene */
    if (!g_present_movie) roster_draw(cw, ch);   /* Dec 7: the lobby roster */
    if (!g_present_movie) rn_hint_draw(cw, ch);   /* Dec 8: R  Rename on the PROFILES screen */
    if (!g_present_movie) class_draw(cw, ch);   /* Dec 8: the edit class panel */
    if (!g_present_movie) tags_draw(cw, ch);   /* Dec 14: name tags over the other players */
    if (!g_present_movie) upd_draw(cw, ch);   /* Dec 15: UPDATE NOW on the menus */
    if (!g_present_movie) hint_draw(cw, ch);   /* Dec 6: the zoom hint */
    win_shot(cw, ch);
    if (!g_present_movie && g_r->pad[58] && (s32)(now - g_r->pad[58]) >= 0 && (s32)(now - g_r->pad[58]) < 300) {   /* Dec 6: Flint's special (single player) hides the reticle behind the lock box;
            our own ring at the reticle (320, 192), its radius the shots' spread (pad[54]: 0.8 aiming .. 1.25 hip) */
        static GLuint cp_; static GLint c_r, c_a;
        if (!cp_) { GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = q * 2.0 - 1.0; gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
            GLuint fs = compile(0x8B30, "#version 130\nuniform vec4 a; in vec2 uv; out vec4 o;\nvoid main() { float d = length(uv) * a.y; float ring = 1.0 - smoothstep(0.6, 1.3, abs(d - a.x)); float dot_ = 1.0 - smoothstep(0.8, 1.6, d); float k = max(ring, dot_); float sh = 1.0 - smoothstep(1.2, 2.4, abs(d - a.x)); o = vec4(vec3(k), max(k, sh * 0.6) * a.z); }\n");
            if (vs && fs) { cp_ = glCreateProgram(); glAttachShader(cp_, vs); glAttachShader(cp_, fs); glBindFragDataLocation(cp_, 0, "o"); glLinkProgram(cp_); c_r = glGetUniformLocation(cp_, "r"); c_a = glGetUniformLocation(cp_, "a"); } }
        if (cp_) { f32 sc = g_r->pad[54] ? g_r->pad[54] / 1000.0f : 1.25f, hip = (sc - 0.8f) / 0.45f; if (hip < 0) hip = 0; if (hip > 1) hip = 1;
            f32 k = dh / 480.0f, R = (18.0f * hip + 1.2f * (1.0f - hip)) * k; if (R < 4.0f * k) R = 4.0f * k; f32 half = R + 4.0f * k, px = dx + dw * 0.5f, py = dy + dh * (1.0f - 192.0f / 480.0f);
            glViewport(0, 0, cw, ch); glUseProgram(cp_); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303);
            glUniform4f(c_a, R, half, 0.9f, 0); glUniform4f(c_r, (px - half) / cw * 2.0f - 1.0f, (py - half) / ch * 2.0f - 1.0f, (px + half) / cw * 2.0f - 1.0f, (py + half) / ch * 2.0f - 1.0f);
            glBindVertexArray(g_pvao); glDrawArrays(5, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; } }
    if (!g_present_movie) {   /* Milestone 101: the hit marker - hitmarker_img.raw (96x96 RGBA) over the reticle for 250 ms after a hit (pad[56]) */
        static GLuint hp, ht; static GLint h_r, h_a, h_t; static u32 hstate;
        u32 hit = g_r->pad[56]; s32 age = (s32)(now - hit);
        if (hit && age >= 0 && age < 250) {
            if (!hstate) { hstate = 2; HANDLE fh = CreateFileA("hitmarker_img.raw", 0x80000000, 1, 0, 3, 0x80, 0);
                if (fh != (HANDLE)-1) { static u8 img[96 * 96 * 4]; DWORD nr = 0; ReadFile(fh, img, sizeof img, &nr, 0); CloseHandle(fh);
                    GLuint vs = compile(0x8B31, "#version 130\nuniform vec4 r; out vec2 uv;\nvoid main() { vec2 q = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); uv = vec2(q.x, 1.0 - q.y); gl_Position = vec4(mix(r.xy, r.zw, q), 0.0, 1.0); }\n");
                    GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D t; uniform vec4 a; in vec2 uv; out vec4 o;\nvoid main() { vec4 c = texture(t, uv); o = vec4(c.rgb, c.a * a.x); }\n");
                    if (nr == sizeof img && vs && fs) { hp = glCreateProgram(); glAttachShader(hp, vs); glAttachShader(hp, fs); glBindFragDataLocation(hp, 0, "o"); glLinkProgram(hp);
                        h_r = glGetUniformLocation(hp, "r"); h_a = glGetUniformLocation(hp, "a"); h_t = glGetUniformLocation(hp, "t");
                        glGenTextures(1, &ht); glBindTexture(0x0DE1, ht); glTexImage2D(0x0DE1, 0, 0x8058, 96, 96, 0, 0x1908 /* RGBA */, 0x1401, img);
                        glTexParameteri(0x0DE1, 0x2800, 0x2601); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2802, 0x812F); glTexParameteri(0x0DE1, 0x2803, 0x812F); hstate = 1; } } }
            if (hstate == 1) {   /* centred on the reticle (320, 192 of the 640x480 frame), square on screen, 18 frame pixels (user: smaller than 44, then than 28); fades out */
                f32 px = dx + dw * 0.5f, py = dy + dh * (1.0f - 192.0f / 480.0f), half = 9.0f * dh / 480.0f * (1.0f + 0.15f * (1.0f - age / 250.0f));
                f32 a = age < 120 ? 1.0f : 1.0f - (age - 120) / 130.0f;
                glViewport(0, 0, cw, ch); glUseProgram(hp); glEnable(0x0BE2); glBlendFunc(0x0302, 0x0303);   /* SRC_ALPHA, ONE_MINUS_SRC_ALPHA */
                glActiveTexture(0x84C0); glBindTexture(0x0DE1, ht); glUniform1i(h_t, 0); glUniform4f(h_a, a, 0, 0, 0);
                glUniform4f(h_r, (px - half) / cw * 2.0f - 1.0f, (py - half) / ch * 2.0f - 1.0f, (px + half) / cw * 2.0f - 1.0f, (py + half) / ch * 2.0f - 1.0f);
                glBindVertexArray(g_pvao); glDrawArrays(5 /* TRIANGLE_STRIP */, 0, 4); glBindVertexArray(g_vao); glDisable(0x0BE2); g_curp = 0; } } } }
/* HD movies (Nov 28): when the game plays a Bink movie (the loader puts its name in RING pad[109..119] and bumps pad[108] on each open) and
   loader\hdmovies\<name>.mp4 exists (tools\hdmovies.py: Real-ESRGAN, 1920x1440), its frames are shown instead of the 640x480 ones. The game's
   movie keeps playing underneath (sound, timing, skipping): the HD clock starts at the first new picture after the open, frames are decoded
   in order with Media Foundation (loaded at run time; RGB32 through its video processor) up to the elapsed time, a stop of the game's movie
   (no CPU-written screen for 0.5 s) closes the file, its end restarts it (looping menu movies). nohdmovies.txt (read every second) = off. */
typedef struct { u32 a; u16 b, c; u8 d[8]; } MGUID;
static const MGUID G_MT_MAJOR = {0x48eba18e, 0xf8c9, 0x4687, {0xbf, 0x11, 0x0a, 0x74, 0xc9, 0xf9, 0x6a, 0x8f}};
static const MGUID G_MT_SUB = {0xf7e34c9a, 0x42e8, 0x4714, {0xb7, 0x4b, 0xcb, 0x29, 0xd7, 0x2c, 0x35, 0xe5}};
static const MGUID G_VIDEO = {0x73646976, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const MGUID G_RGB32 = {0x00000016, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static const MGUID G_VPROC = {0xfb394f3d, 0xccf1, 0x42ee, {0xbb, 0xb3, 0xf9, 0xb8, 0x45, 0xd5, 0x68, 0x1d}};   /* MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING */
static const MGUID G_FSIZE = {0x1652c33d, 0xd6b2, 0x4012, {0xb8, 0x34, 0x72, 0x03, 0x08, 0x49, 0xa3, 0x7d}};   /* MF_MT_FRAME_SIZE */
static const MGUID G_STRIDE = {0x644b4e48, 0x1e02, 0x4516, {0xb0, 0xeb, 0xc0, 0x1c, 0xa9, 0xd4, 0x9a, 0xc6}};  /* MF_MT_DEFAULT_STRIDE */
#define COMF(o, i) ((*(void ***)(o))[i])
typedef s32 (__stdcall *HRf)();
static const MGUID G_NV12 = {0x3231564E, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
static struct { int init; HRf createAttr, createType, createReader; s32 (__stdcall *coinit)(void *, u32); } g_mf;
static void hm_log(const char *a, const char *b, s32 v) {   /* hd_log.txt: each step of the HD movie path (first 200 lines) */
    static u32 n; if (n++ > 200) return; char t[200]; u32 q = 0; for (const char *x = a; *x && q < 120; x++) t[q++] = *x; for (const char *x = b; x && *x && q < 180; x++) t[q++] = *x;
    t[q++] = 0x20; u32 u = (u32)v; for (int s2 = 28; s2 >= 0; s2 -= 4) t[q++] = "0123456789ABCDEF"[(u >> s2) & 15]; t[q++] = 0x0D; t[q++] = 0x0A;
    HANDLE f = CreateFileA("hd_log.txt", 0x4, 1, 0, 4, 0x80, 0); if (f != (HANDLE)-1) { DWORD w; WriteFile(f, t, q, &w, 0); CloseHandle(f); } }
/* Nov 28, second design: decoding on the viewer thread made the movie choppy and the sound drop out (the game waits for the viewer's
   fences; while it decoded, the game's Bink playback and its sound fell behind). Now a worker thread opens the file and decodes NV12 frames
   (the decoder's own format: no CPU colour conversion, 4.1 MB a frame instead of 11) into a ring of 4 slots; the viewer takes the newest frame
   due, uploads the Y and UV planes and turns them into RGB in one GPU pass (BT.601 limited range, ffmpeg's default for the encode). */
#define HM_SLOTS 4
static volatile u32 g_aud_fill = 4800;   /* sound frames (48 kHz) waiting in the shared ring, set by audio_thread at each refill (HD movie A/V sync) */
IMP void WINAPI Sleep(DWORD);
IMP HANDLE WINAPI CreateThread(void *, u32, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *);
static struct {
    u32 seq, have, ri; GLuint tex, ty, tuv, fbo, prog, vao; GLint u_y, u_uv; u32 gw, gh;   /* viewer side (GL objects at gw x gh) */
    long long t0, last_call; u32 lastsum; char name[48]; char path[600]; HANDLE th;
    volatile u32 state, stop, eos, fin; volatile long long ts[HM_SLOTS]; volatile u32 full[HM_SLOTS];   /* shared with the worker */
    u8 *buf[HM_SLOTS]; u32 bcap; volatile u32 w, h, stride; volatile u32 ndec; u32 nshow;
    volatile u32 target_ms, seek_ms; long long cur_ts; u32 last_seek;   /* Dec 1: catching up after the game's movie jumps ahead */
} g_hm;
static DWORD WINAPI hm_worker(void *arg) {
    (void)arg; g_mf.coinit(0, 0);
    u16 wp[600]; u32 n = 0; while (g_hm.path[n] && n < 598) { wp[n] = (u8)g_hm.path[n]; n++; } wp[n] = 0;
    long long tq0, tq1, tqf; QueryPerformanceCounter(&tq0); QueryPerformanceFrequency(&tqf);
    void *rd = 0; s32 hr = g_mf.createReader(wp, 0, &rd);
    QueryPerformanceCounter(&tq1); hm_log("ms to create the reader ", 0, (s32)((tq1 - tq0) * 1000 / tqf));
    if (hr < 0 || !rd) { hm_log("reader failed ", g_hm.path, hr); g_hm.state = 3; g_hm.fin = 1; return 0; }
    void *mt = 0; if (g_mf.createType(&mt) >= 0 && mt) {
        ((s32 (__stdcall *)(void *, const MGUID *, const MGUID *))COMF(mt, 24))(mt, &G_MT_MAJOR, &G_VIDEO);
        ((s32 (__stdcall *)(void *, const MGUID *, const MGUID *))COMF(mt, 24))(mt, &G_MT_SUB, &G_NV12);
        hr = ((s32 (__stdcall *)(void *, u32, void *, void *))COMF(rd, 7))(rd, 0xFFFFFFFC, 0, mt); ((u32 (__stdcall *)(void *))COMF(mt, 2))(mt); } else hr = -1;
    u32 w = 0, h = 0, st = 0; void *cur = 0;
    if (hr >= 0 && ((s32 (__stdcall *)(void *, u32, void **))COMF(rd, 6))(rd, 0xFFFFFFFC, &cur) >= 0 && cur) {
        unsigned long long fs = 0; if (((s32 (__stdcall *)(void *, const MGUID *, unsigned long long *))COMF(cur, 8))(cur, &G_FSIZE, &fs) >= 0) { w = (u32)(fs >> 32); h = (u32)fs; }
        ((s32 (__stdcall *)(void *, const MGUID *, u32 *))COMF(cur, 7))(cur, &G_STRIDE, &st); ((u32 (__stdcall *)(void *))COMF(cur, 2))(cur); }
    if (hr < 0 || !w || !h || w > 4096 || h > 4096) { hm_log("NV12 refused ", 0, hr); ((u32 (__stdcall *)(void *))COMF(rd, 2))(rd); g_hm.state = 3; g_hm.fin = 1; return 0; }
    if ((s32)st < (s32)w) st = w;
    u32 need = st * h * 3 / 2;
    if (g_hm.bcap < need) { for (int k = 0; k < HM_SLOTS; k++) { if (g_hm.buf[k]) HeapFree(GetProcessHeap(), 0, g_hm.buf[k]); g_hm.buf[k] = HeapAlloc(GetProcessHeap(), 0, need); if (!g_hm.buf[k]) { g_hm.bcap = 0; g_hm.state = 3; g_hm.fin = 1; return 0; } } g_hm.bcap = need; }
    g_hm.w = w; g_hm.h = h; g_hm.stride = st; __asm__ volatile("" ::: "memory"); g_hm.state = 2; hm_log("opened ", g_hm.name, (s32)(w << 16 | h));
    QueryPerformanceCounter(&tq1); hm_log("ms to set up the decoder ", 0, (s32)((tq1 - tq0) * 1000 / tqf));
    u32 wi = 0;
    while (!g_hm.stop) {
        if (g_hm.seek_ms) {   /* Dec 1: the game's movie is far ahead: jump (to the keyframe before; older frames are skipped below) */
            u32 s = g_hm.seek_ms; g_hm.seek_ms = 0; static const MGUID gnull; struct { u16 vt, r1, r2, r3; long long v; } pv = {20 /* VT_I8 */, 0, 0, 0, (long long)s * 10000};
            s32 r = ((s32 (__stdcall *)(void *, const MGUID *, const void *))COMF(rd, 8))(rd, &gnull, &pv); hm_log("seek to ms ", 0, r < 0 ? r : (s32)s); }
        u32 k = wi % HM_SLOTS; if (g_hm.full[k]) { Sleep(1); continue; }
        u32 si = 0, fl = 0; long long ts = 0; void *smp = 0;
        hr = ((s32 (__stdcall *)(void *, u32, u32, u32 *, u32 *, long long *, void **))COMF(rd, 9))(rd, 0xFFFFFFFC, 0, &si, &fl, &ts, &smp);
        if (hr < 0 || (fl & 2)) { if (smp) ((u32 (__stdcall *)(void *))COMF(smp, 2))(smp); g_hm.eos = 1; break; }
        if (!smp) continue;
        if (ts / 10000 + 34 < (long long)g_hm.target_ms) { ((u32 (__stdcall *)(void *))COMF(smp, 2))(smp); continue; }   /* already past: not copied (fast catch-up) */
        void *buf = 0; if (((s32 (__stdcall *)(void *, void **))COMF(smp, 41))(smp, &buf) >= 0 && buf) {
            u8 *d = 0; u32 mx = 0, cl = 0; if (((s32 (__stdcall *)(void *, u8 **, u32 *, u32 *))COMF(buf, 3))(buf, &d, &mx, &cl) >= 0 && d) {
                { static u32 nf; if (nf++ < 3) { hm_log("decoded bytes ", 0, (s32)cl); hm_log("expected bytes ", 0, (s32)need); hm_log("stride ", 0, (s32)st); } }
                if (!wi) { QueryPerformanceCounter(&tq1); hm_log("ms to the first frame ", 0, (s32)((tq1 - tq0) * 1000 / tqf)); }
                if (cl >= need) { cpy(g_hm.buf[k], d, need); g_hm.ts[k] = ts; __asm__ volatile("" ::: "memory"); g_hm.full[k] = 1; wi++; g_hm.ndec++; } else { static u32 nk; if (nk++ < 3) hm_log("frame SKIPPED (too small) ", 0, (s32)cl); }
                ((s32 (__stdcall *)(void *))COMF(buf, 4))(buf); }
            ((u32 (__stdcall *)(void *))COMF(buf, 2))(buf); }
        ((u32 (__stdcall *)(void *))COMF(smp, 2))(smp); }
    ((u32 (__stdcall *)(void *))COMF(rd, 2))(rd); g_hm.fin = 1; return 0; }
/* Nov 28: the first HD movie took ~2 s before its first frame (the decoder loading and starting) - the original showed meanwhile. When Media
   Foundation starts (the boot logos), a warm-up thread opens one HD movie, decodes a frame and closes it, so later movies start at once. */
typedef struct { u32 attr, ct_lo, ct_hi, at_lo, at_hi, wt_lo, wt_hi, sz_hi, sz_lo, r0, r1; char name[260]; char alt[14]; } FINDDATA;
IMP HANDLE WINAPI FindFirstFileA(const char *, FINDDATA *); IMP BOOL WINAPI FindClose(HANDLE);
static DWORD WINAPI hm_warm(void *arg) {
    (void)arg; g_mf.coinit(0, 0); char p[600]; u32 n = GetModuleFileNameA(0, p, 500); while (n && p[n - 1] != '\\') n--; u32 base = n;
    const char *pat = "hdmovies\\*.mp4"; for (u32 k = 0; pat[k]; k++) p[n++] = pat[k]; p[n] = 0;
    FINDDATA fd; HANDLE fh = FindFirstFileA(p, &fd); if (fh == (HANDLE)-1) return 0; FindClose(fh);
    n = base; const char *mid = "hdmovies\\"; for (u32 k = 0; mid[k]; k++) p[n++] = mid[k]; for (u32 k = 0; fd.name[k] && n < 590; k++) p[n++] = fd.name[k]; p[n] = 0;
    u16 wp[600]; for (u32 k = 0; k <= n; k++) wp[k] = (u8)p[k];
    long long t0, t1, qf; QueryPerformanceCounter(&t0); QueryPerformanceFrequency(&qf);
    void *rd = 0; if (g_mf.createReader(wp, 0, &rd) < 0 || !rd) return 0;
    void *mt = 0; if (g_mf.createType(&mt) >= 0 && mt) { ((s32 (__stdcall *)(void *, const MGUID *, const MGUID *))COMF(mt, 24))(mt, &G_MT_MAJOR, &G_VIDEO);
        ((s32 (__stdcall *)(void *, const MGUID *, const MGUID *))COMF(mt, 24))(mt, &G_MT_SUB, &G_NV12);
        ((s32 (__stdcall *)(void *, u32, void *, void *))COMF(rd, 7))(rd, 0xFFFFFFFC, 0, mt); ((u32 (__stdcall *)(void *))COMF(mt, 2))(mt); }
    u32 si, fl; long long ts; void *smp = 0; ((s32 (__stdcall *)(void *, u32, u32, u32 *, u32 *, long long *, void **))COMF(rd, 9))(rd, 0xFFFFFFFC, 0, &si, &fl, &ts, &smp);
    if (smp) ((u32 (__stdcall *)(void *))COMF(smp, 2))(smp); ((u32 (__stdcall *)(void *))COMF(rd, 2))(rd);
    QueryPerformanceCounter(&t1); hm_log("warm-up done, ms ", fd.name, (s32)((t1 - t0) * 1000 / qf)); return 0; }
static int mf_init(void) {
    if (!g_mf.init) { g_mf.init = -1;
        void *o = LoadLibraryA("ole32.dll"), *p = LoadLibraryA("mfplat.dll"), *r = LoadLibraryA("mfreadwrite.dll");
        if (o && p && r) { g_mf.coinit = (void *)GetProcAddress(o, "CoInitializeEx"); s32 (__stdcall *start)(u32, u32) = (void *)GetProcAddress(p, "MFStartup");
            g_mf.createAttr = (HRf)GetProcAddress(p, "MFCreateAttributes"); g_mf.createType = (HRf)GetProcAddress(p, "MFCreateMediaType"); g_mf.createReader = (HRf)GetProcAddress(r, "MFCreateSourceReaderFromURL");
            if (g_mf.coinit && start && g_mf.createType && g_mf.createReader) { g_mf.coinit(0, 0); if (start(0x00020070, 1) >= 0) g_mf.init = 1; } }
        hm_log(g_mf.init > 0 ? "MF ready" : "MF unavailable", 0, 0);
        if (g_mf.init > 0 && GetFileAttributesA("nohdwarm.txt") == 0xFFFFFFFF) { HANDLE wt = CreateThread(0, 0, hm_warm, 0, 0, 0); if (wt) CloseHandle(wt); } }
    return g_mf.init > 0; }
static void hm_close(void) {
    if (g_hm.th) { g_hm.stop = 1; for (int i = 0; i < 1000 && !g_hm.fin; i++) Sleep(1); CloseHandle(g_hm.th); g_hm.th = 0; }
    g_hm.state = 0; g_hm.have = 0; }
static int hm_start(void) {   /* starts the worker on loader\hdmovies\<name>.mp4 if it exists */
    char *p = g_hm.path; u32 n = GetModuleFileNameA(0, p, 500); while (n && p[n - 1] != '\\') n--;
    const char *mid = "hdmovies\\"; for (u32 k = 0; mid[k]; k++) p[n++] = mid[k]; for (u32 k = 0; g_hm.name[k] && n < 590; k++) p[n++] = g_hm.name[k];
    p[n++] = '.'; p[n++] = 'm'; p[n++] = 'p'; p[n++] = '4'; p[n] = 0;
    if (GetFileAttributesA(p) == 0xFFFFFFFF) { hm_log("no HD file: ", p, 0); return 0; }
    g_hm.stop = 0; g_hm.eos = 0; g_hm.fin = 0; g_hm.ri = 0; g_hm.have = 0; g_hm.cur_ts = 0; g_hm.target_ms = 0; g_hm.seek_ms = 0; g_hm.last_seek = 0; for (int k = 0; k < HM_SLOTS; k++) g_hm.full[k] = 0;
    g_hm.state = 1; g_hm.th = CreateThread(0, 0, hm_worker, 0, 0, 0); if (!g_hm.th) { g_hm.state = 0; return 0; } return 1; }
static int hm_gl(void) {   /* the GL side at the movie's size: Y / UV textures, the RGB target and the converting program */
    u32 w = g_hm.w, h = g_hm.h;
    if (!g_hm.prog) {
        GLuint vs = compile(0x8B31, "#version 130\nvoid main() { gl_Position = vec4(float((gl_VertexID & 1) * 4 - 1), float((gl_VertexID >> 1) * 4 - 1), 0.0, 1.0); }\n");
        GLuint fs = compile(0x8B30, "#version 130\nuniform sampler2D ty, tuv; out vec4 o;\n"
            "void main() { ivec2 p = ivec2(gl_FragCoord.xy); float y = 1.164383 * (texelFetch(ty, p, 0).r - 0.0627451); vec2 c = texelFetch(tuv, p / 2, 0).rg - 0.5019608;\n"
            "  o = vec4(clamp(vec3(y + 1.596027 * c.y, y - 0.391762 * c.x - 0.812968 * c.y, y + 2.017232 * c.x), 0.0, 1.0), 1.0); }\n");
        if (!vs || !fs) { g_hm.prog = 0xFFFFFFFF; return 0; }
        g_hm.prog = glCreateProgram(); glAttachShader(g_hm.prog, vs); glAttachShader(g_hm.prog, fs); glBindFragDataLocation(g_hm.prog, 0, "o"); glLinkProgram(g_hm.prog);
        GLint ok = 0; glGetProgramiv(g_hm.prog, 0x8B82, &ok); if (!ok) { g_hm.prog = 0xFFFFFFFF; return 0; }
        g_hm.u_y = glGetUniformLocation(g_hm.prog, "ty"); g_hm.u_uv = glGetUniformLocation(g_hm.prog, "tuv"); glGenVertexArrays(1, &g_hm.vao); }
    if (g_hm.prog == 0xFFFFFFFF) return 0;
    if (g_hm.gw != w || g_hm.gh != h) {
        if (!g_hm.tex) { glGenTextures(1, &g_hm.tex); glGenTextures(1, &g_hm.ty); glGenTextures(1, &g_hm.tuv); glGenFramebuffers(1, &g_hm.fbo); }
        glBindTexture(0x0DE1, g_hm.tex); glTexImage2D(0x0DE1, 0, 0x8058, w, h, 0, 0x80E1, 0x1401, 0); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601);
        glBindTexture(0x0DE1, g_hm.ty); glTexImage2D(0x0DE1, 0, 0x8229 /* R8 */, w, h, 0, 0x1903 /* RED */, 0x1401, 0); glTexParameteri(0x0DE1, 0x2801, 0x2600); glTexParameteri(0x0DE1, 0x2800, 0x2600);
        glBindTexture(0x0DE1, g_hm.tuv); glTexImage2D(0x0DE1, 0, 0x822B /* RG8 */, w / 2, h / 2, 0, 0x8227 /* RG */, 0x1401, 0); glTexParameteri(0x0DE1, 0x2801, 0x2600); glTexParameteri(0x0DE1, 0x2800, 0x2600);
        glBindTexture(0x0DE1, 0); glBindFramebuffer(0x8D40, g_hm.fbo); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, g_hm.tex, 0);
        g_hm.gw = w; g_hm.gh = h; }
    return 1; }
static void hm_upload(u32 k) {   /* slot k (NV12) -> g_hm.tex (RGBA) */
    u32 w = g_hm.w, h = g_hm.h, st = g_hm.stride; u8 *d = g_hm.buf[k];
    glPixelStorei(0x0CF5 /* UNPACK_ALIGNMENT */, 1);
    glActiveTexture(0x84CE); glBindTexture(0x0DE1, g_hm.ty); glPixelStorei(0x0CF2, st); glTexSubImage2D(0x0DE1, 0, 0, 0, w, h, 0x1903, 0x1401, d);
    glActiveTexture(0x84CF); glBindTexture(0x0DE1, g_hm.tuv); glPixelStorei(0x0CF2, st / 2); glTexSubImage2D(0x0DE1, 0, 0, 0, w / 2, h / 2, 0x8227, 0x1401, d + st * h);
    glPixelStorei(0x0CF2, 0); glPixelStorei(0x0CF5, 4);
    glBindFramebuffer(0x8D40, g_hm.fbo); glViewport(0, 0, w, h);
    glDisable(0x0B71); glDisable(0x0BE2); glDisable(0x0B44); glDisable(0x0C11); glDisable(0x0B90); glColorMask(1, 1, 1, 1);
    glUseProgram(g_hm.prog); g_curp = 0; glUniform1i(g_hm.u_y, 14); glUniform1i(g_hm.u_uv, 15);
    glBindVertexArray(g_hm.vao); glDrawArrays(4, 0, 3); glBindVertexArray(g_vao);
    glBindTexture(0x0DE1, 0); glActiveTexture(0x84CE); glBindTexture(0x0DE1, 0); glActiveTexture(0x84C0);
    g_state_ok = 0; state_cache_reset(); }
static GLuint hd_movie_frame(u32 sum) {   /* called for every CPU-written screen; returns the HD texture to show, or 0 */
    static u32 tl, off; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; off = GetFileAttributesA("nohdmovies.txt") != 0xFFFFFFFF; }
    long long t, qf; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&qf);
    if (g_hm.th && g_hm.last_call && (t - g_hm.last_call) * 1000 / qf > 1000) { hm_close(); hm_log("game movie stopped", 0, 0); }   /* the game's movie stopped (skipped / ended) */
    u32 seq = g_r->pad[108];
    if (seq != g_hm.seq) { g_hm.seq = seq; hm_close(); const char *nm = (const char *)&g_r->pad[109]; u32 k = 0; for (; k < 43 && nm[k]; k++) g_hm.name[k] = nm[k]; g_hm.name[k] = 0;
        g_hm.t0 = 0; g_hm.lastsum = sum; hm_log("movie: ", g_hm.name, (s32)seq); if (g_hm.name[0] && !off && mf_init()) hm_start(); }
    GLuint res = 0;
    if (off && g_hm.th) hm_close();
    if (g_hm.th) {
        if (g_hm.state == 3) { hm_close(); }
        else if (g_hm.state == 2 && hm_gl()) {
            if (!g_hm.t0 && sum != g_hm.lastsum) { g_hm.t0 = t; hm_log("clock started", 0, 0); }
            if (g_hm.t0) {
                long long el = (t - g_hm.t0) * 10000000 / qf; int got = -1, hd_hold = 0;
                {   /* Dec 1: follow the game's own Bink frame. A briefing's HD picture ran ~3 s behind its sound: the game drew no movie
                       frame for ~3 s while loading (the original skips ahead to its sound; a clock started at the first picture cannot).
                       The game's BINK struct (Width 640, Height 480, Frames, FrameNum, LastFrameNum, FrameRate 2997, FrameRateDiv 100) is
                       found in Xbox memory; of several matches (a closed movie's struct can linger) the one whose FrameNum moves is used.
                       The HD time is then that frame's. oldhdclock.txt (read every second) = the clock only. */
                    static u32 bk_seq = 0xFFFFFFFF, bk_off, bk_next, nc, cand[8], cval[8], oldclk, tclk, tries;
                    if (now - tclk > 1000) { tclk = now; oldclk = GetFileAttributesA("oldhdclock.txt") != 0xFFFFFFFF; }
                    if (bk_seq != g_hm.seq) { bk_seq = g_hm.seq; bk_off = 0; bk_next = 0; nc = 0; tries = 0; }
                    if (!bk_off && !oldclk && tries < 150 && now - bk_next < 0x80000000u) { bk_next = now + 60;   /* ~9 s of tries (a scan is ~15 ms) */
                        if (++tries == 150) hm_log("Bink frame counter NOT found: clock only", 0, (s32)nc);
                        u32 m = 0; const u32 *w = (const u32 *)g_mem;
                        for (u32 i = 0; i + 8 < 0x4000000 / 4 && m < 8; i++) if (w[i] == 640 && w[i + 1] == 480 && w[i + 5] == 2997 && w[i + 6] == 100 && w[i + 3] <= w[i + 2] && w[i + 2] >= 10 && w[i + 2] < 100000) {
                            u32 o = i * 4; for (u32 c = 0; c < nc; c++) if (cand[c] == o && cval[c] != w[i + 3]) { bk_off = o; hm_log("Bink frame counter found at ", 0, (s32)o); break; }
                            if (bk_off) break; m++; }
                        if (!bk_off) { nc = 0; for (u32 i = 0; i + 8 < 0x4000000 / 4 && nc < 8; i++) if (w[i] == 640 && w[i + 1] == 480 && w[i + 5] == 2997 && w[i + 6] == 100 && w[i + 3] <= w[i + 2] && w[i + 2] >= 10 && w[i + 2] < 100000) { cand[nc] = i * 4; cval[nc] = w[i + 3]; nc++; } } }
                    if (bk_off && !oldclk) { const u32 *b = (const u32 *)(g_mem + bk_off);
                        if (b[0] == 640 && b[1] == 480 && b[5] == 2997 && b[6] == 100 && b[3] >= 1 && b[3] <= b[2]) {
                            long long fe = (long long)(b[3] - 1) * 333667;   /* 29.97 frames/s in 100 ns units */
                            { static u32 nd; if (nd++ % 120 == 0) hm_log("ms clock minus Bink frame time ", 0, (s32)((el - fe) / 10000)); }
                            el = fe; }
                        else bk_off = 0; }
                    hd_hold = !bk_off && !oldclk && tries < 150; }   /* Dec 1: no HD frame until the Bink frame is known (it played from the start, then jumped) */
                {   /* Nov 28 A/V sync: the game's sound reaches the speakers late by the shared ring's fill + the 4 x 20 ms output buffers + ~30 ms in the
                       driver, so the HD picture runs that much behind the clock (smoothed). hdavsync.txt (ms, read every second, may be negative) adds to it. */
                    static float lat = -1; static s32 extra; static u32 tx; if (now - tx > 1000) { tx = now; extra = 0; HANDLE fh = CreateFileA("hdavsync.txt", 0x80000000, 1, 0, 3, 0x80, 0);
                        if (fh != (HANDLE)-1) { char b2[16] = {0}; DWORD nr = 0; ReadFile(fh, b2, 15, &nr, 0); CloseHandle(fh); s32 v = 0, neg = 0; for (DWORD k2 = 0; k2 < nr; k2++) { if (b2[k2] == '-') neg = 1; else if (b2[k2] >= '0' && b2[k2] <= '9') v = v * 10 + (b2[k2] - '0'); } extra = neg ? -v : v; } }
                    float now_lat = (float)g_aud_fill * 1000.0f / 48000.0f + 80.0f + 30.0f; if (lat < 0) lat = now_lat; else lat += (now_lat - lat) * 0.05f;
                    el -= (long long)((lat + (float)extra) * 10000.0f);
                    { static u32 nl2; if (nl2++ < 1) hm_log("A/V delay ms ", 0, (s32)(lat + (float)extra)); } }
                {   /* Dec 1: after the game's movie jumps ahead (a loading pause), decoding every skipped frame looked like fast-forward:
                       far behind (> 1.5 s) the decoder seeks; until the HD picture is within 0.2 s, the game's own frame is shown */
                    g_hm.target_ms = el > 0 ? (u32)(el / 10000) : 0;
                    long long newest = -1; for (int i = 0; i < HM_SLOTS; i++) if (g_hm.full[i] && g_hm.ts[i] > newest) newest = g_hm.ts[i];
                    if (newest < g_hm.cur_ts) newest = g_hm.cur_ts;
                    if (el - newest > 15000000 && now - g_hm.last_seek > 1000 && !g_hm.seek_ms) { g_hm.last_seek = now; g_hm.seek_ms = (u32)(el / 10000) + 300; } }
                if (!hd_hold) for (int i = 0; i < HM_SLOTS; i++) { u32 k = g_hm.ri % HM_SLOTS; if (!g_hm.full[k]) break;
                    if (g_hm.ts[k] > el && (got >= 0 || g_hm.have)) break;   /* not due yet (the very first frame is taken at once) */
                    if (got >= 0) g_hm.full[got] = 0; got = (int)k; g_hm.ri++; }   /* the newest frame that is due; older ones are dropped */
                if (got >= 0) { g_hm.cur_ts = g_hm.ts[got]; hm_upload((u32)got); g_hm.full[got] = 0; g_hm.have = 1; g_hm.nshow++; }
                { static long long tr; static u32 nr; if (!tr) tr = t; if ((t - tr) * 1000 / qf >= 2000 && nr < 12) { nr++; hm_log("per 2 s: decoded ", 0, (s32)g_hm.ndec); hm_log("per 2 s: shown ", 0, (s32)g_hm.nshow);
                    hm_log("ms behind (clock - newest decoded) ", 0, (s32)((el - g_hm.ts[(g_hm.ri + HM_SLOTS - 1) % HM_SLOTS]) / 10000)); g_hm.ndec = 0; g_hm.nshow = 0; tr = t; } }
                if (g_hm.eos && g_hm.fin && !g_hm.full[g_hm.ri % HM_SLOTS]) {   /* the end: only menu movies loop (others: back to the game's own screens) */
                    int menu = (g_hm.name[0] | 0x20) == 'm' && (g_hm.name[1] | 0x20) == 'e' && (g_hm.name[2] | 0x20) == 'n' && (g_hm.name[3] | 0x20) == 'u';
                    hm_close(); hm_log("HD movie ended", 0, menu); if (menu && hm_start()) g_hm.t0 = t; else { g_hm.name[0] = 0; QueryPerformanceCounter(&g_hm.last_call); return 0; } }
                res = !hd_hold && g_hm.have && el - g_hm.cur_ts < 2000000 ? g_hm.tex : 0;   /* > 0.2 s behind: the game's own frame (Dec 1) */
                { static u32 nb; if (g_hm.have && !res && nb++ < 20) hm_log("HD behind, showing the original; ms ", 0, (s32)((el - g_hm.cur_ts) / 10000)); } } } }
    { static u32 ns; if (res && ns++ < 1) hm_log("showing HD frames", 0, 0); }
    QueryPerformanceCounter(&g_hm.last_call);   /* measured from the END of this call (the first decode is slow) */
    return res; }
static void present_memory(u32 addr) {
    u32 pitch = K(0x20C) & 0xFFFF; if (!pitch) pitch = 2560; u32 w = 640, h = 480;
    if ((addr & 0x03FFFFFF) + pitch * h > 0x4000000) return;
    if (!g_memfbo) { glGenTextures(1, &g_memtex); glBindTexture(0x0DE1, g_memtex); glTexImage2D(0x0DE1, 0, 0x8058, w, h, 0, 0x80E1, 0x1401, 0); glTexParameteri(0x0DE1, 0x2801, 0x2601); glTexParameteri(0x0DE1, 0x2800, 0x2601);
        glGenFramebuffers(1, &g_memfbo); glBindFramebuffer(0x8D40, g_memfbo); glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, g_memtex, 0); }
    glBindTexture(0x0DE1, g_memtex); glPixelStorei(0x0CF2 /* UNPACK_ROW_LENGTH */, pitch / 4);
    glTexSubImage2D(0x0DE1, 0, 0, 0, w, h, 0x80E1, 0x1401, PHYS(addr)); glPixelStorei(0x0CF2, 0);
    {   /* present probe (Milestone 86): new picture (N) or same (s) and ms since the last present; 600 entries to present_log.txt */
        static char pl[600 * 8]; static u32 np, pn, lastsum, done; static long long lt, qf2; long long t; if (!qf2) QueryPerformanceFrequency(&qf2); QueryPerformanceCounter(&t);
        u32 sum = 0; const u32 *q = (const u32 *)PHYS(addr); for (u32 i = 0; i < 640 * 480; i += 4801) sum = sum * 31 + q[i];
        if (!done && ++pn > 900) { u32 ms = lt ? (u32)((t - lt) * 1000 / qf2) : 0; if (ms > 99) ms = 99; pl[np++] = sum != lastsum ? 0x4E : 0x73; pl[np++] = (char)(0x30 + ms / 10); pl[np++] = (char)(0x30 + ms % 10); pl[np++] = 0x20;
            if (np >= 600 * 4) { HANDLE fh = CreateFileA("present_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { u32 wr; WriteFile(fh, pl, np, &wr, 0); CloseHandle(fh); } done = 1; } }
        lastsum = sum; lt = t; }
    {   GLuint ht = 0; { u32 hs = 0; const u32 *q2 = (const u32 *)PHYS(addr); for (u32 i = 0; i < 640 * 480; i += 4801) hs = hs * 31 + q2[i]; ht = hd_movie_frame(hs); }   /* HD movies (Nov 28) */
        glBindFramebuffer(0x8CA8, g_memfbo); g_present_movie = 1; if (ht) present_tex(ht, g_hm.gw, g_hm.gh); else present_tex(g_memtex, w, h); g_present_movie = 0; }   /* Milestone 96: 4:3 kept, FXAA (the read framebuffer serves the fallback blit) */
    SwapBuffers(g_dc); perf_present(); g_frame++; g_r->frames++; g_state_ok = 0; state_cache_reset();
    { static FB mf; mf.fbo = g_memfbo; mf.w = w; mf.h = h; if (g_shot_req) { { u32 v[2] = {g_shot_n + 1, g_frame}; dcol_line(v, 2, "SHOT"); } static char nm[24]; u32 k = ++g_shot_n, q = 0; const char *s = "shot"; while (*s) nm[q++] = *s++; char d[10]; int z = 0; do d[z++] = (char)(0x30 + k % 10); while (k /= 10); while (z) nm[q++] = d[--z]; s = ".bmp"; while (*s) nm[q++] = *s++; nm[q] = 0; g_save_name = nm; g_shot_req = 0; save_frame(&mf); g_save_name = "frame.bmp"; }
      u32 t = GetTickCount(); if (t - g_last_save > 5000) { g_last_save = t; save_frame(&mf); } }
}
/* depth-pass pixel counts (Milestone 87): an occlusion query runs while the game counts; the total since the last
   clear is written as the NV2A's 16-byte report (timestamp, count, 0) at the physical address it asked for */
/* never 0 (Milestone 87): the game also occlusion-culls objects with these counts, using the previous frame's result,
   so with fast turning objects coming into view counted 0 and popped in late; a minimum of 1 keeps them drawn (the sun
   glare, which scales with the count, is unaffected in practice). loader\zeroreports.txt restores exact counts. */
/* Milestone 96: no waiting. Reading each query's result at once made the viewer wait for the GPU to finish everything before it, up to
   270 times a frame (in-mission cutscenes ran at ~35 frames/s with the viewer 100% busy, worse at 2x resolution). Now each counting
   stretch is its own query (a ring of segments), a report remembers which segments it sums, and its count is written when the GPU
   has them (checked at each report and flip). Until then the report keeps the count its memory held (the game reuses the address
   each frame and uses the previous frame's count anyway). zsync.txt (read at start) = the old waiting reads. */
#define ZSEG 4096
#define ZREC 2048
static GLuint g_zqs[ZSEG]; static u32 g_zval[ZSEG], g_zvalid[ZSEG];   /* segment results (g_zvalid = segment number + 1 when read) */
static u32 g_zseg, g_zbase;                                            /* next segment number; first segment since the last reset */
static struct { u32 addr, s0, s1, gs, kind, fr; } g_zrec[ZREC]; static u32 g_zrh, g_zrt;   /* pending reports (head = oldest); fr = viewer frame */
static u32 g_zmin = 2, g_zfixed, g_zsync = 2;
static void zq_stop(void) { if (!g_zrun) return; glEndQuery(0x8914 /* SAMPLES_PASSED */); g_zseg++; g_zrun = 0; }
static u32 g_zkind;   /* the kind of test of the report being written (primitive << 16 | vertices) */
static void zrep_write(u32 addr, u32 cnt);
static int zseg_ready(u32 s) { u32 k = s % ZSEG; if (g_zvalid[k] == s + 1) return 1; GLuint a = 0; glGetQueryObjectuiv(g_zqs[k], 0x8867 /* RESULT_AVAILABLE */, &a); return a != 0; }
static u32 zseg_val(u32 s) { u32 k = s % ZSEG; if (g_zvalid[k] != s + 1) { GLuint n = 0; glGetQueryObjectuiv(g_zqs[k], 0x8866 /* RESULT */, &n); g_zval[k] = n; g_zvalid[k] = s + 1; } return g_zval[k]; }
static void zq_poll(int force) {   /* write every report whose segments are done (queries finish in order: the last one decides) */
    while (g_zrh != g_zrt) { u32 i = g_zrh % ZREC; u32 s0 = g_zrec[i].s0, s1 = g_zrec[i].s1;
        if (s1 > s0 && !force && !zseg_ready(s1 - 1)) break;
        u32 cnt = 0; for (u32 s = s0; s < s1; s++) cnt += zseg_val(s);
        u32 gs = g_zrec[i].gs; if (gs > 1) cnt = (cnt + gs * gs - 1) / (gs * gs);   /* counts in Xbox pixels (gs x gs GPU pixels per Xbox pixel) */
        g_zkind = g_zrec[i].kind; zrep_write(g_zrec[i].addr, cnt); g_zrh++; } }
/* Nov 23: the flip waited for every count of the frame just drawn (the GPU finishing the whole frame, ~390 ms a second in a busy
   mission, and a 30-60 ms frame every second). Now the flip forces only the counts of EARLIER frames (done long ago, no wait);
   this frame's are written when ready or at the next flip: always exactly one frame late, never drifting (zlag.txt let them drift
   several frames and objects flickered). zsameframe.txt (read every second) = the old wait. */
static void zq_poll_prev(void) {
    while (g_zrh != g_zrt) { u32 i = g_zrh % ZREC;
        if (g_zrec[i].fr == g_frame) { zq_poll(0); return; }   /* this frame's: only if already done */
        u32 s0 = g_zrec[i].s0, s1 = g_zrec[i].s1, cnt = 0; for (u32 s = s0; s < s1; s++) cnt += zseg_val(s);
        u32 gs = g_zrec[i].gs; if (gs > 1) cnt = (cnt + gs * gs - 1) / (gs * gs);
        g_zkind = g_zrec[i].kind; zrep_write(g_zrec[i].addr, cnt); g_zrh++; } }
static void zq_start(void) { if (g_zrun || !g_zon) return;
    if (g_zrh != g_zrt && g_zseg - g_zrec[g_zrh % ZREC].s0 >= ZSEG - 1) zq_poll(1);   /* a pending report still needs the slot about to be reused */
    if (g_zseg - g_zbase >= ZSEG - 1) g_zbase = g_zseg - (ZSEG / 2);                  /* (counting for very long without a reset: keep the newest half) */
    u32 k = g_zseg % ZSEG; if (!g_zqs[k]) glGenQueries(1, &g_zqs[k]); glBeginQuery(0x8914, g_zqs[k]); g_zrun = 1; }
static void zrep_write(u32 addr, u32 cnt) {
    u32 *r = (u32 *)PHYS(addr);
    /* only while the report is still the game's pending one (word 3 = 0xFFFFFFFF, set by D3D before asking): a count arriving a
       frame late can find that memory freed and reused (a level load crashed reading 0x200 from an object); then it is dropped */
    if (r[3] != 0xFFFFFFFFu) { static u32 nd; if (nd++ < 5) { u32 v[2] = {addr, r[3]}; (void)v; } return; }
    {   /* map pop-in: the game hides objects whose test counted 0 last frame. Live switches (every second): minreports.txt = every count at
           least 1; minquads.txt = only the 4-vertex quad tests; minstrips.txt = only the 18-vertex strip tests */
        static u32 tl, mq, ms; u32 t = GetTickCount(); if (t - tl > 1000) { tl = t; g_zmin = GetFileAttributesA("minreports.txt") != 0xFFFFFFFF ? 1 : 0;
            mq = GetFileAttributesA("minquads.txt") != 0xFFFFFFFF; ms = GetFileAttributesA("minstrips.txt") != 0xFFFFFFFF; }
        if (!cnt && ((mq && g_zkind == (8u << 16 | 4u)) || (ms && g_zkind == (6u << 16 | 18u)))) cnt = 1;
        /* Terrain: the game draws a terrain section only if its 4-vertex quad test counts more than some threshold; ours counted 0 or too
           few, so distant ground was never sent (it appeared as you walked up). Quad tests now report a full count; the sun-glare tests
           (other shapes) keep real counts so the glare still hides behind mountains. realquads.txt (every second) = real counts. */
        static u32 tq, rq; if (t - tq > 1000) { tq = t; rq = GetFileAttributesA("realquads.txt") != 0xFFFFFFFF; }
        if (!rq && g_zkind == (6u << 16 | 18u)) cnt = 50000; }   /* the 18-vertex strips (boxes: the terrain sections' tests) report full; quads (the sun glare) stay real */
    r[0] = 0x44556677; r[1] = 0x00112233; r[2] = g_zfixed ? g_zfixed : (cnt ? cnt : g_zmin);
    __asm__ volatile("" ::: "memory"); r[3] = 0;   /* done last: the game reads the count once this word is no longer 0xFFFFFFFF */
    {   /* big-count probe (bigreports.txt): reports above 50000 (address, count) */
        static u32 on2 = 2, nb; if (on2 == 2) on2 = GetFileAttributesA("bigreports.txt") != 0xFFFFFFFF;
        static u32 tb0; if (on2 && !tb0) tb0 = GetTickCount();
        if (on2 && r[2] > 50000 && nb < 40 && GetTickCount() - tb0 > 60000) { nb++; char tx[200]; u32 q2 = 0; u32 vals[9] = {addr, r[2], g_zdraws, g_zverts, g_zdep, g_zfunc, g_zcmask, g_zprim, g_zw * 10000 + g_zh};
            for (int k = 0; k < 9; k++) { u32 v = vals[k]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) tx[q2++] = d[--z]; tx[q2++] = 0x20; } tx[q2++] = 0x0D; tx[q2++] = 0x0A;
            HANDLE fh = CreateFileA("big_reports.txt", 0x04, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, tx, q2, &w, 0); CloseHandle(fh); } } }
    {   /* report log (reportlog.txt): offset and count of 3000 reports after 60 s, to report_log.txt */
        static u32 on = 2, n, t0; static char lg[3000 * 14]; static u32 q; if (on == 2) on = GetFileAttributesA("reportlog.txt") != 0xFFFFFFFF;
        if (on && n < 3000) { u32 t = GetTickCount(); if (!t0) t0 = t; if (t - t0 > 60000) { u32 v = r[2]; char d[12]; int z = 0;
            lg[q++] = (char)(0x30 + (addr >> 12) % 16 + ((addr >> 12) % 16 > 9 ? 7 : 0)); lg[q++] = (char)(0x30 + (addr >> 8) % 16 + ((addr >> 8) % 16 > 9 ? 7 : 0)); lg[q++] = (char)(0x30 + (addr >> 4) % 16 + ((addr >> 4) % 16 > 9 ? 7 : 0)); lg[q++] = 0x3A;
            do d[z++] = (char)(0x30 + v % 10); while (v /= 10); while (z) lg[q++] = d[--z]; lg[q++] = 0x20; n++;
            if (n == 3000) { HANDLE fh = CreateFileA("report_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { DWORD w; WriteFile(fh, lg, q, &w, 0); CloseHandle(fh); } } } } } }
static int g_zreal;   /* realquads.txt, read every second (Dec 16: it was looked for at every test, ~20,000 times a second, 3% of the viewer) */
static void do_zpass(u32 op, u32 arg) {
    { static u32 tz; u32 now = GetTickCount(); if (g_zsync == 2 || now - tz > 1000) { tz = now; g_zsync = GetFileAttributesA("zsync.txt") != 0xFFFFFFFF; g_zreal = GetFileAttributesA("realquads.txt") != 0xFFFFFFFF; } }   /* live A/B */
    if (g_zmin == 2) { g_zmin = GetFileAttributesA("minreports.txt") != 0xFFFFFFFF ? 1 : 0;
        HANDLE f = CreateFileA("fixedreports.txt", 0x80000000, 1, 0, 3, 0x80, 0); if (f != (HANDLE)-1) { char t[16]; DWORD n = 0; ReadFile(f, t, 15, &n, 0); CloseHandle(f); u32 v = 0; for (DWORD k = 0; k < n; k++) if (t[k] >= 0x30 && t[k] <= 0x39) v = v * 10 + t[k] - 0x30; g_zfixed = v ? v : 100000; } }
    if (op == 0) { zq_stop(); g_zbase = g_zseg; g_zdraws = g_zverts = 0; zq_start(); }
    else if (op == 1) { if (arg) { g_zon = 1; zq_start(); } else { zq_stop(); g_zon = 0; } }
    else if (op == 2 && arg + 16 <= 0x4000000 && g_zprim == 6 && g_zverts == 18 && !g_zreal) {
        zq_stop(); g_zkind = 6u << 16 | 18u; zrep_write(arg, 0); zq_start(); }   /* terrain box test: its fixed count at once (performance) */
    else if (op == 2 && arg + 16 <= 0x4000000) { zq_stop(); g_r->pad[43]++;
        /* the game's D3D marks a pending report with word 3 = 0xFFFFFFFF (count 0): it stays so until zrep_write fills in the count */
        if (g_zrt - g_zrh >= ZREC) zq_poll(1);
        u32 i = g_zrt % ZREC; g_zrec[i].fr = g_frame; g_zrec[i].addr = arg; g_zrec[i].s0 = g_zbase; g_zrec[i].s1 = g_zseg; g_zrec[i].gs = g_cur_fb && g_cur_fb->gs ? g_cur_fb->gs : 1; g_zrec[i].kind = g_zprim << 16 | (g_zverts & 0xFFFF); g_zrt++;
        zq_poll(g_zsync); zq_start(); }
}
static void do_flip(u32 addr) {
    cap_poll(); cap_flip(); g_draw_seq++;
    {   /* every pixel count of this frame is written before the flip: one wait per frame, not one per report (counts arriving several
           frames late made objects flicker: the game hides and shows them by these counts). zlag.txt (read every second) = no wait at the flip. */
        static u32 tl, lag, same; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; lag = GetFileAttributesA("zlag.txt") != 0xFFFFFFFF; same = GetFileAttributesA("zsameframe.txt") != 0xFFFFFFFF; }
        PMS if (lag) zq_poll(0); else if (same) zq_poll(1); else zq_poll_prev(); PM(24) }
    PMS
    probe_flip();   /* Milestone 102: the camera-collision probe of this frame */
    menu_flip();    /* Milestone 103: the menu options drawn this frame */
    PM(19)
    if (!(addr & 0x03FFFFFF)) {   /* no display address yet (before AvSetDisplayMode): black, not memory at address 0 */
        glBindFramebuffer(0x8D40, 0); glDisable(0x0C11); glClearColor(0, 0, 0, 1); glClear(0x4000); SwapBuffers(g_dc); g_state_ok = 0; state_cache_reset(); return; }
    FB *f = fb_by_color(addr); g_r->pad[4]++;   /* diagnostics (Milestone 86): flips, memory presents, FBO presents, throttled, slowest present (us) */
    static long long qf; if (!qf) QueryPerformanceFrequency(&qf); long long s0; QueryPerformanceCounter(&s0);
    if (!f || !f->drawn || GetTickCount() - f->gpu_frame > 200) {   /* CPU-written screen (movies): shown as the Xbox's video output would, at the vblank */
        static long long last_mem, qf; long long t; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&t);
        if ((t - last_mem) * 1000 >= qf * 8) { last_mem = t; present_memory(addr); g_r->pad[5]++; } else g_r->pad[7]++; return; }
    g_r->pad[6]++;   /* at most every 8 ms (precise timer: GetTickCount steps 15.6 ms) */
    PMS glBindFramebuffer(0x8CA8, f->fbo); present_tex(f->col, f->w * f->gs, f->h * f->gs); PM(20) PMS   /* the GPU size: FXAA / sharpening steps one GPU pixel */   /* Milestone 96: 4:3 kept, FXAA; upside down as before (the Xbox's row 0 is at the top) */
    {   /* Milestone 90: depth under the reticle (pixel pad[52], pad[53] of a 640x480 screen; default 320, 190), read through
           two pixel-pack buffers (one frame late, no stall) -> pad[50] (float bits, 0..1), pad[51] counts updates. The loader
           unprojects it to aim the player's shots at what the reticle covers. */
        static GLuint pbo[2]; static u32 pi, primed;
        if (!pbo[0]) { glGenBuffers(2, pbo); for (int k = 0; k < 2; k++) { glBindBuffer(0x88EB, pbo[k]); glBufferData(0x88EB, 4, 0, 0x88E1 /* STREAM_READ */); } glBindBuffer(0x88EB, 0); }
        if (f->w >= 320) { u32 rx = g_r->pad[52] ? g_r->pad[52] : 320, ry = g_r->pad[53] ? g_r->pad[53] : 190;
            glBindFramebuffer(0x8CA8, f->fbo); glBindBuffer(0x88EB, pbo[pi]); glReadPixels(rx * f->w / 640 * f->gs + f->gs / 2, ry * f->h / 480 * f->gs + f->gs / 2, 1, 1, 0x1902 /* DEPTH_COMPONENT */, 0x1406, 0);   /* GPU pixel (Milestone 96) */
            if (primed) { f32 dv = 1; glBindBuffer(0x88EB, pbo[pi ^ 1]); glGetBufferSubData(0x88EB, 0, 4, &dv); g_r->pad[50] = *(u32 *)&dv; g_r->pad[51]++; }
            glBindBuffer(0x88EB, 0); pi ^= 1; primed = 1; } }
    {   /* the lock's cover test (Nov 21): a 3 x 3 grid of depth samples around a point the loader asks for - pad[96] = centre x << 16 | y,
           pad[97] = spacing x << 16 | y (640x480) - read one frame late into pad[98..106] (float bits), pad[107] counts updates */
        static GLuint pb9[2]; static u32 pi9, pr9;
        u32 rq = g_r->pad[96];
        if (rq && f->w >= 320) {
            if (!pb9[0]) { glGenBuffers(2, pb9); for (int k = 0; k < 2; k++) { glBindBuffer(0x88EB, pb9[k]); glBufferData(0x88EB, 36, 0, 0x88E1); } glBindBuffer(0x88EB, 0); }
            s32 cx = (s32)(rq >> 16), cy = (s32)(rq & 0xFFFF), sx = (s32)(g_r->pad[97] >> 16), sy = (s32)(g_r->pad[97] & 0xFFFF);
            glBindFramebuffer(0x8CA8, f->fbo); glBindBuffer(0x88EB, pb9[pi9]);
            for (int i = 0; i < 9; i++) { s32 px = cx + (i % 3 - 1) * sx, py = cy + (i / 3 - 1) * sy; if (px < 0) px = 0; if (px > 639) px = 639; if (py < 0) py = 0; if (py > 479) py = 479;
                glReadPixels(px * f->w / 640 * f->gs + f->gs / 2, py * f->h / 480 * f->gs + f->gs / 2, 1, 1, 0x1902, 0x1406, (void *)(u32)(i * 4)); }
            if (pr9) { f32 dv[9]; glBindBuffer(0x88EB, pb9[pi9 ^ 1]); glGetBufferSubData(0x88EB, 0, 36, dv); for (int i = 0; i < 9; i++) g_r->pad[98 + i] = *(u32 *)&dv[i]; g_r->pad[107]++; }
            glBindBuffer(0x88EB, 0); pi9 ^= 1; pr9 = 1; }
        else pr9 = 0; }
    PM(21)
    {   /* brightness probe (lumaprobe.txt, Milestone 88): mean brightness of each presented frame (8x8 samples of the
           surface), 800 frames from 40 s, to luma_log.txt; flicker shows as jumps between consecutive frames */
        static u32 on = 2, n, t0; static u8 lg[800]; if (on == 2) on = GetFileAttributesA("lumaprobe.txt") != 0xFFFFFFFF;
        if (on && n < 800) { u32 t = GetTickCount(); if (!t0) t0 = t;
            if (t - t0 > 40000) { u8 px[4 * 4]; u32 sum = 0; glBindFramebuffer(0x8CA8, f->fbo);
                for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) { glReadPixels((x * 2 + 1) * f->w * f->gs / 16, (y * 2 + 1) * f->h * f->gs / 16, 1, 1, 0x1908, 0x1401, px); sum += px[0] + px[1] + px[2]; }
                lg[n++] = (u8)(sum / (64 * 3));
                if (n == 800) { HANDLE fh = CreateFileA("luma_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { char tx[800 * 4]; u32 q = 0; for (u32 k = 0; k < 800; k++) { u32 v = lg[k]; tx[q++] = (char)(0x30 + v / 100); tx[q++] = (char)(0x30 + v / 10 % 10); tx[q++] = (char)(0x30 + v % 10); tx[q++] = 0x20; } DWORD w; WriteFile(fh, tx, q, &w, 0); CloseHandle(fh); } } } } }
    { PT0 SwapBuffers(g_dc); PT1(0) } perf_present();
    g_frame++; g_r->frames++; g_state_ok = 0; state_cache_reset();
    if (g_shot_req) { { u32 v[2] = {g_shot_n + 1, g_frame}; dcol_line(v, 2, "SHOT"); } static char nm[24]; u32 k = ++g_shot_n, q = 0; const char *s = "shot"; while (*s) nm[q++] = *s++; char d[10]; int z = 0; do d[z++] = (char)(0x30 + k % 10); while (k /= 10); while (z) nm[q++] = d[--z]; s = ".bmp"; while (*s) nm[q++] = *s++; nm[q] = 0; g_save_name = nm; g_shot_req = 0; save_frame(f); g_save_name = "frame.bmp"; }
    u32 t = GetTickCount(); if (t - g_last_save > 5000) { g_last_save = t; save_frame(f); }
}

/* processes ring commands for up to ~10 ms; returns 1 if it did anything */
/* viewer profile (while the performance panel is shown): time spent on each kind of command, every 5 s a line in perf_profile.txt
   (ms per second, count per second and KB per second of each command type; the rest = waiting and presenting) */
static void prof_report(void) {
    static long long t0; long long t; QueryPerformanceCounter(&t); if (!t0) t0 = t; if (!g_pf_qf) return;
    long long el = t - t0; if (el < g_pf_qf * 5) return; t0 = t;
    if (g_perf_on > 0) {
        static const char *const nm[28] = {"(of flip: swap)", "wrap", "state", "draw", "clear", "flip", "fence", "vsh", "const", "draw_idx", "draw_imm", "zpass", "  [idx: setup", "vbuf", "upload+draw", "probe]", "[idx2: debug/hud", "cmp normals", "attribs]", "[flip: probe+menu", "present", "depth read]", "[idx3: vao+groups", "end vao]", "[flip start: wait for pixel counts]", "", "", ""};
        char b[1600], *o = b; o = pf_str(o, "ms/s:"); long long tot = 0;
        for (u32 i = 0; i < 25; i++) if (g_pr_n[i]) { if (i && i < 12) tot += g_pr_t[i]; *o++ = ' '; o = pf_str(o, nm[i]); *o++ = '='; o = pf_num(o, (u32)(g_pr_t[i] * 1000 / el));
            *o++ = '/'; o = pf_num(o, (u32)((long long)g_pr_n[i] * g_pf_qf / el)); *o++ = 'x'; *o++ = '/'; o = pf_num(o, (u32)((long long)g_pr_w[i] * 4 * g_pf_qf / el / 1024)); o = pf_str(o, "KB"); }
        o = pf_str(o, "  commands total "); o = pf_num(o, (u32)(tot * 1000 / el)); o = pf_str(o, " ms/s");
        o = pf_str(o, "  | GPU ms/s:"); { unsigned long long gt = 0; for (u32 i = 1; i < 12; i++) if (g_gpu_ns[i]) { gt += g_gpu_ns[i]; *o++ = 0x20; o = pf_str(o, nm[i]); *o++ = 0x3D; o = pf_num(o, (u32)(g_gpu_ns[i] * g_pf_qf / el / 1000000)); }
            o = pf_str(o, " total "); o = pf_num(o, (u32)(gt * g_pf_qf / el / 1000000)); } o = pf_str(o, "  spec programs "); o = pf_num(o, g_spec_built); o = pf_str(o, " failed "); o = pf_num(o, g_spec_fail); o = pf_str(o, g_spec > 0 ? " (on)" : " (off)");
        o = pf_str(o, "  probe: groups "); o = pf_num(o, g_pN); o = pf_str(o, " draws/replay "); o = pf_num(o, g_pk_frames ? g_pk_recs / g_pk_frames : 0);
        o = pf_str(o, " us/replay "); o = pf_num(o, g_pk_frames ? (u32)(g_pk_t5 * 1000000 / g_pf_qf / g_pk_frames) : 0); o = pf_str(o, "\r\n");
        o -= 2; o = pf_str(o, " readpixels ms/s "); o = pf_num(o, (u32)(g_pk_rp * 1000 / el));
        o = pf_str(o, "  batch (every 8th frame): draws "); o = pf_num(o, g_bj_n); o = pf_str(o, " clean "); o = pf_num(o, g_bj_clean); o = pf_str(o, " addr-only "); o = pf_num(o, g_bj_addr); o = pf_str(o, "\r\n");
        g_bj_n = g_bj_clean = g_bj_addr = 0;
        {   /* the 12 registers changed most often in this period (byte offset x 4 = method): batch_regs.txt, appended */
            static char t[600]; char *w = t; w = pf_str(w, "regs:"); for (int k = 0; k < 12; k++) { u32 bi = 0, bv = 0; for (u32 r = 0; r < 0x800; r++) if (g_bj_reg[r] > bv) { bv = g_bj_reg[r]; bi = r; } if (!bv) break;
                *w++ = 0x20; for (int s = 12; s >= 0; s -= 4) { u32 h = (bi * 4 >> s) & 0xF; *w++ = (char)(h < 10 ? 0x30 + h : 0x37 + h); } *w++ = 0x3D; w = pf_num(w, bv); g_bj_reg[bi] = 0; }
            w = pf_str(w, "\r\n"); for (u32 r = 0; r < 0x800; r++) g_bj_reg[r] = 0;
            HANDLE fh = CreateFileA("batch_regs.txt", 0x4, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD wr; WriteFile(fh, t, (DWORD)(w - t), &wr, 0); CloseHandle(fh); } }
        g_pk_recs = 0; g_pk_frames = 0; g_pk_t5 = 0; g_pk_rp = 0;
        HANDLE fh = CreateFileA("perf_profile.txt", 0x4, 1, 0, 4, 0x80, 0); if (fh != (HANDLE)-1) { DWORD wr; WriteFile(fh, b, (DWORD)(o - b), &wr, 0); CloseHandle(fh); } }
    for (u32 i = 0; i < 16; i++) g_gpu_ns[i] = 0;
    for (u32 i = 0; i < 28; i++) { g_pr_t[i] = 0; g_pr_n[i] = 0; g_pr_w[i] = 0; } }
/* hitch log (Nov 23): any single ring command, or any gap between gl_pump calls (window messages, sound...), over 25 ms -> a line in
   hitch_log.txt: seconds since start, what (command type number, or "gap"), ms, frame, specialised / vertex programs built so far.
   Up to 400 lines per run; nohitchlog.txt (at start) = off. */
static long long g_pump_end;
static void hitch_line(const char *what, u32 type, u32 ms) {
    static int on = -1; static u32 nl, t0; if (on < 0) { on = GetFileAttributesA("nohitchlog.txt") == 0xFFFFFFFF; t0 = GetTickCount(); if (on) { HANDLE f = CreateFileA("hitch_log.txt", 0x40000000, 1, 0, 2, 0x80, 0); if (f != (HANDLE)-1) CloseHandle(f); } }
    if (!on || nl >= 400) return; nl++;
    char b[160]; u32 q = 0; u32 v[6] = {(GetTickCount() - t0) / 1000, type, ms, g_frame, g_spec_built, g_vsh_built};
    for (const char *s = what; *s; ) b[q++] = *s++; b[q++] = 0x20;
    for (int k = 0; k < 6; k++) { u32 x = v[k]; char d[12]; int z = 0; do d[z++] = (char)(0x30 + x % 10); while (x /= 10); while (z) b[q++] = d[--z]; b[q++] = 0x20; }
    b[q++] = 0x0D; b[q++] = 0x0A;
    HANDLE f = CreateFileA("hitch_log.txt", 0x04, 1, 0, 4, 0x80, 0); if (f != (HANDLE)-1) { DWORD w; WriteFile(f, b, q, &w, 0); CloseHandle(f); } }
static void hitch_check(long long dt, u32 type) { static long long qf; if (!qf) QueryPerformanceFrequency(&qf); u32 ms = (u32)(dt * 1000 / qf); if (ms > 25) hitch_line("cmd", type, ms); }
int gl_pump(void) {
    if (!g_r || !g_r->gl_ok) return 0;
    { static long long qf; long long now; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&now);
      if (g_pump_end) { u32 ms = (u32)((now - g_pump_end) * 1000 / qf); if (ms > 25) hitch_line("gap", 0, ms); } }   /* time outside the pump */
    if (g_zrh != g_zrt) { static u32 fl; if (g_r->rpos == g_r->wpos && fl != g_zrt) { fl = g_zrt; glFlush(); } zq_poll(0); }   /* pixel counts the GPU has finished (the game may be waiting for one) */
    u32 t0 = GetTickCount(), did = 0; long long pq0; QueryPerformanceCounter(&pq0);
    while (g_r->rpos != g_r->wpos && GetTickCount() - t0 < 10) {
        u32 p = g_r->rpos, h = g_rb[p], type = h >> 24, len = h & 0xFFFFFF;
        if (type == CMD_WRAP) { g_r->rpos = 0; continue; }
        if (!len) { info(" bad command"); g_r->gl_ok = 0; return 0; }
        u32 *a = &g_rb[p + 1];   /* pq0: the end of the command before */
        int gq = -1; if (g_perf_on > 0 && type < 12 && type != CMD_FLIP && type != CMD_ZPASS && (++g_gq_cnt[type] & 63) == 0 && g_gq_head - g_gq_tail < GQN) {
            u32 k = g_gq_head % GQN; if (!g_gq[k]) glGenQueries(1, &g_gq[k]); g_gq_type[k] = (u8)type; glBeginQuery(0x88BF /* TIME_ELAPSED */, g_gq[k]); gq = (int)k; g_gq_head++; }
        if (type == CMD_DRAW || type == CMD_CLEAR || type == CMD_FLIP || type == CMD_DRAW_IMM) { va2_leave();
            if (type == CMD_DRAW_IMM) { for (u32 i = 0; i < 16; i++) if (g_va2s[i] == 2) g_va2s[i] = 0; }   /* drawing from arrays may change the constants */
            else va2_forget(); }
        switch (type) {
        case CMD_STATE: cpy(g_kel, a, 0x2000); g_state_ok = 0; break;
        case CMD_STATE_DELTA: {   /* Nov 23: only registers apply_state reads make it run again. The busy mission changed the constant upload
                                     window (0x0B00-0x0BFF, the constants come as CMD_CONST) and vertex addresses / index / inline vertex data
                                     (0x1720-0x1AFF, read at each draw) before nearly every draw, so the full GL state was re-applied ~100,000
                                     times a second. OPT-IN (newstateok.txt, read every second): pictures matched, but the setup time per
                                     draw did not drop and fps did not measurably change, so the default stays "any change re-applies". */
            static u32 tl, old; u32 now = GetTickCount(); if (now - tl > 1000) { tl = now; old = GetFileAttributesA("newstateok.txt") == 0xFFFFFFFF; }
            int real = old;
            for (u32 q = 0; q + 2 <= len - 1; q += 2) { u32 ix = a[q]; if (ix < 0x800) { g_kel[ix] = a[q + 1]; if (!((ix >= 0x2C0 && ix <= 0x2FF) || (ix >= 0x5C8 && ix <= 0x6BF))) real = 1; } }
            if (real) g_state_ok = 0; break; }
        case CMD_DRAW: do_draw(a[0], a[1], a + 2); break;
        case CMD_CLEAR: do_clear(a[0]); break;
        case CMD_FLIP: do_flip(a[0]); break;
        case CMD_FENCE: g_r->fence_done = a[0]; break;
        case CMD_VSH: g_vstart = a[0] < 136 ? a[0] : 0; cpy(g_vprog, a + 1, 136 * 16); break;
        case CMD_CONST: if (a[0] < 192 && a[0] + a[1] <= 192) { cpy(&g_vc[a[0]], a + 2, a[1] * 16); g_vcgen++; g_cl[g_vcgen & 63].gen = g_vcgen; g_cl[g_vcgen & 63].lo = (u8)a[0]; g_cl[g_vcgen & 63].hi = (u8)(a[0] + a[1]); if (a[0] < g_cd_lo) g_cd_lo = a[0]; if (a[0] + a[1] > g_cd_hi) g_cd_hi = a[0] + a[1]; } break;
        case CMD_DRAW_IDX: do_draw_idx(a[0], a[1], a[2], a[3], (f32 *)(a + 4), a + 4 + 64); break;
        case CMD_DRAW_IMM: do_draw_imm(a[0], a[1], (f32 *)(a + 2)); break;
        case CMD_ZPASS: do_zpass(a[0], a[1]); break;
        }
        if (gq >= 0) glEndQuery(0x88BF);
        {   /* batching survey (Nov 23): an indexed draw is "clean" if only constant updates (or fences) came since the previous indexed draw
               (same program, state, textures, vertex arrays - only constants and indices differ); "addr" also allows state changes that touch
               nothing but the vertex array addresses (0x1720-0x175C). Counts go into the perf_profile.txt line. */
            static int clean, addr;
            if (!g_prof) ; else if (type == CMD_DRAW_IDX) { g_bj_n++; if (clean) g_bj_clean++; else if (addr) g_bj_addr++; clean = 1; addr = 1; }
            else if (type == CMD_STATE_DELTA) { int real = 0, vaddr = 0; for (u32 q = 0; q + 2 <= len - 1; q += 2) { u32 ix = a[q]; if (ix < 0x800) g_bj_reg[ix]++;
                    if (ix >= 0x5C8 && ix <= 0x5D7) vaddr = 1; else if (!((ix >= 0x2C0 && ix <= 0x2FF) || (ix >= 0x5D8 && ix <= 0x6BF))) real = 1; }
                if (real) { clean = 0; addr = 0; } else if (vaddr) clean = 0; }   /* constant window / index / inline data alone keep a draw "clean" */
            else if (type != CMD_CONST && type != CMD_FENCE) { clean = 0; addr = 0; } }
        { long long pq1; QueryPerformanceCounter(&pq1); if (type < 12) { g_pr_t[type] += pq1 - pq0; g_pr_n[type]++; g_pr_w[type] += len; }
          hitch_check(pq1 - pq0, type); pq0 = pq1; if (type == CMD_FLIP) g_prof = g_perf_on > 0 && !(g_frame & 7); }
        __sync_synchronize(); g_r->rpos = p + len; did = 1;
    }
    while (g_gq_tail != g_gq_head) { u32 k = g_gq_tail % GQN; GLuint av = 0; glGetQueryObjectuiv(g_gq[k], 0x8867 /* RESULT_AVAILABLE */, &av); if (!av) break;
        GLuint ns = 0; glGetQueryObjectuiv(g_gq[k], 0x8866 /* RESULT */, &ns); g_gpu_ns[g_gq_type[k]] += (unsigned long long)ns * 64; g_gq_tail++; }
    va2_leave(); prof_report();
    QueryPerformanceCounter(&g_pump_end);
    return did;
}

/* sets up OpenGL on the window and maps the shared memory; on failure the loader draws in software */
int gl_init(void *wnd) {
    HANDLE m = OpenFileMappingA(0x4 /* read */ | 0x2, 0, "BruteForcePCLoader_Ring");
    if (!m || !(g_r = MapViewOfFile(m, 0x6, 0, 0, sizeof(RING) + RING_WORDS * 4)) || g_r->magic != RING_MAGIC) { g_r = 0; return 0; }
    g_rb = (u32 *)(g_r + 1);
    if (g_r->gl_failed) return 0;   /* software.txt */
    HANDLE mm = OpenFileMappingA(0x6, 0, "BruteForcePCLoader_Mem");
    if (!mm || !(g_mem = MapViewOfFile(mm, 0x6 /* read, write: pixel-count reports are written here (Milestone 87) */, 0, 0, 0x4000000))) { info("no shared Xbox memory"); g_r->gl_failed = 1; return 0; }
    g_kel = HeapAlloc(GetProcessHeap(), 8, 0x2000); g_tbuf = HeapAlloc(GetProcessHeap(), 0, 4096 * 4096 * 4);
    if (!g_kel || !g_tbuf) { info("out of memory"); g_r->gl_failed = 1; return 0; }
    g_wnd = wnd; g_dc = GetDC(wnd);
    PFD pfd; zero(&pfd, sizeof pfd); pfd.size = sizeof pfd; pfd.ver = 1; pfd.flags = 0x4 | 0x20 | 0x1; pfd.color = 32; pfd.depth = 24; pfd.stencil = 8;
    s32 pf = ChoosePixelFormat(g_dc, &pfd);
    if (!pf || !SetPixelFormat(g_dc, pf, &pfd)) { info("no pixel format"); g_r->gl_failed = 1; return 0; }
    void *rc = wglCreateContext(g_dc);
    if (!rc || !wglMakeCurrent(g_dc, rc)) { info("no OpenGL context"); g_r->gl_failed = 1; return 0; }
    #define LOAD(n) if (!(*(void **)&n = glp(#n))) { info("missing "); info(#n); g_r->gl_failed = 1; return 0; }
    *(void **)&glFenceSync_ = glp("glFenceSync"); *(void **)&glClientWaitSync_ = glp("glClientWaitSync"); *(void **)&glDeleteSync_ = glp("glDeleteSync");
    *(void **)&glBufferSubData_ = glp("glBufferSubData");   /* streaming rings (Nov 23); without it the old per-draw uploads are used */
    LOAD(glDeleteBuffers) LOAD(glGetBufferSubData) LOAD(glGenBuffers) LOAD(glBindBuffer) LOAD(glBufferData) LOAD(glGenFramebuffers) LOAD(glBindFramebuffer) LOAD(glFramebufferTexture2D) LOAD(glFramebufferRenderbuffer)
    LOAD(glGenRenderbuffers) LOAD(glBindRenderbuffer) LOAD(glRenderbufferStorage) LOAD(glCheckFramebufferStatus) LOAD(glBlitFramebuffer) LOAD(glCreateShader) LOAD(glShaderSource)
    LOAD(glCompileShader) LOAD(glGetShaderiv) LOAD(glGetShaderInfoLog) LOAD(glCreateProgram) LOAD(glAttachShader) LOAD(glLinkProgram) LOAD(glGetProgramiv) LOAD(glGetProgramInfoLog)
    LOAD(glUseProgram) LOAD(glDeleteProgram) LOAD(glGetUniformLocation) LOAD(glUniform1i) LOAD(glUniform4fv) LOAD(glUniform4iv) LOAD(glUniform2iv) LOAD(glUniform4f) LOAD(glUniform1f) LOAD(glVertexAttribPointer)
    LOAD(glEnableVertexAttribArray) LOAD(glBindAttribLocation) LOAD(glBlendEquation) LOAD(glBlendColor) LOAD(glActiveTexture) LOAD(glGenVertexArrays) LOAD(glBindVertexArray) LOAD(glBindFragDataLocation) LOAD(glGenerateMipmap) LOAD(glGenQueries) LOAD(glBeginQuery) LOAD(glEndQuery) LOAD(glGetQueryObjectuiv)
    GLuint vs = compile(0x8B31, g_vs), fs = compile(0x8B30, g_fs);
    if (!vs || !fs) { g_r->gl_failed = 1; return 0; }
    g_prog = glCreateProgram(); glAttachShader(g_prog, vs); glAttachShader(g_prog, fs);
    static const char *an[8] = {"a_pos", "a_d0", "a_d1", "a_t0", "a_t1", "a_t2", "a_t3", "a_fog"};
    for (u32 i = 0; i < 8; i++) glBindAttribLocation(g_prog, i, an[i]);
    glBindFragDataLocation(g_prog, 0, "o_col");
    glLinkProgram(g_prog);
    GLint ok = 0; glGetProgramiv(g_prog, 0x8B82, &ok);
    if (!ok) { char log[200]; GLsizei n = 0; glGetProgramInfoLog(g_prog, 199, &n, log); log[n < 199 ? n : 199] = 0; info(" link: "); info(log); g_r->gl_failed = 1; return 0; }
    {   /* constants block (Nov 23): on if the driver has it, a test shader with the block compiles, and oldconst.txt is absent */
        *(void **)&glGetUniformBlockIndex_ = glp("glGetUniformBlockIndex"); *(void **)&glUniformBlockBinding_ = glp("glUniformBlockBinding"); *(void **)&glBindBufferBase_ = glp("glBindBufferBase");
        /* OPT-IN (constbuffer.txt): tested Nov 23 in Return to Osiris, the per-draw glBufferSubData into the block made the driver
           stall - 16 hitches of 200-1,000 ms in a minute and setup ~5.8 us a draw instead of ~1.5. Needs a ring of snapshots
           (glBindBufferRange at a fresh offset per change) before it can be the default. */
        *(void **)&glBufferStorage_ = glp("glBufferStorage"); *(void **)&glMapBufferRange_ = glp("glMapBufferRange"); *(void **)&glBindBufferRange_ = glp("glBindBufferRange");
        /* opt-in (constring.txt): it drew correctly but made no measurable difference in the busy part of Return to Osiris (Nov 23) */
        int ring = glBufferStorage_ && glMapBufferRange_ && glBindBufferRange_ && glFenceSync_ && glClientWaitSync_ && glDeleteSync_ && GetFileAttributesA("constring.txt") != 0xFFFFFFFF;
        int sub = !ring && GetFileAttributesA("constbuffer.txt") != 0xFFFFFFFF;   /* the first design (stalled), opt-in only */
        if (glGetUniformBlockIndex_ && glUniformBlockBinding_ && glBindBufferBase_ && glBufferSubData_ && (ring || sub)) {
            GLuint t = compile(0x8B31, "#version 130\n#extension GL_ARB_uniform_buffer_object : require\nlayout(std140) uniform CB { vec4 u_c[192]; };\nin vec4 v0; uniform int u_i;\nvoid main() { gl_Position = v0 + u_c[clamp(u_i, 0, 191)]; }\n");
            if (t && ring) { GLuint b = 0; glGenBuffers(1, &b); glBindBuffer(0x8A11, b);
                glBufferStorage_(0x8A11, CR_SEG * CR_NSEG, 0, 0x2 | 0x40 | 0x80 /* WRITE | PERSISTENT | COHERENT */);
                void *m = glMapBufferRange_(0x8A11, 0, CR_SEG * CR_NSEG, 0x2 | 0x40 | 0x80);
                if (m) { g_ubo = b; g_cr_map = m; g_cr_off = 0; g_cr_seg = 0; cr_put(g_vc); g_cbgen = g_vcgen; } else glDeleteBuffers(1, &b); }
            else if (t && sub) { GLuint b = 0; glGenBuffers(1, &b); glBindBuffer(0x8A11, b); glBufferData(0x8A11, 192 * 16, g_vc, 0x88E8 /* DYNAMIC_DRAW */); glBindBufferBase_(0x8A11, 0, b); g_ubo = b; g_cd_lo = 192; g_cd_hi = 0; }
        }
        info(g_cr_map ? " constants: ring" : g_ubo ? " constants: uniform buffer" : " constants: per-program uniforms"); }
    g_fsobj = fs; g_fixedp.id = g_prog; g_fixedp.vs = vs; prog_locs(&g_fixedp); g_curp = 0; spec_init();
    LOAD(glVertexAttrib4fv) LOAD(glDisableVertexAttribArray)
    g_stage = HeapAlloc(GetProcessHeap(), 0, 16 * 262144 * 16); g_idxb = HeapAlloc(GetProcessHeap(), 0, (1u << 20) * 4);
    if (!g_stage || !g_idxb) { info("out of memory"); g_r->gl_failed = 1; return 0; }
    glGenVertexArrays(1, &g_vao2); glGenBuffers(1, &g_vbo2); glGenBuffers(1, &g_ibo);
    glGenVertexArrays(1, &g_vao); glBindVertexArray(g_vao);
    glGenBuffers(1, &g_vbo); glBindBuffer(0x8892, g_vbo);
    static const u32 offs[7] = {0, 4, 8, 13, 17, 21, 25};   /* words: pos, D0, D1, (fog), T0..T3 */
    for (u32 i = 0; i < 7; i++) { glEnableVertexAttribArray(i); glVertexAttribPointer(i, 4, 0x1406, 0, VTX_WORDS * 4, (void *)(offs[i] * 4)); }
    glEnableVertexAttribArray(7); glVertexAttribPointer(7, 1, 0x1406, 0, VTX_WORDS * 4, (void *)(12 * 4));   /* fog */
    g_swapint = glp("wglSwapIntervalEXT"); vsync_apply(1);   /* Milestone 87: vsync on (no tearing); see vsync_apply */
    const u8 *ren = glGetString(0x1F01); if (ren) info((const char *)ren);
    __sync_synchronize(); g_r->gl_ok = 1;
    return 1;
}

int _fltused = 0x9875;

/* ---- sound output (Milestone 80): plays the loader's mixed sound from "BruteForcePCLoader_Audio" ---- */
IMP HANDLE WINAPI CreateEventA(void *, BOOL, BOOL, const char *);
IMP DWORD WINAPI WaitForSingleObject(HANDLE, DWORD);
IMP void WINAPI Sleep(DWORD);
IMP HANDLE WINAPI CreateThread(void *, u32, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *);
IMP u32 WINAPI waveOutOpen(void **, u32, void *, u32, u32, u32);
IMP u32 WINAPI waveOutPrepareHeader(void *, void *, u32);
IMP u32 WINAPI waveOutWrite(void *, void *, u32);
typedef struct { char *data; u32 len, rec, user, flags, loops; void *next; u32 res; } WHDR;
/* the monitor's vertical blank (Milestone 86): DwmFlush returns once per composed frame, i.e. per real refresh. The
   count goes to the ring (pad[9]); the loader runs the Xbox vblank on it, so game frames line up with screen refreshes
   (an emulated 60.000 Hz beat against the monitor's refresh and made movies judder now and then). */
IMP BOOL WINAPI SetThreadPriority(HANDLE, int);
IMP BOOL WINAPI SetEvent(HANDLE);
IMP HANDLE WINAPI GetCurrentThread(void);
static DWORD WINAPI vsync_thread(void *p) {
    void *d = LoadLibraryA("dwmapi.dll"); long (WINAPI *flush)(void) = d ? (long (WINAPI *)(void))GetProcAddress(d, "DwmFlush") : 0;
    if (!flush) return 0;
    for (;;) { while (!g_r) Sleep(10); if (flush() < 0) { Sleep(16); continue; } g_r->pad[9]++; }
}
/* during a freeze: every loader thread's previous suspend count and eip */
IMP HANDLE WINAPI CreateToolhelp32Snapshot(DWORD, DWORD);
IMP BOOL WINAPI Thread32First(HANDLE, void *);
IMP BOOL WINAPI Thread32Next(HANDLE, void *);
IMP HANDLE WINAPI OpenThread(DWORD, BOOL, DWORD);
IMP DWORD WINAPI SuspendThread(HANDLE);
IMP DWORD WINAPI ResumeThread(HANDLE);
IMP BOOL WINAPI GetThreadContext(HANDLE, void *);
__declspec(dllimport) long __stdcall NtQueryInformationThread(HANDLE, u32, void *, u32, u32 *);
static void put_s(char *b, u32 *n, const char *s) { while (*s && *n < 15900) b[(*n)++] = *s++; }
static void put_h(char *b, u32 *n, u32 v) { for (int i = 28; i >= 0; i -= 4) { u32 d = (v >> i) & 15; if (*n < 15900) b[(*n)++] = (char)(d < 10 ? 0x30 + d : 0x57 + d); } }
static void thread_dump(u32 pid, char *b, u32 *n) {
    HANDLE s = CreateToolhelp32Snapshot(4 /* TH32CS_SNAPTHREAD */, 0); if (s == (HANDLE)-1) return;
    u32 te[7]; te[0] = 28; put_s(b, n, "threads during freeze:\r\n");
    for (BOOL ok = Thread32First(s, te); ok; ok = Thread32Next(s, te)) { if (te[3] != pid) continue;
        HANDLE h = OpenThread(0x0002 | 0x0008 | 0x0040, 0, te[2]); if (!h) continue;
        DWORD prev = SuspendThread(h); static u32 c[0xB4]; for (u32 i = 0; i < 0xB4; i++) c[i] = 0; c[0] = 0x10001; BOOL g = GetThreadContext(h, c); ResumeThread(h); CloseHandle(h);
        put_s(b, n, "  tid "); put_h(b, n, te[2]); put_s(b, n, " suspended "); put_h(b, n, prev); put_s(b, n, " eip "); put_h(b, n, g ? c[0xB8 / 4] : 0); put_s(b, n, " esp "); put_h(b, n, g ? c[0xC4 / 4] : 0);
        { HANDLE h2 = OpenThread(0x0040, 0, te[2]); u32 sa = 0, rl; if (h2) { NtQueryInformationThread(h2, 9, &sa, 4, &rl); CloseHandle(h2); } put_s(b, n, " start "); put_h(b, n, sa); }
        put_s(b, n, "\r\n"); }
    CloseHandle(s);
    HANDLE fh = CreateFileA("freeze_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { u32 wr; WriteFile(fh, b, *n, &wr, 0); CloseHandle(fh); }
}
/* freeze probe (Milestone 86 diagnosis): samples the loader's heartbeats every ms; logs freezes of the canary */
static DWORD WINAPI freeze_probe(void *p) {
    static char fl[16000]; u32 n = 0, nf = 0, sampled = 0, nsamp = 0; long long qf, t0, t; QueryPerformanceFrequency(&qf);
    while (!g_r) Sleep(10);
    u32 c = g_r->pad[20], tk = g_r->pad[21], kc = g_r->pad[22]; QueryPerformanceCounter(&t0);
    for (;;) { Sleep(1); QueryPerformanceCounter(&t);
        if (g_r->pad[20] != c) { u32 ms = (u32)((t - t0) * 1000 / qf);
            if (ms > 200 && nf < 30) { u32 dt = g_r->pad[21] - tk, dk = g_r->pad[22] - kc; nf++;
                const char *s1 = "freeze ms "; while (*s1) fl[n++] = *s1++; char d[12]; int q = 0; u32 v = ms; do d[q++] = (char)(0x30 + v % 10); while (v /= 10); while (q) fl[n++] = d[--q];
                s1 = " ticker loops "; while (*s1) fl[n++] = *s1++; v = dt; do d[q++] = (char)(0x30 + v % 10); while (v /= 10); while (q) fl[n++] = d[--q];
                s1 = " kernel calls "; while (*s1) fl[n++] = *s1++; v = dk; do d[q++] = (char)(0x30 + v % 10); while (v /= 10); while (q) fl[n++] = d[--q];
                fl[n++] = 0x0D; fl[n++] = 0x0A;
                HANDLE fh = CreateFileA("freeze_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { u32 wr; WriteFile(fh, fl, n, &wr, 0); CloseHandle(fh); } }
            c = g_r->pad[20]; tk = g_r->pad[21]; kc = g_r->pad[22]; t0 = t; sampled = 0; }
        else if (!sampled && nsamp < 4 && (t - t0) * 1000 > qf * 400) { sampled = 1; nsamp++; thread_dump(g_r->pad[24], fl, &n); } }
}
/* the PC controller (Milestone 86): polled here, in a normal Windows program, and handed to the loader in the ring */
/* pad_thread: pad.h */
static void vsync_start(void) { CreateThread(0, 0, pad_thread, 0, 0, 0); if (GetFileAttributesA("canary.txt") != 0xFFFFFFFF) CreateThread(0, 0, freeze_probe, 0, 0, 0); if (GetFileAttributesA("vsync.txt") != 0xFFFFFFFF) CreateThread(0, 0, vsync_thread, 0, 0, 0); }   /* opt-in: you saw constant stutter with it */
static DWORD WINAPI audio_thread(void *p) {
    AUDIO *a = 0;
    SetThreadPriority(GetCurrentThread(), 15);   /* time critical: sound must not wait */
    while (!a) { HANDLE m = OpenFileMappingA(0x6, 0, "BruteForcePCLoader_Audio"); if (m) a = MapViewOfFile(m, 0x6, 0, 0, sizeof(AUDIO)); if (!a || a->magic != AUDIO_MAGIC) { a = 0; Sleep(1000); } }
    HANDLE ev = CreateEventA(0, 0, 0, 0); void *wo = 0;
    HANDLE mixev = CreateEventA(0, 0, 0, "BruteForcePCLoader_AudioEv");
    struct { u16 tag, ch; u32 rate, avg; u16 align, bits, cb; } f = {1, 2, 48000, 192000, 4, 16, 0};
    if (waveOutOpen(&wo, 0xFFFFFFFF, &f, (u32)ev, 0, 0x50000)) return 0;
    a->playing = 1;
    static short buf[4][960 * 2]; static WHDR h[4];
    for (u32 i = 0; i < 4; i++) { zero(&h[i], sizeof h[i]); h[i].data = (char *)buf[i]; h[i].len = 960 * 4; waveOutPrepareHeader(wo, &h[i], sizeof h[i]); h[i].flags |= 1; }
    for (;;) {
        for (u32 i = 0; i < 4; i++) if (h[i].flags & 1) {
            h[i].flags &= ~1u;
            {   /* refill log: ms since the last refill and the fill (frames), 300 entries after 20 s, to audio_log.txt */
                static char al[300 * 12]; static u32 na, done, cnt; static long long lt, qf; long long t; if (!qf) QueryPerformanceFrequency(&qf); QueryPerformanceCounter(&t);
                if (!done && ++cnt > 1000) { u32 ms = lt ? (u32)((t - lt) * 1000 / qf) : 0, fl = a->wpos - a->rpos; if (ms > 999) ms = 999; if (fl > 99999) fl = 99999;
                    al[na++] = (char)(0x30 + ms / 100); al[na++] = (char)(0x30 + ms / 10 % 10); al[na++] = (char)(0x30 + ms % 10); al[na++] = 0x2F;
                    for (int q = 10000; q; q /= 10) al[na++] = (char)(0x30 + fl / q % 10); al[na++] = (char)(0x30 + i); al[na++] = 0x20;
                    if (na >= 300 * 11) { HANDLE fh = CreateFileA("audio_log.txt", 0x40000000, 0, 0, 2, 0x80, 0); if (fh != (HANDLE)-1) { u32 wr; WriteFile(fh, al, na, &wr, 0); CloseHandle(fh); } done = 1; } }
                lt = t; }
            g_aud_fill = a->wpos - a->rpos;
            if (g_r) { u32 fill = a->wpos - a->rpos; g_r->pad[11]++; if (fill < g_r->pad[12] || !g_r->pad[13]) { g_r->pad[12] = fill; g_r->pad[13] = 1; } }   /* buffers refilled, lowest fill seen */
            for (u32 k = 0; k < 960; k++) {
                if (a->wpos != a->rpos) { u32 r = a->rpos % AUDIO_FRAMES; buf[i][k * 2] = a->pcm[r * 2]; buf[i][k * 2 + 1] = a->pcm[r * 2 + 1]; a->rpos++; }
                else { buf[i][k * 2] = 0; buf[i][k * 2 + 1] = 0; if (g_r) g_r->pad[10]++; }   /* underrun (frames of silence) */
            }
            waveOutWrite(wo, &h[i], sizeof h[i]);
            if (mixev) SetEvent(mixev);   /* wake the loader's mixer to refill the ring */
        }
        WaitForSingleObject(ev, 50);
    }
}
void audio_start(void) { CreateThread(0, 0, audio_thread, 0, 0, 0); vsync_start(); }
/* viewer time accounting: pad[2] busy ms, pad[3] idle loops */
void gl_account(u32 busy, int any) { if (g_r) { if (any) g_r->pad[2] += busy; else g_r->pad[3]++; } }
