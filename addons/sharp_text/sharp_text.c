/*
 * SPV3 Sharp Text v0.7 — controls\spv3_sharp_text.dll
 *
 * 1. Letters. Halo CE 1.0.10 draws every letter through one callback
 *    (0x518580) that samples a low-res glyph cache. We point Halo at our own
 *    callback, which draws the same on-screen square from a high-res atlas.
 *      - Fonts listed in ttf_fonts are rebuilt IN MEMORY from a TrueType
 *        font (metrics, spacing and pixels), then drawn from vector at the
 *        screen's scale. Tag files are never modified.
 *      - Every other font is upscaled from its own pixels ("smooth").
 * 2. Bitmaps. *.shb files in controls\spv3_hires\ hold high-res copies of tag
 *    bitmaps (same layout, N x the size). When Halo binds the original
 *    texture, we bind the high-res one. Halo's coordinates are normalised by
 *    the tag's own size, so the larger texture lines up exactly.
 *
 * Written from scratch; no CRT. Build: build.sh (clang + lld-link).
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef int i32;
typedef short i16;
typedef int BOOL;
typedef void *HANDLE;
#define WINAPI __stdcall
#define NULL ((void *)0)

/* ---------- Windows imports (declared by hand, no SDK) ---------- */
__declspec(dllimport) HANDLE WINAPI GetModuleHandleA(const char *);
__declspec(dllimport) u32 WINAPI GetModuleFileNameA(HANDLE, char *, u32);
__declspec(dllimport) BOOL WINAPI VirtualProtect(void *, u32, u32, u32 *);
__declspec(dllimport) BOOL WINAPI FlushInstructionCache(HANDLE, const void *, u32);
__declspec(dllimport) HANDLE WINAPI GetCurrentProcess(void);
__declspec(dllimport) HANDLE WINAPI CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE, const void *, u32, u32 *, void *);
__declspec(dllimport) BOOL WINAPI ReadFile(HANDLE, void *, u32, u32 *, void *);
__declspec(dllimport) u32 WINAPI GetFileSize(HANDLE, u32 *);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE);
__declspec(dllimport) HANDLE WINAPI FindFirstFileA(const char *, void *);
__declspec(dllimport) BOOL WINAPI FindNextFileA(HANDLE, void *);
__declspec(dllimport) BOOL WINAPI FindClose(HANDLE);
__declspec(dllimport) HANDLE WINAPI GetProcessHeap(void);
__declspec(dllimport) void *WINAPI HeapAlloc(HANDLE, u32, u32);
__declspec(dllimport) BOOL WINAPI HeapFree(HANDLE, u32, void *);
__declspec(dllimport) u32 WINAPI GetPrivateProfileIntA(const char *, const char *, i32, const char *);
__declspec(dllimport) u32 WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, u32, const char *);
__declspec(dllimport) BOOL WINAPI DisableThreadLibraryCalls(HANDLE);
__declspec(dllimport) i16 WINAPI GetAsyncKeyState(i32);
__declspec(dllimport) HANDLE WINAPI CreateCompatibleDC(HANDLE);
__declspec(dllimport) BOOL WINAPI DeleteDC(HANDLE);
__declspec(dllimport) HANDLE WINAPI SelectObject(HANDLE, HANDLE);
__declspec(dllimport) BOOL WINAPI DeleteObject(HANDLE);
__declspec(dllimport) HANDLE WINAPI CreateFontA(i32, i32, i32, i32, i32, u32, u32, u32, u32, u32, u32, u32, u32, const char *);
__declspec(dllimport) u32 WINAPI GetGlyphOutlineW(HANDLE, u32, u32, void *, u32, void *, const void *);
__declspec(dllimport) i32 WINAPI AddFontResourceExA(const char *, u32, void *);
__declspec(dllimport) u32 WINAPI GetGlyphIndicesW(HANDLE, const u16 *, i32, u16 *, u32);
__declspec(dllimport) u32 WINAPI GetPrivateProfileSectionA(const char *, char *, u32, const char *);

/* ---------- small libc replacements ---------- */
void *memset(void *d, int c, unsigned n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
int _fltused = 0;
static void *mem_alloc(u32 n) { return HeapAlloc(GetProcessHeap(), 8 /*ZERO*/, n); }
static void mem_free(void *p) { if (p) HeapFree(GetProcessHeap(), 0, p); }
static i32 slen(const char *s) { i32 n = 0; while (s[n]) n++; return n; }
static void scat(char *d, const char *s) { d += slen(d); while ((*d++ = *s++)); }
static void scat_int(char *d, i32 v) {
    char t[16]; i32 i = 0; u32 u;
    if (v < 0) { scat(d, "-"); u = (u32)(-v); } else u = (u32)v;
    do { t[i++] = (char)('0' + u % 10); u /= 10; } while (u);
    d += slen(d); while (i) *d++ = t[--i]; *d = 0;
}
static void scat_hex(char *d, u32 v) {
    char t[11]; i32 i; t[0] = '0'; t[1] = 'x';
    for (i = 0; i < 8; i++) t[2 + i] = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 15];
    t[10] = 0; scat(d, t);
}
static i32 lower(i32 c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }
static i32 path_eq(const char *a, const char *b) { /* case-insensitive, / == \ */
    for (;; a++, b++) {
        i32 x = lower(*a == '/' ? '\\' : *a), y = lower(*b == '/' ? '\\' : *b);
        if (x != y) return 0;
        if (!x) return 1;
    }
}
static float fabsf_(float x) { return x < 0 ? -x : x; }
static i32 ifloor(float x) { i32 i = (i32)x; return (x < (float)i) ? i - 1 : i; }
static i32 iceil(float x) { i32 i = (i32)x; return (x > (float)i) ? i + 1 : i; }
static i32 iround(float x) { return ifloor(x + 0.5f); }

/* ---------- settings + log ---------- */
static char g_dir[260], g_ini[300], g_log[300];
static i32 g_enabled = 1, g_toggle_key = 0xDC, g_min_scale = 2, g_max_scale = 8, g_sharp = 100, g_logging = 1;
static i32 g_smooth_other = 1;
/* [style] for TrueType fonts: soft edges + glow, like the pause-menu bitmaps */
static i32 g_style = 1, g_soften = 3, g_glow = 18, g_glow_opacity = 45, g_hard_shadow = 0;
/* [fonts] section: <font tag path> = <ttf file>, <family name>, <cap height or 0> */
typedef struct { char tag[128]; char file[260]; char face[64]; float cap; i32 caps; i32 loaded; u8 *target; } FontMap;
#define MAX_TTF_FONTS 16
static FontMap g_maps[MAX_TTF_FONTS];
static i32 g_ttf_font_count = 0;

static void log_line(const char *s) {
    HANDLE f; u32 w;
    if (!g_logging) return;
    f = CreateFileA(g_log, 4 /*FILE_APPEND_DATA*/, 1, NULL, 4 /*OPEN_ALWAYS*/, 0x80, NULL);
    if (f == (HANDLE)-1) return;
    WriteFile(f, s, slen(s), &w, NULL);
    WriteFile(f, "\r\n", 2, &w, NULL);
    CloseHandle(f);
}

static void load_settings(void) {
    char buf[1024]; i32 i, n;
    g_enabled = GetPrivateProfileIntA("sharp_text", "enabled", 1, g_ini);
    g_toggle_key = GetPrivateProfileIntA("sharp_text", "toggle_key", 0xDC, g_ini);
    g_min_scale = GetPrivateProfileIntA("sharp_text", "min_scale", 2, g_ini);
    g_max_scale = GetPrivateProfileIntA("sharp_text", "max_scale", 8, g_ini);
    g_sharp = GetPrivateProfileIntA("sharp_text", "sharpness", 100, g_ini);
    g_logging = GetPrivateProfileIntA("sharp_text", "log", 1, g_ini);
    g_smooth_other = GetPrivateProfileIntA("sharp_text", "smooth_other_fonts", 1, g_ini);
    g_ttf_font_count = 0;
    {
        static char sec[8192]; char *p; u32 got = GetPrivateProfileSectionA("fonts", sec, sizeof sec, g_ini);
        for (p = sec; got && *p && g_ttf_font_count < MAX_TTF_FONTS; p += slen(p) + 1) {
            FontMap *m = &g_maps[g_ttf_font_count]; char *eq = p, *f[4]; i32 nf = 0, j;
            if (*p == ';' || *p == '#') continue;
            while (*eq && *eq != '=') eq++;
            if (!*eq) continue;
            memset(m, 0, sizeof *m);
            for (j = 0; p + j < eq && j < 127; j++) m->tag[j] = p[j];
            while (j > 0 && m->tag[j - 1] == ' ') j--; m->tag[j] = 0;
            /* split value on commas */
            f[0] = eq + 1; nf = 1;
            for (i = 0; f[0][i]; i++) if (f[0][i] == ',' && nf < 4) f[nf++] = f[0] + i + 1;
            for (j = 0; j < nf; j++) {
                char tmp[260]; i32 a = 0, b; const char *q = f[j];
                while (*q == ' ') q++;
                for (b = 0; q[b] && q[b] != ',' && b < 259; b++) tmp[b] = q[b];
                while (b > 0 && tmp[b - 1] == ' ') b--; tmp[b] = 0;
                if (j == 0) { for (a = 0; a <= b; a++) m->file[a] = tmp[a]; }
                else if (j == 1) { for (a = 0; a <= b && a < 63; a++) m->face[a] = tmp[a]; m->face[63] = 0; }
                else if (j == 3) { m->caps = (lower(tmp[0]) == 'c' || tmp[0] == '1'); }
                else { float v = 0, frac = 0; for (a = 0; tmp[a] >= '0' && tmp[a] <= '9'; a++) v = v * 10 + (float)(tmp[a] - '0');
                       if (tmp[a] == '.') { float sc = 0.1f; for (a++; tmp[a] >= '0' && tmp[a] <= '9'; a++, sc *= 0.1f) frac += sc * (float)(tmp[a] - '0'); }
                       m->cap = v + frac; }
            }
            if (m->tag[0] && m->face[0]) g_ttf_font_count++;
        }
    }
    g_style = GetPrivateProfileIntA("style", "enabled", 1, g_ini);
    g_soften = GetPrivateProfileIntA("style", "soften", 3, g_ini);
    g_glow = GetPrivateProfileIntA("style", "glow_size", 18, g_ini);
    g_glow_opacity = GetPrivateProfileIntA("style", "glow_opacity", 45, g_ini);
    g_hard_shadow = GetPrivateProfileIntA("style", "hard_shadow", 0, g_ini);
    if (g_soften < 0) g_soften = 0; if (g_soften > 30) g_soften = 30;
    if (g_glow < 0) g_glow = 0; if (g_glow > 60) g_glow = 60;
    if (g_glow_opacity < 0) g_glow_opacity = 0; if (g_glow_opacity > 100) g_glow_opacity = 100;
    (void)n; (void)buf;
    if (g_min_scale < 1) g_min_scale = 1;
    if (g_max_scale > 8) g_max_scale = 8;
    if (g_max_scale < g_min_scale) g_max_scale = g_min_scale;
    if (g_sharp < 25) g_sharp = 25;
    if (g_sharp > 400) g_sharp = 400;
}

/* ---------- Halo 1.0.10 addresses (verified at load) ---------- */
#define ADDR_DRAW_CHAR       0x518580u  /* original per-letter callback          */
#define ADDR_PUSH_8BIT       0x518336u  /* push 0x518580 in draw 8-bit text      */
#define ADDR_PUSH_16BIT      0x518536u  /* push 0x518580 in draw 16-bit text     */
#define ADDR_FLUSH_CACHE     0x518550u  /* empties the glyph cache                */
#define ADDR_DEVICE          0x6b840cu  /* IDirect3DDevice9 *                    */
#define ADDR_CACHE_BITMAP    0x673764u  /* bitmap_data * of the glyph cache      */
#define ADDR_SHADOW_COLOR    0x6b83dcu  /* shadow colour override (0 = none)     */
#define ADDR_CAN_DRAW_A      0x6249e2u  /* u8, must be non-zero                  */
#define ADDR_CAN_DRAW_B      0x75c580u  /* i16, must be 1                        */
#define ADDR_STRING_STAMP    0x637d4cu  /* u16, bumped by Halo for every string  */
#define ADDR_RESOLUTION      0x637cf0u  /* u16 height, u16 width                 */
#define ADDR_TAG_HEADER      0x40440000u

/* font tag (in memory): */
#define FONT_ASC      0x04
#define FONT_DESC     0x06
#define FONT_NCHARS   0x7C
#define FONT_CHARS    0x80
#define FONT_PIXSIZE  0x88
#define FONT_PIXELS   0x94
/* character entry, 20 bytes */
#define CH_SIZE   20
#define CH_CODE   0x00
#define CH_WIDTH  0x02
#define CH_BW     0x04
#define CH_BH     0x06
#define CH_OX     0x08
#define CH_OY     0x0A
#define CH_HWIDX  0x0C
#define CH_PIXOFF 0x10
/* bitmap tag: bitmaps block at 0x60, bitmap_data 0x30 bytes, D3D texture at +0x28 */
#define BITM_COUNT 0x60
#define BITM_PTR   0x64
#define BMD_SIZE   0x30
#define BMD_TEX    0x28

typedef void(__cdecl *draw_char_fn)(i32, u8 *, u8 *, u32, i32, i32, i32, i32, i32, i32);
static draw_char_fn g_orig = (draw_char_fn)ADDR_DRAW_CHAR;

/* ---------- tag lookup ---------- */
static u32 map_key(void) {
    u32 *h = (u32 *)ADDR_TAG_HEADER;
    return h[0] ^ (h[1] * 2654435761u) ^ (h[2] * 40503u) ^ (h[3] << 7);
}
static u8 *find_tag(u32 cls, const char *path) {
    u32 *h = (u32 *)ADDR_TAG_HEADER; u8 *arr = (u8 *)h[0]; u32 n = h[3], i;
    if ((u32)arr < 0x40440000u || (u32)arr >= 0x41B40000u || n > 65535) return NULL;
    for (i = 0; i < n; i++) {
        u8 *t = arr + i * 32; const char *p = *(const char **)(t + 0x10);
        if (*(u32 *)t != cls) continue;
        if ((u32)p < 0x40440000u || (u32)p >= 0x41B40000u) continue;
        if (path_eq(p, path)) return *(u8 **)(t + 0x14);
    }
    return NULL;
}
static const char *tag_path_of(u32 cls, u8 *data) {
    u32 *h = (u32 *)ADDR_TAG_HEADER; u8 *arr = (u8 *)h[0]; u32 n = h[3], i;
    if ((u32)arr < 0x40440000u || (u32)arr >= 0x41B40000u || n > 65535) return "?";
    for (i = 0; i < n; i++) {
        u8 *t = arr + i * 32;
        if (*(u32 *)t == cls && *(u8 **)(t + 0x14) == data) {
            const char *p = *(const char **)(t + 0x10);
            if ((u32)p >= 0x40440000u && (u32)p < 0x41B40000u) return p;
        }
    }
    return "?";
}
#define CLASS_FONT 0x666F6E74u /* 'font' */
#define CLASS_BITM 0x6269746Du /* 'bitm' */

/* ---------- Direct3D 9 by vtable ---------- */
typedef struct { u32 X, Y, Width, Height; float MinZ, MaxZ; } D3DVIEWPORT9;
typedef struct { i32 Pitch; void *pBits; } D3DLOCKED_RECT;
#define VT(obj, idx) ((*(void ***)(obj))[idx])
typedef i32(WINAPI *pfnCreateTexture)(void *, u32, u32, u32, u32, u32, u32, void **, void *);
typedef i32(WINAPI *pfnGetViewport)(void *, D3DVIEWPORT9 *);
typedef i32(WINAPI *pfnSetTexture)(void *, u32, void *);
typedef i32(WINAPI *pfnDrawPrimitiveUP)(void *, u32, u32, const void *, u32);
typedef i32(WINAPI *pfnLockRect)(void *, u32, D3DLOCKED_RECT *, const void *, u32);
typedef i32(WINAPI *pfnUnlockRect)(void *, u32);
typedef u32(WINAPI *pfnRelease)(void *);

typedef struct { float x, y, z; u32 color; float u, v; } Vertex;

static i32 screen_scale(void *dev) {
    D3DVIEWPORT9 vp; i32 kx, ky, k;
    vp.Height = *(u16 *)ADDR_RESOLUTION; vp.Width = *(u16 *)(ADDR_RESOLUTION + 2);
    if (vp.Height < 240 || vp.Width < 320) {
        if (!dev || ((pfnGetViewport)VT(dev, 48))(dev, &vp) < 0) return g_min_scale;
    }
    kx = (i32)((vp.Width + 639) / 640); ky = (i32)((vp.Height + 479) / 480);
    k = kx > ky ? kx : ky;
    if (k < g_min_scale) k = g_min_scale;
    if (k > g_max_scale) k = g_max_scale;
    return k;
}

/* ======================================================================
 *  TrueType (GDI)
 * ====================================================================== */
typedef struct { u32 bbx, bby; i32 ox, oy; i16 incx, incy; } GLYPHMETRICS;
typedef struct { u16 fract; i16 value; } FIXED;
typedef struct { FIXED m11, m12, m21, m22; } MAT2;
static const MAT2 g_ident = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};
static u8 *g_gbuf = NULL;
#define GBUF_SIZE (1u << 21)

static i32 ttf_ready(FontMap *m) {
    if (!m || !m->face[0]) return 0;
    if (!g_gbuf) g_gbuf = mem_alloc(GBUF_SIZE);
    if (!m->loaded) {
        char path[600], line[700]; i32 i;
        m->loaded = -1;
        for (i = 0; i < g_ttf_font_count; i++)  /* same file already loaded for another font */
            if (&g_maps[i] != m && g_maps[i].loaded > 0 && path_eq(g_maps[i].file, m->file)) m->loaded = 1;
        if (m->loaded < 0 && m->file[0]) {
            path[0] = 0;
            if (m->file[1] != ':') scat(path, g_dir);
            scat(path, m->file);
            if (AddFontResourceExA(path, 0x10 /*FR_PRIVATE*/, NULL) > 0) m->loaded = 1;
            line[0] = 0; scat(line, m->loaded > 0 ? "loaded font file " : "COULD NOT load font file "); scat(line, path); log_line(line);
        } else if (!m->file[0]) m->loaded = 1; /* installed system font */
    }
    return m->loaded > 0 && g_gbuf;
}
static HANDLE make_gdi_font(const char *face, i32 px) {
    return CreateFontA(-px, 0, 0, 0, 400, 0, 0, 0, 1 /*DEFAULT_CHARSET*/, 0, 0, 4 /*ANTIALIASED*/, 0, face);
}
static i32 has_glyph(HANDLE dc, u16 code) {
    u16 idx = 0xFFFF;
    if (GetGlyphIndicesW(dc, &code, 1, &idx, 1 /*GGI_MARK_NONEXISTING_GLYPHS*/) == 0xFFFFFFFFu) return 0;
    return idx != 0xFFFF;
}
/* GGO_GRAY8 glyph; returns bytes (0 = blank) or -1 */
static i32 gdi_glyph(HANDLE dc, u32 code, GLYPHMETRICS *gm) {
    u32 n = GetGlyphOutlineW(dc, code, 6 /*GGO_GRAY8_BITMAP*/, gm, 0, NULL, &g_ident);
    if (n == 0xFFFFFFFFu || n > GBUF_SIZE) return -1;
    if (n == 0) return 0;
    if (GetGlyphOutlineW(dc, code, 6, gm, n, g_gbuf, &g_ident) == 0xFFFFFFFFu) return -1;
    return (i32)n;
}
/* draw the current g_gbuf glyph into a box whose top-left sits at (left, top) in pen/baseline space */
static void blit_glyph(u32 *dst, i32 pitch, i32 W, i32 H, const GLYPHMETRICS *gm, i32 left, i32 top) {
    i32 rowb = (gm->bbx + 3) & ~3, x, y, X0 = gm->ox - left, Y0 = top - gm->oy;
    for (y = 0; y < (i32)gm->bby; y++) {
        i32 dy = Y0 + y; if (dy < 0 || dy >= H) continue;
        for (x = 0; x < (i32)gm->bbx; x++) {
            i32 dx = X0 + x; u32 a;
            if (dx < 0 || dx >= W) continue;
            a = g_gbuf[y * rowb + x]; a = a >= 64 ? 255 : a * 4;
            dst[dy * pitch + dx] = (a << 24) | 0x00FFFFFFu;
        }
    }
}

/* A font we rebuilt in memory from the TrueType file */
typedef struct {
    u8 *font;
    u32 sig;          /* checksum after rewrite: a changed sig means the map reloaded the tag */
    float px1;        /* TrueType pixel size at 1x (640x480 units) */
    float cap1;       /* capital height at 1x */
    FontMap *map;
    i16 *left, *top;  /* per character box, 1x units, pen/baseline space */
    u8 *pixels;       /* our 1x pixel data (Halo's own path, when toggled off) */
} Rebuilt;
#define MAX_REBUILT 8
static Rebuilt g_rebuilt[MAX_REBUILT];

static u32 font_sig(u8 *font) {
    i32 n = *(i32 *)(font + FONT_NCHARS), i; u8 *c = *(u8 **)(font + FONT_CHARS); u32 h = 2166136261u;
    if (!c || n <= 0 || n > 65535) return 0;
    for (i = 0; i < n; i++) { u8 *e = c + i * CH_SIZE; i32 j; for (j = 0; j < 12; j++) { h ^= e[j]; h *= 16777619u; } }
    return h ^ (u32)n;
}

static Rebuilt *find_rebuilt(u8 *font) {
    i32 i;
    for (i = 0; i < MAX_REBUILT; i++) if (g_rebuilt[i].font == font) return &g_rebuilt[i];
    return NULL;
}

static u32 map_code(FontMap *m, u16 code) {
    if (m && m->caps) {
        if (code >= 'a' && code <= 'z') return code - 32;
        if (code >= 0xE0 && code <= 0xFE && code != 0xF7) return code - 32;
    }
    return code;
}
/* Rewrite the font tag in memory: metrics + 1x pixels from the TrueType font */
static Rebuilt *rebuild_font(u8 *font, FontMap *m) {
    u8 *chars = *(u8 **)(font + FONT_CHARS), *oldpix = *(u8 **)(font + FONT_PIXELS);
    i32 n = *(i32 *)(font + FONT_NCHARS), i, total = 0, capo = 0, done = 0; float cap1;
    HANDLE dc, gf, old; GLYPHMETRICS gm; float R = 200.0f, f, capR; Rebuilt *rb = find_rebuilt(font);
    char line[300];
    if (!rb) { for (i = 0; i < MAX_REBUILT; i++) if (!g_rebuilt[i].font) { rb = &g_rebuilt[i]; break; } }
    if (!rb) rb = &g_rebuilt[0];
    mem_free(rb->left); mem_free(rb->top);
    /* our old pixel buffer is free once the map has reloaded the tag with Halo's own pixels */
    if (rb->pixels && (rb->font != font || oldpix != rb->pixels)) mem_free(rb->pixels);
    memset(rb, 0, sizeof *rb);
    if (!chars || !oldpix || n <= 0 || !ttf_ready(m)) return NULL;

    /* target cap height in 1x pixels: ini value, else the original tag's 'H' */
    for (i = 0; i < n; i++) { u8 *e = chars + i * CH_SIZE; if (*(u16 *)e == 'H') {
        i32 bw = *(i16 *)(e + CH_BW), bh = *(i16 *)(e + CH_BH), x, y, t = bh, b = -1; u8 *p = oldpix + *(u32 *)(e + CH_PIXOFF);
        for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) if (p[y * bw + x] >= 128) { if (y < t) t = y; if (y > b) b = y; }
        capo = b - t + 1; } }
    if (capo <= 0) capo = 10;
    cap1 = m->cap > 0.0f ? m->cap : (float)capo;
    /* a different size: scale line metrics with it so line spacing follows */
    if (m->cap > 0.0f && (float)capo != cap1) {
        i16 *asc = (i16 *)(font + FONT_ASC), *dsc = (i16 *)(font + FONT_DESC);
        i32 na = iround((float)*asc * cap1 / (float)capo), nd = iround((float)*dsc * cap1 / (float)capo);
        *asc = (i16)(na < 1 ? 1 : na); *dsc = (i16)(nd < 1 ? 1 : nd);
    }

    dc = CreateCompatibleDC(NULL); if (!dc) return NULL;
    gf = make_gdi_font(m->face, (i32)R); if (!gf) { DeleteDC(dc); return NULL; }
    old = SelectObject(dc, gf);
    if (gdi_glyph(dc, 'H', &gm) <= 0) { SelectObject(dc, old); DeleteObject(gf); DeleteDC(dc); { char l2[200]; l2[0] = 0; scat(l2, "TrueType font has no 'H'; is the family name right? "); scat(l2, m->face); log_line(l2); } return NULL; }
    capR = (float)gm.bby;
    f = cap1 / capR;
    rb->px1 = R * f;
    rb->left = mem_alloc(n * 2); rb->top = mem_alloc(n * 2);

    /* pass 1: metrics at 1x */
    for (i = 0; i < n; i++) {
        u8 *e = chars + i * CH_SIZE; i32 r, l, rt, t, b;
        if (!has_glyph(dc, (u16)map_code(m, *(u16 *)(e + CH_CODE)))) { rb->left[i] = (i16)0x7FFF; continue; } /* keep Halo's glyph */
        r = gdi_glyph(dc, map_code(m, *(u16 *)(e + CH_CODE)), &gm);
        if (r < 0) { rb->left[i] = (i16)0x7FFF; continue; }
        *(i16 *)(e + CH_WIDTH) = (i16)iround((float)gm.incx * f);
        if (r == 0) { *(i16 *)(e + CH_BW) = 0; *(i16 *)(e + CH_BH) = 0; *(i16 *)(e + CH_OX) = 0; *(i16 *)(e + CH_OY) = 0; rb->left[i] = 0; rb->top[i] = 0; done++; continue; }
        l = ifloor((float)gm.ox * f); rt = iceil((float)(gm.ox + (i32)gm.bbx) * f);
        t = iceil((float)gm.oy * f); b = ifloor((float)(gm.oy - (i32)gm.bby) * f);
        if (rt <= l) rt = l + 1; if (t <= b) t = b + 1;
        *(i16 *)(e + CH_BW) = (i16)(rt - l); *(i16 *)(e + CH_BH) = (i16)(t - b);
        *(i16 *)(e + CH_OX) = (i16)(-l); *(i16 *)(e + CH_OY) = (i16)t;
        rb->left[i] = (i16)l; rb->top[i] = (i16)t;
        done++;
    }
    SelectObject(dc, old); DeleteObject(gf);

    /* pass 2: 1x pixels, rendered at 4x and averaged down */
    for (i = 0; i < n; i++) { u8 *e = chars + i * CH_SIZE; if (rb->left[i] != (i16)0x7FFF) {
        i32 bw = *(i16 *)(e + CH_BW), bh = *(i16 *)(e + CH_BH); if (bw > 0 && bh > 0) total += bw * bh; } else {
        i32 bw = *(i16 *)(e + CH_BW), bh = *(i16 *)(e + CH_BH); if (bw > 0 && bh > 0) total += bw * bh; } }
    rb->pixels = mem_alloc(total + 16);
    gf = make_gdi_font(m->face, iround(rb->px1 * 4.0f));
    if (rb->pixels && gf) {
        u32 *tmp = mem_alloc(64 * 4 * 64 * 4 * 4 * 4); i32 off = 0;
        old = SelectObject(dc, gf);
        for (i = 0; i < n; i++) {
            u8 *e = chars + i * CH_SIZE; i32 bw = *(i16 *)(e + CH_BW), bh = *(i16 *)(e + CH_BH), x, y;
            if (bw <= 0 || bh <= 0) { *(u32 *)(e + CH_PIXOFF) = 0; continue; }
            if (rb->left[i] == (i16)0x7FFF) { /* untouched glyph: copy Halo's pixels */
                memcpy(rb->pixels + off, oldpix + *(u32 *)(e + CH_PIXOFF), bw * bh);
            } else if (tmp && bw <= 64 && bh <= 64 && gdi_glyph(dc, map_code(m, *(u16 *)(e + CH_CODE)), &gm) > 0) {
                memset(tmp, 0, bw * 4 * bh * 4 * 4);
                blit_glyph(tmp, bw * 4, bw * 4, bh * 4, &gm, rb->left[i] * 4, rb->top[i] * 4);
                for (y = 0; y < bh; y++) for (x = 0; x < bw; x++) {
                    u32 s = 0; i32 a, c; for (a = 0; a < 4; a++) for (c = 0; c < 4; c++) s += tmp[(y * 4 + a) * bw * 4 + x * 4 + c] >> 24;
                    rb->pixels[off + y * bw + x] = (u8)(s / 16);
                }
            }
            *(u32 *)(e + CH_PIXOFF) = (u32)off; off += bw * bh;
        }
        SelectObject(dc, old);
        mem_free(tmp);
        *(u8 **)(font + FONT_PIXELS) = rb->pixels;
        *(i32 *)(font + FONT_PIXSIZE) = off;
    }
    if (gf) DeleteObject(gf);
    DeleteDC(dc);

    /* Halo's glyph cache holds letters in the old shapes: empty it */
    for (i = 0; i < n; i++) *(i16 *)(chars + i * CH_SIZE + CH_HWIDX) = -1;
    ((void(__cdecl *)(void))ADDR_FLUSH_CACHE)();

    rb->font = font; rb->sig = font_sig(font); rb->map = m; rb->cap1 = cap1;
    line[0] = 0; scat(line, "rebuilt font "); scat(line, tag_path_of(CLASS_FONT, font));
    scat(line, " from "); scat(line, m->face); scat(line, ": "); scat_int(line, done); scat(line, "/"); scat_int(line, n);
    scat(line, " glyphs, cap height "); scat_int(line, iround(cap1 * 10.0f)); scat(line, "/10 px at 640x480");
    log_line(line);
    return rb;
}

/* ======================================================================
 *  Glyph atlases
 * ====================================================================== */
typedef struct { i16 ax, ay; u8 valid; } GlyphRect;
typedef struct {
    void *tex;
    i32 w, h;
    i32 k;            /* pixels per 640x480 unit */
    i32 pad;          /* 640x480 units of margin around each glyph box */
    GlyphRect *rects;
} Layer;
typedef struct {
    u8 *font;
    i32 count;
    u32 sig;
    i32 k;            /* main scale actually used */
    i32 req_k;        /* scale asked for (cache key) */
    void *device;
    Layer main, glow;
    i32 styled;       /* soft edges + glow instead of Halo's hard shadow */
    i32 failed;
    u16 stamp;
} Atlas;
#define MAX_ATLASES 32
static Atlas g_atlas[MAX_ATLASES];

static float tag_px(const u8 *p, i32 bw, i32 bh, i32 x, i32 y) {
    if (x < 0 || y < 0 || x >= bw || y >= bh) return 0.0f;
    return p[y * bw + x] * (1.0f / 255.0f);
}
static float cubic_w(float t) { /* Catmull-Rom */
    t = fabsf_(t);
    if (t < 1.0f) return 1.5f * t * t * t - 2.5f * t * t + 1.0f;
    if (t < 2.0f) return -0.5f * t * t * t + 2.5f * t * t - 4.0f * t + 2.0f;
    return 0.0f;
}
static float bicubic(const u8 *p, i32 bw, i32 bh, float fx, float fy) {
    i32 x0 = ifloor(fx), y0 = ifloor(fy), i, j; float s = 0.0f;
    for (j = -1; j <= 2; j++) {
        float wy = cubic_w(fy - (float)(y0 + j));
        for (i = -1; i <= 2; i++) s += wy * cubic_w(fx - (float)(x0 + i)) * tag_px(p, bw, bh, x0 + i, y0 + j);
    }
    return s;
}
/* tag glyph rebuilt from its own pixels, into a float cell at (ox, oy) */
static void render_smooth_f(float *cell, i32 cw, i32 ch, i32 ox, i32 oy, const u8 *p, i32 bw, i32 bh, i32 k) {
    i32 W = bw * k, H = bh * k, x, y;
    float slope = (float)k * (float)g_sharp / 100.0f;
    for (y = 0; y < H; y++) {
        if (oy + y < 0 || oy + y >= ch) continue;
        for (x = 0; x < W; x++) {
            float a, t;
            if (ox + x < 0 || ox + x >= cw) continue;
            a = bicubic(p, bw, bh, ((float)x + 0.5f) / (float)k - 0.5f, ((float)y + 0.5f) / (float)k - 0.5f);
            t = (a - 0.5f) * slope + 0.5f;
            if (t < 0) t = 0; if (t > 1) t = 1;
            cell[(oy + y) * cw + ox + x] = t;
        }
    }
}
/* the current g_gbuf glyph into a float cell whose top-left is (left, top) in pen/baseline space */
static void blit_glyph_f(float *cell, i32 cw, i32 ch, const GLYPHMETRICS *gm, i32 left, i32 top) {
    i32 rowb = (gm->bbx + 3) & ~3, x, y, X0 = gm->ox - left, Y0 = top - gm->oy;
    for (y = 0; y < (i32)gm->bby; y++) {
        i32 dy = Y0 + y; if (dy < 0 || dy >= ch) continue;
        for (x = 0; x < (i32)gm->bbx; x++) {
            i32 dx = X0 + x; u32 a;
            if (dx < 0 || dx >= cw) continue;
            a = g_gbuf[y * rowb + x];
            cell[dy * cw + dx] = a >= 64 ? 1.0f : (float)a / 64.0f;
        }
    }
}
/* separable Gaussian blur in place; tmp has cw*ch floats */
static void blur_f(float *cell, float *tmp, i32 cw, i32 ch, float sigma) {
    float w[64], s = 0; i32 r, i, x, y;
    if (sigma < 0.3f) return;
    r = iceil(sigma * 3.0f); if (r > 63) r = 63;
    for (i = 0; i <= r; i++) { float t = (float)i / sigma; w[i] = 1.0f / (1.0f + 0.5f * t * t + 0.125f * t * t * t * t + 0.0208333f * t * t * t * t * t * t); }
    /* (1 / truncated series of e^(t^2/2): a Gaussian to within a few percent) */
    for (i = -r; i <= r; i++) s += w[i < 0 ? -i : i];
    for (i = 0; i <= r; i++) w[i] /= s;
    for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) {
        float acc = 0; for (i = -r; i <= r; i++) { i32 xx = x + i; if (xx >= 0 && xx < cw) acc += w[i < 0 ? -i : i] * cell[y * cw + xx]; }
        tmp[y * cw + x] = acc; }
    for (y = 0; y < ch; y++) for (x = 0; x < cw; x++) {
        float acc = 0; for (i = -r; i <= r; i++) { i32 yy = y + i; if (yy >= 0 && yy < ch) acc += w[i < 0 ? -i : i] * tmp[yy * cw + x]; }
        cell[y * cw + x] = acc; }
}

/* lower-case letters drawn as capitals when a font is set to "caps" */
static u32 draw_code(Rebuilt *rb, u16 code) { return map_code(rb ? rb->map : NULL, code); }

/* Lay out and render one layer. Returns 0 on failure. */
static i32 build_layer(Atlas *a, Layer *L, Rebuilt *rb, i32 k, i32 pad, float sigma_units, float gain, void *dev, i32 allow_shrink) {
    u8 *chars = *(u8 **)(a->font + FONT_CHARS), *pixels = *(u8 **)(a->font + FONT_PIXELS);
    i32 n = a->count, i, x, y, rowh, W, H, area, from_ttf = 0;
    u32 *img; void *tex = NULL; D3DLOCKED_RECT lr; HANDLE dc = NULL, gf = NULL, old = NULL;
    float *cell = NULL, *tmp = NULL;
    L->rects = mem_alloc(sizeof(GlyphRect) * n);
    if (!L->rects) return 0;
    for (;;) { /* lay out; if it doesn't fit in 4096x4096, step the scale down */
        area = 0; W = 256; x = 1; y = 1; rowh = 0;
        for (i = 0; i < n; i++) { u8 *e = chars + i * CH_SIZE; i32 bw = *(i16 *)(e + CH_BW), bh = *(i16 *)(e + CH_BH);
            if (bw > 0 && bh > 0) area += ((bw + 2 * pad) * k + 2) * ((bh + 2 * pad) * k + 2); }
        while (W * W < area * 2 && W < 4096) W *= 2;
        memset(L->rects, 0, sizeof(GlyphRect) * n);
        for (i = 0; i < n; i++) {
            u8 *e = chars + i * CH_SIZE; i32 bw = *(i16 *)(e + CH_BW), bh = *(i16 *)(e + CH_BH), gw, gh;
            if (bw <= 0 || bh <= 0) continue;
            gw = (bw + 2 * pad) * k; gh = (bh + 2 * pad) * k;
            if (gw + 2 > W) continue;
            if (x + gw + 1 > W) { x = 1; y += rowh + 2; rowh = 0; }
            L->rects[i].ax = (i16)x; L->rects[i].ay = (i16)y; L->rects[i].valid = 1;
            x += gw + 2; if (gh > rowh) rowh = gh;
        }
        H = 64; while (H < y + rowh + 1) H *= 2;
        if (H <= 4096) break;
        if (k <= 1 || !allow_shrink) { log_line("atlas too large, font skipped"); return 0; }
        k--;
    }
    L->k = k; L->pad = pad;
    img = mem_alloc((u32)(W * H * 4));
    cell = mem_alloc(512 * 512 * 4); tmp = mem_alloc(512 * 512 * 4);
    if (!img || !cell || !tmp) { mem_free(img); mem_free(cell); mem_free(tmp); return 0; }

    if (rb && ttf_ready(rb->map)) {
        dc = CreateCompatibleDC(NULL);
        if (dc) { gf = make_gdi_font(rb->map->face, iround(rb->px1 * (float)k)); if (gf) { old = SelectObject(dc, gf); from_ttf = 1; } }
    }
    for (i = 0; i < n; i++) {
        u8 *e = chars + i * CH_SIZE; i32 bw = *(i16 *)(e + CH_BW), bh = *(i16 *)(e + CH_BH), cw, ch, xx, yy; GLYPHMETRICS gm;
        if (!L->rects[i].valid) continue;
        cw = (bw + 2 * pad) * k; ch = (bh + 2 * pad) * k;
        if (cw * ch > 512 * 512) continue;
        memset(cell, 0, cw * ch * 4);
        if (from_ttf && rb->left[i] != (i16)0x7FFF) {
            if (gdi_glyph(dc, draw_code(rb, *(u16 *)(e + CH_CODE)), &gm) > 0)
                blit_glyph_f(cell, cw, ch, &gm, (rb->left[i] - pad) * k, (rb->top[i] + pad) * k);
        } else {
            render_smooth_f(cell, cw, ch, pad * k, pad * k, pixels + *(u32 *)(e + CH_PIXOFF), bw, bh, k);
        }
        blur_f(cell, tmp, cw, ch, sigma_units * (float)k);
        for (yy = 0; yy < ch; yy++) {
            u32 *row = img + (L->rects[i].ay + yy) * W + L->rects[i].ax;
            for (xx = 0; xx < cw; xx++) {
                float v = cell[yy * cw + xx] * gain; i32 b;
                if (v > 1) v = 1; if (v < 0) v = 0;
                b = (i32)(v * 255.0f + 0.5f);
                row[xx] = ((u32)b << 24) | 0x00FFFFFFu;
            }
        }
    }
    if (gf) { SelectObject(dc, old); DeleteObject(gf); }
    if (dc) DeleteDC(dc);
    mem_free(cell); mem_free(tmp);

    if (((pfnCreateTexture)VT(dev, 23))(dev, W, H, 1, 0, 21 /*A8R8G8B8*/, 1 /*MANAGED*/, &tex, NULL) < 0 || !tex) {
        log_line("CreateTexture failed"); mem_free(img); return 0;
    }
    if (((pfnLockRect)VT(tex, 19))(tex, 0, &lr, NULL, 0) < 0) {
        ((pfnRelease)VT(tex, 2))(tex); mem_free(img); log_line("LockRect failed"); return 0;
    }
    for (i = 0; i < H; i++) memcpy((u8 *)lr.pBits + i * lr.Pitch, img + i * W, (u32)W * 4);
    ((pfnUnlockRect)VT(tex, 20))(tex, 0);
    mem_free(img);
    L->tex = tex; L->w = W; L->h = H;
    return 1;
}

static void build_atlas(Atlas *a, void *dev, Rebuilt *rb) {
    char line[300]; i32 from_ttf = rb && ttf_ready(rb->map);
    a->failed = 1;
    if (!*(u8 **)(a->font + FONT_CHARS) || !*(u8 **)(a->font + FONT_PIXELS) || a->count <= 0) return;
    a->styled = from_ttf && g_style;
    if (a->styled) {
        float cap = rb->cap1, soft = cap * (float)g_soften / 100.0f, glow = cap * (float)g_glow / 100.0f;
        i32 pm = soft > 0.01f ? iceil(soft * 3.0f) : 0, pg = iceil(glow * 3.0f) + 1, kg = a->k < 2 ? a->k : 2;
        if (!build_layer(a, &a->main, rb, a->k, pm, soft, 1.0f, dev, 1)) return;
        if (g_glow_opacity > 0 && glow > 0.01f && !build_layer(a, &a->glow, rb, kg, pg, glow, 2.0f, dev, 1)) a->glow.tex = NULL;
    } else {
        if (!build_layer(a, &a->main, rb, a->k, 0, 0.0f, 1.0f, dev, 1)) return;
    }
    a->k = a->main.k; a->device = dev; a->failed = 0;

    line[0] = 0;
    scat(line, "atlas built: "); scat(line, tag_path_of(CLASS_FONT, a->font));
    scat(line, " glyphs "); scat_int(line, a->count); scat(line, " scale x"); scat_int(line, a->main.k);
    scat(line, " size "); scat_int(line, a->main.w); scat(line, "x"); scat_int(line, a->main.h);
    scat(line, from_ttf ? " source TrueType" : " source smooth-upscale");
    if (a->styled) { scat(line, ", soft style"); if (a->glow.tex) { scat(line, " + glow "); scat_int(line, a->glow.w); scat(line, "x"); scat_int(line, a->glow.h); } }
    if (rb && rb->map && rb->map->caps) scat(line, ", capitals");
    log_line(line);
}

static void free_atlas(Atlas *a, i32 release) {
    if (release) {
        if (a->main.tex) ((pfnRelease)VT(a->main.tex, 2))(a->main.tex);
        if (a->glow.tex) ((pfnRelease)VT(a->glow.tex, 2))(a->glow.tex);
    }
    mem_free(a->main.rects); mem_free(a->glow.rects);
    memset(a, 0, sizeof *a);
}

/* is this font one of the ttf_fonts tag paths? (resolved once per map) */
static u32 g_ttf_targets_key = 0xFFFFFFFFu;
static FontMap *ttf_target(u8 *font) {
    i32 i; u32 key = map_key();
    if (!g_ttf_font_count) return NULL;
    if (key != g_ttf_targets_key) {
        for (i = 0; i < g_ttf_font_count; i++) g_maps[i].target = find_tag(CLASS_FONT, g_maps[i].tag);
        g_ttf_targets_key = key;
    }
    for (i = 0; i < g_ttf_font_count; i++) if (g_maps[i].target == font) return &g_maps[i];
    return NULL;
}

static Atlas *get_atlas(u8 *font, void *dev, i32 k) {
    i32 i, n; u32 sig; Atlas *slot = NULL; Rebuilt *rb = NULL; FontMap *fm; u16 stamp = *(u16 *)ADDR_STRING_STAMP;
    /* fast path: known atlas, same string batch */
    for (i = 0; i < MAX_ATLASES; i++) {
        Atlas *a = &g_atlas[i];
        if (a->font == font && a->req_k == k && a->device == dev && a->stamp == stamp) return a->failed ? NULL : a;
    }
    /* TrueType fonts: rebuild the tag in memory when first seen, or after a map reload */
    if ((fm = ttf_target(font)) != NULL) {
        rb = find_rebuilt(font);
        if (!rb || rb->sig != font_sig(font)) rb = rebuild_font(font, fm);
    } else if (!g_smooth_other) {
        return NULL;
    }
    n = *(i32 *)(font + FONT_NCHARS);
    sig = font_sig(font);
    if (!sig) return NULL;
    for (i = 0; i < MAX_ATLASES; i++) {
        Atlas *a = &g_atlas[i];
        if (a->font == font) {
            if (a->req_k == k && a->device == dev && a->count == n && a->sig == sig) { a->stamp = stamp; return a->failed ? NULL : a; }
            free_atlas(a, a->device == dev);
            slot = a; break;
        }
        if (!a->font && !slot) slot = a;
    }
    if (!slot) { slot = &g_atlas[0]; free_atlas(slot, slot->device == dev); }
    slot->font = font; slot->count = n; slot->sig = sig; slot->k = k; slot->req_k = k; slot->device = dev; slot->stamp = stamp;
    build_atlas(slot, dev, rb);
    return slot->failed ? NULL : slot;
}

/* ======================================================================
 *  High-res bitmap replacements (*.shb)
 * ====================================================================== */
typedef struct {
    char path[256];
    i32 index;          /* bitmap index inside the tag */
    i32 bw, bh, scale;  /* base size and stored scale */
    u8 *data;           /* BGRA, (bw*scale) x (bh*scale) */
    u8 *bmd;            /* resolved bitmap_data for the current map */
    u32 key;            /* map key it was resolved for */
    void *tex;          /* our texture */
    void *tex_device;
    i32 tex_k;
    i32 hits;
    i32 resolve_tries;
} Hires;
#define MAX_HIRES 32
static Hires g_hires[MAX_HIRES];
static i32 g_hires_count = 0;

static void load_hires(void) {
    char pattern[400], path[600], line[700]; HANDLE fh; u8 fd[320 + 8];
    pattern[0] = 0; scat(pattern, g_dir); scat(pattern, "spv3_hires\\*.shb");
    fh = FindFirstFileA(pattern, fd);
    if (fh == (HANDLE)-1) { log_line("no high-res bitmaps found (controls\\spv3_hires\\*.shb)"); return; }
    do {
        HANDLE f; u32 size, got; u8 *buf; const char *name = (const char *)(fd + 44);
        path[0] = 0; scat(path, g_dir); scat(path, "spv3_hires\\"); scat(path, name);
        f = CreateFileA(path, 0x80000000u /*GENERIC_READ*/, 1, NULL, 3 /*OPEN_EXISTING*/, 0x80, NULL);
        if (f == (HANDLE)-1) continue;
        size = GetFileSize(f, NULL);
        buf = (size > 288 && size < (64u << 20)) ? mem_alloc(size) : NULL;
        if (buf && ReadFile(f, buf, size, &got, NULL) && got == size && *(u32 *)buf == 0x31424853u /*'SHB1'*/ && g_hires_count < MAX_HIRES) {
            Hires *h = &g_hires[g_hires_count];
            memcpy(h->path, buf + 8, 255); h->path[255] = 0;
            h->index = *(i32 *)(buf + 264); h->bw = *(i32 *)(buf + 268); h->bh = *(i32 *)(buf + 272); h->scale = *(i32 *)(buf + 276);
            if (h->scale >= 1 && h->scale <= 16 && (u32)(h->bw * h->scale * h->bh * h->scale * 4 + 288) <= size) {
                h->data = buf + 288; g_hires_count++;
                line[0] = 0; scat(line, "high-res bitmap loaded: "); scat(line, h->path); scat(line, " #"); scat_int(line, h->index);
                scat(line, " "); scat_int(line, h->bw); scat(line, "x"); scat_int(line, h->bh); scat(line, " at x"); scat_int(line, h->scale);
                log_line(line);
                buf = NULL;
            }
        }
        if (buf) { line[0] = 0; scat(line, "ignored (bad file): "); scat(line, path); log_line(line); mem_free(buf); }
        CloseHandle(f);
    } while (FindNextFileA(fh, fd));
    FindClose(fh);
}

/* box-filter the stored image down to bw*k x bh*k */
static void *make_hires_texture(Hires *h, void *dev, i32 k) {
    i32 S = h->scale, W, H, x, y; void *tex = NULL; D3DLOCKED_RECT lr; float r;
    if (k > S) k = S;
    W = h->bw * k; H = h->bh * k; r = (float)S / (float)k;
    if (((pfnCreateTexture)VT(dev, 23))(dev, W, H, 1, 0, 21, 1, &tex, NULL) < 0 || !tex) return NULL;
    if (((pfnLockRect)VT(tex, 19))(tex, 0, &lr, NULL, 0) < 0) { ((pfnRelease)VT(tex, 2))(tex); return NULL; }
    for (y = 0; y < H; y++) {
        u8 *row = (u8 *)lr.pBits + y * lr.Pitch;
        float y0 = (float)y * r, y1 = y0 + r;
        for (x = 0; x < W; x++) {
            float x0 = (float)x * r, x1 = x0 + r, acc[4] = {0, 0, 0, 0}, wsum = 0; i32 sx, sy, c;
            for (sy = ifloor(y0); sy < iceil(y1); sy++) {
                float wy = (sy + 1 < y1 ? sy + 1 : y1) - (sy > y0 ? sy : y0);
                for (sx = ifloor(x0); sx < iceil(x1); sx++) {
                    float wx = (sx + 1 < x1 ? sx + 1 : x1) - (sx > x0 ? sx : x0), w = wx * wy;
                    const u8 *p = h->data + ((u32)sy * (u32)(h->bw * S) + (u32)sx) * 4;
                    for (c = 0; c < 4; c++) acc[c] += w * (float)p[c];
                    wsum += w;
                }
            }
            for (c = 0; c < 4; c++) row[x * 4 + c] = (u8)iround(acc[c] / wsum);
        }
    }
    ((pfnUnlockRect)VT(tex, 20))(tex, 0);
    return tex;
}

static pfnSetTexture g_orig_set_texture = NULL;
static void *g_hooked_vtable = NULL;
static i32 g_frame_k = 2;

static u32 g_st_calls = 0, g_st_reports = 0;

static void resolve_hires(Hires *h, u32 key) {
    u8 *t = find_tag(CLASS_BITM, h->path); char line[500];
    h->bmd = NULL; h->key = key; h->resolve_tries++;
    line[0] = 0; scat(line, "map check: "); scat(line, h->path);
    if (!t) scat(line, " -> tag not in this map");
    else if (h->index >= *(i32 *)(t + BITM_COUNT)) scat(line, " -> bitmap index out of range");
    else {
        u8 *bmd = *(u8 **)(t + BITM_PTR) + h->index * BMD_SIZE;
        if (*(i16 *)(bmd + 4) == h->bw && *(i16 *)(bmd + 6) == h->bh) { h->bmd = bmd; scat(line, " -> found, texture "); scat_hex(line, *(u32 *)(bmd + BMD_TEX)); }
        else { scat(line, " -> size mismatch "); scat_int(line, *(i16 *)(bmd + 4)); scat(line, "x"); scat_int(line, *(i16 *)(bmd + 6)); }
    }
    if (h->resolve_tries <= 3 || h->bmd) log_line(line);
}

static void precision_frame(void);
static i32 WINAPI hook_set_texture(void *dev, u32 stage, void *tex) {
    g_st_calls++;
    if ((g_st_calls & 1023) == 0) precision_frame();
    if (tex && g_enabled && g_hires_count) {
        u32 key = map_key(); i32 i;
        for (i = 0; i < g_hires_count; i++) {
            Hires *h = &g_hires[i];
            if (h->key != key || (!h->bmd && (g_st_calls & 4095) == 0)) resolve_hires(h, key);
            if (h->bmd && *(void **)(h->bmd + BMD_TEX) == tex) {
                if (!h->tex || h->tex_device != dev || h->tex_k != g_frame_k) {
                    if (h->tex && h->tex_device == dev) ((pfnRelease)VT(h->tex, 2))(h->tex);
                    h->tex = make_hires_texture(h, dev, g_frame_k); h->tex_device = dev; h->tex_k = g_frame_k;
                    if (!h->tex) log_line("could not create high-res texture");
                }
                if (h->tex) {
                    if (!h->hits++) { char line[400]; line[0] = 0; scat(line, "high-res bitmap in use: "); scat(line, h->path); scat(line, " at x"); scat_int(line, g_frame_k > h->scale ? h->scale : g_frame_k); log_line(line); }
                    tex = h->tex;
                }
                break;
            }
        }
    }
    if ((g_st_calls & 0x3FFFF) == 0 && g_st_reports < 6 && g_hires_count) {
        char line[500]; Hires *h = &g_hires[0]; g_st_reports++;
        line[0] = 0; scat(line, "status: texture binds "); scat_int(line, (i32)g_st_calls);
        scat(line, ", "); scat(line, h->path); scat(line, h->bmd ? " found" : " not found");
        if (h->bmd) { scat(line, ", Halo texture "); scat_hex(line, *(u32 *)(h->bmd + BMD_TEX)); }
        scat(line, ", replaced "); scat_int(line, h->hits); scat(line, " times");
        log_line(line);
    }
    return g_orig_set_texture(dev, stage, tex);
}

static void hook_device(void *dev) {
    void **vt = *(void ***)dev; u32 old;
    if (!g_hires_count || vt[65] == (void *)hook_set_texture) return;
    if (!VirtualProtect(&vt[65], 4, 0x40, &old)) { if (g_hooked_vtable != vt) log_line("could not hook SetTexture"); g_hooked_vtable = vt; return; }
    g_orig_set_texture = (pfnSetTexture)vt[65];
    vt[65] = (void *)hook_set_texture;
    VirtualProtect(&vt[65], 4, old, &old);
    log_line(g_hooked_vtable ? "texture binding hook was replaced by something else; hooked it again" : "hooked texture binding for high-res bitmaps");
    g_hooked_vtable = vt;
}

/* ======================================================================
 *  More particles (same method as OpenSauce's upgrade, sized by measurement)
 *  - the particle pool is allocated from Halo's fixed 0x440000-byte game state,
 *    which has no overflow check (tag data sits right after it), so the DLL
 *    first measures how much of it Halo + OpenSauce use, then grows the pool
 *    only into what is free, minus a safety margin.
 *  - the renderer collects visible particles into a 1024-entry list on the
 *    stack; five instructions are pointed at our own list instead.
 * ====================================================================== */
__declspec(dllimport) BOOL WINAPI WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
#define ADDR_PARTICLE_COUNT_PUSH 0x45b4b6u   /* push 0x400 before game_state_data_new("particle") */
#define ADDR_PARTICLE_DATA       0x8160f0u   /* data_array * particles */
#define ADDR_GS_BASE             0x67dd88u   /* game state base address */
#define ADDR_GS_USED             0x67dd8cu   /* game state bytes allocated */
#define PARTICLE_SIZE            0x70
#define MAX_PARTICLES_CAP        8192
typedef struct { i16 index, def, field_2c; u8 flag; u8 pad; } RenderedParticle;
static RenderedParticle g_rendered_particles[MAX_PARTICLES_CAP];
static i32 g_particles_want = 0, g_particles_set = 0, g_particles_before = 0, g_particle_margin_kb = 512;
static char g_calib[300];

static i32 write_bytes(u32 addr, const u8 *b, u32 n) {
    u32 old, i;
    if (!VirtualProtect((void *)addr, n, 0x40, &old)) return 0;
    for (i = 0; i < n; i++) ((u8 *)addr)[i] = b[i];
    VirtualProtect((void *)addr, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, n);
    return 1;
}
static void lea_patch(u8 *b, u8 op0, u8 op1, u8 op2, u32 imm) { /* 7-byte lea reg,[imm32(+idx*8)] */
    b[0] = op0; b[1] = op1;
    if (op2) { b[2] = op2; *(u32 *)(b + 3) = imm; }
    else { *(u32 *)(b + 2) = imm; b[6] = 0x90; }
}

static void particles_setup(void) {
    static const u8 orig[5][7] = {
        {0x8d, 0x8c, 0xcc, 0x00, 0x05, 0x00, 0x00}, {0x8d, 0x84, 0xc4, 0x04, 0x05, 0x00, 0x00},
        {0x8d, 0x8c, 0x24, 0x04, 0x05, 0x00, 0x00}, {0x8d, 0x84, 0x24, 0x04, 0x05, 0x00, 0x00},
        {0x8d, 0x84, 0x24, 0x00, 0x05, 0x00, 0x00}};
    static const u32 sites[5] = {0x5136ba, 0x51374b, 0x513752, 0x513779, 0x5137cb};
    char line[300]; u8 *push = (u8 *)ADDR_PARTICLE_COUNT_PUSH; i32 i, j, base_used, capacity, free_bytes, n, others_patched = 0;
    u8 b[5][7]; u32 arr = (u32)g_rendered_particles;

    g_calib[0] = 0; scat(g_calib, g_dir); scat(g_calib, "spv3_sharp_text_particles.ini");
    g_particles_want = GetPrivateProfileIntA("particles", "max_particles", 0, g_ini);
    g_particle_margin_kb = GetPrivateProfileIntA("particles", "safety_margin_kb", 512, g_ini);
    if (push[0] != 0x68) { log_line("particles: unexpected code at 0x45b4b6; not changing particles"); return; }
    g_particles_before = *(i32 *)(push + 1);
    for (i = 0; i < 5; i++) for (j = 0; j < 7; j++) if (((u8 *)sites[i])[j] != orig[i][j]) others_patched = 1;
    line[0] = 0; scat(line, "particles: game currently allocates "); scat_int(line, g_particles_before);
    scat(line, others_patched ? " (render list already redirected by another mod)" : " (stock render list)");
    log_line(line);
    if (*(u32 *)ADDR_PARTICLE_DATA) { log_line("particles: pool already allocated before this DLL loaded; can't change it"); return; }
    if (g_particles_want <= g_particles_before) return;
    if (g_particles_before != 1024 && !others_patched) { log_line("particles: unexpected count with stock render list; not changing"); return; }

    base_used = GetPrivateProfileIntA("measured", "game_state_used_without_upgrade", 0, g_calib);
    capacity = GetPrivateProfileIntA("measured", "game_state_capacity", 0, g_calib);
    if (base_used <= 0 || capacity <= 0) {
        log_line("particles: first run - measuring free game-state memory; more particles from the next launch");
        return;
    }
    free_bytes = capacity - base_used - g_particle_margin_kb * 1024;
    n = g_particles_before + (free_bytes > 0 ? free_bytes / PARTICLE_SIZE : 0);
    if (n > g_particles_want) n = g_particles_want;
    if (n > MAX_PARTICLES_CAP) n = MAX_PARTICLES_CAP;
    if (n <= g_particles_before) { log_line("particles: not enough free game-state memory to add particles"); return; }

    lea_patch(b[0], 0x8d, 0x0c, 0xcd, arr);       /* lea ecx,[arr+ecx*8] */
    lea_patch(b[1], 0x8d, 0x04, 0xc5, arr);       /* lea eax,[arr+eax*8] */
    lea_patch(b[2], 0x8d, 0x0d, 0, arr);          /* lea ecx,[arr]       */
    lea_patch(b[3], 0x8d, 0x05, 0, arr + 4);      /* lea eax,[arr+4]     */
    lea_patch(b[4], 0x8d, 0x05, 0, arr);          /* lea eax,[arr]       */
    for (i = 0; i < 5; i++) if (!write_bytes(sites[i], b[i], 7)) { log_line("particles: could not patch the renderer"); return; }
    {
        u8 p[5]; p[0] = 0x68; *(u32 *)(p + 1) = (u32)n;
        if (!write_bytes(ADDR_PARTICLE_COUNT_PUSH, p, 5)) { log_line("particles: could not patch the count"); return; }
    }
    g_particles_set = n;
    line[0] = 0; scat(line, "particles: limit raised from "); scat_int(line, g_particles_before); scat(line, " to "); scat_int(line, n);
    scat(line, " (asked for "); scat_int(line, g_particles_want); scat(line, ", free game state "); scat_int(line, free_bytes / 1024); scat(line, " KB after margin)");
    log_line(line);
}

/* after Halo has set up its game state: record usage for next launch */
static i32 g_particles_measured = 0;
static void particles_measure(void) {
    u8 *data = *(u8 **)ADDR_PARTICLE_DATA; char line[300], v[32];
    i32 used, capacity, count, extra;
    if (g_particles_measured || !data) return;
    g_particles_measured = 1;
    used = *(i32 *)ADDR_GS_USED;
    capacity = (i32)(0x40440000u - *(u32 *)ADDR_GS_BASE);
    count = *(i16 *)(data + 0x20);
    extra = g_particles_set ? (g_particles_set - g_particles_before) * PARTICLE_SIZE : 0;
    line[0] = 0; scat(line, "particles: pool has "); scat_int(line, count); scat(line, " slots; game state used ");
    scat_int(line, used / 1024); scat(line, " KB of "); scat_int(line, capacity / 1024); scat(line, " KB");
    log_line(line);
    if (used > capacity) log_line("particles: WARNING game state over capacity - set max_particles=0");
    if (capacity <= 0 || capacity > 0x1000000 || used <= 0) return;
    v[0] = 0; scat_int(v, used - extra); WritePrivateProfileStringA("measured", "game_state_used_without_upgrade", v, g_calib);
    v[0] = 0; scat_int(v, capacity); WritePrivateProfileStringA("measured", "game_state_capacity", v, g_calib);
}

/* ======================================================================
 *  Rendering precision fixes
 *  1. FPU precision: Halo creates its Direct3D device without
 *     D3DCREATE_FPU_PRESERVE, so Direct3D drops the main thread's x87 maths to
 *     single precision. World positions far from the origin then round coarsely
 *     and geometry jitters/flickers. We add the flag at CreateDevice (0x51a983);
 *     if the device already exists, we restore double precision on the thread.
 *  2. Decal z-bias slope: Halo sets -2 only on AMD cards; -2 everywhere stops
 *     decals z-fighting with the level on other GPUs (same as Chimera).
 * ====================================================================== */
#define ADDR_CREATEDEVICE_FLAGS 0x51a983u   /* add edi,edx ; mov edx,[esp+0x28] ; push edi (flags) */
#define ADDR_DECAL_ZBIAS        0x6bde58u   /* float decal slope, +4 transparent decal slope */
static i32 g_fpu_fix = 1, g_fpu_mode = 0, g_decal_fix = 1;

__attribute__((naked)) static void createdevice_flags_stub(void) {
    __asm__ volatile(
        "addl %edx, %edi\n\t"
        "orl $2, %edi\n\t"            /* D3DCREATE_FPU_PRESERVE */
        "movl 0x2c(%esp), %edx\n\t"   /* original mov edx,[esp+0x28], +4 for our return address */
        "ret\n\t");
}

static void precision_setup(void) {
    static const u8 orig[6] = {0x03, 0xfa, 0x8b, 0x54, 0x24, 0x28};
    u8 b[6]; i32 j;
    g_fpu_fix = GetPrivateProfileIntA("precision", "fpu_precision_fix", 1, g_ini);
    g_decal_fix = GetPrivateProfileIntA("precision", "decal_zbias_fix", 1, g_ini);
    if (!g_fpu_fix) return;
    if (*(void **)ADDR_DEVICE) {
        g_fpu_mode = 2;
        log_line("precision: Direct3D device already exists; will restore double precision on the game thread instead");
        return;
    }
    for (j = 0; j < 6; j++) if (((u8 *)ADDR_CREATEDEVICE_FLAGS)[j] != orig[j]) {
        g_fpu_mode = 2;
        log_line("precision: CreateDevice code differs (another mod?); will restore double precision on the game thread instead");
        return;
    }
    b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)createdevice_flags_stub - (ADDR_CREATEDEVICE_FLAGS + 5)); b[5] = 0x90;
    if (write_bytes(ADDR_CREATEDEVICE_FLAGS, b, 6)) { g_fpu_mode = 1; log_line("precision: Direct3D will keep Halo's floating-point precision (FPU_PRESERVE)"); }
    else { g_fpu_mode = 2; log_line("precision: could not patch CreateDevice; will restore precision on the game thread"); }
}

/* called from the render-thread hooks */
static i32 g_precision_logged = 0;
static void precision_frame(void) {
    if (g_fpu_mode == 2) {
        u16 cw;
        __asm__ volatile("fnstcw %0" : "=m"(cw));
        if ((cw & 0x0300) != 0x0200) {           /* precision control: 10b = 53-bit (double) */
            cw = (u16)((cw & ~0x0300) | 0x0200);
            __asm__ volatile("fldcw %0" : : "m"(cw));
            if (!g_precision_logged) { g_precision_logged = 1; log_line("precision: restored double precision on the game thread"); }
        }
    }
    if (g_decal_fix) {
        float *z = (float *)ADDR_DECAL_ZBIAS;
        if (z[0] != -2.0f || z[1] != -2.0f) {
            if (!g_precision_logged && g_fpu_mode != 2) { g_precision_logged = 1; log_line("precision: decal z-bias slope set to -2"); }
            z[0] = -2.0f; z[1] = -2.0f;
        }
    }
}

/* ======================================================================
 *  The letter hook
 * ====================================================================== */
static i32 g_key_was_down = 0, g_logged_first = 0;

/* one textured quad: glyph sub-rect (x, y, dx, dy) of a layer, grown by `grow` units, moved by `off` */
static void draw_layer_quad(void *dev, Layer *L, i32 idx, float cw, float ch,
                            i16 x0, i16 y0, i16 x, i16 y, i16 dx, i16 dy, i32 grow, float off, u32 color) {
    Vertex v[4]; i32 i, k = L->k, p = L->pad;
    float U0 = ((float)(L->rects[idx].ax + (p + x - grow) * k) / (float)L->w) * cw;
    float V0 = ((float)(L->rects[idx].ay + (p + y - grow) * k) / (float)L->h) * ch;
    float U1 = ((float)(L->rects[idx].ax + (p + x + dx + grow) * k) / (float)L->w) * cw;
    float V1 = ((float)(L->rects[idx].ay + (p + y + dy + grow) * k) / (float)L->h) * ch;
    v[0].x = v[3].x = (float)(x0 - grow) + off;  v[1].x = v[2].x = (float)(x0 + dx + grow) + off;
    v[0].y = v[1].y = (float)(y0 - grow) + off;  v[2].y = v[3].y = (float)(y0 + dy + grow) + off;
    v[0].u = v[3].u = U0; v[1].u = v[2].u = U1;
    v[0].v = v[1].v = V0; v[2].v = v[3].v = V1;
    for (i = 0; i < 4; i++) { v[i].z = 0.0f; v[i].color = color; }
    ((pfnDrawPrimitiveUP)VT(dev, 83))(dev, 6 /*TRIANGLEFAN*/, 2, v, sizeof(Vertex));
}

void __cdecl sharp_draw_char(i32 a1, u8 *font, u8 *fc, u32 color, i32 x0_, i32 y0_, i32 x_, i32 y_, i32 dx_, i32 dy_) {
    void *dev; u8 *cache; Atlas *at; u8 *chars; i32 idx, whole;
    i16 x0 = (i16)x0_, y0 = (i16)y0_, x = (i16)x_, y = (i16)y_, dx = (i16)dx_, dy = (i16)dy_;
    float cw, ch;
    u32 shadow;

    if (g_toggle_key) {
        i32 down = (GetAsyncKeyState(g_toggle_key) & 0x8000) != 0;
        if (down && !g_key_was_down) { g_enabled = !g_enabled; log_line(g_enabled ? "toggled ON" : "toggled OFF"); }
        g_key_was_down = down;
    }
    dev = *(void **)ADDR_DEVICE;
    if (dev) { hook_device(dev); g_frame_k = screen_scale(dev); }
    if (!g_particles_measured) particles_measure();
    precision_frame();
    if (!g_enabled || !font || !fc) goto original;
    cache = *(u8 **)ADDR_CACHE_BITMAP;
    if (!dev || !cache) goto original;

    at = get_atlas(font, dev, g_frame_k);     /* may rebuild the font: read the table after */
    chars = *(u8 **)(font + FONT_CHARS);
    if (!at || !chars || fc < chars) goto original;
    idx = (i32)(fc - chars) / CH_SIZE;
    if (idx >= at->count || !at->main.rects[idx].valid) goto original;
    if (!g_logged_first) {
        char line[128]; line[0] = 0; g_logged_first = 1;
        scat(line, "first sharp letter drawn, scale x"); scat_int(line, at->k);
        log_line(line);
    }
    if (!(*(u8 *)ADDR_CAN_DRAW_A && *(i16 *)ADDR_CAN_DRAW_B == 1)) return;

    /* Halo's text shader multiplies texel coordinates by 1/cache size */
    cw = (float)*(i16 *)(cache + 4); ch = (float)*(i16 *)(cache + 6);
    shadow = *(u32 *)ADDR_SHADOW_COLOR;
    if (!shadow) shadow = color & 0xFF000000u;
    /* the whole glyph (not clipped by a text box edge): margins may be drawn */
    whole = x == 0 && y == 0 && dx == *(i16 *)(fc + CH_BW) && dy == *(i16 *)(fc + CH_BH);

    if (at->styled) {
        if (at->glow.tex && at->glow.rects[idx].valid) {
            u32 a = ((shadow >> 24) * (u32)g_glow_opacity) / 100u;
            ((pfnSetTexture)VT(dev, 65))(dev, 0, at->glow.tex);
            draw_layer_quad(dev, &at->glow, idx, cw, ch, x0, y0, x, y, dx, dy, whole ? at->glow.pad : 0, 0.0f, (a << 24) | (shadow & 0x00FFFFFFu));
        }
        ((pfnSetTexture)VT(dev, 65))(dev, 0, at->main.tex);
        if (g_hard_shadow) draw_layer_quad(dev, &at->main, idx, cw, ch, x0, y0, x, y, dx, dy, whole ? at->main.pad : 0, 1.0f, shadow);
        draw_layer_quad(dev, &at->main, idx, cw, ch, x0, y0, x, y, dx, dy, whole ? at->main.pad : 0, 0.0f, color);
    } else {
        ((pfnSetTexture)VT(dev, 65))(dev, 0, at->main.tex);
        draw_layer_quad(dev, &at->main, idx, cw, ch, x0, y0, x, y, dx, dy, 0, 1.0f, shadow);
        draw_layer_quad(dev, &at->main, idx, cw, ch, x0, y0, x, y, dx, dy, 0, 0.0f, color);
    }
    ((pfnSetTexture)VT(dev, 65))(dev, 0, *(void **)(cache + 0x28));
    return;

original:
    g_orig(a1, font, fc, color, x0_, y0_, x_, y_, dx_, dy_);
}

/* ---------- install ---------- */
static i32 patch_push(u32 addr, u32 expect, u32 value, char *why) {
    u8 *p = (u8 *)addr; u32 old;
    if (p[0] != 0x68 || *(u32 *)(p + 1) != expect) {
        scat(why, "unexpected bytes at "); scat_hex(why, addr); scat(why, ": ");
        scat_hex(why, *(u32 *)p); scat(why, " "); scat_hex(why, *(u32 *)(p + 4));
        return 0;
    }
    if (!VirtualProtect(p + 1, 4, 0x40, &old)) { scat(why, "VirtualProtect failed"); return 0; }
    *(u32 *)(p + 1) = value;
    VirtualProtect(p + 1, 4, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return 1;
}

static const u8 g_sig_draw_char[] = {0x8B, 0x44, 0x24, 0x08, 0x83, 0xEC, 0x78, 0x56, 0x8B, 0xB4, 0x24, 0x88, 0x00, 0x00, 0x00};
static const u8 g_sig_flush[] = {0xA0, 0x58, 0x37, 0x67, 0x00, 0x84, 0xC0, 0x74, 0x22, 0xB8, 0x68, 0x37, 0x67, 0x00};

static void install(HANDLE self) {
    char line[400]; i32 i; u32 j; u8 *exe = (u8 *)GetModuleHandleA(NULL);
    GetModuleFileNameA(self, g_dir, sizeof g_dir);
    for (i = slen(g_dir); i > 0 && g_dir[i - 1] != '\\' && g_dir[i - 1] != '/'; i--) ;
    g_dir[i] = 0;
    g_ini[0] = 0; scat(g_ini, g_dir); scat(g_ini, "spv3_sharp_text.ini");
    g_log[0] = 0; scat(g_log, g_dir); scat(g_log, "spv3_sharp_text.log");
    load_settings();
    log_line("---- SPV3 Sharp Text v0.7 starting ----");

    if (exe != (u8 *)0x400000 || *(u32 *)(exe + 0x3C) > 0x1000) { log_line("not loaded into a Halo 1.0.10 executable; doing nothing"); return; }
    particles_setup();
    precision_setup();
    for (j = 0; j < sizeof g_sig_draw_char; j++) if (((u8 *)ADDR_DRAW_CHAR)[j] != g_sig_draw_char[j]) {
        log_line("letter-draw function not found at 0x518580 (different Halo build or patched); doing nothing"); return; }
    for (j = 0; j < sizeof g_sig_flush; j++) if (((u8 *)ADDR_FLUSH_CACHE)[j] != g_sig_flush[j]) {
        log_line("glyph-cache function not found at 0x518550; doing nothing"); return; }
    line[0] = 0;
    if (!patch_push(ADDR_PUSH_8BIT, ADDR_DRAW_CHAR, (u32)sharp_draw_char, line)) { log_line(line); return; }
    if (!patch_push(ADDR_PUSH_16BIT, ADDR_DRAW_CHAR, (u32)sharp_draw_char, line)) {
        char tmp[64]; tmp[0] = 0; patch_push(ADDR_PUSH_8BIT, (u32)sharp_draw_char, ADDR_DRAW_CHAR, tmp);
        log_line(line); return;
    }
    line[0] = 0; scat(line, "hooked letter drawing. enabled="); scat_int(line, g_enabled);
    scat(line, " toggle_key="); scat_int(line, g_toggle_key);
    log_line(line);
    for (i = 0; i < g_ttf_font_count; i++) {
        line[0] = 0; scat(line, "font map: "); scat(line, g_maps[i].tag); scat(line, " -> "); scat(line, g_maps[i].face);
        scat(line, " ("); scat(line, g_maps[i].file); scat(line, ")"); log_line(line);
    }
    load_hires();
}

BOOL WINAPI DllMain(HANDLE self, u32 reason, void *reserved) {
    (void)reserved;
    if (reason == 1) { DisableThreadLibraryCalls(self); install(self); }
    return 1;
}
