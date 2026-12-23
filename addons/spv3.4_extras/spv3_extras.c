/*
 * SPV3.4 Extras v0.8 — controls\spv3.4_extras.dll (formerly SPV3 Sharp Text)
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
__declspec(dllimport) HANDLE WINAPI LoadLibraryA(const char *);
__declspec(dllimport) i32 WINAPI IsBadReadPtr(const void *, u32);
__declspec(dllimport) void *WINAPI GetProcAddress(HANDLE, const char *);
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
__declspec(dllimport) u32 WINAPI SendInput(u32, void *, i32);
__declspec(dllimport) HANDLE WINAPI GetForegroundWindow(void);
__declspec(dllimport) u32 WINAPI GetWindowThreadProcessId(HANDLE, u32 *);
__declspec(dllimport) u32 WINAPI GetCurrentProcessId(void);
__declspec(dllimport) HANDLE WINAPI CreateThread(void *, u32, u32(WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) void WINAPI Sleep(u32);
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
int memcmp(const void *a, const void *b, unsigned n) { const u8 *p = a, *q = b; while (n--) { if (*p != *q) return *p - *q; p++; q++; } return 0; }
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
    g_enabled = GetPrivateProfileIntA("general", "enabled", 1, g_ini);
    g_toggle_key = GetPrivateProfileIntA("general", "toggle_key", 0xDC, g_ini);
    g_min_scale = GetPrivateProfileIntA("general", "min_scale", 2, g_ini);
    g_max_scale = GetPrivateProfileIntA("general", "max_scale", 8, g_ini);
    g_sharp = GetPrivateProfileIntA("general", "sharpness", 100, g_ini);
    g_logging = GetPrivateProfileIntA("general", "log", 1, g_ini);
    g_smooth_other = GetPrivateProfileIntA("general", "smooth_other_fonts", 1, g_ini);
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
static void sun_frame(void);
static void render_limits_apply(void);
static void particles_measure(void);
static i32 g_render_limits_done, g_particles_measured;
static i32 WINAPI hook_set_texture(void *dev, u32 stage, void *tex) {
    g_st_calls++;
    if ((g_st_calls & 1023) == 0) { precision_frame(); sun_frame(); if (!g_render_limits_done) render_limits_apply(); if (!g_particles_measured) particles_measure(); }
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

typedef i32 (WINAPI *pfnSetSamplerState)(void *, u32, u32, u32);
static pfnSetSamplerState g_orig_set_sampler = NULL;
static i32 g_aniso = 16;
static void *g_orig_sampler_fn_ptr = NULL;
static i32 WINAPI hook_set_sampler(void *dev, u32 sampler, u32 type, u32 value);
static i32 hook_slot(void **vt, i32 slot, void *fn, void **orig) {
    u32 old;
    if (vt[slot] == fn) return 1;
    if (!VirtualProtect(&vt[slot], 4, 0x40, &old)) return 0;
    *orig = vt[slot]; vt[slot] = fn;
    VirtualProtect(&vt[slot], 4, old, &old);
    return 2;
}
/* CEnshine's model_environment shaders read Halo's self-illumination colour, alpha
 * reference and fog colour from c4-c6, but OpenSauce reuses c5-c7 for its own values.
 * The merged shader files read them from c28-c30 instead; copy Halo's writes there. */
typedef i32 (WINAPI *pfnSetPSConstF)(void *, u32, const float *, u32);
static pfnSetPSConstF g_orig_set_psconst = NULL;
static void *g_orig_psconst_ptr = NULL;
static i32 WINAPI hook_set_psconst(void *dev, u32 start, const float *data, u32 count) {
    u32 ret = (u32)__builtin_return_address(0);
    i32 r = g_orig_set_psconst(dev, start, data, count);
    if (ret >= 0x401000u && ret < 0x600000u && data && start <= 6 && start + count > 4) {
        u32 a = start > 4 ? start : 4, b = start + count < 7 ? start + count : 7;
        g_orig_set_psconst(dev, a + 24, data + (a - start) * 4, b - a);
    }
    return r;
}
static i32 write_bytes(u32 addr, const u8 *b, u32 n);
static i32 jmp_patch(u32 at, void *to, u32 len);
static i32 match(u32 addr, const u8 *b, u32 n);
__declspec(dllimport) u32 WINAPI GetTickCount(void);
#include "spv3_gbatch.c"
static void hook_device(void *dev) {
    void **vt = *(void ***)dev; i32 a, b, c;
    gb_hook(dev);
    if (vt[65] == (void *)hook_set_texture && vt[109] == (void *)hook_set_psconst && (!g_aniso || vt[69] == (void *)hook_set_sampler)) return;
    a = hook_slot(vt, 65, (void *)hook_set_texture, (void **)&g_orig_set_texture);
    b = g_aniso ? hook_slot(vt, 69, (void *)hook_set_sampler, &g_orig_sampler_fn_ptr) : 1;
    if (b == 2) g_orig_set_sampler = (pfnSetSamplerState)g_orig_sampler_fn_ptr;
    c = hook_slot(vt, 109, (void *)hook_set_psconst, &g_orig_psconst_ptr);
    if (c == 2) g_orig_set_psconst = (pfnSetPSConstF)g_orig_psconst_ptr;
    if (!a || !b || !c) { if (g_hooked_vtable != vt) log_line("could not hook Direct3D functions"); g_hooked_vtable = vt; return; }
    log_line(g_hooked_vtable ? "Direct3D hooks were replaced by something else; hooked them again" : "hooked Direct3D texture binding, filtering and shader constants");
    g_hooked_vtable = vt;
}

/* ======================================================================
 *  Bigger engine limits that live in Halo's game state
 *  (particles, effects, effect locations, particle-system particles, and the
 *   object render-state cache that backs the visible-object limit)
 *  - Halo allocates these from a fixed 0x440000-byte game state with no
 *    overflow check (tag data sits right after it). The DLL measures how much
 *    Halo + OpenSauce use on one launch, then grows the arrays only into what is
 *    free, minus a safety margin, in priority order.
 *  - The particle renderer collects visible particles into a 1024-entry stack
 *    list; five instructions are pointed at our own list (as OpenSauce did).
 * ====================================================================== */
__declspec(dllimport) BOOL WINAPI WritePrivateProfileStringA(const char *, const char *, const char *, const char *);
#define ADDR_PARTICLE_DATA       0x8160f0u   /* data_array * particles */
#define ADDR_RENDER_CACHE_DATA   0x75e44cu   /* data_array * cached object render states */
#define ADDR_GS_BASE             0x67dd88u   /* game state base address */
#define ADDR_GS_USED             0x67dd8cu   /* game state bytes allocated */
#define MAX_PARTICLES_CAP        8192
typedef struct { i16 index, def, field_2c; u8 flag; u8 pad; } RenderedParticle;
static RenderedParticle g_rendered_particles[MAX_PARTICLES_CAP];
static char g_calib[300];
static i32 g_gs_margin_kb = 512;

typedef struct {
    const char *label, *ini_section, *ini_key;
    u32 push_addr, name_addr, size; i32 dflt, cap;
    i32 want, before, set;
} GsUpgrade;
static GsUpgrade g_gs[] = {  /* priority order */
    {"object render cache", "limits", "visible_objects",         0x45b40c, 0x60e520, 0x100, 1024, 4096},
    {"effects",             "limits", "effects",                 0x45b4ca, 0x5fead8, 0xfc,  512,  4096},
    {"effect locations",    "limits", "effect_locations",        0x45b4e3, 0x5feac8, 0x3c,  1024, 8192},
    {"particle system particles", "limits", "particle_system_particles", 0x45b52b, 0x5feae0, 0x80, 1024, 8192},
    {"particles",           "particles", "max_particles",        0x45b4b6, 0x5feb24, 0x70,  4096, MAX_PARTICLES_CAP},
};
#define GS_COUNT ((i32)(sizeof g_gs / sizeof g_gs[0]))
#define GS_PARTICLES 4

static i32 write_bytes(u32 addr, const u8 *b, u32 n) {
    u32 old, i;
    if (!VirtualProtect((void *)addr, n, 0x40, &old)) return 0;
    for (i = 0; i < n; i++) ((u8 *)addr)[i] = b[i];
    VirtualProtect((void *)addr, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, n);
    return 1;
}
static i32 write_u32(u32 addr, u32 v) { return write_bytes(addr, (const u8 *)&v, 4); }
static i32 write_u16(u32 addr, u16 v) { return write_bytes(addr, (const u8 *)&v, 2); }
static void lea_patch(u8 *b, u8 op0, u8 op1, u8 op2, u32 imm) { /* 7-byte lea reg,[imm32(+idx*8)] */
    b[0] = op0; b[1] = op1;
    if (op2) { b[2] = op2; *(u32 *)(b + 3) = imm; }
    else { *(u32 *)(b + 2) = imm; b[6] = 0x90; }
}

static i32 particles_redirect_render_list(void) {
    static const u8 orig_op[5][3] = {{0x8d, 0x8c, 0xcc}, {0x8d, 0x84, 0xc4}, {0x8d, 0x8c, 0x24}, {0x8d, 0x84, 0x24}, {0x8d, 0x84, 0x24}};
    static const u8 os_op[5][3] = {{0x8d, 0x0c, 0xcd}, {0x8d, 0x04, 0xc5}, {0x8d, 0x0d, 0}, {0x8d, 0x05, 0}, {0x8d, 0x05, 0}};
    static const u32 sites[5] = {0x5136ba, 0x51374b, 0x513752, 0x513779, 0x5137cb};
    u8 b[5][7]; u32 arr = (u32)g_rendered_particles; i32 i;
    for (i = 0; i < 5; i++) { /* each site must be Halo's stack lea or a redirected lea */
        u8 *p = (u8 *)sites[i];
        i32 stock = p[0] == orig_op[i][0] && p[1] == orig_op[i][1] && p[2] == orig_op[i][2];
        i32 moved = p[0] == os_op[i][0] && p[1] == os_op[i][1] && (!os_op[i][2] || p[2] == os_op[i][2]);
        if (!stock && !moved) return 0;
    }
    lea_patch(b[0], 0x8d, 0x0c, 0xcd, arr);       /* lea ecx,[arr+ecx*8] */
    lea_patch(b[1], 0x8d, 0x04, 0xc5, arr);       /* lea eax,[arr+eax*8] */
    lea_patch(b[2], 0x8d, 0x0d, 0, arr);          /* lea ecx,[arr]       */
    lea_patch(b[3], 0x8d, 0x05, 0, arr + 4);      /* lea eax,[arr+4]     */
    lea_patch(b[4], 0x8d, 0x05, 0, arr);          /* lea eax,[arr]       */
    for (i = 0; i < 5; i++) if (!write_bytes(sites[i], b[i], 7)) return 0;
    return 1;
}

static void gamestate_setup(void) {
    char line[300]; i32 i, base_used, capacity, free_bytes, allocated = 0;
    g_calib[0] = 0; scat(g_calib, g_dir); scat(g_calib, "spv3.4_extras_limits.ini");
    g_gs_margin_kb = GetPrivateProfileIntA("particles", "safety_margin_kb", 512, g_ini);
    if (*(u32 *)ADDR_PARTICLE_DATA) { log_line("limits: game state already allocated before this DLL loaded; can't change array sizes"); return; }
    for (i = 0; i < GS_COUNT; i++) {
        GsUpgrade *g = &g_gs[i]; u8 *p = (u8 *)g->push_addr;
        g->want = GetPrivateProfileIntA(g->ini_section, g->ini_key, g->dflt, g_ini);
        if (g->want > g->cap) g->want = g->cap;
        if (p[0] != 0x68 || p[5] != 0x68 || *(u32 *)(p + 6) != g->name_addr) {
            line[0] = 0; scat(line, "limits: unexpected code for "); scat(line, g->label); scat(line, "; leaving it"); log_line(line);
            g->before = -1; continue;
        }
        g->before = *(i32 *)(p + 1);
        line[0] = 0; scat(line, "limits: "); scat(line, g->label); scat(line, " currently "); scat_int(line, g->before);
        scat(line, ", asked for "); scat_int(line, g->want); log_line(line);
    }
    base_used = GetPrivateProfileIntA("measured", "game_state_used_without_upgrade", 0, g_calib);
    capacity = GetPrivateProfileIntA("measured", "game_state_capacity", 0, g_calib);
    if (base_used <= 0 || capacity <= 0) {
        log_line("limits: measuring free game-state memory on this launch; larger limits apply from the next launch");
        return;
    }
    free_bytes = capacity - base_used - g_gs_margin_kb * 1024;
    for (i = 0; i < GS_COUNT; i++) {
        GsUpgrade *g = &g_gs[i]; i32 n;
        if (g->before <= 0 || g->want <= g->before || free_bytes <= 0) continue;
        n = g->before + free_bytes / (i32)g->size;
        if (n > g->want) n = g->want;
        if (n <= g->before) continue;
        if (i == GS_PARTICLES && !particles_redirect_render_list()) { log_line("limits: particle render list code unexpected; not raising particles"); continue; }
        if (!write_u32(g->push_addr + 1, (u32)n)) continue;
        g->set = n; free_bytes -= (n - g->before) * (i32)g->size; allocated += (n - g->before) * (i32)g->size;
        line[0] = 0; scat(line, "limits: "); scat(line, g->label); scat(line, " raised from "); scat_int(line, g->before);
        scat(line, " to "); scat_int(line, n); log_line(line);
    }
    line[0] = 0; scat(line, "limits: used "); scat_int(line, allocated / 1024); scat(line, " KB of game state, ");
    scat_int(line, free_bytes / 1024); scat(line, " KB left after the safety margin"); log_line(line);
}

/* after Halo has set up its game state: record usage for the next launch */
static i32 g_particles_measured;
static void particles_measure(void) {
    u8 *data = *(u8 **)ADDR_PARTICLE_DATA; char line[300], v[32];
    i32 used, capacity, extra = 0, i;
    if (g_particles_measured || !data) return;
    g_particles_measured = 1;
    used = *(i32 *)ADDR_GS_USED;
    capacity = (i32)(0x40440000u - *(u32 *)ADDR_GS_BASE);
    for (i = 0; i < GS_COUNT; i++) if (g_gs[i].set) extra += (g_gs[i].set - g_gs[i].before) * (i32)g_gs[i].size;
    line[0] = 0; scat(line, "limits: particle pool has "); scat_int(line, *(i16 *)(data + 0x20)); scat(line, " slots; game state used ");
    scat_int(line, used / 1024); scat(line, " KB of "); scat_int(line, capacity / 1024); scat(line, " KB");
    log_line(line);
    if (used > capacity) log_line("limits: WARNING game state over capacity - set the [limits]/[particles] values back to 0");
    if (capacity <= 0 || capacity > 0x1000000 || used <= 0) return;
    v[0] = 0; scat_int(v, used - extra); WritePrivateProfileStringA("measured", "game_state_used_without_upgrade", v, g_calib);
    v[0] = 0; scat_int(v, capacity); WritePrivateProfileStringA("measured", "game_state_capacity", v, g_calib);
}

/* ======================================================================
 *  Render limits: level triangles and visible objects (per-frame lists,
 *  not game state). Applied on the first frame, after OpenSauce's own
 *  upgrades, rewriting every reference so all of them agree.
 * ====================================================================== */
#define MAX_TRIANGLES_CAP 0x7FF0
/* Halo shares one dynamic index buffer per frame between the level and everything else drawn with
   dynamic triangles (created at 0x51F290 with 0x30000 bytes = 32768 triangles; 0x51F460 hands out
   pieces and returns -1 when it is full, and whatever asked for that piece is simply not drawn).
   Raising the level triangle limit to 32752 let the level alone fill it, so other passes dropped
   out and stretches of the level vanished. The buffer is made bigger here (before Halo creates it),
   and the level limit always leaves the stock 16384 triangles free for the rest. */
#define DYN_TRIS_WANT 0x10000
static u32 g_dyn_tris = 0x8000;
static void dyn_index_patch(void) {
    u8 *create = (u8 *)0x51F2C1, *alloc = (u8 *)0x51F467; char line[160]; u32 cur;
    if (create[0] != 0x68 || alloc[0] != 0xB9 || *(u32 *)(create + 1) != *(u32 *)(alloc + 1) * 6) { log_line("limits: dynamic triangle buffer code unexpected; left alone"); return; }
    cur = *(u32 *)(alloc + 1); g_dyn_tris = cur;
    if (*(void **)0x67B918) { log_line("limits: dynamic triangle buffer already created; left at its size"); return; }
    if (cur >= DYN_TRIS_WANT) return;
    if (write_u32((u32)create + 1, DYN_TRIS_WANT * 6) && write_u32((u32)alloc + 1, DYN_TRIS_WANT)) {
        g_dyn_tris = DYN_TRIS_WANT;
        line[0] = 0; scat(line, "limits: dynamic triangle buffer raised from "); scat_int(line, (i32)cur); scat(line, " to "); scat_int(line, DYN_TRIS_WANT); log_line(line);
    }
}
/* the buffer Halo actually made: never hand out more than it holds */
static u32 dyn_index_actual(void) {
    void *ib = *(void **)0x67B918; u32 desc[5] = {0, 0, 0, 0, 0};
    typedef i32(WINAPI * getdesc_t)(void *, u32 *);
    if (!ib) return g_dyn_tris;
    if (((getdesc_t)(*(void ***)ib)[13])(ib, desc) < 0 || desc[4] < 6) return g_dyn_tris;
    if (desc[4] / 6 < *(u32 *)0x51F468) {
        char line[160]; write_u32(0x51F468, desc[4] / 6);
        line[0] = 0; scat(line, "limits: dynamic triangle buffer holds only "); scat_int(line, (i32)(desc[4] / 6)); scat(line, " triangles; allocator matched to it"); log_line(line);
    }
    return desc[4] / 6;
}
#define MAX_VISIBLE_CAP   4096
static u32 g_bsp_tris[MAX_TRIANGLES_CAP];
static u32 g_visible_objects[MAX_VISIBLE_CAP];
static i32 g_render_limits_done;

static void render_limits_apply(void) {
    static const u32 tri_refs[13] = {0x50faae, 0x50fc0c, 0x50fc4e, 0x50fc87, 0x50fcb9, 0x50fce3, 0x50fd1e, 0x50fe2f, 0x50fe50, 0x555c40, 0x555d7c, 0x555e66, 0x555f46};
    static const u8 tri_ops[13] = {0xb9, 0xb9, 0xb9, 0xb9, 0xb9, 0xb9, 0xb9, 0xb9, 0xb9, 0x68, 0xb9, 0xbb, 0xbb};
    static const u32 tri_cmps[4] = {0x556d80, 0x556df0, 0x556e53, 0x556f70};
    static const u8 cmp_head[7] = {0x66, 0x81, 0x3d, 0xf4, 0xb6, 0x7e, 0x00};
    char line[300]; i32 i, j, want, ok;
    if (g_render_limits_done) return;
    g_render_limits_done = 1;

    /* level triangles */
    want = GetPrivateProfileIntA("limits", "level_triangles", MAX_TRIANGLES_CAP, g_ini);
    if (want > MAX_TRIANGLES_CAP) want = MAX_TRIANGLES_CAP;
    {   u32 dyn = dyn_index_actual(); i32 room = (i32)dyn - 16384;   /* keep stock's share free for everything else */
        if (room < 16384) room = 16384;
        if (want > room) { want = room; line[0] = 0; scat(line, "limits: level triangles kept to "); scat_int(line, want); scat(line, " so the dynamic triangle buffer ("); scat_int(line, (i32)dyn); scat(line, ") has room for everything else"); log_line(line); }
    }
    ok = 1;
    if (want <= 0) log_line("limits: level triangles left at Halo's value (ini)");
    for (i = 0; ok && i < 13; i++) if (*((u8 *)tri_refs[i] - 1) != tri_ops[i] || *(u32 *)tri_refs[i] != *(u32 *)tri_refs[0]) ok = 0;
    for (i = 0; ok && i < 4; i++) { for (j = 0; j < 7; j++) if (((u8 *)tri_cmps[i])[j] != cmp_head[j]) ok = 0;
        if (ok && *(u16 *)(tri_cmps[i] + 7) != *(u16 *)(tri_cmps[0] + 7)) ok = 0; }
    if (ok && want > 0 && want > *(u16 *)(tri_cmps[0] + 7)) {
        i32 before = *(u16 *)(tri_cmps[0] + 7);
        for (i = 0; i < 13; i++) write_u32(tri_refs[i], (u32)g_bsp_tris);
        for (i = 0; i < 4; i++) write_u16(tri_cmps[i] + 7, (u16)want);
        line[0] = 0; scat(line, "limits: level triangles raised from "); scat_int(line, before); scat(line, " to "); scat_int(line, want); log_line(line);
    } else if (!ok) log_line("limits: level triangle code unexpected; left alone");

    /* visible objects: never more than the render-state cache Halo allocated */
    {
        static const u32 ptr_refs[4] = {0x5122b6, 0x5123fb, 0x512441, 0x512496};
        u8 *cache = *(u8 **)ADDR_RENDER_CACHE_DATA; i32 cache_n = cache ? *(i16 *)(cache + 0x20) : 0, before;
        want = GetPrivateProfileIntA("limits", "visible_objects", 1024, g_ini);
        if (want > cache_n) want = cache_n;
        if (want > MAX_VISIBLE_CAP) want = MAX_VISIBLE_CAP;
        ok = *(u8 *)0x5122b3 == 0x8b && *(u8 *)0x5123fa == 0x68 && *(u8 *)0x51243e == 0x8d && *(u8 *)0x512493 == 0x8b
            && *(u8 *)0x5123f5 == 0x68 && *(u8 *)0x512429 == 0xb9
            && *(u16 *)0x51245f == 0x8166 && *(u8 *)0x512461 == 0x3d && *(u32 *)0x512462 == 0x653cf0;
        for (i = 1; ok && i < 4; i++) if (*(u32 *)ptr_refs[i] != *(u32 *)ptr_refs[0]) ok = 0;
        before = ok ? *(i32 *)0x5123f6 : 0;
        if (ok && want > before) {
            for (i = 0; i < 4; i++) write_u32(ptr_refs[i], (u32)g_visible_objects);
            write_u32(0x5123f6, (u32)want); write_u32(0x51242a, (u32)want); write_u16(0x512466, (u16)want);
            line[0] = 0; scat(line, "limits: visible objects raised from "); scat_int(line, before); scat(line, " to "); scat_int(line, want); log_line(line);
        } else if (!ok) log_line("limits: visible object code unexpected; left alone");
        else { line[0] = 0; scat(line, "limits: visible objects stay at "); scat_int(line, before); scat(line, " (render cache has "); scat_int(line, cache_n); scat(line, ")"); log_line(line); }
    }
}

/* ======================================================================
 *  Sun size: Halo PC sizes the sun/lens flares for 768-pixel-tall screens, so
 *  the sun shrinks at higher resolutions. Point the scale at our own value,
 *  0.0625 x (screen height / 768), kept up to date every frame.
 * ====================================================================== */
#define ADDR_SUN_SCALE_OPERAND 0x5298adu   /* fmul dword [0x61226c] at 0x5298ab */
#define ADDR_RESOLUTION        0x637cf0u   /* i16 height, i16 width */
static float g_sun_scale = 0.0625f;
static i32 g_sun_fix = 0, g_sun_height = 0;
static void sun_setup(void) {
    u8 *p = (u8 *)(ADDR_SUN_SCALE_OPERAND - 2);
    if (!GetPrivateProfileIntA("fixes", "sun_size_fix", 1, g_ini)) return;
    if (p[0] != 0xD8 || p[1] != 0x0D || p[6] != 0xD8 || p[7] != 0x0D) { log_line("sun: unexpected code; left alone"); return; }
    if (*(u32 *)ADDR_SUN_SCALE_OPERAND != 0x61226cu) { log_line("sun: already changed by another mod; left alone"); return; }
    if (write_u32(ADDR_SUN_SCALE_OPERAND, (u32)&g_sun_scale)) { g_sun_fix = 1; log_line("sun: size follows screen height"); }
}
static void sun_frame(void) {
    i32 h;
    if (!g_sun_fix) return;
    h = *(i16 *)ADDR_RESOLUTION;
    if (!g_enabled) { g_sun_scale = *(float *)0x61226cu; g_sun_height = 0; return; }   /* Halo's own value */
    if (h != g_sun_height && h > 0 && h < 20000) { g_sun_height = h; g_sun_scale = 0.0625f * (float)h / 768.0f; }
}

/* ======================================================================
 *  Anisotropic filtering: whenever Halo asks for smooth (linear) texture
 *  minification, use anisotropic instead, so floors and walls seen at an
 *  angle stay sharp. Point-filtered textures are left alone.
 * ====================================================================== */
static i32 g_aniso_logged = 0;
#define ADDR_CAPS_RASTER  0x75c444u   /* D3DCAPS9.RasterCaps (Halo's copy) */
#define ADDR_CAPS_MAXANISO 0x75c48cu  /* D3DCAPS9.MaxAnisotropy */
static i32 aniso_level(void) {
    u32 caps_max = *(u32 *)ADDR_CAPS_MAXANISO; i32 n = g_aniso;
    if (n < 2 || !g_enabled) return 0;
    if (caps_max >= 2 && caps_max <= 64 && (u32)n > caps_max) n = (i32)caps_max;
    if (caps_max < 2 || caps_max > 64) return 0;      /* card didn't report anisotropy */
    return n;
}
static i32 WINAPI hook_set_sampler(void *dev, u32 sampler, u32 type, u32 value) {
    i32 n = aniso_level();
    if (n) {
        if (type == 6 /*MINFILTER*/ && value == 2 /*LINEAR*/) {
            g_orig_set_sampler(dev, sampler, 10 /*MAXANISOTROPY*/, (u32)n);
            if (!g_aniso_logged) { char line[96]; g_aniso_logged = 1; line[0] = 0; scat(line, "anisotropic filtering in use: x"); scat_int(line, n); log_line(line); }
            return g_orig_set_sampler(dev, sampler, type, 3 /*ANISOTROPIC*/);
        }
        if (type == 10) value = (u32)n;
    }
    return g_orig_set_sampler(dev, sampler, type, value);
}

/* ======================================================================
 *  Crash fixes (all from known Halo PC bugs; each site is checked first)
 *  - index buffer lock asks for 4 bytes then writes 8 (crashes some drivers)
 *  - sound "PAS" data read without checking it exists (crash in some maps)
 *  - file handles: Halo limits read sizes in a way that leaks handles
 *  - maps bigger than 384 MB are refused / crash on load
 * ====================================================================== */
__attribute__((naked)) static void pas_stub(void) {
    __asm__ volatile(
        "cmpl $0, 0x220(%edi)\n\t"
        "je 1f\n\t"
        "movl %eax, %esi\n\t"
        "cmpw %si, %cx\n\t"
        "pushl $0x555656\n\t"
        "ret\n\t"
        "1:\n\t"
        "xorb %al, %al\n\t"
        "popl %esi\n\t"
        "ret\n\t");
}
static i32 match(u32 addr, const u8 *b, u32 n) { u32 i; for (i = 0; i < n; i++) if (((u8 *)addr)[i] != b[i]) return 0; return 1; }
static void crash_fixes_setup(void) {
    static const u8 lock_sig[] = {0x8D, 0x4C, 0x24, 0x08, 0x51, 0x6A, 0x04, 0x6A, 0x00, 0xC7, 0x44, 0x24, 0x14};
    static const u8 pas_sig[] = {0x56, 0x8B, 0xF0, 0x66, 0x3B, 0xCE, 0x74, 0x38, 0x7E, 0x06};
    static const struct { u32 addr; u8 op0, op1; u32 imm_off; } big[] = {
        {0x444129, 0x05, 0, 1}, {0x444157, 0x81, 0xC1, 2}, {0x444179, 0x05, 0, 1},   /* file handles */
        {0x442372, 0x3D, 0, 1}, {0x443fab, 0x3D, 0, 1},                              /* max map size */
    };
    char line[200]; i32 i, n = 0;
    if (!GetPrivateProfileIntA("fixes", "crash_fixes", 1, g_ini)) return;
    if (match(0x52fc89, lock_sig, sizeof lock_sig)) { u8 v = 8; if (write_bytes(0x52fc8f, &v, 1)) n++; }
    else if (*(u8 *)0x52fc8f == 8) n++;
    if (match(0x555650, pas_sig, sizeof pas_sig)) {
        u8 b[5]; b[0] = 0xE9; *(i32 *)(b + 1) = (i32)((u32)pas_stub - (0x555651 + 5));
        if (write_bytes(0x555651, b, 5)) n++;
    } else log_line("crash fixes: sound PAS code already changed (another mod?); left alone");
    for (i = 0; i < 5; i++) {
        u8 *p = (u8 *)big[i].addr; u32 *imm = (u32 *)(big[i].addr + big[i].imm_off);
        if (p[0] != big[i].op0 || (big[i].op1 && p[1] != big[i].op1)) continue;
        if (*imm == 0x7F000000u) { n++; continue; }
        if ((*imm == 0x08000000u || *imm == 0x18000000u) && write_u32((u32)imm, 0x7F000000u)) n++;
    }
    line[0] = 0; scat(line, "crash fixes: "); scat_int(line, n); scat(line, " of 7 applied"); log_line(line);
}

/* ======================================================================
 *  Continue / resume for every map
 *  Halo writes the current map into savegame.sav as an index into its list of
 *  the 10 original campaign maps (found by searching the name for "a10", "a30"
 *  ...), and Continue loads the map at that index. SPV3 maps either match the
 *  wrong original (spv3a10 -> a10, which isn't installed) or none at all.
 *  Here the index is an exact match: the 10 originals keep 0-9, and every other
 *  map gets its own number from 10 up, listed under [campaign] in the ini (new
 *  maps are added there automatically the first time they save a checkpoint).
 * ====================================================================== */
#define CAMPAIGN_MAX 100
#define ADDR_STOCK_LEVELS 0x631b64u     /* const char *levels\a10\a10 ... x10 */
static const char *g_campaign[CAMPAIGN_MAX];
static char g_campaign_names[CAMPAIGN_MAX][64];
static i32 g_campaign_count = 0, g_resume_on = 0;
static const char *const g_stock_short[10] = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"};

static void basename_lower(const char *path, char *out, i32 n) {
    const char *b = path; i32 i;
    for (i = 0; path[i]; i++) if (path[i] == '\\' || path[i] == '/') b = path + i + 1;
    for (i = 0; i < n - 1 && b[i]; i++) out[i] = (char)lower(b[i]);
    out[i] = 0;
    if (i > 5 && out[i - 4] == '.' ) out[i - 4] = 0;   /* drop .map / .yelo-ish 3-4 letter extension */
    else if (i > 6 && out[i - 5] == '.') out[i - 5] = 0;
}
static i32 str_eq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
static void resume_patch_counts(void) {
    u16 n16 = (u16)g_campaign_count; u8 n8 = (u8)g_campaign_count;
    write_bytes(0x53c58a, (const u8 *)&n16, 2);   /* load:  cmp ax,10 */
    write_bytes(0x53c4c2, &n8, 1);                /* list:  cmp dx,10 */
}
static i16 __cdecl campaign_index(const char *map) {
    char name[64], key[16]; i32 i;
    if (!map || !map[0]) return -1;
    basename_lower(map, name, sizeof name);
    if (!name[0] || str_eq(name, "ui")) return -1;
    for (i = 0; i < 10; i++) if (str_eq(name, g_stock_short[i])) return (i16)i;
    for (i = 10; i < g_campaign_count; i++) if (str_eq(name, g_campaign[i])) return (i16)i;
    if (g_campaign_count >= CAMPAIGN_MAX) { log_line("resume: campaign map list is full"); return -1; }
    i = g_campaign_count;
    { i32 j; for (j = 0; j < 63 && name[j]; j++) g_campaign_names[i][j] = name[j]; g_campaign_names[i][j] = 0; }
    g_campaign[i] = g_campaign_names[i]; g_campaign_count++;
    resume_patch_counts();
    key[0] = 0; scat(key, "map"); scat_int(key, i);
    WritePrivateProfileStringA("campaign", key, name, g_ini);
    { char line[160]; line[0] = 0; scat(line, "resume: added "); scat(line, name); scat(line, " to the campaign list as "); scat(line, key); log_line(line); }
    return (i16)i;
}
/* v0.46 (Dec 23 2026): Continue from the main menu.
   Before Halo starts a map from the menu it checks that maps\<name>.map exists (_access at 0x4ccb7c,
   in the menu's load step 0x4ccb00); if not, it silently drops the load and the menu sits on its loading
   screen. SPV3's maps are .yelo files, so a Continue into any SPV3 map could stop there. The check now
   also accepts maps\<name>.yelo. Both steps write to the log, so a Continue that still stalls shows
   where it stopped. */
typedef i32(__cdecl *access_fn)(const char *, i32);
static char g_res_last_check[300];
static i32 __cdecl resume_access(const char *path, i32 mode) {
    i32 r = ((access_fn)0x5c8f36u)(path, mode), n, i, same = 1;
    char alt[300], line[400];
    if (!path) return r;
    for (i = 0; i < 299 && (path[i] || g_res_last_check[i]); i++) if (path[i] != g_res_last_check[i]) { same = 0; break; }
    if (r == 0) {
        if (!same) { line[0] = 0; scat(line, "resume: map file check "); scat(line, path); scat(line, " -> found"); log_line(line); }
    } else {
        n = slen(path);
        if (n > 4 && n < 290 && lower(path[n - 4]) == '.' && lower(path[n - 3]) == 'm' && lower(path[n - 2]) == 'a' && lower(path[n - 1]) == 'p') {
            for (i = 0; i < n - 4; i++) alt[i] = path[i];
            alt[i] = 0; scat(alt, ".yelo");
            if (((access_fn)0x5c8f36u)(alt, mode) == 0) {
                if (!same) { line[0] = 0; scat(line, "resume: map file check "); scat(line, path); scat(line, " -> not there, using "); scat(line, alt); log_line(line); }
                r = 0;
            } else if (!same) { line[0] = 0; scat(line, "resume: map file check "); scat(line, path); scat(line, " -> MISSING (no .map or .yelo), Halo will drop the load"); log_line(line); }
        } else if (!same) { line[0] = 0; scat(line, "resume: map file check "); scat(line, path); scat(line, " -> MISSING"); log_line(line); }
    }
    for (i = 0; i < 299 && path[i]; i++) g_res_last_check[i] = path[i];
    g_res_last_check[i] = 0;
    return r;
}
__attribute__((used)) void __cdecl resume_log_load(const char *map);
__attribute__((used)) void __cdecl resume_log_load(const char *map) {
    char line[200]; line[0] = 0;
    scat(line, "resume: Continue loads "); scat(line, map && map[0] ? map : "(no map name)");
    log_line(line);
}
__asm__(
    ".globl _resume_load_stub\n"
    "_resume_load_stub:\n"
    "    pushal\n"
    "    pushl %eax\n"
    "    call _resume_log_load\n"
    "    addl $4, %esp\n"
    "    popal\n"
    "    pushl $0x4CBAA0\n"                  /* Halo's own 'start this map from the menu' (map name in eax) */
    "    ret\n");
extern void resume_load_stub(void);
/* v0.47 (Dec 23 2026): SPV3's main-menu Continue button (ui\shell\main_menu\main_menu_item_load_fire) never calls
   Halo's own "load saved game" function (UI function 175, 0x4a7230); its A-button handler only opens a loading
   screen and runs the script diff_continue, which used to load the map with map_name and is now empty. The UI
   looks the script up by name (0x485ff0, called at 0x49d401) just before running it, so when that name is
   [campaign] continue_script (default diff_continue) Halo's own Continue is called there: it reads
   savegame.sav, loads the saved map and then the checkpoint (savegame.bin). */
typedef i16(__cdecl *script_find_fn)(const char *);
static char g_continue_script[64];
static i16 __cdecl resume_ui_script(const char *name) {
    i16 r = ((script_find_fn)0x485ff0u)(name);
    i32 i;
    if (name && g_continue_script[0]) {
        for (i = 0; i < 63; i++) { if (lower(name[i]) != lower(g_continue_script[i])) break; if (!name[i]) break; }
        if (i < 63 && !name[i] && !g_continue_script[i]) {
            u8 ok;
            log_line("resume: Continue pressed in the menu, calling Halo's own Continue (savegame)");
            ok = ((u8(__cdecl *)(void))0x4a7230u)();
            log_line(ok ? "resume: Halo found the saved game and is loading it" : "resume: Halo found no saved game (savegame.sav / savegame.bin in the profile's folder)");
        }
    }
    return r;
}
static void resume_continue_button_setup(void) {
    static const u8 ctx[] = {0x50, 0xE8};               /* push eax; call 0x485ff0 */
    u8 b[5];
    GetPrivateProfileStringA("campaign", "continue_script", "diff_continue", g_continue_script, sizeof g_continue_script, g_ini);
    if (!g_continue_script[0]) { log_line("resume: Continue button hook off (ini continue_script is empty)"); return; }
    if (match(0x49d400u, ctx, sizeof ctx) && 0x49d401u + 5 + *(i32 *)0x49d402u == 0x485ff0u) {
        b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)resume_ui_script - (0x49d401u + 5));
        if (write_bytes(0x49d401u, b, 5)) { char l[160]; l[0] = 0; scat(l, "resume: the menu script "); scat(l, g_continue_script); scat(l, " now starts Halo's own Continue"); log_line(l); }
    } else log_line("resume: menu script call differs (another mod?); Continue button left alone");
}
static void resume_menu_load_setup(void) {
    static const u8 acc_ctx[] = {0x53, 0x50, 0xE8};     /* push ebx; push eax; call _access */
    static const u8 ld_ctx[] = {0x8B, 0xC1, 0xE8};      /* mov eax,ecx; call 0x4cbaa0 */
    u8 b[5];
    if (!GetPrivateProfileIntA("campaign", "continue_yelo_fix", 1, g_ini)) { log_line("resume: menu load check fix off (ini)"); return; }
    if (match(0x4ccb7au, acc_ctx, sizeof acc_ctx) && 0x4ccb7cu + 5 + *(i32 *)0x4ccb7du == 0x5c8f36u) {
        b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)resume_access - (0x4ccb7cu + 5));
        if (write_bytes(0x4ccb7cu, b, 5)) log_line("resume: menu map check also accepts .yelo maps");
    } else log_line("resume: menu map check code differs (another mod?); left alone");
    if (match(0x53c599u, ld_ctx, sizeof ld_ctx) && 0x53c59bu + 5 + *(i32 *)0x53c59cu == 0x4cbaa0u) {
        b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)resume_load_stub - (0x53c59bu + 5));
        write_bytes(0x53c59bu, b, 5);
    } else log_line("resume: Continue load call differs (another mod?); not logged");
}
static void resume_setup(void) {
    static const u8 load_sig[] = {0x33, 0xc9, 0x66, 0x85, 0xc0, 0x7c, 0x10, 0x66, 0x3d, 0x0a, 0x00, 0x73, 0x0a, 0x0f, 0xbf, 0xc8, 0x8b, 0x0c, 0x8d, 0x64, 0x1b, 0x63, 0x00};
    static const u8 list_sig[] = {0x33, 0xc9, 0x66, 0x85, 0xd2, 0x7c, 0x10, 0x66, 0x83, 0xfa, 0x0a, 0x73, 0x0a, 0x0f, 0xbf, 0xca, 0x8b, 0x0c, 0x8d, 0x64, 0x1b, 0x63, 0x00};
    u8 call[5]; i32 i; char key[16], val[64];
    if (!GetPrivateProfileIntA("campaign", "resume_any_map", 1, g_ini)) return;
    if (!match(0x53c581, load_sig, sizeof load_sig) || !match(0x53c4b8, list_sig, sizeof list_sig)
        || *(u8 *)0x53bf45 != 0xE8 || *(i32 *)0x53bf46 != (i32)(0x4cbef0 - 0x53bf4a)) {
        log_line("resume: save/load code differs (another mod?); left alone"); return;
    }
    for (i = 0; i < 10; i++) g_campaign[i] = ((const char **)ADDR_STOCK_LEVELS)[i];
    g_campaign_count = 10;
    for (i = 10; i < CAMPAIGN_MAX; i++) {        /* stable numbers: read map10, map11, ... until a gap */
        key[0] = 0; scat(key, "map"); scat_int(key, i);
        GetPrivateProfileStringA("campaign", key, "", val, sizeof val, g_ini);
        if (!val[0]) break;
        basename_lower(val, g_campaign_names[i], 64);
        g_campaign[i] = g_campaign_names[i]; g_campaign_count = i + 1;
    }
    write_u32(0x53c594, (u32)g_campaign);          /* load: map path table */
    write_u32(0x53c4cb, (u32)g_campaign);          /* saved-game list: map name table */
    resume_patch_counts();
    call[0] = 0xE8; *(i32 *)(call + 1) = (i32)((u32)campaign_index - (0x53bf45 + 5));
    write_bytes(0x53bf45, call, 5);
    g_resume_on = 1;
    { char line[96]; line[0] = 0; scat(line, "resume: Continue works for any map ("); scat_int(line, g_campaign_count - 10); scat(line, " extra maps listed)"); log_line(line); }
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

/* One switch for everything visual this DLL adds: sharp text, high-res HUD bitmaps, anisotropic
   filtering, the sun size fix, and OpenSauce's post-processing (pp_unload / pp_load, run on the
   next game tick). Driven by toggle_key (| by default) and the controller's Back button. */
volatile i32 g_vis_request = 0; static i32 g_vis_done = 0, g_pp_pending = -1, g_pp_toggle = 1, g_shaders_pending = -1, g_osx_toggle = 1, g_osx_pending = -1;
static void visuals_toggle(const char *by) {
    char line[120];
    g_enabled = !g_enabled;
    if (g_pp_toggle) g_pp_pending = g_enabled;
    g_shaders_pending = g_enabled;
    if (g_osx_toggle) g_osx_pending = g_enabled;
    line[0] = 0; scat(line, "visual enhancements "); scat(line, g_enabled ? "ON" : "OFF"); scat(line, " ("); scat(line, by); scat(line, ")"); log_line(line);
}
static void run_console(const char *cmd) {   /* Halo's console_process_command: edi = text, push access flags */
    __asm__ volatile("pushl $0\n\tmovl $0x4C9DC0, %%eax\n\tcall *%%eax\n\taddl $4, %%esp" : : "D"(cmd) : "eax", "ecx", "edx", "memory", "cc");
}
/* Halo's own pixel shaders (shaders\EffectCollection_ps_2_0.enc, which CEnshine replaced) live in a
   table: 0x75B720 = effect count, 0x75B724 -> effects of 0x88 bytes (name, variant count @0x80,
   variants @0x84); a variant is 0x84 bytes (name, IDirect3DPixelShader9* @0x80). With the visuals
   switched off, every shader that also exists in the original collection (kept in
   controls\spv3_original_shaders) is swapped for the original, and back again when switched on. */
typedef struct { void **slot; void *enhanced, *original; } ShaderSwap;
static ShaderSwap *g_swaps; static i32 g_swap_n = -1, g_shader_toggle = 1;
static i32 str_eq_n(const char *a, const u8 *b, u32 n) { u32 i; for (i = 0; i < n; i++) if (!a[i] || a[i] != (char)b[i]) return 0; return a[n] == 0; }
static void shaders_prepare(void) {
    char path[400]; u8 *buf = 0; u32 size = 0, pos, ne, e, made = 0, missing = 0, dummy; i32 ok;
    void *dev = *(void **)ADDR_DEVICE; u32 hc = *(u32 *)0x75B720u; u8 *table = *(u8 **)0x75B724u;
    g_swap_n = 0;
    if (!dev || !table || hc == 0 || hc > 4096) { log_line("shaders: Halo's shader table not found; CEnshine shaders stay"); return; }
    path[0] = 0; scat(path, g_dir); scat(path, "spv3_original_shaders\\EffectCollection_ps_2_0.enc");
    /* Halo's own reader opens and decrypts the file: ecx = path, (void **buffer, u32 *size) */
    __asm__ volatile("pushl %4\n\tpushl %3\n\tmovl $0x51D0F0, %%eax\n\tcall *%%eax\n\taddl $8, %%esp"
                     : "=a"(ok), "=c"(dummy) : "1"(path), "r"(&buf), "r"(&size) : "edx", "memory", "cc");
    if (!(ok & 0xFF) || !buf || size < 8) { log_line("shaders: controls\\spv3_original_shaders\\EffectCollection_ps_2_0.enc not found; CEnshine shaders stay"); return; }
    g_swaps = (ShaderSwap *)HeapAlloc(GetProcessHeap(), 8, 4096 * sizeof(ShaderSwap));
    if (!g_swaps) return;
    ne = *(u32 *)buf; pos = 4;
    for (e = 0; e < ne && pos + 8 <= size; e++) {
        u32 nl = *(u32 *)(buf + pos), nv, v, k; const u8 *ename; u8 *heff = 0;
        pos += 4; ename = buf + pos; pos += nl; if (pos + 4 > size) break;
        nv = *(u32 *)(buf + pos); pos += 4;
        for (k = 0; k < hc && !heff; k++) if (str_eq_n((char *)(table + k * 0x88), ename, nl)) heff = table + k * 0x88;
        for (v = 0; v < nv && pos + 8 <= size; v++) {
            u32 vl = *(u32 *)(buf + pos), dw, j; const u8 *vname, *code; void *ps = 0;
            pos += 4; vname = buf + pos; pos += vl; if (pos + 4 > size) break;
            dw = *(u32 *)(buf + pos); pos += 4; code = buf + pos; pos += dw * 4; if (pos > size) break;
            (void)vname; (void)j;
            /* same effect, same position: CEnshine renamed some variants, so match by order */
            if (!heff || v >= *(u32 *)(heff + 0x80)) { missing++; continue; }
            {   u8 *hv = *(u8 **)(heff + 0x84) + v * 0x84;
                typedef i32(WINAPI * create_ps_t)(void *, const u32 *, void **);
                if (!*(void **)(hv + 0x80) || g_swap_n >= 4096) { missing++; continue; }
                /* IDirect3DDevice9::CreatePixelShader (vtable slot 106) */
                if (((create_ps_t)(*(void ***)dev)[106])(dev, (const u32 *)code, &ps) < 0 || !ps) { missing++; continue; }
                made++;
                g_swaps[g_swap_n].slot = (void **)(hv + 0x80); g_swaps[g_swap_n].enhanced = *(void **)(hv + 0x80); g_swaps[g_swap_n].original = ps; g_swap_n++;
            }
        }
    }
    {   char line[200]; line[0] = 0; scat(line, "shaders: original SPV3 shaders ready to swap in ("); scat_int(line, g_swap_n);
        scat(line, " shaders, "); scat_int(line, (i32)made); scat(line, " created, "); scat_int(line, (i32)missing); scat(line, " without a match)"); log_line(line); }
}
static void shaders_apply(i32 enhanced) {
    i32 i;
    if (!g_shader_toggle) return;
    if (g_swap_n < 0) { if (enhanced) return; shaders_prepare(); }
    for (i = 0; i < g_swap_n; i++) *g_swaps[i].slot = enhanced ? g_swaps[i].enhanced : g_swaps[i].original;
    if (g_swap_n > 0) log_line(enhanced ? "shaders: CEnshine shaders" : "shaders: original SPV3 shaders");
}


/* OpenSauce shader extensions (normal / detail normal / specular maps, specular lights, directional
   lightmaps, effect depth fade) are switched off with the visuals and back on to the player's own
   settings. Those come from OpenSauce\OS_Settings.User.xml (under -path, or Documents\My Games\Halo CE);
   while they are off the values are kept in controls\spv3.4_extras_state.ini, so if the game is
   closed in the off state the next start puts them back. */
static const char *const g_osx_cmd[7] = { "rasterizer_model_normal_mapping", "rasterizer_model_detail_normal_mapping",
    "rasterizer_model_specular_map", "rasterizer_model_specular_lights", "rasterizer_environment_dlm_diffuse",
    "rasterizer_environment_dlm_specular", "rasterizer_effect_depth_fade" };
static const char *const g_osx_xml[7] = { "NormalMaps", "DetailNormalMaps", "SpecularMaps", "SpecularLighting",
    "DiffuseDirectionalLightmaps", "SpecularDirectionalLightmaps", "DepthFade" };
static i32 g_osx_boot = 0;
static char g_state_ini[300];
static i32 is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static i32 ci_eq(const char *a, const char *b, u32 n) { u32 i; for (i = 0; i < n; i++) { char x = a[i], y = b[i]; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; } return 1; }
static i32 osx_profile_dir(char *out) {   /* -path from the command line, else Documents\My Games\Halo CE */
    typedef char *(WINAPI * gcl_t)(void); typedef i32(WINAPI * shp_t)(void *, i32, void *, u32, char *);
    gcl_t gcl = (gcl_t)GetProcAddress(GetModuleHandleA("kernel32.dll"), "GetCommandLineA");
    HANDLE sh; shp_t shp; out[0] = 0;
    if (gcl) { const char *c = gcl(); while (c && *c) {
        if ((*c == '-' || *c == '/') && ci_eq(c + 1, "path", 4) && (c[5] == ' ' || c[5] == '\t')) {
            u32 n = 0; c += 5; while (*c == ' ' || *c == '\t') c++;
            if (*c == '"') { c++; while (*c && *c != '"' && n < 250) out[n++] = *c++; } else while (*c && *c != ' ' && n < 250) out[n++] = *c++;
            out[n] = 0; if (n && out[n - 1] != '\\') scat(out, "\\"); return 1; }
        c++; } }
    if ((sh = LoadLibraryA("shell32.dll")) && (shp = (shp_t)GetProcAddress(sh, "SHGetFolderPathA")) && shp(0, 5 /*CSIDL_PERSONAL*/, 0, 0, out) >= 0 && out[0]) {
        scat(out, "\\My Games\\Halo CE\\"); return 1; }
    return 0;
}
static void osx_read_settings(i32 *val) {   /* 1/0 per extension from OS_Settings.User.xml; 1 when unknown */
    char path[400]; HANDLE f; u32 size, got = 0, k, i; char *buf;
    for (k = 0; k < 7; k++) val[k] = 1;
    path[0] = 0;
    if (GetPrivateProfileStringA("general", "opensauce_settings_file", "", path, 300, g_ini) == 0) {
        if (!osx_profile_dir(path)) { log_line("os shader extensions: profile folder not found; will restore all to on"); return; }
        scat(path, "OpenSauce\\OS_Settings.User.xml"); }
    f = CreateFileA(path, 0x80000000u, 3, NULL, 3, 0x80, NULL);
    if (f == (HANDLE)-1) { char l[460]; l[0] = 0; scat(l, "os shader extensions: "); scat(l, path); scat(l, " not found; will restore all to on"); log_line(l); return; }
    size = GetFileSize(f, NULL);
    if (size == 0 || size > 1000000 || !(buf = (char *)HeapAlloc(GetProcessHeap(), 8, size + 1))) { CloseHandle(f); return; }
    ReadFile(f, buf, size, &got, NULL); CloseHandle(f); buf[got] = 0;
    for (k = 0; k < 7; k++) {
        u32 n = slen(g_osx_xml[k]);
        for (i = 1; i + n < got; i++) {
            if (!ci_eq(buf + i, g_osx_xml[k], n) || is_alpha(buf[i - 1]) || is_alpha(buf[i + n])) continue;
            {   u32 j = i + n, end = j + 80; if (end > got) end = got;   /* <Tag>true</Tag> or Tag="true" */
                for (; j < end; j++) {
                    if (ci_eq(buf + j, "false", 5) || (buf[j] == '0' && !is_alpha(buf[j + 1]) && (buf[j - 1] == '>' || buf[j - 1] == '"'))) { val[k] = 0; break; }
                    if (ci_eq(buf + j, "true", 4) || (buf[j] == '1' && (buf[j - 1] == '>' || buf[j - 1] == '"'))) { val[k] = 1; break; }
                    if (buf[j] == '<' && buf[j + 1] != '/') break;
                } }
            break;
        }
    }
    HeapFree(GetProcessHeap(), 0, buf);
    {   char l[200]; l[0] = 0; scat(l, "os shader extensions: player settings ");
        for (k = 0; k < 7; k++) scat(l, val[k] ? "1" : "0"); scat(l, " from OS_Settings.User.xml"); log_line(l); }
}
static void osx_apply(i32 enhanced) {
    i32 val[7], k, saved = GetPrivateProfileIntA("os_shader_extensions", "saved", 0, g_state_ini);
    char cmd[80], key[4];
    if (saved) for (k = 0; k < 7; k++) { key[0] = (char)('0' + k); key[1] = 0; val[k] = GetPrivateProfileIntA("os_shader_extensions", key, 1, g_state_ini) ? 1 : 0; }
    else osx_read_settings(val);
    if (!enhanced && !saved) {
        for (k = 0; k < 7; k++) { key[0] = (char)('0' + k); key[1] = 0; WritePrivateProfileStringA("os_shader_extensions", key, val[k] ? "1" : "0", g_state_ini); }
        WritePrivateProfileStringA("os_shader_extensions", "saved", "1", g_state_ini);
    }
    for (k = 0; k < 7; k++) {
        cmd[0] = 0; scat(cmd, g_osx_cmd[k]); scat(cmd, (enhanced && val[k]) ? " true" : " false");
        run_console(cmd);
    }
    if (enhanced) WritePrivateProfileStringA("os_shader_extensions", NULL, NULL, g_state_ini);
    log_line(enhanced ? "os shader extensions: back to player settings" : "os shader extensions: off");
}

/* For other DLLs (spv3_public_test.dll): switch the visual enhancements and read their state.
   spv3x_visuals_state returns 1 = on, 0 = off, -1 = a switch is still being applied. */
static const char *g_vis_by = "controller Back button";
__declspec(dllexport) void __cdecl spv3x_toggle_visuals(void) { g_vis_by = "public test screenshot"; g_vis_request++; }
__declspec(dllexport) i32 __cdecl spv3x_visuals_state(void) {
    if (g_vis_request != g_vis_done || g_pp_pending >= 0 || g_shaders_pending >= 0 || g_osx_pending >= 0) return -1;
    return g_enabled ? 1 : 0;
}

/* runs once per game tick, on Halo's game thread (safe moment for console commands) */
static void game_tick_tasks(void) {
    static const u8 head[] = {0x8A, 0x07, 0x81, 0xEC, 0x00, 0x05, 0x00, 0x00};
    if (g_vis_request != g_vis_done) { g_vis_done = g_vis_request; visuals_toggle(g_vis_by); g_vis_by = "controller Back button"; }
    if (g_shaders_pending >= 0) { i32 en = g_shaders_pending; g_shaders_pending = -1; shaders_apply(en); }
    if (g_pp_pending >= 0) {
        const char *cmd = g_pp_pending ? "pp_load" : "pp_unload";
        g_pp_pending = -1;
        if (match(0x4C9DC0u, head, sizeof head)) { run_console(cmd); log_line(cmd); }
        else log_line("console command function not found; post-processing left as is");
    }
    if (g_osx_boot && g_enabled) { g_osx_boot = 0; if (match(0x4C9DC0u, head, sizeof head)) { log_line("os shader extensions: last session ended with them off; restoring"); osx_apply(1); } }
    if (g_osx_pending >= 0) {
        i32 en = g_osx_pending; g_osx_pending = -1;
        if (match(0x4C9DC0u, head, sizeof head)) osx_apply(en);
        else log_line("console command function not found; OpenSauce shader extensions left as is");
    }
}

void __cdecl sharp_draw_char(i32 a1, u8 *font, u8 *fc, u32 color, i32 x0_, i32 y0_, i32 x_, i32 y_, i32 dx_, i32 dy_) {
    void *dev; u8 *cache; Atlas *at; u8 *chars; i32 idx, whole;
    i16 x0 = (i16)x0_, y0 = (i16)y0_, x = (i16)x_, y = (i16)y_, dx = (i16)dx_, dy = (i16)dy_;
    float cw, ch;
    u32 shadow;

    if (g_toggle_key) {
        i32 down = (GetAsyncKeyState(g_toggle_key) & 0x8000) != 0;
        if (down && !g_key_was_down) visuals_toggle("key");
        g_key_was_down = down;
    }
    if (g_vis_request != g_vis_done) { g_vis_done = g_vis_request; visuals_toggle(g_vis_by); g_vis_by = "controller Back button"; }
    dev = *(void **)ADDR_DEVICE;
    if (dev) { hook_device(dev); g_frame_k = screen_scale(dev); }
    if (!g_particles_measured) particles_measure();
    precision_frame();
    sun_frame();
    if (!g_render_limits_done) render_limits_apply();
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

/* ======================================================================
 *  Controller / input fixes (Halo CE 1.0.10 PC)
 *  Each site is checked byte-for-byte first and left alone if it differs.
 *
 *  - Aim assist. The PC port keeps a "last look input came from a stick" flag
 *    (0x6ad4c8: stick look sets it, mouse look clears it) but never reads it,
 *    and the aim-assist test reads a field the PC port never sets, so aim
 *    assist is effectively off on a gamepad. We stop the per-frame reset of
 *    the flag and make the aim-assist test read it instead.
 *  - Deadzones. Each raw stick axis (+-4096) is rescaled: values
 *    inside the deadzone become 0 and the rest is stretched back to full range.
 *  - Diagonals. Halo turns stick movement into digital directions at 5% stick;
 *    the threshold is configurable.
 *  - Mouse acceleration. Optional flat mouse curve.
 *  - Vehicle auto-center. Optional.
 * ====================================================================== */
i32 spv3x_dz_min = 0, spv3x_dz_range = 4096;
float spv3x_diag_pos = 0.05f, spv3x_diag_neg = -0.05f;
static float g_zero_f = 0.0f;

/* replaces "test al,al / je 0x4742c8" at 0x473f52 */
__attribute__((naked)) static void aim_assist_stub(void) {
    __asm__ volatile(
        "cmpb $0, 0x6ad4c8\n\t"
        "je 1f\n\t"
        "pushl $0x473f5a\n\t"   /* stick in use: run the aim-assist code */
        "ret\n\t"
        "1:\n\t"
        "pushl $0x4742c8\n\t"   /* mouse/keyboard: skip it, as before */
        "ret\n\t");
}

/* replaces "mov [ecx],dx / mov edx,[ebx+0x234]" at 0x494e54 */
volatile u8 g_menu_active = 0;   /* a Halo menu (main, pause, settings) is on screen */
static i32 g_menu_nav = 1;
__attribute__((naked)) static void deadzone_stub(void) {
    __asm__ volatile(
        "cmpb $0, _g_menu_active\n\t"
        "je 9f\n\t"
        "movw $0, (%ecx)\n\t"          /* in a menu: the stick reads as centred */
        "movl 0x234(%ebx), %edx\n\t"
        "pushl $0x494e5d\n\t"
        "ret\n\t"
        "9:\n\t"
        "pushl %eax\n\t"
        "pushl %ecx\n\t"
        "movswl %dx, %eax\n\t"
        "movl %eax, %ecx\n\t"          /* ecx = sign source */
        "testl %eax, %eax\n\t"
        "jns 2f\n\t"
        "negl %eax\n\t"
        "2:\n\t"
        "subl _spv3x_dz_min, %eax\n\t"
        "jg 3f\n\t"
        "xorl %eax, %eax\n\t"
        "jmp 5f\n\t"
        "3:\n\t"
        "pushl %edx\n\t"
        "shll $12, %eax\n\t"           /* * 4096 */
        "cdq\n\t"
        "idivl _spv3x_dz_range\n\t"
        "popl %edx\n\t"
        "cmpl $4096, %eax\n\t"
        "jle 4f\n\t"
        "movl $4096, %eax\n\t"
        "4:\n\t"
        "testl %ecx, %ecx\n\t"
        "jns 5f\n\t"
        "negl %eax\n\t"
        "5:\n\t"
        "popl %ecx\n\t"
        "movw %ax, (%ecx)\n\t"
        "popl %eax\n\t"
        "movl 0x234(%ebx), %edx\n\t"
        "pushl $0x494e5d\n\t"
        "ret\n\t");
}

static i32 jmp_patch(u32 at, void *to, u32 len) {
    u8 b[16]; u32 i;
    b[0] = 0xE9; *(i32 *)(b + 1) = (i32)((u32)to - (at + 5));
    for (i = 5; i < len; i++) b[i] = 0x90;
    return write_bytes(at, b, len);
}
static float ini_float(const char *sec, const char *key, float dflt) {
    char buf[32], *p; float v = 0, frac = 0.1f; i32 neg = 0, any = 0;
    GetPrivateProfileStringA(sec, key, "", buf, sizeof buf, g_ini);
    p = buf; while (*p == ' ') p++;
    if (*p == '-') { neg = 1; p++; }
    while (*p >= '0' && *p <= '9') { v = v * 10 + (*p++ - '0'); any = 1; }
    if (*p == '.') { p++; while (*p >= '0' && *p <= '9') { v += (*p++ - '0') * frac; frac *= 0.1f; any = 1; } }
    if (!any) return dflt;
    return neg ? -v : v;
}
static void log_kv(const char *what, i32 ok) {
    char line[160]; line[0] = 0; scat(line, "controller: "); scat(line, what);
    scat(line, ok ? " on" : " left alone (unexpected code at that spot; another mod or a different Halo build?)");
    log_line(line);
}
/* ---------- Start button opens the pause menu ----------
   Halo PC only opens its menu from the Escape key. A small thread watches the controllers' Start
   button (XInput: Xbox and most modern pads) and, while Halo is the window in front, presses
   Escape for it. Runs even while the game is paused, so Start also closes the menu. */
typedef struct { u32 packet; u16 buttons; u8 lt, rt; i16 lx, ly, rx, ry; } XState;
typedef u32(WINAPI *xinput_get_t)(u32, XState *);
static xinput_get_t g_xinput_get;
static void press_escape(void) {
    struct { u32 type; u16 vk, scan; u32 flags, time; u32 extra; u32 pad[2]; } in;   /* INPUT, 28 bytes on 32-bit */
    memset(&in, 0, sizeof in); in.type = 1; in.scan = 0x01; in.flags = 0x0008;        /* keyboard, scancode Esc */
    SendInput(1, &in, sizeof in);
    Sleep(60);                                                                        /* long enough for Halo to see it */
    in.flags = 0x0008 | 0x0002;                                                       /* key up */
    SendInput(1, &in, sizeof in);
}
/* winmm's joystick API: sees every DirectInput game controller, the same ones Halo sees */
typedef struct { u32 size, flags, x, y, z, r, u, v, buttons, button_number, pov, res1, res2; } JoyInfoEx;
typedef u32(WINAPI *joy_get_t)(u32, JoyInfoEx *);
static i32 rd_menu_up(void);
static void press_key(u16 scan, i32 extended);
static i32 g_start_menu = 1, g_back_toggle = 1, g_back_button = 7;
extern volatile i32 g_vis_request;
static u32 WINAPI start_button_thread(void *arg) {
    static const char *dlls[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll", 0};
    u16 was_x[4] = {0, 0, 0, 0}; u8 was_j[16]; HANDLE m = 0, w; i32 k; joy_get_t joy_get = 0; u32 jbit, jmask = 0, tick = 0, nav_next = 0; i32 nav_dir = -1, back_was = 0;
    i32 jbutton = GetPrivateProfileIntA("controller", "start_button", 8, g_ini);   /* DirectInput button number (Xbox pads: 8) */
    (void)arg; memset(was_j, 0, sizeof was_j);
    if (jbutton < 1 || jbutton > 32) jbutton = 8;
    jbit = 1u << (jbutton - 1);
    /* loaded here, not while Halo is still loading this DLL */
    for (k = 0; dlls[k] && !m; k++) m = LoadLibraryA(dlls[k]);
    if (m) g_xinput_get = (xinput_get_t)GetProcAddress(m, "XInputGetState");
    if ((w = LoadLibraryA("winmm.dll"))) joy_get = (joy_get_t)GetProcAddress(w, "joyGetPosEx");
    if (!g_xinput_get && !joy_get) { log_line("controller: no controller API found; Start can't open the menu"); return 0; }
    {   char line[160]; line[0] = 0; scat(line, "controller: Start opens the pause menu (");
        if (g_xinput_get) scat(line, "XInput pads");
        if (g_xinput_get && joy_get) scat(line, ", ");
        if (joy_get) { scat(line, "DirectInput pads: button "); scat_int(line, jbutton); }
        scat(line, ")"); log_line(line); }
    for (;;) {
        u32 i, pid = 0, any_x = 0, press = 0; HANDLE fg = GetForegroundWindow();
        if (fg) GetWindowThreadProcessId(fg, &pid);
        /* Xbox-style pads through XInput (works alongside Halo reading them through DirectInput) */
        if (g_xinput_get) for (i = 0; i < 4; i++) {
            XState st; u16 now = 0;
            if (g_xinput_get(i, &st) == 0) { now = st.buttons & 0x0010; any_x = 1; }   /* START */
            if (now && !was_x[i]) press = 1;
            was_x[i] = now;
        }
        /* any other pad through DirectInput's joystick interface (skipped when an XInput pad is in
           use, since that same pad also shows up here) */
        if (joy_get && !any_x) for (i = 0; i < 16; i++) {
            JoyInfoEx ji; u8 now = 0;
            if (!(jmask & (1u << i)) && (tick % 120) != 0) continue;   /* look for newly plugged pads every 2 s */
            memset(&ji, 0, sizeof ji); ji.size = sizeof ji; ji.flags = 0x80;   /* JOY_RETURNBUTTONS */
            if (joy_get(i, &ji) == 0) { now = (ji.buttons & jbit) != 0; jmask |= 1u << i; } else jmask &= ~(1u << i);
            if (now && !was_j[i]) press = 1;
            was_j[i] = now;
        }
        if (press && g_start_menu && pid == GetCurrentProcessId()) press_escape();
        /* Back: the same switch as the | key (all visual enhancements + post-processing) */
        if (g_back_toggle) {
            i32 back = 0;
            if (g_xinput_get) for (i = 0; i < 4; i++) { XState st; if (g_xinput_get(i, &st) == 0 && (st.buttons & 0x0020)) back = 1; }
            if (joy_get && !any_x) for (i = 0; i < 16; i++) {
                JoyInfoEx ji; if (!(jmask & (1u << i))) continue;
                memset(&ji, 0, sizeof ji); ji.size = sizeof ji; ji.flags = 0x80;
                if (joy_get(i, &ji) == 0 && (ji.buttons & (1u << (g_back_button - 1)))) back = 1;
            }
            if (back && !back_was && pid == GetCurrentProcessId()) g_vis_request++;
            back_was = back;
        }
        /* menus: D-pad and left stick move through the menu like the arrow keys */
        if (g_menu_nav) {
            i32 dir = -1;   /* 0 up, 1 down, 2 left, 3 right */
            g_menu_active = (u8)rd_menu_up();
            if (g_menu_active && pid == GetCurrentProcessId()) {
                if (g_xinput_get) for (i = 0; i < 4 && dir < 0; i++) {
                    XState st;
                    if (g_xinput_get(i, &st) != 0) continue;
                    if (st.buttons & 0x0001 || st.ly > 16000) dir = 0;
                    else if (st.buttons & 0x0002 || st.ly < -16000) dir = 1;
                    else if (st.buttons & 0x0004 || st.lx < -16000) dir = 2;
                    else if (st.buttons & 0x0008 || st.lx > 16000) dir = 3;
                }
                if (dir < 0 && joy_get && !any_x) for (i = 0; i < 16 && dir < 0; i++) {
                    JoyInfoEx ji;
                    if (!(jmask & (1u << i))) continue;
                    memset(&ji, 0, sizeof ji); ji.size = sizeof ji; ji.flags = 0x01 | 0x02 | 0x40;   /* X, Y, POV */
                    if (joy_get(i, &ji) != 0) continue;
                    if (ji.pov != 0xFFFF && ji.pov < 36000) {
                        u32 p = ji.pov;
                        dir = (p >= 31500 || p < 4500) ? 0 : p < 13500 ? 3 : p < 22500 ? 1 : 2;
                    }
                    else if (ji.y < 12000) dir = 0; else if (ji.y > 53000) dir = 1;
                    else if (ji.x < 12000) dir = 2; else if (ji.x > 53000) dir = 3;
                }
            }
            if (dir < 0) { nav_dir = -1; nav_next = 0; }
            else if (dir != nav_dir || tick >= nav_next) {
                static const u16 scans[4] = {0x48, 0x50, 0x4B, 0x4D};   /* arrow keys */
                nav_next = tick + (dir != nav_dir ? 25 : 7);            /* hold: repeat after ~0.4 s, then ~9 a second */
                nav_dir = dir;
                press_key(scans[dir], 1);
            }
        } else g_menu_active = 0;
        tick++;
        Sleep(16);
    }
    return 0;
}
static void start_button_setup(void) {
    g_start_menu = GetPrivateProfileIntA("controller", "start_opens_menu", 1, g_ini);
    g_back_toggle = GetPrivateProfileIntA("controller", "back_toggles_visuals", 1, g_ini);
    g_back_button = GetPrivateProfileIntA("controller", "back_button", 7, g_ini); if (g_back_button < 1 || g_back_button > 32) g_back_button = 7;
    g_pp_toggle = GetPrivateProfileIntA("general", "toggle_post_processing", 1, g_ini);
    g_shader_toggle = GetPrivateProfileIntA("general", "toggle_shaders", 1, g_ini);
    g_osx_toggle = GetPrivateProfileIntA("general", "toggle_os_shader_extensions", 1, g_ini);
    g_state_ini[0] = 0; scat(g_state_ini, g_dir); scat(g_state_ini, "spv3.4_extras_state.ini");
    g_osx_boot = GetPrivateProfileIntA("os_shader_extensions", "saved", 0, g_state_ini);
    if (!g_start_menu) log_line("controller: Start button menu off (ini)");
    if (!g_start_menu && !g_menu_nav && !g_back_toggle) return;
    if (!CreateThread(0, 0, start_button_thread, 0, 0, 0)) log_line("controller: could not start the controller watcher");
}

/* Split triggers. Through DirectInput an Xbox controller reports both triggers on one shared axis
   (Z), so holding one cancels the other. Before Halo reads each pad's state (0x494D90: ebx = the pad's
   description, [esp+4] = its 0xE0-byte state: axes 0x00-0x7F, POV hats 0x80-0xBF, buttons 0xC0-0xDF),
   the triggers are read separately through XInput and given to Halo as two extra buttons
   (11 = left trigger, 12 = right trigger). The shared axis is held at rest so it can't fire either. */
typedef struct { u32 packet; u16 buttons; u8 lt, rt; i16 lx, ly, rx, ry; } XState2;
typedef u32(WINAPI *xinput_get2_t)(u32, XState2 *);
static xinput_get2_t g_xin_trig; static i32 g_split_triggers = 0, g_trig_logged = 0; static u32 g_z_rest = 0x80000000u;
void __cdecl rd_pad_filter(u8 *dev, u8 *state) {
    XState2 st; i32 i, have = 0; u8 lt = 0, rt = 0;
    if (!g_split_triggers || !dev || !state) return;
    if (!g_xin_trig) {
        static i32 tried = 0; static const char *dl[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll", 0}; HANDLE xm = 0; i32 k;
        if (tried) return;
        tried = 1;
        for (k = 0; dl[k] && !xm; k++) xm = LoadLibraryA(dl[k]);
        if (xm) g_xin_trig = (xinput_get2_t)GetProcAddress(xm, "XInputGetState");
        if (!g_xin_trig) { log_line("controller: XInput not found; triggers stay on the shared axis"); return; }
    }
    if (*(u32 *)(dev + 0x238) != 10 && *(u32 *)(dev + 0x238) != 12) return;   /* an Xbox-style pad has 10 buttons */
    for (i = 0; i < 4; i++) if (g_xin_trig(i, &st) == 0) { have = 1; if (st.lt > lt) lt = st.lt; if (st.rt > rt) rt = st.rt; }
    if (!have) return;
    *(u32 *)(dev + 0x238) = 12;                                 /* buttons 11 and 12 exist from now on */
    state[0xC0 + 10] = lt > 30 ? 0x80 : 0;
    state[0xC0 + 11] = rt > 30 ? 0x80 : 0;
    if (lt <= 3 && rt <= 3) g_z_rest = *(u32 *)(state + 8);   /* the shared axis at rest */
    if (g_z_rest != 0x80000000u) *(u32 *)(state + 8) = g_z_rest;
    if (!g_trig_logged) { g_trig_logged = 1; log_line("controller: triggers split into buttons 11 (left) and 12 (right)"); }
}
__attribute__((naked)) static void pad_stub(void) {
    __asm__ volatile(
        "pushal\n\t"
        "pushl 36(%esp)\n\t"           /* the pad's state */
        "pushl %ebx\n\t"               /* the pad's description */
        "call _rd_pad_filter\n\t"
        "addl $8, %esp\n\t"
        "popal\n\t"
        "movl 0x238(%ebx), %ecx\n\t"   /* the instruction we replaced */
        "pushl $0x494d96\n\t"
        "ret\n\t");
}

/* In menus a controller button counts when it is released, not when it is pressed. Otherwise the
   press that opens "change control" is still held on the next frame and becomes the new binding. */
static u8 *g_btn_dev[8]; static u8 g_btn_held[8][128];
void __cdecl rd_button_filter(u32 value, u8 *base, u32 index) {
    u8 v = (u8)value; i32 d;
    if (!g_menu_active || index >= 128) { base[index] = v; return; }
    for (d = 0; d < 8 && g_btn_dev[d] && g_btn_dev[d] != base; d++) ;
    if (d >= 8) { base[index] = v; return; }
    if (!g_btn_dev[d]) g_btn_dev[d] = base;
    base[index] = (!v && g_btn_held[d][index]) ? 1 : 0;   /* 1 for one frame, on release */
    g_btn_held[d][index] = v != 0;
}
__attribute__((naked)) static void button_stub(void) {
    __asm__ volatile(
        "pushal\n\t"
        "pushl %eax\n\t"                 /* button index */
        "pushl %ebp\n\t"                 /* this pad's held-frames array */
        "movzbl %cl, %ecx\n\t"
        "pushl %ecx\n\t"                 /* held frames Halo just worked out */
        "call _rd_button_filter\n\t"
        "addl $12, %esp\n\t"
        "popal\n\t"
        "movl 0x238(%ebx), %ecx\n\t"     /* the instruction we replaced */
        "pushl $0x494ddc\n\t"
        "ret\n\t");
}
/* A menu is up when a UI widget is alive (Halo's widget data array, pointer at 0x7FB6F8) and either
   the game isn't running (paused, game time standing still) or this is the main-menu map. During
   play the stick and buttons are never touched. */
static const char *rd_tag_path(u32 tag_id);
static i32 path_has(const char *s, const char *w) {
    i32 i, j;
    for (i = 0; s[i] && i < 256; i++) { for (j = 0; w[j] && lower(s[i + j]) == w[j]; j++) ; if (!w[j]) return 1; }
    return 0;
}
static i32 rd_menu_up(void) {
    static u32 last_time = 0, still = 0;
    u8 *a = *(u8 **)0x7FB6F8u, *data, *gt = *(u8 **)0x68CD70u; i32 n, size, i, any = 0, stopped = 0, shell = 0;
    if (!a || IsBadReadPtr(a, 0x38)) return 0;
    n = *(i16 *)(a + 0x2E); size = *(i16 *)(a + 0x22); data = *(u8 **)(a + 0x34);
    if (n <= 0 || n > 512 || size <= 0 || !data || IsBadReadPtr(data, n * size)) return 0;
    for (i = 0; i < n && !any; i++) if (*(u16 *)(data + i * size)) any = 1;
    if (!any) return 0;
    if (gt && !IsBadReadPtr(gt, 0x20)) {   /* game time globals: active +1, paused +2, game time +0xC */
        u32 now = *(u32 *)(gt + 0xC);
        if (now == last_time) { if (still < 1000) still++; } else still = 0;
        last_time = now;
        stopped = !gt[1] || gt[2] || still >= 6;
    }
    {   u32 *h = (u32 *)ADDR_TAG_HEADER; const char *p;
        if (!IsBadReadPtr(h, 16) && (p = rd_tag_path(h[1])) && p[0] != '?')
            shell = path_has(p, "ui\\") || path_has(p, "main_menu") || path_has(p, "mainmenu") || path_has(p, "shell");
    }
    return stopped || shell;
}
static void press_key(u16 scan, i32 extended) {
    struct { u32 type; u16 vk, scan; u32 flags, time; u32 extra; u32 pad[2]; } in;
    memset(&in, 0, sizeof in); in.type = 1; in.scan = scan; in.flags = 0x0008 | (extended ? 1 : 0);
    SendInput(1, &in, sizeof in);
    Sleep(40);
    in.flags |= 0x0002;
    SendInput(1, &in, sizeof in);
}

static void controller_setup(void) {
    static const u8 flag_reset[] = {0x88, 0x15, 0xC8, 0xD4, 0x6A, 0x00};
    static const u8 aa_test[]   = {0x84, 0xC0, 0x0F, 0x84, 0x6E, 0x03, 0x00, 0x00, 0x8A, 0x57, 0x0B};
    static const u8 dz_site[]   = {0x66, 0x89, 0x11, 0x8B, 0x93, 0x34, 0x02, 0x00, 0x00, 0x40, 0x83, 0xC1, 0x02};
    static const u8 diag_a[]    = {0xD8, 0x1D, 0xB0, 0x22, 0x61, 0x00};
    static const u8 diag_b[]    = {0xD8, 0x1D, 0xE0, 0x22, 0x61, 0x00};
    static const u8 accel_a[]   = {0x7E, 0x0F, 0x83, 0xC1, 0x10, 0x40};
    static const u8 accel_b[]   = {0xD9, 0x80, 0x84, 0x9A, 0x62, 0x00, 0xD8, 0xA0, 0x74, 0x9A, 0x62, 0x00};
    static const u8 center[]    = {0x7A, 0x0B, 0x8A, 0x47, 0x26, 0x84, 0xC0};
    static const u8 nop6[] = {0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    char line[160]; float dz, diag;

    if (!GetPrivateProfileIntA("controller", "enabled", 1, g_ini)) { log_line("controller: off (ini)"); return; }

    if (GetPrivateProfileIntA("controller", "aim_assist", 1, g_ini)) {
        i32 ok = match(0x48f926, flag_reset, sizeof flag_reset) && match(0x473f52, aa_test, sizeof aa_test);
        if (ok) ok = write_bytes(0x48f926, nop6, 6) && jmp_patch(0x473f52, (void *)aim_assist_stub, 8);
        log_kv("aim assist fix", ok);
    }

    g_split_triggers = GetPrivateProfileIntA("controller", "split_triggers", 0, g_ini);
    if (g_split_triggers) {
        static const u8 pad_site[] = {0x8B, 0x8B, 0x38, 0x02, 0x00, 0x00};
        if (match(0x494d90, pad_site, sizeof pad_site) && jmp_patch(0x494d90, (void *)pad_stub, 6)) {
            /* XInput is loaded the first time a pad is read (on the game thread, after startup) */
            log_line("controller: trigger split ready (bind the triggers to buttons 11 and 12)");
        } else { log_kv("trigger split", 0); g_split_triggers = 0; }
    }
    g_menu_nav = GetPrivateProfileIntA("controller", "menu_navigation", 1, g_ini);
    if (g_menu_nav) {
        static const u8 btn_site[] = {0x88, 0x0C, 0x28, 0x8B, 0x8B, 0x38, 0x02, 0x00, 0x00};
        log_kv("menu buttons act on release", match(0x494dd3, btn_site, sizeof btn_site) && jmp_patch(0x494dd3, (void *)button_stub, 9));
    }
    dz = ini_float("controller", "deadzone", 0.15f);
    if (g_menu_nav && dz <= 0.0f) dz = 0.0001f;   /* the stick hook also centres the stick in menus */
    if (dz > 0.0f) {
        if (dz > 0.95f) dz = 0.95f;
        spv3x_dz_min = (i32)(4096.0f * dz);
        spv3x_dz_range = 4096 - spv3x_dz_min;
        if (match(0x494e54, dz_site, sizeof dz_site)) {
            i32 ok = jmp_patch(0x494e54, (void *)deadzone_stub, 9);
            line[0] = 0; scat(line, "deadzone "); scat_int(line, (i32)(dz * 100.0f + 0.5f)); scat(line, "%");
            log_kv(line, ok);
        } else log_kv("deadzone", 0);
    }

    diag = ini_float("controller", "diagonal_threshold", 0.05f);
    if (diag != 0.05f && diag > 0.0f && diag < 1.0f) {
        spv3x_diag_pos = diag; spv3x_diag_neg = -diag;
        if (match(0x473c3a, diag_a, sizeof diag_a) && match(0x473c53, diag_b, sizeof diag_b)) {
            i32 ok = write_u32(0x473c3c, (u32)&spv3x_diag_pos) && write_u32(0x473c55, (u32)&spv3x_diag_neg);
            log_kv("diagonal threshold", ok);
        } else log_kv("diagonal threshold", 0);
    }

    if (GetPrivateProfileIntA("mouse", "block_acceleration", 0, g_ini)) {
        if (match(0x48f7e2, accel_a, sizeof accel_a) && match(0x48f818, accel_b, sizeof accel_b)) {
            /* always use the first speed band, and make its curve flat */
            u8 jmp = 0xEB; u8 a[12]; u32 z = (u32)&g_zero_f;
            a[0] = 0xD9; a[1] = 0x05; *(u32 *)(a + 2) = z;   /* fld  [zero] */
            a[6] = 0xD8; a[7] = 0x25; *(u32 *)(a + 8) = z;   /* fsub [zero] */
            log_kv("mouse acceleration off", write_bytes(0x48f7e2, &jmp, 1) && write_bytes(0x48f818, a, 12));
        } else log_kv("mouse acceleration off", 0);
    }

    if (GetPrivateProfileIntA("controller", "block_vehicle_auto_center", 0, g_ini)) {
        if (match(0x47512a, center, sizeof center)) { u8 n2[2] = {0x90, 0x90}; log_kv("vehicle auto-center off", write_bytes(0x47512a, n2, 2)); }
        else log_kv("vehicle auto-center off", 0);
    }
}

/* ======================================================================
 *  Ragdolls. When a unit we saw alive dies, its bones are handed to Box3D
 *  (spv3_physics.dll, loaded from this folder on first use): one convex body
 *  per bone with joints and limits from the MCC Box3D Physics Mod's rigs,
 *  colliding with the level's collision geometry. Every game tick, after Halo
 *  updates its objects, the physics steps and the bone matrices Halo renders
 *  are replaced with the simulated ones.
 * ====================================================================== */
#define RD_OBJECT_TABLE   0x7fb710u  /* object table pointer */
#define RD_COLLISION_BSP  0x6E2258u  /* pointer to the current structure BSP's collision data */
#define RD_MAX_BODIES 64
#define RD_MAX_NODES  64
#define RD_NODE_SIZE  52

typedef struct {
    u32 id; u8 *obj; i32 n, handle, settled, age, rig; float kick_scale;
    float last_vel[3];
    float pose[RD_MAX_NODES * 13];
} RdBody;
static RdBody g_rd[RD_MAX_BODIES];
static u32 g_rd_alive[4096];   /* id of the living unit last seen in each object slot */
static u32 g_rd_pend[4096];    /* id of a unit playing its death animation */
static u8 g_rd_seated[4096];   /* 1 if that living unit was in a vehicle seat (attached to a parent object) last tick */
static i32 g_rd_skip_seated = 1, g_rd_skipped_seated = 0;
static u8 g_rd_slept[4096];    /* 1 if that living unit's AI was asleep (actor action = sleep) last tick */
static i32 g_rd_skip_asleep = 1, g_rd_skipped_asleep = 0;
static i32 g_rd_pend_tick[4096], g_rd_pend_last[4096];
static i32 g_rd_full_logged = 0, g_rd_dll_tried = 0, g_rd_anim_logged = 0, g_rd_kicks = 0, g_rd_rewakes = 0;
static i32 g_rd_on = 0, g_rd_max = 12, g_rd_started = 0, g_rd_skipped = 0, g_rd_ticks = 0, g_rd_substeps = 4;
static i32 g_rd_wait_anim = 0, g_rd_objects = 1, g_rd_react = 1, g_rd_props = 1;
static float g_rd_anim_portion = 0.7f; static i32 g_rd_anim_max_ticks = 30 * 4;
static i32 g_rd_player_at_once = 1; static float g_rd_air_vz = 0.03f;
static float g_rd_prop_size = 2.0f, g_rd_prop_push = 3.2f;
static i32 g_rd_items = 1;
static float g_item_mass[3] = {12.0f, 6.0f, 6.0f};   /* weapon, equipment, garbage */
static i32 g_rd_max_ticks = 6 * 30, g_rd_timeouts = 0;
static float g_rd_gravity = 1.0f, g_rd_friction = 0.8f;
static const void *g_rd_level = 0; static i32 g_rd_level_ok = 0;

typedef void(__cdecl *sp_log_t)(const char *);
static i32(__cdecl *sp_init)(sp_log_t, float, float, i32);
static i32(__cdecl *sp_find_rig)(const char *, const i16 *, i32, const char *);
static i32(__cdecl *sp_auto_rig)(const char *, const i16 *, i32, const float *, const char *);
static const char *(__cdecl *sp_rig_name)(i32);
static i32(__cdecl *sp_set_level)(const void *);
static i32(__cdecl *sp_spawn)(i32, const float *, i32, const float *, i32);
static void(__cdecl *sp_step)(float);
static i32(__cdecl *sp_get)(i32, float *);
static void(__cdecl *sp_kick)(i32, const float *);
static void(__cdecl *sp_remove)(i32);
static void(__cdecl *sp_clear)(void);
static void(__cdecl *sp_coll_begin)(void);
static i32(__cdecl *sp_coll_put)(u32, const void *, const float *, i32);
static i32(__cdecl *sp_coll_end)(void);
static i32(__cdecl *sp_prop_add)(u32, const void *, const float *, const float *, float, i32, float);
static float(__cdecl *sp_prop_mass)(i32);
static i32(__cdecl *sp_prop_add_model)(u32, u32, const float *, const float *, float, i32, float);
static i32(__cdecl *sp_has_model_shape)(u32);
static u32(__cdecl *sp_hull_key)(const char *, u32);
static void(__cdecl *sp_prop_set_velocity)(i32, const float *, const float *);
static void(__cdecl *sp_prop_kick)(i32, const float *);
static void(__cdecl *sp_set_gravity)(float);
static float(__cdecl *sp_prop_lift)(i32);
static void(__cdecl *sp_prop_blast)(i32, const float *, float, float, float);
static i32(__cdecl *sp_prop_get)(i32, float *);
static i32(__cdecl *sp_prop_awake)(i32);
static void(__cdecl *sp_prop_remove)(i32);
static void(__cdecl *sp_cache_start)(const char *, const char *);
static void(__cdecl *sp_cache_poll)(void);
static void(__cdecl *sp_set_mass_scale)(float);   /* optional (spv3_physics 0.18+) */
static void(__cdecl *sp_set_looseness)(float);    /* optional (Dec 2026 build) */
static float g_rd_looseness = 1.6f, g_rd_body_weight = 0.6f;
static i32(__cdecl *sp_plant_add)(u32, const float *, float, float, float, float);   /* optional (plants, v0.39) */
static void(__cdecl *sp_plant_blast)(i32, const float *, float, float, float);
static i32(__cdecl *sp_plant_get)(i32, float *);
static i32(__cdecl *sp_plant_awake)(i32);
static void(__cdecl *sp_plant_remove)(i32);
static i32 g_rd_rig_cache_tag[64], g_rd_rig_cache_rig[64], g_rd_rig_cache_n = 0;

static i32 rd_ok_ptr(const void *p) { return (u32)p >= 0x40000000u && (u32)p < 0x41C00000u; }
/* Actor data (haloce.exe): array pointer at 0x81b8a0, 0x724 bytes per actor; the unit's actor handle is at unit +0x1F4.
 * Actor +0x6C is the current action: actor_set_action (0x40d8d0) indexes its handler table at 0x5f3768 with it,
 * and that table's names run none(0), sleep(1), alert(2), fight(3)... (checked in haloce.exe, Dec 14 2026). */
#define RD_ACTORS 0x81b8a0u
static i32 rd_unit_asleep(u8 *obj) {
    u32 actor = *(u32 *)(obj + 0x1F4), idx = actor & 0xFFFF; u8 *t = *(u8 **)RD_ACTORS, *a;
    if (actor == 0xFFFFFFFFu || !rd_ok_ptr(t) || idx >= *(u16 *)(t + 0x20)) return 0;
    a = *(u8 **)(t + 0x34) + idx * 0x724;
    if (!rd_ok_ptr(a) || *(u16 *)a != (u16)(actor >> 16)) return 0;
    return *(i16 *)(a + 0x6C) == 1;
}
static u8 *rd_tag_data(u32 tag_id) {
    u32 *h = (u32 *)ADDR_TAG_HEADER; u8 *arr = (u8 *)h[0]; u32 n = h[3], i = tag_id & 0xFFFF; u8 *t;
    if (tag_id == 0xFFFFFFFFu || !rd_ok_ptr(arr) || i >= n) return NULL;
    t = arr + i * 32;
    if (*(u32 *)(t + 0xC) != tag_id) return NULL;
    return rd_ok_ptr(*(u8 **)(t + 0x14)) ? *(u8 **)(t + 0x14) : NULL;
}
static const char *rd_tag_path(u32 tag_id) {
    u32 *h = (u32 *)ADDR_TAG_HEADER; u8 *arr = (u8 *)h[0]; u32 n = h[3], i = tag_id & 0xFFFF; const char *p;
    if (!rd_ok_ptr(arr) || i >= n) return "?";
    p = *(const char **)(arr + i * 32 + 0x10);
    return rd_ok_ptr(p) ? p : "?";
}

static i32 rd_load_dll(void) {
    char path[300]; HANDLE m;
    if (g_rd_dll_tried) return sp_spawn != 0;
    g_rd_dll_tried = 1;
    path[0] = 0; scat(path, g_dir); scat(path, "spv3_physics.dll");
    m = LoadLibraryA(path);
    if (!m) { log_line("ragdoll: spv3_physics.dll not found next to spv3.4_extras.dll; ragdolls off"); g_rd_on = 0; return 0; }
    sp_init = (void *)GetProcAddress(m, "sp_init"); sp_find_rig = (void *)GetProcAddress(m, "sp_find_rig");
    sp_auto_rig = (void *)GetProcAddress(m, "sp_auto_rig"); sp_kick = (void *)GetProcAddress(m, "sp_kick");
    sp_rig_name = (void *)GetProcAddress(m, "sp_rig_name"); sp_set_level = (void *)GetProcAddress(m, "sp_set_level");
    sp_spawn = (void *)GetProcAddress(m, "sp_spawn"); sp_step = (void *)GetProcAddress(m, "sp_step");
    sp_get = (void *)GetProcAddress(m, "sp_get"); sp_remove = (void *)GetProcAddress(m, "sp_remove"); sp_clear = (void *)GetProcAddress(m, "sp_clear");
    sp_coll_begin = (void *)GetProcAddress(m, "sp_coll_begin"); sp_coll_put = (void *)GetProcAddress(m, "sp_coll_put"); sp_coll_end = (void *)GetProcAddress(m, "sp_coll_end");
    sp_prop_add = (void *)GetProcAddress(m, "sp_prop_add"); sp_prop_blast = (void *)GetProcAddress(m, "sp_prop_blast");
    sp_cache_start = (void *)GetProcAddress(m, "sp_cache_start"); sp_cache_poll = (void *)GetProcAddress(m, "sp_cache_poll");
    sp_set_mass_scale = (void *)GetProcAddress(m, "sp_set_mass_scale");
    sp_set_looseness = (void *)GetProcAddress(m, "sp_set_looseness");
    sp_plant_add = (void *)GetProcAddress(m, "sp_plant_add"); sp_plant_blast = (void *)GetProcAddress(m, "sp_plant_blast");
    sp_plant_get = (void *)GetProcAddress(m, "sp_plant_get"); sp_plant_awake = (void *)GetProcAddress(m, "sp_plant_awake");
    sp_plant_remove = (void *)GetProcAddress(m, "sp_plant_remove");
    if (!sp_plant_add || !sp_plant_blast || !sp_plant_get || !sp_plant_awake || !sp_plant_remove) { sp_plant_add = 0; log_line("ragdoll: spv3_physics.dll has no plant functions (old version); trees and bushes won't sway"); }
    sp_prop_get = (void *)GetProcAddress(m, "sp_prop_get"); sp_prop_mass = (void *)GetProcAddress(m, "sp_prop_mass");
    sp_prop_add_model = (void *)GetProcAddress(m, "sp_prop_add_model"); sp_has_model_shape = (void *)GetProcAddress(m, "sp_has_model_shape");
    sp_hull_key = (void *)GetProcAddress(m, "sp_hull_key"); sp_prop_set_velocity = (void *)GetProcAddress(m, "sp_prop_set_velocity");
    sp_prop_kick = (void *)GetProcAddress(m, "sp_prop_kick"); sp_set_gravity = (void *)GetProcAddress(m, "sp_set_gravity");
    sp_prop_lift = (void *)GetProcAddress(m, "sp_prop_lift"); sp_prop_awake = (void *)GetProcAddress(m, "sp_prop_awake"); sp_prop_remove = (void *)GetProcAddress(m, "sp_prop_remove");
    if (!sp_init || !sp_find_rig || !sp_auto_rig || !sp_kick || !sp_rig_name || !sp_set_level || !sp_spawn || !sp_step || !sp_get || !sp_remove || !sp_clear ||
        !sp_coll_begin || !sp_coll_put || !sp_coll_end || !sp_prop_add || !sp_prop_mass || !sp_prop_add_model || !sp_has_model_shape || !sp_hull_key || !sp_prop_set_velocity || !sp_prop_kick || !sp_set_gravity || !sp_prop_lift || !sp_prop_blast || !sp_prop_get || !sp_prop_awake || !sp_prop_remove) {
        log_line("ragdoll: spv3_physics.dll is missing functions (old version?); ragdolls off"); sp_spawn = 0; g_rd_on = 0; return 0;
    }
    sp_init(log_line, -4.0f * g_rd_gravity, g_rd_friction, g_rd_substeps);
    if (sp_set_looseness) sp_set_looseness(g_rd_looseness);
    if (sp_cache_start && GetPrivateProfileIntA("ragdoll", "prepare_all_maps", 1, g_ini)) {
        char maps[300], cache[300]; i32 i;
        GetModuleFileNameA(NULL, maps, sizeof maps);
        for (i = slen(maps); i > 0 && maps[i - 1] != '\\' && maps[i - 1] != '/'; i--) ;
        maps[i] = 0; scat(maps, "maps\\");
        cache[0] = 0; scat(cache, g_dir); scat(cache, "spv3_physics_cache\\");
        sp_cache_start(maps, cache);
    }
    return 1;
}

/* the rig for an object's model: one of the MCC mod's if the bones match, otherwise one built from the skeleton */
static i32 rd_rig_for(u8 *obj, u8 *nodes, i32 n) {
    u32 tag = *(u32 *)obj; u8 *def, *mod, *mn; i32 i, cnt, rig, autorig = 0; char names[RD_MAX_NODES * 32]; i16 parents[RD_MAX_NODES]; char line[300];
    for (i = 0; i < g_rd_rig_cache_n; i++) if (g_rd_rig_cache_tag[i] == (i32)tag) return g_rd_rig_cache_rig[i];
    rig = -1;
    def = rd_tag_data(tag);
    mod = def ? rd_tag_data(*(u32 *)(def + 0x34)) : NULL;
    if (mod) {
        cnt = *(i32 *)(mod + 0xB8); mn = *(u8 **)(mod + 0xBC);
        if (cnt == n && rd_ok_ptr(mn)) {
            for (i = 0; i < n; i++) { memcpy(names + i * 32, mn + i * 0x9C, 32); names[i * 32 + 31] = 0; parents[i] = *(i16 *)(mn + i * 0x9C + 0x24); }
            rig = sp_find_rig(names, parents, n, rd_tag_path(tag));
            if (rig < 0) { rig = sp_auto_rig(names, parents, n, (const float *)nodes, rd_tag_path(tag)); autorig = 1; }
        }
    }
    line[0] = 0; scat(line, "ragdoll: "); scat(line, rd_tag_path(tag));
    if (rig >= 0 && !autorig) { scat(line, " uses rig "); scat(line, sp_rig_name(rig)); }
    else if (rig >= 0) { scat(line, " uses a rig built from its own "); scat_int(line, n); scat(line, " bones"); }
    else { scat(line, " could not be rigged ("); scat_int(line, n); scat(line, " bones); its deaths stay animated"); }
    log_line(line);
    if (g_rd_rig_cache_n < 64) { g_rd_rig_cache_tag[g_rd_rig_cache_n] = (i32)tag; g_rd_rig_cache_rig[g_rd_rig_cache_n++] = rig; }
    return rig;
}

static u8 *rd_object(u32 id) {
    u8 *t = *(u8 **)RD_OBJECT_TABLE, *e; u32 idx = id & 0xFFFF;
    if (!rd_ok_ptr(t) || idx >= *(u16 *)(t + 0x2E)) return NULL;
    e = *(u8 **)(t + 0x34) + idx * 12;
    if (*(u16 *)e != (u16)(id >> 16)) return NULL;
    return *(u8 **)(e + 8);
}
static u8 *rd_nodes_any(u8 *obj, i32 *n) {
    u16 size = *(u16 *)(obj + 0x1F0), off = *(u16 *)(obj + 0x1F2);
    *n = size / RD_NODE_SIZE;
    if (*n < 1 || *n > RD_MAX_NODES || off < 0x1F4 || off > 0x2000) return NULL;
    return obj + off;
}
static u8 *rd_nodes(u8 *obj, i32 *n) { u8 *r = rd_nodes_any(obj, n); return (r && *n >= 2) ? r : NULL; }
static i32 rd_is_corpse(u8 *obj) {
    return obj && *(u16 *)(obj + 0xB4) == 0 && (*(u8 *)(obj + 0x106) & 4) && *(u32 *)(obj + 0x11C) == 0xFFFFFFFFu;
}
static i32 rd_name_has(const char *s, const char *w) {
    i32 i, j;
    for (i = 0; s[i] && i < 32; i++) {
        for (j = 0; w[j] && lower(s[i + j]) == w[j]; j++) ;
        if (!w[j]) return 1;
    }
    return 0;
}
static float rd_speed2(const float *v) { return v[0] * v[0] + v[1] * v[1] + v[2] * v[2]; }

/* The players' units, so a player's body can go limp the moment they die. Halo's "players" data
   array lives in the game state; each player keeps its unit's object id at +0x34. */
static u8 *g_players_hdr = NULL; static u32 g_player_units[4] = {0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
static i32 g_players_scan_tick = -100000;
static i32 rd_players_hdr_ok(u8 *h) {
    return h && rd_ok_ptr(h) && h[0] == 'p' && h[1] == 'l' && h[2] == 'a' && h[3] == 'y' && h[4] == 'e' && h[5] == 'r' && h[6] == 's' && h[7] == 0 &&
           *(u32 *)(h + 0x28) == 0x64407440u && rd_ok_ptr(*(u8 **)(h + 0x34));
}
static void rd_track_players(void) {
    u8 *h = g_players_hdr, *arr; u32 i, n, size;
    if (!rd_players_hdr_ok(h)) {
        u8 *base = *(u8 **)ADDR_GS_BASE; i32 used = *(i32 *)ADDR_GS_USED, off;
        g_players_hdr = NULL;
        if (g_rd_ticks - g_players_scan_tick < 300 || !rd_ok_ptr(base) || used <= 0 || used > 0x440000) return;
        g_players_scan_tick = g_rd_ticks;
        for (off = 0; off + 0x40 < used; off += 4) if (rd_players_hdr_ok(base + off)) { g_players_hdr = base + off; break; }
        if (!g_players_hdr) return;
        log_line("ragdoll: found the players table (player bodies go limp at once)");
        h = g_players_hdr;
    }
    n = *(u16 *)(h + 0x2E); size = *(u16 *)(h + 0x22); arr = *(u8 **)(h + 0x34);
    if (size < 0x38 || size > 0x400) return;
    for (i = 0; i < n && i < 4; i++) {
        u8 *e = arr + i * size; u32 u;
        if (!*(u16 *)e) continue;
        u = *(u32 *)(e + 0x34);
        if (u != 0xFFFFFFFFu) g_player_units[i] = u;   /* kept after death: the body is still theirs */
    }
}
static i32 rd_is_player_body(u32 id) {
    i32 k; for (k = 0; k < 4; k++) if (g_player_units[k] == id) return 1; return 0;
}

/* Is the death animation over? 1 = start physics now. Airborne deaths start at once. */
static i32 rd_death_anim_done(u8 *obj, u32 slot, i32 *why) {
    u8 *graph = rd_tag_data(*(u32 *)(obj + 0xCC)), *anims, *a; i32 idx = *(i16 *)(obj + 0xD0), frame = *(i16 *)(obj + 0xD2), count, fc;
    i32 key = (idx << 16) | (frame & 0xFFFF);
    *why = 0;
    if (g_rd_player_at_once && rd_is_player_body(g_rd_pend[slot])) { *why = 5; return 1; }        /* the player */
    if (fabsf_(*(float *)(obj + 0x70)) > g_rd_air_vz) { *why = 2; return 1; }                    /* falling / in the air */
    if (!g_rd_wait_anim) { *why = 1; return 1; }
    if (g_rd_ticks - g_rd_pend_tick[slot] > g_rd_anim_max_ticks) { *why = 4; return 1; }   /* death_animation_max_seconds at most */
    if (rd_speed2((float *)(obj + 0x68)) > 0.12f * 0.12f) { *why = 2; return 1; }  /* thrown hard */
    if (!graph || idx < 0) { *why = 1; return 1; }
    count = *(i32 *)(graph + 0x74); anims = *(u8 **)(graph + 0x78);
    if (idx >= count || !rd_ok_ptr(anims)) { *why = 1; return 1; }
    a = anims + idx * 0xB4; fc = *(i16 *)(a + 0x22);
    if (g_rd_anim_logged < 12 && g_rd_pend_last[slot] != key && frame == 0) {
        char line[200]; g_rd_anim_logged++; line[0] = 0; scat(line, "ragdoll: death animation '"); scat(line, (const char *)a);
        scat(line, "' ("); scat_int(line, fc); scat(line, " frames)"); log_line(line);
    }
    if (rd_name_has((const char *)a, "airborne")) { *why = 2; return 1; }
    if (frame >= fc - 1 || (float)frame >= (float)(fc - 1) * g_rd_anim_portion) { *why = 3; return 1; }   /* death_animation_portion of it played */
    if (g_rd_pend_last[slot] == key && g_rd_ticks - g_rd_pend_tick[slot] > 10) { *why = 3; return 1; }   /* animation stopped moving */
    g_rd_pend_last[slot] = key;
    return 0;
}

static void rd_drop(RdBody *B) { if (B->handle >= 0 && !B->settled) sp_remove(B->handle); B->id = 0; B->handle = -1; }
static void rd_write(RdBody *B, u8 *nodes) {
    i32 i; float c[3] = {0, 0, 0};
    for (i = 0; i < B->n; i++) {
        float *m = (float *)(nodes + i * RD_NODE_SIZE), *p = B->pose + i * 13; i32 k;
        for (k = 1; k < 13; k++) m[k] = p[k];
        c[0] += p[10]; c[1] += p[11]; c[2] += p[12];
    }
    /* keep Halo's visibility sphere on the body */
    *(float *)(B->obj + 0xA0) = c[0] / B->n; *(float *)(B->obj + 0xA4) = c[1] / B->n; *(float *)(B->obj + 0xA8) = c[2] / B->n;
}


/* ---------- loose scenery ----------
   Small scenery (crates, barrels, boxes...) becomes a physics object when an explosion goes off
   near it or a moving body comes close; it is handed back to Halo where it comes to rest. */
#define RD_MAX_PROPS 512
typedef struct { u32 id; u8 *obj; i32 h, near_ticks, item; float last[3], start[3]; } RdProp;
static RdProp g_prop[RD_MAX_PROPS];
static u16 g_prop_of[4096];                 /* object slot -> prop index + 1 */
static i32 g_prop_retry[4096];              /* object slot -> tick to try again (shape not ready yet) */
static u32 g_item_held[4096], g_item_holder[4096];   /* item id last seen carried, and by whom */
static u32 g_item_known[4096];   /* item id that belongs to Halo: placed in the level, or handed back */
static i32 g_bsp_tick = 0, g_item_rescued = 0, g_item_handed_back = 0; static float g_level_minz = -1e30f;

static i32 g_item_props = 0, g_scenery_model = 0, g_item_made = 0, g_item_halo_moved = 0, g_item_kicks = 0, g_item_lifted = 0;
static float g_halo_gravity = 0.0035651792f, g_halo_gravity_scale = 1.0f, g_halo_gravity_raw = -1.0f;
static u32 g_prop_reject[128]; static i32 g_prop_reject_n = 0;
static i32 g_prop_moved = 0, g_expl_logged = 0, g_expl_count = 0;
typedef struct { u32 def; float pos[3]; } RdBlast;
static RdBlast g_blast[16]; static i32 g_blast_n = 0;
static u32 g_blast_seen[64]; static i32 g_blast_seen_n = 0;

/* called by Halo's area-damage function (an explosion) before it damages anything */
void __cdecl rd_on_area_damage(u8 *dd) {
    if (!g_rd_on || !g_rd_props || !dd || g_blast_n >= 16) return;
    g_blast[g_blast_n].def = *(u32 *)dd;
    g_blast[g_blast_n].pos[0] = *(float *)(dd + 0x1C); g_blast[g_blast_n].pos[1] = *(float *)(dd + 0x20); g_blast[g_blast_n].pos[2] = *(float *)(dd + 0x24);
    g_blast_n++;
}
u32 g_rd_area_ret = 0x4f1646u;
__attribute__((naked)) static void area_damage_stub(void) {
    __asm__ volatile(
        "pushal\n\t"
        "pushl 36(%esp)\n\t"          /* the damage data pointer */
        "call _rd_on_area_damage\n\t"
        "addl $4, %esp\n\t"
        "popal\n\t"
        "movl 0x817144, %ecx\n\t"     /* the instruction we replaced */
        "jmp *_g_rd_area_ret\n\t");
}

static void rd_set_position(u32 id, float *pos, float *fwd, float *up) {
    __asm__ volatile(
        "pushl %3\n\t"
        "pushl %2\n\t"
        "pushl %1\n\t"
        "movl $0x4F8AD0, %%eax\n\t"
        "call *%%eax\n\t"
        "addl $12, %%esp\n\t"
        : : "D"(pos), "r"(id), "r"(fwd), "r"(up) : "eax", "ecx", "edx", "memory", "cc");
}

/* lists from the ini: "word,word" or "word=number,word=number"; a tag matches when its path contains the word */
typedef struct { char w[40]; float v; } RdWord;
static RdWord g_prop_ignore[48], g_prop_mass_list[32], g_blast_scale[32], g_prop_multi[32], g_body_mass_scale[32]; static i32 g_prop_ignore_n, g_prop_mass_n, g_blast_scale_n, g_prop_multi_n, g_body_mass_scale_n;
static i32 rd_read_words(const char *key, const char *dflt, RdWord *out, i32 cap) {
    char buf[1024], *p; i32 n = 0;
    GetPrivateProfileStringA("ragdoll", key, dflt, buf, sizeof buf, g_ini);
    p = buf;
    while (*p && n < cap) {
        i32 k = 0; float v = 0, frac = 0; i32 dot = 0;
        while (*p == ' ' || *p == ',') p++;
        if (!*p) break;
        while (*p && *p != ',' && *p != '=' && k < 39) out[n].w[k++] = lower(*p++);
        while (k > 0 && out[n].w[k - 1] == ' ') k--;
        out[n].w[k] = 0;
        if (*p == '=') { p++; while (*p == ' ') p++; while ((*p >= '0' && *p <= '9') || *p == '.') { if (*p == '.') { dot = 1; frac = 0.1f; } else if (!dot) v = v * 10 + (*p - '0'); else { v += (*p - '0') * frac; frac *= 0.1f; } p++; } }
        while (*p && *p != ',') p++;
        out[n].v = v;
        if (k) n++;
    }
    return n;
}
static RdWord *rd_word_match(const char *path, RdWord *list, i32 n) {
    i32 i, j, k;
    for (k = 0; k < n; k++) for (i = 0; path[i]; i++) {
        for (j = 0; list[k].w[j] && lower(path[i + j]) == list[k].w[j]; j++) ;
        if (!list[k].w[j]) return &list[k];
    }
    return NULL;
}
static RdWord g_plant_words[32], g_plant_skip[32]; static i32 g_plant_words_n, g_plant_skip_n, g_plants_on = 1;
static i32 rd_name_bad_prop(const char *p) {   /* plants sway in place instead of flying off */
    if (rd_word_match(p, g_prop_ignore, g_prop_ignore_n)) return 1;
    return g_plants_on && rd_word_match(p, g_plant_words, g_plant_words_n) && !rd_word_match(p, g_plant_skip, g_plant_skip_n);
}
/* scenery (6), and with loose_items on, weapons (2), equipment (3) and garbage (4) lying in the world */
static i32 g_rd_weapons = 0;   /* loose_weapons: weapons (type 2) left to Halo unless this is on */
static i32 rd_prop_type(u16 t) { return t == 6 || (g_rd_items && (t == 3 || t == 4 || (t == 2 && g_rd_weapons))); }
/* the first collision piece of a small free-standing scenery object, or NULL */
/* The object's collision model (first node), or 0 with *model_key set to its render model's shape key
   (items, and scenery when loose_scenery_without_collision is on). Returns -1 if it can't be loose. */
static i32 rd_prop_shape(u8 *obj, u8 **bsp, u32 *model_key) {
    u8 *def, *coll, *cn, *mod; u32 tag = *(u32 *)obj; i32 i; u16 ty = *(u16 *)(obj + 0xB4);
    *bsp = NULL; *model_key = 0;
    if (!rd_prop_type(ty) || *(u32 *)(obj + 0x11C) != 0xFFFFFFFFu) return -1;
    for (i = 0; i < g_prop_reject_n; i++) if (g_prop_reject[i] == tag) return -1;
    if (rd_name_bad_prop(rd_tag_path(tag))) goto reject;
    def = rd_tag_data(tag); if (!def) goto reject;
    coll = rd_tag_data(*(u32 *)(def + 0x7C));
    if (coll && (*(i32 *)(coll + 0x28C) == 1 || (*(i32 *)(coll + 0x28C) > 1 && rd_word_match(rd_tag_path(tag), g_prop_multi, g_prop_multi_n))) && rd_ok_ptr(cn = *(u8 **)(coll + 0x290)) && *(i32 *)(cn + 0x34) > 0 && rd_ok_ptr(*(u8 **)(cn + 0x38))) {
        *bsp = *(u8 **)(cn + 0x38); return 0;
    }
    if (ty == 6 && !g_scenery_model) goto reject;
    if (!(mod = rd_tag_data(*(u32 *)(def + 0x34)))) goto reject;
    *model_key = sp_hull_key(rd_tag_path(*(u32 *)(def + 0x34)), *(u32 *)(mod + 4));
    return 0;
reject:
    if (g_prop_reject_n < 128) g_prop_reject[g_prop_reject_n++] = tag;
    return -1;
}
static i32 rd_prop_make(u32 slot, u32 id, u8 *obj, i32 awake) {
    u8 *bsp, *nodes; i32 n, k, h; float objv[9], *node, m[13];
    u32 model_key;
    if (g_prop_of[slot]) return g_prop_of[slot] - 1;
    if (g_prop_retry[slot] > g_rd_ticks) return -1;
    if (rd_prop_shape(obj, &bsp, &model_key) < 0) return -1;
    if (!bsp && !sp_has_model_shape(model_key)) { g_prop_retry[slot] = g_rd_ticks + 90; return -1; }   /* shape still being prepared */
    for (k = 0; k < RD_MAX_PROPS && g_prop[k].id; k++) ;
    if (k >= RD_MAX_PROPS) return -1;
    memcpy(objv, obj + 0x5C, 12); memcpy(objv + 3, obj + 0x74, 12); memcpy(objv + 6, obj + 0x80, 12);
    nodes = rd_nodes_any(obj, &n);
    if (nodes && bsp) node = (float *)nodes;
    else {   /* the object's own frame (render model shapes are in object space) */
        float *f = objv + 3, *u = objv + 6;
        m[0] = *(float *)(obj + 0xB0); m[1] = f[0]; m[2] = f[1]; m[3] = f[2];
        m[4] = u[1] * f[2] - u[2] * f[1]; m[5] = u[2] * f[0] - u[0] * f[2]; m[6] = u[0] * f[1] - u[1] * f[0];
        m[7] = u[0]; m[8] = u[1]; m[9] = u[2]; m[10] = objv[0]; m[11] = objv[1]; m[12] = objv[2]; node = m;
    }
    {   RdWord *mw = rd_word_match(rd_tag_path(*(u32 *)obj), g_prop_mass_list, g_prop_mass_n);
        u16 ty = *(u16 *)(obj + 0xB4);
        float mass = mw ? mw->v : (ty >= 2 && ty <= 4 ? g_item_mass[ty - 2] : 0.0f);
        h = bsp ? sp_prop_add(id, bsp, node, objv, g_rd_prop_size, awake, mass) : sp_prop_add_model(id, model_key, node, objv, g_rd_prop_size, awake, mass); }
    if (h < 0) { if (g_prop_reject_n < 128) g_prop_reject[g_prop_reject_n++] = *(u32 *)obj; return -1; }
    if (*(u16 *)(obj + 0xB4) != 6) {   /* an item keeps the speed Halo gave it (dropped, thrown) and tumbles */
        float *v = (float *)(obj + 0x68), w[3];
        if (awake && sp_prop_lift(h) > 0) g_item_lifted++;          /* started partly under the floor: lift it out */
        if (awake && rd_speed2(v) > 1e-8f) {
            static u32 seed = 12345; i32 a;
            for (a = 0; a < 3; a++) { seed = seed * 1103515245u + 12345u; w[a] = ((i32)((seed >> 16) & 0x7FFF) - 16384) / 16384.0f * 0.12f; }   /* up to ~3.6 rad/s */
            sp_prop_set_velocity(h, v, w);
        }
        g_item_props++; g_item_made++;
    }
    g_prop[k].id = id; g_prop[k].obj = obj; g_prop[k].h = h; g_prop[k].near_ticks = 0;
    g_prop[k].item = *(u16 *)(obj + 0xB4) != 6; memcpy(g_prop[k].last, obj + 0x5C, 12); memcpy(g_prop[k].start, obj + 0x5C, 12);
    g_prop_of[slot] = (u16)(k + 1);
    {   static u32 seen[96]; static i32 nseen; i32 q, known = 0; u32 tag = *(u32 *)obj;
        for (q = 0; q < nseen; q++) if (seen[q] == tag) known = 1;
        if (!known && nseen < 96) {
            char line[300]; seen[nseen++] = tag; line[0] = 0; scat(line, *(u16 *)(obj + 0xB4) == 6 ? "ragdoll: loose scenery " : "ragdoll: physics item "); scat(line, rd_tag_path(tag));
            if (!bsp) scat(line, " [shape from its render model]");
            scat(line, " ("); scat_int(line, (i32)sp_prop_mass(h)); scat(line, " kg)"); log_line(line);
        }
    }
    g_prop_moved++;
    return k;
}
static void rd_prop_drop(i32 k) {
    if (!g_prop[k].id) return;
    sp_prop_remove(g_prop[k].h);
    if (g_prop[k].item) g_item_props--;
    g_prop_of[g_prop[k].id & 0xFFFF] = 0;
    g_prop[k].id = 0;
}
/* move every node of the object by the same rigid change as its origin */
static void rd_prop_move_nodes(u8 *obj, const float *o0, const float *o1) {
    u8 *nodes; i32 n, i, a; float R0[3][3], R1[3][3], M[3][3];
    if (!(nodes = rd_nodes_any(obj, &n))) return;
    for (a = 0; a < 3; a++) {   /* columns: forward, left, up */
        R0[a][0] = o0[3 + a]; R0[a][2] = o0[6 + a]; R1[a][0] = o1[3 + a]; R1[a][2] = o1[6 + a];
    }
    R0[0][1] = R0[1][2] * R0[2][0] - R0[2][2] * R0[1][0]; R0[1][1] = R0[2][2] * R0[0][0] - R0[0][2] * R0[2][0]; R0[2][1] = R0[0][2] * R0[1][0] - R0[1][2] * R0[0][0];
    R1[0][1] = R1[1][2] * R1[2][0] - R1[2][2] * R1[1][0]; R1[1][1] = R1[2][2] * R1[0][0] - R1[0][2] * R1[2][0]; R1[2][1] = R1[0][2] * R1[1][0] - R1[1][2] * R1[0][0];
    for (a = 0; a < 3; a++) for (i = 0; i < 3; i++) M[a][i] = R1[a][0] * R0[i][0] + R1[a][1] * R0[i][1] + R1[a][2] * R0[i][2];   /* R1 * R0^T */
    for (i = 0; i < n; i++) {
        float *m = (float *)(nodes + i * RD_NODE_SIZE), v[3]; i32 c;
        for (c = 0; c < 3; c++) {
            float *ax = m + 1 + c * 3; v[0] = ax[0]; v[1] = ax[1]; v[2] = ax[2];
            for (a = 0; a < 3; a++) ax[a] = M[a][0] * v[0] + M[a][1] * v[1] + M[a][2] * v[2];
        }
        v[0] = m[10] - o0[0]; v[1] = m[11] - o0[1]; v[2] = m[12] - o0[2];
        for (a = 0; a < 3; a++) m[10 + a] = M[a][0] * v[0] + M[a][1] * v[1] + M[a][2] * v[2] + o1[a];
    }
}
static float gr_sqrt(float x);
/* ---------- plants (v0.39) ----------
   Trees and bushes near an explosion sway: each gets a springy Box3D body pinned at its base
   (spv3_physics.dll), and while it swings its node matrices are turned about the base. When it has
   settled upright the original matrices go back and the body is freed. */
#define RD_MAX_PLANTS 48
#define RD_PLANT_NODES 64
typedef struct { u32 id; u8 *obj; i32 h, n; float base[3]; float rest[RD_PLANT_NODES * 13]; float wrote[13]; i32 ticks; } RdPlant;
static RdPlant g_plant[RD_MAX_PLANTS];
static i32 g_plant_logged = 0, g_plant_swayed = 0;
static float g_plant_strength = 1.0f, g_plant_max_deg = 10.0f, g_plant_damping = 0.2f, g_plant_hertz = 2.4f;
static u32 g_plant_ok_tag[256], g_plant_bad_tag[256]; static i32 g_plant_ok_n, g_plant_bad_n;
static i32 rd_is_plant(u8 *obj) {   /* by the scenery tag's path, remembered per tag */
    u32 tag = *(u32 *)obj; i32 k; const char *path;
    for (k = 0; k < g_plant_ok_n; k++) if (g_plant_ok_tag[k] == tag) return 1;
    for (k = 0; k < g_plant_bad_n; k++) if (g_plant_bad_tag[k] == tag) return 0;
    path = rd_tag_path(tag);
    if (rd_word_match(path, g_plant_words, g_plant_words_n) && !rd_word_match(path, g_plant_skip, g_plant_skip_n)) {
        if (g_plant_ok_n < 256) g_plant_ok_tag[g_plant_ok_n++] = tag;
        if (g_plant_logged < 20) { char line[300]; g_plant_logged++; line[0] = 0; scat(line, "plants: sways "); scat(line, path); log_line(line); }
        return 1;
    }
    if (g_plant_bad_n < 256) g_plant_bad_tag[g_plant_bad_n++] = tag;
    return 0;
}
static void rd_plant_put_back(RdPlant *P) {
    u8 *obj = rd_object(P->id), *nodes; i32 n;
    if (obj && (nodes = rd_nodes_any(obj, &n)) && n == P->n) memcpy(nodes, P->rest, n * RD_NODE_SIZE);
    if (P->h >= 0 && sp_plant_remove) sp_plant_remove(P->h);
    P->id = 0; P->h = -1;
}
static void rd_plants_clear(void) { i32 k; for (k = 0; k < RD_MAX_PLANTS; k++) { g_plant[k].id = 0; g_plant[k].h = -1; } g_plant_ok_n = g_plant_bad_n = 0; }
/* an explosion this tick: every plant it reaches starts (or keeps) swaying */
static void rd_plants_blast(u8 *arr, u32 count, const float *pos, float radius, float core, float speed) {
    u32 i; i32 k;
    if (!g_plants_on || !sp_plant_add || speed <= 0) return;
    for (i = 0; i < count; i++) {
        u8 *e = arr + i * 12, *obj = *(u8 **)(e + 8), *nodes; float *bc, dx, dy, dz, rr, h, top, *op; u32 id; i32 n, slot = -1, fr = -1;
        if (!*(u16 *)e || !rd_ok_ptr(obj) || *(u16 *)(obj + 0xB4) != 6 || *(u32 *)(obj + 0x11C) != 0xFFFFFFFFu) continue;
        bc = (float *)(obj + 0xA0); rr = radius + *(float *)(obj + 0xAC);
        dx = bc[0] - pos[0]; dy = bc[1] - pos[1]; dz = bc[2] - pos[2];
        if (dx * dx + dy * dy + dz * dz > rr * rr || !rd_is_plant(obj)) continue;
        if (!(nodes = rd_nodes_any(obj, &n)) || n > RD_PLANT_NODES) continue;
        id = ((u32)*(u16 *)e << 16) | i;
        for (k = 0; k < RD_MAX_PLANTS; k++) { if (g_plant[k].id == id) { slot = k; break; } if (!g_plant[k].id && fr < 0) fr = k; }
        if (slot < 0) {
            float hz, maxr;
            if (fr < 0) continue;
            op = (float *)(obj + 0x5C);
            top = bc[2] + *(float *)(obj + 0xAC); h = top - op[2]; if (h < 0.2f) h = 0.2f; if (h > 40.0f) h = 40.0f;
            hz = g_plant_hertz / gr_sqrt(h); if (hz < 0.3f) hz = 0.3f; if (hz > 3.0f) hz = 3.0f;   /* tall trees swing slower */
            maxr = g_plant_max_deg * 0.0174533f / gr_sqrt(h > 1.0f ? h : 1.0f);                   /* and less far */
            slot = fr;
            g_plant[slot].h = sp_plant_add(id, op, h, hz, g_plant_damping, maxr);
            if (g_plant[slot].h < 0) continue;
            g_plant[slot].id = id; g_plant[slot].n = n; g_plant[slot].ticks = 0;
            memcpy(g_plant[slot].base, op, 12);
            memcpy(g_plant[slot].rest, nodes, n * RD_NODE_SIZE); memcpy(g_plant[slot].wrote, nodes, RD_NODE_SIZE);
        }
        sp_plant_blast(g_plant[slot].h, pos, radius, core, speed * g_plant_strength);
        g_plant_swayed++;
    }
}
static i32 rd_plants_awake(void) {
    i32 k; if (!sp_plant_add) return 0;
    for (k = 0; k < RD_MAX_PLANTS; k++) if (g_plant[k].id && sp_plant_awake(g_plant[k].h)) return 1;
    return 0;
}
/* after the physics step: turn each swaying plant's nodes about its base */
static void rd_plants_tick(void) {
    i32 k, i, a, r; float q[4], M[3][3];
    if (!sp_plant_add) return;
    for (k = 0; k < RD_MAX_PLANTS; k++) {
        RdPlant *P = &g_plant[k]; u8 *obj, *nodes; i32 n;
        if (!P->id) continue;
        obj = rd_object(P->id);
        if (!obj || !(nodes = rd_nodes_any(obj, &n)) || n != P->n) { if (P->h >= 0) sp_plant_remove(P->h); P->id = 0; P->h = -1; continue; }
        if (memcmp(nodes, P->wrote, RD_NODE_SIZE)) memcpy(P->rest, nodes, n * RD_NODE_SIZE);   /* Halo rebuilt the matrices: new rest pose */
        r = sp_plant_get(P->h, q);
        if (r <= 0 || ++P->ticks > 30 * 20) { rd_plant_put_back(P); continue; }
        M[0][0] = 1 - 2 * (q[1] * q[1] + q[2] * q[2]); M[0][1] = 2 * (q[0] * q[1] - q[3] * q[2]); M[0][2] = 2 * (q[0] * q[2] + q[3] * q[1]);
        M[1][0] = 2 * (q[0] * q[1] + q[3] * q[2]); M[1][1] = 1 - 2 * (q[0] * q[0] + q[2] * q[2]); M[1][2] = 2 * (q[1] * q[2] - q[3] * q[0]);
        M[2][0] = 2 * (q[0] * q[2] - q[3] * q[1]); M[2][1] = 2 * (q[1] * q[2] + q[3] * q[0]); M[2][2] = 1 - 2 * (q[0] * q[0] + q[1] * q[1]);
        for (i = 0; i < n; i++) {
            const float *s = P->rest + i * 13; float *m = (float *)(nodes + i * RD_NODE_SIZE), v[3]; i32 c;
            m[0] = s[0];
            for (c = 0; c < 3; c++) for (a = 0; a < 3; a++) m[1 + c * 3 + a] = M[a][0] * s[1 + c * 3] + M[a][1] * s[2 + c * 3] + M[a][2] * s[3 + c * 3];
            v[0] = s[10] - P->base[0]; v[1] = s[11] - P->base[1]; v[2] = s[12] - P->base[2];
            for (a = 0; a < 3; a++) m[10 + a] = M[a][0] * v[0] + M[a][1] * v[1] + M[a][2] * v[2] + P->base[a];
        }
        memcpy(P->wrote, nodes, RD_NODE_SIZE);
    }
}

static void rd_props_tick(float ctr[][3], i32 nctr) {
    u8 *t = *(u8 **)RD_OBJECT_TABLE, *arr; u32 i, count; i32 k, b;
    if (!g_rd_props || !rd_ok_ptr(t) || !rd_ok_ptr(arr = *(u8 **)(t + 0x34))) { g_blast_n = 0; return; }
    count = *(u16 *)(t + 0x2E); if (count > 4096) count = 4096;
    /* explosions this tick */
    for (b = 0; b < g_blast_n; b++) {
        u8 *jpt = rd_tag_data(g_blast[b].def); float radius, core, acc, speed; i32 pushed = 0;
        if (!jpt) continue;
        radius = *(float *)(jpt + 4); core = *(float *)(jpt + 0x1CC); acc = *(float *)(jpt + 0x1F4);
        if (radius <= 0.05f || radius > 30.0f) continue;
        {   RdWord *bw = rd_word_match(rd_tag_path(g_blast[b].def), g_blast_scale, g_blast_scale_n);
            speed = g_rd_prop_push * (acc > 0 ? acc : 0.0f) * (bw ? bw->v : 1.0f); if (speed > 20.0f) speed = 20.0f; }
        g_expl_count++;
        rd_plants_blast(arr, count, g_blast[b].pos, radius, core, speed);
        if (speed > 0) for (i = 0; i < count; i++) {
            u8 *e = arr + i * 12, *obj = *(u8 **)(e + 8); float *bc, dx, dy, dz, rr; i32 h;
            if (!*(u16 *)e || !rd_ok_ptr(obj) || *(u16 *)(obj + 0xB4) != 6 || *(u32 *)(obj + 0x11C) != 0xFFFFFFFFu) continue;
            bc = (float *)(obj + 0xA0); rr = radius + *(float *)(obj + 0xAC);
            dx = bc[0] - g_blast[b].pos[0]; dy = bc[1] - g_blast[b].pos[1]; dz = bc[2] - g_blast[b].pos[2];
            if (dx * dx + dy * dy + dz * dz > rr * rr) continue;
            if ((h = rd_prop_make(i, ((u32)*(u16 *)e << 16) | i, obj, 1)) < 0) continue;
            sp_prop_blast(g_prop[h].h, g_blast[b].pos, radius, core, speed); pushed++;
        }
        {   i32 q, known = 0; for (q = 0; q < g_blast_seen_n; q++) if (g_blast_seen[q] == g_blast[b].def) known = 1;
            if (!known && g_blast_seen_n < 64) { g_blast_seen[g_blast_seen_n++] = g_blast[b].def; g_expl_logged = 0; } else g_expl_logged = 99; }
        if (g_expl_logged < 10) {   /* first time each kind of explosion is seen */
            char line[300]; g_expl_logged++; line[0] = 0; scat(line, "ragdoll: explosion "); scat(line, rd_tag_path(g_blast[b].def));
            scat(line, " radius x100 "); scat_int(line, (i32)(radius * 100)); scat(line, " push x100 "); scat_int(line, (i32)(acc * 100));
            scat(line, " throw speed x100 "); scat_int(line, (i32)(speed * 100));
            scat(line, ", loose objects pushed "); scat_int(line, pushed); log_line(line);
        }
    }
    g_blast_n = 0;
    /* every weapon, equipment and garbage object lying in the world (or flying) is moved by the physics */
    if (g_rd_items) {
        i32 made = 0; u32 j;
        for (j = 0; j < count && made < 16; j++) {   /* at most 16 new ones a tick, so a map full of weapons doesn't hitch */
            u8 *e = arr + j * 12, *obj = *(u8 **)(e + 8); u16 ty;
            if (!*(u16 *)e || g_prop_of[j] || g_prop_retry[j] > g_rd_ticks || !rd_ok_ptr(obj)) continue;
            ty = *(u16 *)(obj + 0xB4);
            if (ty < 2 || ty > 4 || (ty == 2 && !g_rd_weapons)) continue;
            {   u32 id = ((u32)*(u16 *)e << 16) | j; i32 dropped, k2;
                if (*(u32 *)(obj + 0x11C) != 0xFFFFFFFFu) { g_item_held[j] = id; g_item_holder[j] = *(u32 *)(obj + 0x11C); continue; }   /* carried */
                /* Only items that leave someone's hands, or that the game creates while playing with some
                   speed (dropped on death), are moved by the physics. Items placed in the level (and anything
                   that shows up in the first 3 s after a map or BSP loads) stay Halo's: Halo lets placed items
                   settle with a little speed when they appear, and the physics may not have the collision of
                   the part of the level they are in, so treating those as "dropped" made them fall through. */
                if (g_item_held[j] == id) dropped = 1;
                else if (g_item_known[j] == id) continue;
                else if (g_rd_ticks - g_bsp_tick < 90 || rd_speed2((float *)(obj + 0x68)) <= 1e-8f) { g_item_known[j] = id; continue; }
                else dropped = 1;
                k2 = rd_prop_make(j, id, obj, dropped);
                if (k2 >= 0) {
                    made++;
                    if (dropped && g_item_held[j] == id) {   /* it leaves the hand with the carrier's speed */
                        u8 *holder = rd_object(g_item_holder[j]);
                        if (holder) { float v[3], w[3] = {0, 0, 0}; i32 a; static u32 seed = 777;
                            for (a = 0; a < 3; a++) { v[a] = ((float *)(obj + 0x68))[a] + ((float *)(holder + 0x68))[a]; seed = seed * 1103515245u + 12345u; w[a] = ((i32)((seed >> 16) & 0x7FFF) - 16384) / 16384.0f * 0.15f; }
                            v[2] += 0.02f;   /* a little toss */
                            sp_prop_set_velocity(g_prop[k2].h, v, w);
                        }
                    }
                    g_item_held[j] = 0;
                }
                else if (g_prop_retry[j] <= g_rd_ticks) g_prop_retry[j] = g_rd_ticks + 300;   /* can't be loose: look again in 10 s */
            }
        }
    }
    /* small scenery near moving bodies or moving props can be bumped (it waits asleep until touched) */
    {   i32 nc = nctr; float c2[RD_MAX_BODIES + 16][3];
        for (k = 0; k < nctr; k++) { c2[k][0] = ctr[k][0]; c2[k][1] = ctr[k][1]; c2[k][2] = ctr[k][2]; }
        for (k = 0; k < RD_MAX_PROPS && nc < RD_MAX_BODIES + 16; k++) if (g_prop[k].id && g_prop[k].obj && sp_prop_awake(g_prop[k].h)) {
            c2[nc][0] = *(float *)(g_prop[k].obj + 0xA0); c2[nc][1] = *(float *)(g_prop[k].obj + 0xA4); c2[nc][2] = *(float *)(g_prop[k].obj + 0xA8); nc++;
        }
        if (nc) for (i = 0; i < count; i++) {
            u8 *e = arr + i * 12, *obj = *(u8 **)(e + 8); float *bc, rr; i32 near = 0;
            if (!*(u16 *)e || !rd_ok_ptr(obj) || !rd_prop_type(*(u16 *)(obj + 0xB4)) || *(u32 *)(obj + 0x11C) != 0xFFFFFFFFu || g_prop_of[i]) continue;
            if (*(u16 *)(obj + 0xB4) != 6) continue;   /* items are handled above */
            bc = (float *)(obj + 0xA0); rr = *(float *)(obj + 0xAC) + 1.0f;
            for (b = 0; b < nc && !near; b++) {
                float dx = bc[0] - c2[b][0], dy = bc[1] - c2[b][1], dz = bc[2] - c2[b][2];
                if (dx * dx + dy * dy + dz * dz < rr * rr) near = 1;
            }
            if (near) rd_prop_make(i, ((u32)*(u16 *)e << 16) | i, obj, 0);
        }
        /* move the objects; let go of the ones that have settled with nothing moving nearby */
        for (k = 0; k < RD_MAX_PROPS; k++) {
            RdProp *P = &g_prop[k]; float o0[9], o1[9]; i32 st;
            if (!P->id) continue;
            if (!P->obj || *(u32 *)(P->obj + 0x11C) != 0xFFFFFFFFu) { rd_prop_drop(k); continue; }   /* gone or picked up */
            {   float *pp = (float *)(P->obj + 0x5C), dx = pp[0] - P->last[0], dy = pp[1] - P->last[1], dz = pp[2] - P->last[2];
                /* moved by a script or teleported: start again from there. (An item's small drift is Halo's own
                   item physics, which we overrule below.) */
                if (dx * dx + dy * dy + dz * dz > (P->item ? 0.5f * 0.5f : 0.03f * 0.03f)) { if (P->item) g_item_halo_moved++; rd_prop_drop(k); continue; }
            }
            if (P->item) {   /* Halo pushed the item this tick (explosion, melee, vehicle): pass the push to the physics */
                float *v = (float *)(P->obj + 0x68), dv[3];
                dv[0] = v[0]; dv[1] = v[1]; dv[2] = v[2] + g_halo_gravity;   /* minus the tick of gravity Halo added */
                if (rd_speed2(dv) > 0.01f * 0.01f) { sp_prop_kick(P->h, dv); g_item_kicks++; }
            }
            st = sp_prop_get(P->h, o1);
            if (st < 0) { rd_prop_drop(k); continue; }
            memcpy(o0, P->obj + 0x5C, 12); memcpy(o0 + 3, P->obj + 0x74, 12); memcpy(o0 + 6, P->obj + 0x80, 12);
            if (P->item && o1[2] < g_level_minz - 0.3f) {   /* fell out of the level: put it back where it started and give it to Halo */
                u32 slot = P->id & 0xFFFF, id = P->id;
                memcpy(o1, P->start, 12); rd_set_position(id, o1, o0 + 3, o0 + 6);
                memset(P->obj + 0x68, 0, 12); memset(P->obj + 0x8C, 0, 12);
                rd_prop_drop(k); g_item_known[slot] = id; g_item_held[slot] = 0; g_item_rescued++;
                if (g_item_rescued <= 10) { char line[300]; line[0] = 0; scat(line, "ragdoll: item fell out of the level, put back: "); scat(line, rd_tag_path(*(u32 *)P->obj)); log_line(line); }
                continue;
            }
            if ((o1[0] - o0[0]) * (o1[0] - o0[0]) + (o1[1] - o0[1]) * (o1[1] - o0[1]) + (o1[2] - o0[2]) * (o1[2] - o0[2]) > 1e-8f ||
                (o1[3] - o0[3]) * (o1[3] - o0[3]) + (o1[4] - o0[4]) * (o1[4] - o0[4]) + (o1[5] - o0[5]) * (o1[5] - o0[5]) +
                (o1[6] - o0[6]) * (o1[6] - o0[6]) + (o1[7] - o0[7]) * (o1[7] - o0[7]) + (o1[8] - o0[8]) * (o1[8] - o0[8]) > 1e-8f) {
                rd_prop_move_nodes(P->obj, o0, o1);
                rd_set_position(P->id, o1, o1 + 3, o1 + 6);
            }
            if (P->item) { memset(P->obj + 0x68, 0, 12); memset(P->obj + 0x8C, 0, 12); }   /* we move items, not Halo */
            memcpy(P->last, P->obj + 0x5C, 12);
            if (st == 1 || P->item) { P->near_ticks = 0; continue; }   /* items stay with the physics while they lie in the world */
            if (++P->near_ticks > 45) {
                i32 busy = 0; float *bc = (float *)(P->obj + 0xA0);
                for (b = 0; b < nc && !busy; b++) {
                    float dx = bc[0] - c2[b][0], dy = bc[1] - c2[b][1], dz = bc[2] - c2[b][2];
                    if (dx * dx + dy * dy + dz * dz < 9.0f) busy = 1;
                }
                if (!busy) rd_prop_drop(k);
            }
        }
    }
}

/* scenery, vehicles and machines near moving bodies become things the bodies can land on */
static void rd_object_colliders(float ctr[][3], i32 nm) {
    u8 *t = *(u8 **)RD_OBJECT_TABLE, *arr; u32 i, count; i32 b;
    sp_coll_begin();
    if (nm && g_rd_objects && rd_ok_ptr(t) && rd_ok_ptr(arr = *(u8 **)(t + 0x34))) {
        count = *(u16 *)(t + 0x2E); if (count > 4096) count = 4096;
        for (i = 0; i < count; i++) {
            u8 *e = arr + i * 12, *obj = *(u8 **)(e + 8), *def, *coll, *cn, *nodes; u16 type; i32 near = 0, ncn, j, nn;
            float r, *bc;
            if (!*(u16 *)e || !rd_ok_ptr(obj) || g_prop_of[i]) continue;
            type = *(u16 *)(obj + 0xB4);
            if (type != 1 && type != 6 && type != 7) continue;     /* vehicle, scenery, machine */
            bc = (float *)(obj + 0xA0); r = *(float *)(obj + 0xAC) + 2.0f;
            for (b = 0; b < nm && !near; b++) {
                float dx = bc[0] - ctr[b][0], dy = bc[1] - ctr[b][1], dz = bc[2] - ctr[b][2];
                if (dx * dx + dy * dy + dz * dz < r * r) near = 1;
            }
            if (!near) continue;
            def = rd_tag_data(*(u32 *)obj);
            coll = def ? rd_tag_data(*(u32 *)(def + 0x7C)) : NULL;
            if (!coll) continue;
            ncn = *(i32 *)(coll + 0x28C); cn = *(u8 **)(coll + 0x290);
            if (ncn <= 0 || ncn > 64 || !rd_ok_ptr(cn)) continue;
            nodes = rd_nodes_any(obj, &nn);
            for (j = 0; j < ncn; j++) {
                u8 *node = cn + j * 0x40, *bsp = *(u8 **)(node + 0x38); float m[13], *src;
                if (*(i32 *)(node + 0x34) <= 0 || !rd_ok_ptr(bsp)) continue;
                if (nodes && j < nn) src = (float *)(nodes + j * RD_NODE_SIZE);
                else {   /* from the object's position and facing */
                    float *f = (float *)(obj + 0x74), *u = (float *)(obj + 0x80), *p = (float *)(obj + 0x5C);
                    m[0] = *(float *)(obj + 0xB0); m[1] = f[0]; m[2] = f[1]; m[3] = f[2];
                    m[4] = u[1] * f[2] - u[2] * f[1]; m[5] = u[2] * f[0] - u[0] * f[2]; m[6] = u[0] * f[1] - u[1] * f[0];
                    m[7] = u[0]; m[8] = u[1]; m[9] = u[2]; m[10] = p[0]; m[11] = p[1]; m[12] = p[2];
                    src = m;
                }
                sp_coll_put((((u32)*(u16 *)e << 16) | i) ^ ((u32)j * 0x9E3779B1u), bsp, src, type != 6);
            }
        }
    }
    sp_coll_end();
}

static i32 rd_start(i32 slot, u32 id, u8 *obj, u8 *nodes, i32 n, i32 rig, const float *pose_or_null, const char *why) {
    RdBody *B = &g_rd[slot]; float vel[3]; i32 h;
    if (B->id) rd_drop(B);
    vel[0] = *(float *)(obj + 0x68); vel[1] = *(float *)(obj + 0x6C); vel[2] = *(float *)(obj + 0x70);
    {   RdWord *mw = rd_word_match(rd_tag_path(*(u32 *)obj), g_body_mass_scale, g_body_mass_scale_n); float ms = (mw && mw->v > 0.05f ? mw->v : 1.0f) * g_rd_body_weight;
        B->kick_scale = sp_set_mass_scale ? 1.0f / ms : 1.0f;   /* lighter bodies are thrown further by explosions */
        if (sp_set_mass_scale) sp_set_mass_scale(ms); }
    h = sp_spawn(rig, pose_or_null ? pose_or_null : (const float *)nodes, n, vel, slot);
    if (sp_set_mass_scale) sp_set_mass_scale(1.0f);
    if (h < 0) { g_rd_skipped++; return 0; }
    if (!pose_or_null) memcpy(B->pose, nodes, n * RD_NODE_SIZE);
    B->id = id; B->obj = obj; B->n = n; B->handle = h; B->settled = 0; B->age = 0; B->rig = rig;
    B->last_vel[0] = vel[0]; B->last_vel[1] = vel[1]; B->last_vel[2] = vel[2];
    sp_get(h, B->pose); rd_write(B, nodes);
    if (!pose_or_null) {
        g_rd_started++;
        if (g_rd_started <= 10 || g_rd_started % 50 == 0) {
            char line[300]; line[0] = 0; scat(line, "ragdoll: started on "); scat(line, rd_tag_path(*(u32 *)obj));
            scat(line, " "); scat(line, why); scat(line, " (total "); scat_int(line, g_rd_started); scat(line, ")"); log_line(line);
        }
    }
    return 1;
}

static void ragdoll_tick(void) {
    u8 *t = *(u8 **)RD_OBJECT_TABLE, *arr; u32 i, count; i32 b, n, any = 0; const void *level;
    if (!g_rd_on || !rd_ok_ptr(t)) return;
    if (!rd_load_dll()) return;
    /* the level's collision: rebuilt when the map or structure BSP changes */
    level = *(const void **)RD_COLLISION_BSP;
    if (sp_cache_poll && (g_rd_ticks % 300) == 0) sp_cache_poll();
    if (level != g_rd_level) {
        static u32 map_stamp = 0; u32 stamp = ((u32 *)ADDR_TAG_HEADER)[2] ^ ((u32 *)ADDR_TAG_HEADER)[1];   /* tag checksum ^ scenario id */
        if (stamp != map_stamp) {   /* a different map: start over */
            map_stamp = stamp;
            for (b = 0; b < RD_MAX_BODIES; b++) if (g_rd[b].id) { g_rd[b].id = 0; g_rd[b].handle = -1; }
            rd_plants_clear();
            sp_clear(); g_rd_rig_cache_n = 0; g_item_props = 0; memset(g_prop_retry, 0, sizeof g_prop_retry); memset(g_item_held, 0, sizeof g_item_held); memset(g_item_known, 0, sizeof g_item_known);
            memset(g_prop, 0, sizeof g_prop); memset(g_prop_of, 0, sizeof g_prop_of); g_prop_reject_n = 0; g_blast_n = 0;
            g_halo_gravity_raw = -1.0f;   /* re-send gravity to the new world */
        }
        /* items the physics was holding go back to Halo where they lie (the new collision may not cover them) */
        {   i32 k; for (k = 0; k < RD_MAX_PROPS; k++) if (g_prop[k].id && g_prop[k].item) {
                u32 slot = g_prop[k].id & 0xFFFF; g_item_known[slot] = g_prop[k].id; g_item_held[slot] = 0; rd_prop_drop(k); g_item_handed_back++; } }
        g_bsp_tick = g_rd_ticks; g_level_minz = -1e30f;
        g_rd_level = level; g_rd_level_ok = 0;
        {   char line[200]; i32 ok = 0;
            line[0] = 0; scat(line, "ragdoll: level collision at "); scat_hex(line, (u32)level);
            if (level && !IsBadReadPtr(level, 96)) {
                const u32 *r = (const u32 *)level;   /* reflexives: count, address, definition */
                scat(line, " surfaces "); scat_int(line, (i32)r[5 * 3]); scat(line, " edges "); scat_int(line, (i32)r[6 * 3]);
                scat(line, " vertices "); scat_int(line, (i32)r[7 * 3]);
                ok = r[5 * 3] > 0 && r[6 * 3] > 0 && r[7 * 3] > 0 &&
                     !IsBadReadPtr((void *)r[5 * 3 + 1], r[5 * 3] * 12) && !IsBadReadPtr((void *)r[6 * 3 + 1], r[6 * 3] * 24) &&
                     !IsBadReadPtr((void *)r[7 * 3 + 1], r[7 * 3] * 16);
            }
            log_line(line);
            if (ok) {   /* lowest point of the level: an item below it has fallen through */
                const u32 *r = (const u32 *)level; const float *vtx = (const float *)r[7 * 3 + 1]; u32 q; float mz = 1e30f;
                for (q = 0; q < r[7 * 3]; q++) if (vtx[q * 4 + 2] < mz) mz = vtx[q * 4 + 2];
                g_level_minz = mz < 1e29f ? mz : -1e30f;
            }
            if (ok) { g_rd_level_ok = sp_set_level(level); if (!g_rd_level_ok) log_line("ragdoll: physics could not use the level collision; deaths stay animated on this level"); }
            else if (level) log_line("ragdoll: level collision not readable; deaths stay animated on this level");
        }
    }
    if (!level || !g_rd_level_ok) return;
    g_rd_ticks++;
    if (g_rd_player_at_once) rd_track_players();
    {   /* physics_set_gravity writes Halo's gravity value; only when that value changes does the physics follow */
        float *gp = (float *)0x637BE4u, raw;   /* Halo reads it with fld [0x637BE4] */
        if (gp && (raw = *gp) != g_halo_gravity_raw) {
            g_halo_gravity_raw = raw;
            if (raw >= 0 && raw < 1.0f) {
                char line[120]; float sc = raw / 0.0035651792f;
                g_halo_gravity = raw; g_halo_gravity_scale = sc; sp_set_gravity(-4.0f * g_rd_gravity * sc);
                if (sc < 0.999f || sc > 1.001f || g_rd_ticks > 1) {
                    line[0] = 0; scat(line, "ragdoll: Halo gravity set to x"); scat_int(line, (i32)(sc * 100)); scat(line, "/100; physics follows"); log_line(line);
                }
            }
        }
    }
    /* things to land on, then step the world */
    /* Halo can move an object's data in memory, so every tracked object is found again by its id */
    for (b = 0; b < RD_MAX_BODIES; b++) if (g_rd[b].id) g_rd[b].obj = rd_object(g_rd[b].id);
    {   i32 k; for (k = 0; k < RD_MAX_PROPS; k++) if (g_prop[k].id) g_prop[k].obj = rd_object(g_prop[k].id); }
    {   static float ctr[RD_MAX_BODIES + RD_MAX_PROPS][3]; i32 nm = 0, k;   /* static: keeps the stack frame small */
        for (b = 0; b < RD_MAX_BODIES; b++) if (g_rd[b].id && !g_rd[b].settled && g_rd[b].obj) {
            ctr[nm][0] = *(float *)(g_rd[b].obj + 0xA0); ctr[nm][1] = *(float *)(g_rd[b].obj + 0xA4); ctr[nm][2] = *(float *)(g_rd[b].obj + 0xA8); nm++;
        }
        rd_props_tick(ctr, nm);   /* explosions push loose scenery; nearby small scenery joins in */
        any = nm > 0;
        for (k = 0; k < RD_MAX_PROPS; k++) if (g_prop[k].id && g_prop[k].obj && sp_prop_awake(g_prop[k].h)) {
            ctr[nm][0] = *(float *)(g_prop[k].obj + 0xA0); ctr[nm][1] = *(float *)(g_prop[k].obj + 0xA4); ctr[nm][2] = *(float *)(g_prop[k].obj + 0xA8); nm++; any = 1;
        }
        if (any || (g_rd_ticks & 31) == 0) rd_object_colliders(ctr, nm);
    }
    if (!any && rd_plants_awake()) any = 1;
    if (any) { sp_step(1.0f / 60.0f); sp_step(1.0f / 60.0f); }
    rd_plants_tick();
    for (b = 0; b < RD_MAX_BODIES; b++) {
        RdBody *B = &g_rd[b]; u8 *obj, *nodes; float *v;
        if (!B->id) continue;
        obj = B->obj;   /* refreshed by id at the start of the tick */
        if (!obj || !rd_is_corpse(obj) || !(nodes = rd_nodes(obj, &n)) || n != B->n) { rd_drop(B); continue; }
        v = (float *)(obj + 0x68);
        if (!B->settled) {
            B->age++;
            /* Halo pushed the corpse harder than it was already moving (an explosion): pass it on */
            if (g_rd_react && rd_speed2(v) > rd_speed2(B->last_vel) + 0.03f * 0.03f) {
                float dv[3]; dv[0] = v[0] - B->last_vel[0]; dv[1] = v[1] - B->last_vel[1]; dv[2] = v[2] - B->last_vel[2];
                if (rd_speed2(dv) > 0.03f * 0.03f) { dv[0] *= B->kick_scale; dv[1] *= B->kick_scale; dv[2] *= B->kick_scale; sp_kick(B->handle, dv); g_rd_kicks++; B->age = 0; }
            }
            if (!sp_get(B->handle, B->pose) || B->age > g_rd_max_ticks) {   /* at rest, or moving too long: freeze the pose, free the bodies */
                if (B->age > g_rd_max_ticks) g_rd_timeouts++;
                sp_remove(B->handle); B->handle = -1; B->settled = 1;
                if (g_rd_started <= 5) { char line[120]; line[0] = 0; scat(line, "ragdoll: body came to rest after "); scat_int(line, B->age); scat(line, " ticks"); log_line(line); }
            }
        } else if (g_rd_react && rd_speed2(v) > 0.05f * 0.05f && rd_speed2(v) > rd_speed2(B->last_vel) + 0.03f * 0.03f &&
                   (v[0] - B->last_vel[0]) * (v[0] - B->last_vel[0]) + (v[1] - B->last_vel[1]) * (v[1] - B->last_vel[1]) + (v[2] - B->last_vel[2]) * (v[2] - B->last_vel[2]) > 0.04f * 0.04f) {
            /* a body at rest was hit: back to physics from where it lies */
            i32 moving = 0, k; for (k = 0; k < RD_MAX_BODIES; k++) if (g_rd[k].id && !g_rd[k].settled) moving++;
            if (moving < g_rd_max) {
                static float pose[RD_MAX_NODES * 13]; memcpy(pose, B->pose, n * RD_NODE_SIZE);
                if (rd_start(b, B->id, obj, nodes, n, B->rig, pose, "")) { memcpy(B->pose, pose, n * RD_NODE_SIZE); g_rd_rewakes++; }
            }
        }
        B->last_vel[0] = v[0]; B->last_vel[1] = v[1]; B->last_vel[2] = v[2];
        if (B->id) rd_write(B, nodes);
    }
    if (g_rd_ticks % 600 == 0) {
        char line[400]; i32 active = 0, asleep = 0;
        for (b = 0; b < RD_MAX_BODIES; b++) if (g_rd[b].id) { if (g_rd[b].settled) asleep++; else active++; }
        if (active || asleep || g_item_props) { line[0] = 0; scat(line, "ragdoll: moving "); scat_int(line, active); scat(line, ", at rest "); scat_int(line, asleep);
            scat(line, ", started "); scat_int(line, g_rd_started); scat(line, ", pushed "); scat_int(line, g_rd_kicks); scat(line, ", woken "); scat_int(line, g_rd_rewakes); scat(line, ", stopped early "); scat_int(line, g_rd_timeouts);
            scat(line, "; items: physics "); scat_int(line, g_item_props); scat(line, ", new "); scat_int(line, g_item_made); scat(line, ", lifted off the floor "); scat_int(line, g_item_lifted); scat(line, ", put back after falling out "); scat_int(line, g_item_rescued); scat(line, ", handed to Halo at BSP changes "); scat_int(line, g_item_handed_back);
            scat(line, ", pushed by Halo "); scat_int(line, g_item_kicks); scat(line, ", taken back by Halo "); scat_int(line, g_item_halo_moved); log_line(line); }
    }
    /* new corpses: only units we saw alive (bodies placed dead in the level are left alone) */
    count = *(u16 *)(t + 0x2E); arr = *(u8 **)(t + 0x34);
    if (!rd_ok_ptr(arr)) return;
    if (count > 4096) count = 4096;
    for (i = 0; i < count; i++) {
        u8 *e = arr + i * 12, *obj = *(u8 **)(e + 8), *nodes; u32 id; i32 free_slot = -1, oldest = -1, moving = 0, rig, why;
        if (!*(u16 *)e || !rd_ok_ptr(obj) || *(u16 *)(obj + 0xB4) != 0) continue;
        id = ((u32)*(u16 *)e << 16) | i;
        if (!(*(u8 *)(obj + 0x106) & 4)) { g_rd_alive[i] = id; g_rd_pend[i] = 0; g_rd_seated[i] = *(u32 *)(obj + 0x11C) != 0xFFFFFFFFu; g_rd_slept[i] = g_rd_skip_asleep ? (u8)rd_unit_asleep(obj) : 0; continue; }   /* alive */
        if (g_rd_alive[i] == id) {                      /* just died: let the death animation play */
            g_rd_alive[i] = 0;
            if (g_rd_skip_asleep && g_rd_slept[i]) {   /* killed in its sleep: keep Halo's own death */
                g_rd_slept[i] = 0; g_rd_seated[i] = 0;
                if (++g_rd_skipped_asleep <= 5) { char line[300]; line[0] = 0; scat(line, "ragdoll: skipped (killed while asleep) "); scat(line, rd_tag_path(*(u32 *)obj)); log_line(line); }
                continue;
            }
            if (g_rd_skip_seated && (g_rd_seated[i] || *(u32 *)(obj + 0x11C) != 0xFFFFFFFFu)) {   /* died in a vehicle seat: keep Halo's own death */
                g_rd_seated[i] = 0;
                if (++g_rd_skipped_seated <= 5) { char line[300]; line[0] = 0; scat(line, "ragdoll: skipped (died in a vehicle seat) "); scat(line, rd_tag_path(*(u32 *)obj)); log_line(line); }
                continue;
            }
            if (!rd_is_corpse(obj)) continue;
            g_rd_pend[i] = id; g_rd_pend_tick[i] = g_rd_ticks; g_rd_pend_last[i] = -1;
        }
        if (g_rd_pend[i] != id) continue;
        if (!rd_is_corpse(obj)) { g_rd_pend[i] = 0; continue; }
        if (!rd_death_anim_done(obj, i, &why)) continue;
        g_rd_pend[i] = 0;
        if (!(nodes = rd_nodes(obj, &n))) continue;
        if ((rig = rd_rig_for(obj, nodes, n)) < 0) { g_rd_skipped++; continue; }
        for (b = 0; b < RD_MAX_BODIES; b++) {
            if (!g_rd[b].id) { if (free_slot < 0) free_slot = b; }
            else if (!g_rd[b].settled) moving++;
            else if (oldest < 0 || g_rd[b].age > g_rd[oldest].age) oldest = b;
        }
        if (moving >= g_rd_max) {   /* full: the body that has been moving longest stops where it is */
            i32 longest = -1;
            for (b = 0; b < RD_MAX_BODIES; b++) if (g_rd[b].id && !g_rd[b].settled && (longest < 0 || g_rd[b].age > g_rd[longest].age)) longest = b;
            if (longest < 0) continue;
            sp_remove(g_rd[longest].handle); g_rd[longest].handle = -1; g_rd[longest].settled = 1; g_rd_timeouts++;
            if (!g_rd_full_logged) { g_rd_full_logged = 1; log_line("ragdoll: all moving slots busy; the longest-moving body was stopped to make room"); }
            if (free_slot < 0) free_slot = longest == oldest ? -1 : oldest;
        }
        if (free_slot < 0) free_slot = oldest;    /* oldest body at rest goes back to Halo's pose */
        if (free_slot < 0) continue;
        rd_start(free_slot, id, obj, nodes, n, rig, NULL,
                 why == 5 ? "(player, at once)" : why == 2 ? "(thrown / airborne)" : why == 3 ? "(after its death animation)" : why == 4 ? "(death animation timed out)" : "(no death animation)");
    }
}
/* ======================================================================
 *  OpenSauce actor transforms (flood infection, reanimation). OpenSauce 4
 *  makes a transforming unit brain-dead and unable to take damage, and only
 *  undoes that when the transform animation reaches its last frame. If the
 *  unit loses its actor part-way (actor limit reached, ai_erase, actor
 *  replaced) OpenSauce gives up on the transform but never clears "cannot
 *  take damage", and if the animation never finishes the unit waits forever.
 *  Either way the unit is left brain-dead and invincible. This watches every
 *  transforming unit and undoes what OpenSauce left behind.
 * ====================================================================== */
#define TW_ACTORS     0x81b8a0u   /* actor data array pointer */
#define TW_AI_GLOBALS 0x81b894u   /* ai globals pointer; first byte = ai active */
#define TW_GAME_TIME  0x68cd70u   /* game time globals pointer; +0xC = game ticks */
#define TW_SET_ANIM_STATE 0x569450u /* unit_animation_set_state(unit, state), cdecl */
static i32 g_tw_on = 1, g_tw_timeout = 20 * 30, g_tw_kill = 0, g_tw_logged = 0, g_tw_anim_ok = 0;
static i32 g_tw_fixed_lost = 0, g_tw_fixed_stuck = 0;
static u32 g_tw_id[4096], g_tw_bits[4096];
static i32 g_tw_since[4096]; static u8 g_tw_done[4096];

static void tw_log(const char *what, u8 *obj, u32 id) {
    char line[300];
    if (g_tw_logged >= 40) return;
    g_tw_logged++;
    line[0] = 0; scat(line, "transform fix: "); scat(line, what); scat(line, " ");
    scat(line, rd_tag_path(*(u32 *)obj)); scat(line, " (object "); scat_hex(line, id); scat(line, ")");
    log_line(line);
}
static void tw_unfreeze_actor(u32 actor) {   /* what OpenSauce's actor_braindead(false) does */
    u8 *t = *(u8 **)TW_ACTORS, *a; u32 idx = actor & 0xFFFF;
    if (actor == 0xFFFFFFFFu || !rd_ok_ptr(t) || idx >= *(u16 *)(t + 0x20)) return;
    a = *(u8 **)(t + 0x34) + idx * 0x724;
    if (!rd_ok_ptr(a) || *(u16 *)a != (u16)(actor >> 16)) return;
    if (*(i16 *)(a + 0x6A) == 0) *(i16 *)(a + 0x6A) = 2;   /* none -> alert */
}
static void transform_watch_tick(void) {
    u8 *t = *(u8 **)RD_OBJECT_TABLE, *arr, *gt = *(u8 **)TW_GAME_TIME, *aig = *(u8 **)TW_AI_GLOBALS;
    u32 i, count; i32 now, ai_on;
    if (!g_tw_on || !rd_ok_ptr(t) || !gt) return;
    now = *(i32 *)(gt + 0xC);
    ai_on = aig ? aig[0] != 0 : 1;
    arr = *(u8 **)(t + 0x34); count = *(u16 *)(t + 0x2E);
    if (!rd_ok_ptr(arr)) return;
    if (count > 4096) count = 4096;
    for (i = 0; i < count; i++) {
        u8 *e = arr + i * 12, *obj = *(u8 **)(e + 8); u16 salt = *(u16 *)e; u32 id, bits, actor; u16 *dmg;
        if (!salt || !rd_ok_ptr(obj) || obj[0xB4] > 1) { g_tw_id[i] = 0; continue; }   /* bipeds and vehicles only */
        id = ((u32)salt << 16) | i;
        bits = *(u32 *)(obj + 0x10) & 0x30000000u;      /* OpenSauce: transforming out / in */
        dmg = (u16 *)(obj + 0x106); actor = *(u32 *)(obj + 0x1F4);
        if (g_tw_id[i] != id) {
            if (!bits) continue;
            g_tw_id[i] = id; g_tw_bits[i] = bits; g_tw_since[i] = now; g_tw_done[i] = 0;
            continue;
        }
        if (bits) {
            if (bits != g_tw_bits[i] || !ai_on || now < g_tw_since[i]) { g_tw_bits[i] = bits; g_tw_since[i] = now; g_tw_done[i] = 0; continue; }
            if (!g_tw_done[i] && now - g_tw_since[i] > g_tw_timeout && !(*dmg & 0x20)) {
                /* the transform animation never finished: let the unit move, think and be hurt again.
                   OpenSauce still counts it as transforming and tidies up when it dies. */
                g_tw_done[i] = 1; g_tw_fixed_stuck++;
                *dmg &= (u16)~0x0800u;
                tw_unfreeze_actor(actor);
                if (g_tw_anim_ok && obj[0x2A3] == 0x2F) ((void(__cdecl *)(u32, i32))TW_SET_ANIM_STATE)(id, 0);
                tw_log(bits & 0x10000000u ? "transform-out animation never finished; unit freed:" : "transform-in animation never finished; unit freed:", obj, id);
            }
            continue;
        }
        /* the transform is over */
        g_tw_id[i] = 0;
        if ((*dmg & 0x0800) && !(*dmg & 0x20) && actor == 0xFFFFFFFFu) {
            /* OpenSauce gave up because the actor was lost, and left the unit invincible */
            g_tw_fixed_lost++;
            *dmg &= (u16)~0x0800u;
            if (g_tw_kill) *dmg |= 0x20;
            tw_log(g_tw_kill ? "unit lost its AI mid-transform; killed:" : "unit lost its AI mid-transform; no longer invincible:", obj, id);
        }
    }
}
static void transform_watch_setup(void) {
    static const u8 anim_head[] = {0x83, 0xEC, 0x14, 0x8B, 0x44, 0x24, 0x18, 0x53};
    char line[200];
    g_tw_on = GetPrivateProfileIntA("transform_fix", "enabled", 1, g_ini);
    g_tw_timeout = (i32)(ini_float("transform_fix", "stuck_seconds", 20.0f) * 30.0f); if (g_tw_timeout < 90) g_tw_timeout = 90;
    g_tw_kill = GetPrivateProfileIntA("transform_fix", "kill_units_without_ai", 0, g_ini);
    g_tw_anim_ok = match(TW_SET_ANIM_STATE, anim_head, sizeof anim_head);
    if (!g_tw_on) { log_line("transform fix: off (ini)"); return; }
    line[0] = 0; scat(line, "transform fix: on, stuck after "); scat_int(line, g_tw_timeout / 30); scat(line, " s");
    if (!g_tw_anim_ok) scat(line, " (animation reset unavailable)");
    log_line(line);
}

#include "spv3_chimera_fixes.c"

/* Runs inside the game tick, right after Halo updates every object (call 0x4f87a0 at
   0x45c198) and before anything else reads their bones. We take over the next call
   (0x45c19d) and run first; if another mod already redirected that call we call its target. */
#define RD_AFTER_OBJECTS_CALL 0x45c19du
static u32 g_rd_next_target = 0x477560u;
typedef void(__cdecl *rd_void_fn)(void);
static void __cdecl rd_after_objects(void) {
    game_tick_tasks();
    transform_watch_tick();
    ragdoll_tick();
    cf_tick();
    ((rd_void_fn)g_rd_next_target)();
}
static void rd_log_bytes(const char *what, u32 addr, u32 n) {
    char line[200]; u32 i; line[0] = 0; scat(line, "ragdoll: "); scat(line, what); scat(line, " bytes at "); scat_hex(line, addr); scat(line, ":");
    for (i = 0; i < n; i++) { static const char hx[] = "0123456789ABCDEF"; char b[4]; u8 v = ((u8 *)addr)[i];
        b[0] = ' '; b[1] = hx[v >> 4]; b[2] = hx[v & 15]; b[3] = 0; scat(line, b); }
    log_line(line);
}
static void ragdoll_setup(void) {
    char line[200]; u8 b[5]; i32 i;
    g_rd_on = GetPrivateProfileIntA("ragdoll", "enabled", 0, g_ini);
    if (!g_rd_on) {   /* still hook the tick for the other per-tick jobs */
        log_line("ragdoll: off (ini)");
        if (*(u8 *)RD_AFTER_OBJECTS_CALL == 0xE8 && (*(u8 *)(RD_AFTER_OBJECTS_CALL - 5) & 0xFE) == 0xE8) {
            g_rd_next_target = RD_AFTER_OBJECTS_CALL + 5 + *(i32 *)(RD_AFTER_OBJECTS_CALL + 1);
            b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)rd_after_objects - (RD_AFTER_OBJECTS_CALL + 5));
            write_bytes(RD_AFTER_OBJECTS_CALL, b, 5);
        }
        return;
    }
    for (i = 0; i < RD_MAX_BODIES; i++) g_rd[i].handle = -1;
    g_rd_max = GetPrivateProfileIntA("ragdoll", "max_bodies", 24, g_ini);
    g_rd_max_ticks = (i32)(ini_float("ragdoll", "max_moving_seconds", 6.0f) * 30.0f); if (g_rd_max_ticks < 30) g_rd_max_ticks = 30;
    if (g_rd_max < 1) g_rd_max = 1; if (g_rd_max > RD_MAX_BODIES) g_rd_max = RD_MAX_BODIES;
    g_rd_gravity = ini_float("ragdoll", "gravity", 1.0f);
    g_rd_friction = ini_float("ragdoll", "body_friction", 0.8f);
    g_rd_substeps = GetPrivateProfileIntA("ragdoll", "substeps", 4, g_ini);
    g_rd_wait_anim = GetPrivateProfileIntA("ragdoll", "play_death_animation", 0, g_ini);
    g_rd_looseness = ini_float("ragdoll", "looseness", 1.6f); if (g_rd_looseness < 0.5f) g_rd_looseness = 0.5f; if (g_rd_looseness > 4.0f) g_rd_looseness = 4.0f;
    g_rd_body_weight = ini_float("ragdoll", "body_weight", 0.6f); if (g_rd_body_weight < 0.1f) g_rd_body_weight = 0.1f; if (g_rd_body_weight > 3.0f) g_rd_body_weight = 3.0f;
    g_rd_player_at_once = GetPrivateProfileIntA("ragdoll", "player_ragdoll_at_once", 1, g_ini);
    g_rd_skip_seated = GetPrivateProfileIntA("ragdoll", "skip_vehicle_seat_deaths", 1, g_ini);
    g_rd_skip_asleep = GetPrivateProfileIntA("ragdoll", "skip_sleeping_deaths", 1, g_ini);
    g_rd_air_vz = ini_float("ragdoll", "airborne_fall_speed", 0.03f); if (g_rd_air_vz < 0.005f) g_rd_air_vz = 0.005f;
    g_rd_anim_portion = ini_float("ragdoll", "death_animation_portion", 0.7f); if (g_rd_anim_portion < 0.05f) g_rd_anim_portion = 0.05f; if (g_rd_anim_portion > 1.0f) g_rd_anim_portion = 1.0f;
    g_rd_anim_max_ticks = (i32)(ini_float("ragdoll", "death_animation_max_seconds", 4.0f) * 30.0f); if (g_rd_anim_max_ticks < 15) g_rd_anim_max_ticks = 15;
    g_rd_objects = GetPrivateProfileIntA("ragdoll", "collide_with_objects", 1, g_ini);
    g_rd_react = GetPrivateProfileIntA("ragdoll", "react_to_explosions", 1, g_ini);
    g_rd_props = GetPrivateProfileIntA("ragdoll", "loose_scenery", 1, g_ini);
    g_rd_prop_size = ini_float("ragdoll", "loose_scenery_max_size", 2.0f);
    g_rd_prop_push = ini_float("ragdoll", "loose_scenery_explosion_push", 3.2f);
    g_rd_items = GetPrivateProfileIntA("ragdoll", "loose_items", 1, g_ini);
    g_rd_weapons = GetPrivateProfileIntA("ragdoll", "loose_weapons", 0, g_ini);
    g_scenery_model = GetPrivateProfileIntA("ragdoll", "loose_scenery_without_collision", 0, g_ini);
    g_item_mass[0] = ini_float("ragdoll", "weapon_mass", 12.0f); g_item_mass[1] = ini_float("ragdoll", "equipment_mass", 6.0f); g_item_mass[2] = ini_float("ragdoll", "garbage_mass", 6.0f);
    g_prop_ignore_n = rd_read_words("loose_scenery_ignore", "generator,shield,tree,rock,boulder,cliff,stump,pillar,door,bridge,wall,terrain,column,light,sky", g_prop_ignore, 48);
    g_prop_mass_n = rd_read_words("loose_scenery_mass", "oxygen_tank=1000", g_prop_mass_list, 32);
    g_blast_scale_n = rd_read_words("explosion_strength", "brute_shot=2", g_blast_scale, 32);
    g_prop_multi_n = rd_read_words("loose_scenery_multi_part", "c_storage,c_uplink", g_prop_multi, 32);
    g_plants_on = GetPrivateProfileIntA("ragdoll", "plants_sway", 1, g_ini);
    g_plant_strength = ini_float("ragdoll", "plants_sway_strength", 1.0f);
    g_plant_max_deg = ini_float("ragdoll", "plants_max_tilt_degrees", 10.0f);
    g_plant_damping = ini_float("ragdoll", "plants_damping", 0.2f);
    g_plant_hertz = ini_float("ragdoll", "plants_sway_speed", 2.4f);
    g_plant_words_n = rd_read_words("plants", "tree,bush,shrub,plant,fern,palm,foliage,leaf,leaves,flora,vine,reed,grass,sapling,pine", g_plant_words, 32);
    g_plant_skip_n = rd_read_words("plants_ignore", "stump,log,dead,rock,boulder,street,lamp,light,trunk_base,root", g_plant_skip, 32);
    rd_plants_clear();
    g_body_mass_scale_n = rd_read_words("body_mass_scale", "elite=0.7,jackal=0.7,brute=0.7", g_body_mass_scale, 32);
    if (*(u8 *)RD_AFTER_OBJECTS_CALL != 0xE8 || (*(u8 *)(RD_AFTER_OBJECTS_CALL - 5) & 0xFE) != 0xE8 || (*(u8 *)(RD_AFTER_OBJECTS_CALL + 5) & 0xFE) != 0xE8) {
        rd_log_bytes("object update code not recognised;", RD_AFTER_OBJECTS_CALL - 5, 15); g_rd_on = 0; log_line("ragdoll: left off"); return;
    }
    g_rd_next_target = RD_AFTER_OBJECTS_CALL + 5 + *(i32 *)(RD_AFTER_OBJECTS_CALL + 1);
    if (g_rd_next_target != 0x477560u) log_line("ragdoll: the call after object update was already redirected by another mod; chaining through it");
    b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)rd_after_objects - (RD_AFTER_OBJECTS_CALL + 5));
    if (!write_bytes(RD_AFTER_OBJECTS_CALL, b, 5)) { g_rd_on = 0; log_line("ragdoll: could not hook the game tick"); return; }
    if (g_rd_props) {   /* explosions: Halo's area-damage function, 0x4f1640, starts with mov ecx,[0x817144] */
        static const u8 area_head[] = {0x8B, 0x0D, 0x44, 0x71, 0x81, 0x00};
        if (match(0x4f1640u, area_head, sizeof area_head) && jmp_patch(0x4f1640u, (void *)area_damage_stub, 6)) log_line("ragdoll: loose scenery on (explosions hooked)");
        else { rd_log_bytes("area damage code not recognised;", 0x4f1640u, 8); log_line("ragdoll: loose scenery moves only when bodies hit it"); }
    }
    line[0] = 0; scat(line, "ragdoll: on (Box3D), up to "); scat_int(line, g_rd_max); scat(line, " moving bodies"); log_line(line);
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

/* ======================================================================
 *  Crash catcher: when Halo hits a fatal exception, write where it happened to
 *  controls\spv3.4_extras_crash.txt (exception, address as module+offset, registers
 *  and the return addresses on the stack), then let OpenSauce/Windows handle it as usual.
 *  Exceptions a program catches itself can show up too, so only a few are written per run.
 * ====================================================================== */
typedef struct { u32 code, flags; void *rec; void *addr; u32 nparams; u32 info[15]; } XRecord;
typedef struct { XRecord *rec; u8 *ctx; } XPointers;
typedef struct { u16 y, mo, dow, d, h, mi, s, ms; } XTime;
static char g_crash_path[300]; static volatile i32 g_crash_count = 0, g_crash_in = 0;
static i32(WINAPI *x_get_module_ex)(u32, const void *, HANDLE *);
static HANDLE g_mod_kernel32, g_mod_kernelbase;
static void(WINAPI *x_get_local_time)(XTime *);
static void crash_mod(char *line, u32 a) {
    HANDLE m = NULL; char path[300]; i32 i;
    if (x_get_module_ex && x_get_module_ex(6 /*FROM_ADDRESS|UNCHANGED_REFCOUNT*/, (const void *)a, &m) && m) {
        path[0] = 0; GetModuleFileNameA(m, path, sizeof path);
        for (i = slen(path); i > 0 && path[i - 1] != '\\' && path[i - 1] != '/'; i--) ;
        scat(line, path + i); scat(line, "+"); scat_hex(line, a - (u32)m);
    } else scat(line, "?");
}
static void crash_write(HANDLE f, const char *s) { u32 w; WriteFile(f, s, slen(s), &w, NULL); WriteFile(f, "\r\n", 2, &w, NULL); }
static i32 WINAPI crash_handler(XPointers *xp) {
    XRecord *r; u8 *c; HANDLE f; char line[400]; u32 code, *sp, i, n = 0, eip;
    if (!xp || !(r = xp->rec) || !(c = xp->ctx)) return 0;
    code = r->code;
    if (code != 0xC0000005u && code != 0xC000001Du && code != 0xC0000094u && code != 0xC00000FDu &&
        code != 0xC0000096u && code != 0xC0000409u && code != 0xC000008Eu && code != 0xC0000090u && code != 0xC0000374u) return 0;
    if (g_crash_in || g_crash_count >= 6) return 0;
    {   /* IsBadReadPtr (used by this DLL and others) probes memory by catching its own access violations: skip those */
        HANDLE m = NULL; u32 a = *(u32 *)(c + 0xB8);
        if (code == 0xC0000005u && x_get_module_ex && x_get_module_ex(6, (const void *)a, &m) && m &&
            (m == g_mod_kernel32 || m == g_mod_kernelbase)) return 0;
    }
    g_crash_in = 1; g_crash_count++;
    f = CreateFileA(g_crash_path, 4 /*APPEND*/, 1, NULL, 4 /*OPEN_ALWAYS*/, 0x80, NULL);
    if (f != (HANDLE)-1) {
        XTime t; line[0] = 0; scat(line, "==== SPV3.4 Extras v0.35 exception ");
        if (x_get_local_time) { x_get_local_time(&t); scat_int(line, t.y); scat(line, "-"); scat_int(line, t.mo); scat(line, "-"); scat_int(line, t.d); scat(line, " ");
            scat_int(line, t.h); scat(line, ":"); if (t.mi < 10) scat(line, "0"); scat_int(line, t.mi); scat(line, ":"); if (t.s < 10) scat(line, "0"); scat_int(line, t.s); }
        scat(line, " ===="); crash_write(f, line);
        line[0] = 0; scat(line, "code "); scat_hex(line, code);
        scat(line, code == 0xC0000005u ? " (access violation" : code == 0xC00000FDu ? " (stack overflow" : code == 0xC0000094u ? " (divide by zero" : code == 0xC0000374u ? " (heap corruption" : " (");
        if (code == 0xC0000005u && r->nparams >= 2) { scat(line, r->info[0] == 0 ? ", reading " : r->info[0] == 1 ? ", writing " : ", executing "); scat_hex(line, r->info[1]); }
        scat(line, ")"); if (g_crash_count > 1) scat(line, "  [may be one the program handles itself]"); crash_write(f, line);
        eip = *(u32 *)(c + 0xB8);
        line[0] = 0; scat(line, "at "); scat_hex(line, eip); scat(line, " = "); crash_mod(line, eip); crash_write(f, line);
        line[0] = 0;
        scat(line, "eax "); scat_hex(line, *(u32 *)(c + 0xB0)); scat(line, " ebx "); scat_hex(line, *(u32 *)(c + 0xA4));
        scat(line, " ecx "); scat_hex(line, *(u32 *)(c + 0xAC)); scat(line, " edx "); scat_hex(line, *(u32 *)(c + 0xA8)); crash_write(f, line);
        line[0] = 0;
        scat(line, "esi "); scat_hex(line, *(u32 *)(c + 0xA0)); scat(line, " edi "); scat_hex(line, *(u32 *)(c + 0x9C));
        scat(line, " ebp "); scat_hex(line, *(u32 *)(c + 0xB4)); scat(line, " esp "); scat_hex(line, *(u32 *)(c + 0xC4)); crash_write(f, line);
        crash_write(f, "return addresses on the stack (newest first):");
        sp = (u32 *)*(u32 *)(c + 0xC4);
        for (i = 0; i < 1024 && n < 40; i++) {
            u32 v; HANDLE m = NULL;
            if (IsBadReadPtr(sp + i, 4)) break;
            v = sp[i];
            if (v < 0x400000u || v >= 0x7FFF0000u || !x_get_module_ex || !x_get_module_ex(6, (const void *)v, &m) || !m) continue;
            if (IsBadReadPtr((void *)(v - 5), 5)) continue;
            if (((u8 *)v)[-5] != 0xE8 && ((u8 *)v)[-6] != 0xFF && ((u8 *)v)[-3] != 0xFF && ((u8 *)v)[-2] != 0xFF) continue;   /* not right after a call */
            line[0] = 0; scat(line, "  [esp+"); scat_int(line, (i32)(i * 4)); scat(line, "] "); scat_hex(line, v); scat(line, " = "); crash_mod(line, v); crash_write(f, line); n++;
        }
        crash_write(f, "");
        CloseHandle(f);
    }
    g_crash_in = 0;
    return 0;   /* EXCEPTION_CONTINUE_SEARCH: OpenSauce / Halo / Windows still handle it */
}
static void crash_catcher_setup(void) {
    HANDLE k = GetModuleHandleA("kernel32.dll");
    void *(WINAPI *add_veh)(u32, void *);
    if (!GetPrivateProfileIntA("general", "crash_log", 1, g_ini)) return;
    g_crash_path[0] = 0; scat(g_crash_path, g_dir); scat(g_crash_path, "spv3.4_extras_crash.txt");
    g_mod_kernel32 = k; g_mod_kernelbase = GetModuleHandleA("kernelbase.dll");
    x_get_module_ex = (void *)GetProcAddress(k, "GetModuleHandleExA"); x_get_local_time = (void *)GetProcAddress(k, "GetLocalTime");
    add_veh = (void *)GetProcAddress(k, "AddVectoredExceptionHandler");
    if (add_veh && add_veh(1, (void *)crash_handler)) log_line("crash catcher on (writes controls\\spv3.4_extras_crash.txt)");
    else log_line("crash catcher could not be installed");
}

/* ======================================================================
 *  Fog screen layers
 *  The Xbox draws a fog tag's "screen layers" (up to four scrolling, wind-blown
 *  texture layers seen while the camera is inside a fog volume). Halo PC loads
 *  the settings (window parameters fog.screen, 0x75c7b0) but its renderer has no
 *  code that draws them. This draws them again right after the environment fog
 *  pass (0x50fd2a), before effects and transparent geometry:
 *  - the camera's height in the fog plane gives the eye density (start distance
 *    from fog plane .. planar max depth), as on the Xbox;
 *  - each layer is a screen-space copy of the map, scaled by its distance, moved
 *    with the camera (strafing), the camera's roll (rotation), forward motion
 *    (zoom: layers pass the camera and wrap around) and the wind;
 *  - animation steps through the bitmap's frames and blends three noise
 *    channels per frame;
 *  - the layers are put down in depth slices between the near and far distance,
 *    so a nearer wall or model gets less of them (the Xbox's depth mask).
 *  Our own implementation of the Xbox behaviour; no Xbox code is used.
 * ====================================================================== */
__declspec(dllimport) u32 WINAPI GetTickCount(void);
#define ADDR_FS_HOOK     0x50fd2au   /* mov eax,[0x68cd24] just after the environment fog pass */
#define ADDR_WINPARAMS   0x75c580u   /* rasterizer window parameters (camera @+8, fog @+0x1e8) */
#define ADDR_SET_BITMAP  0x51bf70u   /* eax = bitmap tag; push frame, push stage -> al = ok */
#define ADDR_TAG_INSTANCES 0x817144u /* tag instance array, 0x20 bytes each, data @+0x14 */

static i32 g_fs_on = 1, g_fs_slices = 8, g_fs_planar_color = 0, g_fs_hooked = 0, g_fs_logged = 0, g_fs_fail_logged = 0;
/* indoor fog screens (v0.38): a sky's "indoor fog screen" fog tag gives layers in the sky's atmospheric fog */
static i32 g_fs_indoor = 1; static float g_fs_indoor_strength = 1.0f;
typedef struct { float color[3]; u8 *screen; } FsIndoor;
static FsIndoor g_fs_in[16]; static i32 g_fs_in_n = 0; static u32 g_fs_in_key = 0; static i32 g_fs_in_logged = 0;
static float g_fs_intensity = 1.0f;
static void *g_fs_ps = 0, *g_fs_ps_dev = 0; static i32 g_fs_ps_failed = 0;

static const u32 g_fs_ps_code[] = {
    0xFFFF0200u, 0x05000051u, 0xA00F0007u, 0x3F800000u, 0x00000000u, 0x00000000u, 0x00000000u, 0x0200001Fu,
    0x80000000u, 0xB0030000u, 0x0200001Fu, 0x80000000u, 0xB0030001u, 0x0200001Fu, 0x80000000u, 0xB0030002u,
    0x0200001Fu, 0x80000000u, 0xB0030003u, 0x0200001Fu, 0x90000000u, 0xA00F0800u, 0x0200001Fu, 0x90000000u,
    0xA00F0801u, 0x0200001Fu, 0x90000000u, 0xA00F0802u, 0x0200001Fu, 0x90000000u, 0xA00F0803u, 0x0200001Fu,
    0x90000000u, 0xA00F0804u, 0x0200001Fu, 0x90000000u, 0xA00F0805u, 0x0200001Fu, 0x90000000u, 0xA00F0806u,
    0x0200001Fu, 0x90000000u, 0xA00F0807u, 0x03000042u, 0x800F0000u, 0xB0E40000u, 0xA0E40800u, 0x03000042u,
    0x800F0001u, 0xB0E40001u, 0xA0E40801u, 0x03000042u, 0x800F0002u, 0xB0E40002u, 0xA0E40802u, 0x03000042u,
    0x800F0003u, 0xB0E40003u, 0xA0E40803u, 0x03000042u, 0x800F0004u, 0xB0E40000u, 0xA0E40804u, 0x03000042u,
    0x800F0005u, 0xB0E40001u, 0xA0E40805u, 0x03000042u, 0x800F0006u, 0xB0E40002u, 0xA0E40806u, 0x03000042u,
    0x800F0007u, 0xB0E40003u, 0xA0E40807u, 0x03000008u, 0x80010008u, 0x80E40000u, 0xA0E40000u, 0x03000008u,
    0x80020008u, 0x80E40001u, 0xA0E40001u, 0x03000008u, 0x80040008u, 0x80E40002u, 0xA0E40002u, 0x03000008u,
    0x80080008u, 0x80E40003u, 0xA0E40003u, 0x03000008u, 0x80010009u, 0x80E40004u, 0xA0E40008u, 0x03000008u,
    0x80020009u, 0x80E40005u, 0xA0E40009u, 0x03000008u, 0x80040009u, 0x80E40006u, 0xA0E4000Au, 0x03000008u,
    0x80080009u, 0x80E40007u, 0xA0E4000Bu, 0x03000002u, 0x801F0008u, 0x80E40008u, 0x80E40009u, 0x03000002u,
    0x800F000Au, 0xA0000007u, 0x81E40008u, 0x03000005u, 0x8001000Au, 0x8000000Au, 0x8055000Au, 0x03000005u,
    0x8001000Au, 0x8000000Au, 0x80AA000Au, 0x03000005u, 0x8001000Au, 0x8000000Au, 0x80FF000Au, 0x03000002u,
    0x8001000Au, 0xA0000007u, 0x8100000Au, 0x03000005u, 0x8008000Bu, 0x8000000Au, 0xA0000005u, 0x02000001u,
    0x8007000Bu, 0xA0E40004u, 0x02000001u, 0x800F0800u, 0x80E4000Bu, 0x0000FFFFu,
};

typedef struct {
    i32 init; u32 screen;
    float u[4], v[4];
    float rotation, base_z; i32 anim_index;
    float wdir[2], wmag, wtdir[2], wtmag, wchange_time, wchange_period;
    float pos[3], fwd[3], up[3], right[3];
    float time; u32 last_ms, rng;
} FogScreen;
static FogScreen g_fsx;

/* x87 helpers: the DLL has no maths library */
static float fs_sin(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static float fs_cos(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
static float fs_atan2(float y, float x) { float r; __asm__("fpatan" : "=t"(r) : "0"(x), "u"(y) : "st(1)"); return r; }
static float fs_floor(float x) { i32 i = (i32)x; float f = (float)i; return f > x ? f - 1.0f : f; }
static float fs_log2(float x) { float r; __asm__("fyl2x" : "=t"(r) : "0"(x), "u"(1.0f) : "st(1)"); return r; }
static float fs_exp2(float a) {
    float n = fs_floor(a), f = a - n, r; i32 e = (i32)n; union { u32 u; float f; } s;
    __asm__("f2xm1" : "=t"(r) : "0"(f)); r += 1.0f;
    if (e < -126) return 0.0f; if (e > 127) e = 127;
    s.u = (u32)(e + 127) << 23; return r * s.f;
}
static float fs_pow(float x, float y) { if (x <= 0.0f) return 0.0f; if (y == 0.0f) return 1.0f; return fs_exp2(y * fs_log2(x)); }
static float fs_rand(void) { g_fsx.rng = g_fsx.rng * 1664525u + 1013904223u; return (float)(g_fsx.rng >> 8) * (1.0f / 16777216.0f); }
static float fs_clamp01(float x) { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
static float fs_dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void fs_cross(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static void fs_norm2(float *v) {
    float l = v[0] * v[0] + v[1] * v[1], s;
    if (l < 1e-12f) { v[0] = 1.0f; v[1] = 0.0f; return; }
    __asm__("fsqrt" : "=t"(s) : "0"(l)); v[0] /= s; v[1] /= s;
}

static i32 fs_set_bitmap(i32 tag, i32 stage, i32 frame) {
    u32 r = (u32)tag;
    __asm__ volatile("pushl %2\n\tpushl %1\n\tmovl $0x51bf70, %%ecx\n\tcall *%%ecx\n\taddl $8, %%esp"
                     : "+a"(r) : "r"(stage), "r"(frame) : "ecx", "edx", "memory", "cc");
    return (r & 0xFF) != 0;
}
static i32 fs_bitmap_count(i32 tag) {
    u8 *inst = *(u8 **)ADDR_TAG_INSTANCES, *data;
    if (tag == -1 || !inst) return 0;
    inst += (u32)(tag & 0xFFFF) * 0x20;
    if (IsBadReadPtr(inst, 0x20)) return 0;
    data = *(u8 **)(inst + 0x14);
    if (!data || IsBadReadPtr(data + 0x60, 8)) return 0;
    return *(i32 *)(data + 0x60);
}

typedef i32(WINAPI *pfnGetPtr)(void *, void **);
typedef i32(WINAPI *pfnSetPtr)(void *, void *);
typedef i32(WINAPI *pfnRS)(void *, u32, u32);
typedef i32(WINAPI *pfnGetRS)(void *, u32, u32 *);
typedef i32(WINAPI *pfnGetSS)(void *, u32, u32, u32 *);
typedef i32(WINAPI *pfnGetTex)(void *, u32, void **);
typedef i32(WINAPI *pfnConstF)(void *, u32, float *, u32);
typedef i32(WINAPI *pfnSetConstF)(void *, u32, const float *, u32);
typedef i32(WINAPI *pfnU32)(void *, u32);
typedef i32(WINAPI *pfnGetU32)(void *, u32 *);
typedef i32(WINAPI *pfnGetStream)(void *, u32, void **, u32 *, u32 *);
typedef i32(WINAPI *pfnSetStream)(void *, u32, void *, u32, u32);
typedef i32(WINAPI *pfnCreatePS)(void *, const u32 *, void **);

static const u32 g_fs_rs[] = { 7, 14, 23, 27, 19, 20, 171, 15, 22, 168, 28, 52, 206, 174 };
#define FS_RS_N ((i32)(sizeof g_fs_rs / sizeof g_fs_rs[0]))
static const u32 g_fs_ss[] = { 1, 2, 5, 6, 7 };

typedef struct { float x, y, z, rhw, t[8]; } FsVertex;

static u8 *fs_tag_data(i32 tag) {
    u8 *inst = *(u8 **)ADDR_TAG_INSTANCES;
    if (tag == -1 || !inst) return 0;
    inst += (u32)(tag & 0xFFFF) * 0x20;
    if (IsBadReadPtr(inst, 0x20)) return 0;
    return *(u8 **)(inst + 0x14);
}
/* the indoor fog screen of the sky whose atmospheric fog colour is the one being drawn */
static u8 *fs_indoor_screen(const u8 *fog) {
    u32 *h = (u32 *)ADDR_TAG_HEADER, key; i32 i;
    if (IsBadReadPtr(h, 16)) return 0;
    key = map_key();
    if (key != g_fs_in_key) {   /* new map: list the skies that have an indoor fog screen */
        u8 *arr = (u8 *)h[0]; u32 n = h[3], k;
        g_fs_in_key = key; g_fs_in_n = 0; g_fs_in_logged = 0;
        if ((u32)arr >= 0x40440000u && (u32)arr < 0x41B40000u && n <= 65535)
            for (k = 0; k < n && g_fs_in_n < 16; k++) {
                u8 *t = arr + k * 32, *sky = *(u8 **)(t + 0x14), *fd;
                if (*(u32 *)t != 0x736B7920u || !sky || IsBadReadPtr(sky, 0xB0)) continue;   /* 'sky ' */
                fd = fs_tag_data(*(i32 *)(sky + 0xA4));
                if (!fd || IsBadReadPtr(fd, 0x84 + 0x68)) continue;
                g_fs_in[g_fs_in_n].color[0] = *(float *)(sky + 0x78); g_fs_in[g_fs_in_n].color[1] = *(float *)(sky + 0x7C);
                g_fs_in[g_fs_in_n].color[2] = *(float *)(sky + 0x80); g_fs_in[g_fs_in_n].screen = fd + 0x84;
                g_fs_in_n++;
            }
        if (g_fs_in_n) { char line[120]; line[0] = 0; scat(line, "fog screen: "); scat_int(line, g_fs_in_n); scat(line, " sky indoor fog screen(s) on this map"); log_line(line); }
    }
    for (i = 0; i < g_fs_in_n; i++) {
        float d0 = *(float *)(fog + 4) - g_fs_in[i].color[0], d1 = *(float *)(fog + 8) - g_fs_in[i].color[1], d2 = *(float *)(fog + 0xC) - g_fs_in[i].color[2];
        if (d0 < 0) d0 = -d0; if (d1 < 0) d1 = -d1; if (d2 < 0) d2 = -d2;
        if (d0 < 0.004f && d1 < 0.004f && d2 < 0.004f) return g_fs_in[i].screen;
    }
    return 0;
}

void __cdecl fs_frame(void) {
    u8 *W = (u8 *)ADDR_WINPARAMS, *fog = W + 0x1E8, *scr; void *dev;
    float *pos = (float *)(W + 8), *fwd = (float *)(W + 0x14), *up = (float *)(W + 0x20);
    float right[3], m[16], eye, dist, z0, base, near_d, far_d, far_dens, near_dens, spacing, dt, time, rot_c, rot_s;
    float wind[3] = { 0, 0, 0 }, color[4], weights[4][4], weights_b[4][4], uvx[4][4], aspect;
    i32 lc, map, count, frames[4], frames_b[4], i, j, k, slices, indoor; u32 now, ms; u8 *gt;
    D3DVIEWPORT9 vp;

    if (!g_fs_on || !g_enabled || !g_fs_hooked) return;
    if (*(i16 *)(W + 2) != 0) return;                        /* first window only */
    indoor = *(u16 *)(fog + 0x1C) == 0;                        /* no planar fog: the sky's atmospheric fog */
    if (indoor) { if (!g_fs_indoor || *(float *)(fog + 0x10) <= 0.0f) { g_fsx.init = 0; return; } scr = fs_indoor_screen(fog); }
    else scr = *(u8 **)(fog + 0x48);
    if (!scr || (u32)scr < 0x40000000u || IsBadReadPtr(scr, 0x68)) { g_fsx.init = 0; return; }
    lc = *(i16 *)(scr + 2); map = *(i32 *)(scr + 0x44);
    near_d = *(float *)(scr + 4); far_d = *(float *)(scr + 8);
    near_dens = *(float *)(scr + 0xC); far_dens = *(float *)(scr + 0x10);
    if (lc < 1 || lc > 4 || map == -1 || far_d == 0.0f || far_dens == 0.0f || far_d <= near_d) { g_fsx.init = 0; return; }
    count = fs_bitmap_count(map);
    if (count <= 0) return;

    /* eye density: from start distance above the fog plane down to the plane's max depth */
    if (indoor) eye = fs_clamp01(g_fs_indoor_strength);       /* inside the indoor fog: full strength */
    else {
        dist = fs_dot(pos, (float *)(fog + 0x20)) - *(float *)(fog + 0x2C);
        z0 = *(float *)(scr + 0x14); base = -*(float *)(fog + 0x44);
        if (z0 == base) z0 = 0.0001f + base;
        eye = fs_clamp01((dist - z0) / (base - z0));
    }
    if (eye <= 0.0f) return;

    dev = *(void **)ADDR_DEVICE;
    if (!dev) return;
    if (!g_fs_ps || g_fs_ps_dev != dev) {
        if (g_fs_ps_failed) return;
        g_fs_ps = 0;
        if (((pfnCreatePS)VT(dev, 106))(dev, g_fs_ps_code, &g_fs_ps) < 0 || !g_fs_ps) {
            g_fs_ps_failed = 1; log_line("fog screen: could not create its pixel shader; fog screen layers off"); return; }
        g_fs_ps_dev = dev;
    }
    /* the environment's world -> clip matrix, still in vertex shader constants c0-c3 */
    if (((pfnConstF)VT(dev, 95))(dev, 0, m, 4) < 0) {
        if (!g_fs_fail_logged) { g_fs_fail_logged = 1; log_line("fog screen: could not read the camera transform; fog screen layers off"); }
        return;
    }
    if (((pfnGetViewport)VT(dev, 48))(dev, &vp) < 0 || !vp.Width || !vp.Height) return;
    aspect = (float)vp.Height / (float)vp.Width;
    fs_cross(fwd, up, right);

    /* time */
    now = GetTickCount(); ms = g_fsx.init ? now - g_fsx.last_ms : 0; g_fsx.last_ms = now;
    dt = ms > 250 ? 0.25f : (float)ms * 0.001f;
    gt = *(u8 **)0x68CD70u;
    if (gt && !IsBadReadPtr(gt, 4) && (!gt[1] || gt[2])) dt = 0.0f;  /* game not running / paused */

    if (!g_fsx.init || g_fsx.screen != (u32)scr) {
        u32 seed = g_fsx.rng ? g_fsx.rng : now | 1u;
        for (i = 0; i < (i32)sizeof g_fsx; i++) ((u8 *)&g_fsx)[i] = 0;
        g_fsx.rng = seed;
        for (i = 0; i < 4; i++) { g_fsx.u[i] = fs_rand(); g_fsx.v[i] = fs_rand(); }
        g_fsx.wdir[0] = 1.0f; g_fsx.wchange_period = 0.0f;
        for (i = 0; i < 3; i++) { g_fsx.pos[i] = pos[i]; g_fsx.fwd[i] = fwd[i]; g_fsx.up[i] = up[i]; g_fsx.right[i] = right[i]; }
        g_fsx.screen = (u32)scr; g_fsx.init = 1; g_fsx.last_ms = now;
        if (g_fs_logged < 8) {
            char line[200]; g_fs_logged++; line[0] = 0;
            scat(line, "fog screen: drawing "); scat_int(line, lc); scat(line, " layers (fog screen ");
            scat_hex(line, (u32)scr); scat(line, ", map frames "); scat_int(line, count); scat(line, ")");
            log_line(line);
        }
    }
    g_fsx.time += dt; time = g_fsx.time;

    /* wind: eases toward a target direction and speed that change every wind period */
    {   float vlo = *(float *)(scr + 0x50), vhi = *(float *)(scr + 0x54), plo = *(float *)(scr + 0x58), phi = *(float *)(scr + 0x5C);
        float acc = *(float *)(scr + 0x60), perpw = *(float *)(scr + 0x64);
        if (vhi > 0.0f) {
            float w = fs_pow(fs_clamp01(1.0f - acc), dt * 30.0f), a = 1.0f - w;
            g_fsx.wdir[0] = g_fsx.wdir[0] * w + g_fsx.wtdir[0] * a; g_fsx.wdir[1] = g_fsx.wdir[1] * w + g_fsx.wtdir[1] * a;
            fs_norm2(g_fsx.wdir);
            g_fsx.wmag += (g_fsx.wtmag - g_fsx.wmag) * a;
            if (time - g_fsx.wchange_time >= g_fsx.wchange_period) {
                float r = fs_pow(fs_rand(), 1.0f - perpw), sgn = fs_rand() > 0.5f ? -1.0f : 1.0f;
                g_fsx.wtdir[0] = g_fsx.wdir[0] * (1.0f - r) - g_fsx.wdir[1] * r * sgn;
                g_fsx.wtdir[1] = g_fsx.wdir[1] * (1.0f - r) + g_fsx.wdir[0] * r * sgn;
                fs_norm2(g_fsx.wtdir);
                g_fsx.wtmag = vlo + (vhi - vlo) * fs_rand();
                g_fsx.wchange_time = time; g_fsx.wchange_period = plo + (phi - plo) * fs_rand();
            }
            wind[0] = g_fsx.wdir[0] * g_fsx.wmag * dt; wind[1] = g_fsx.wdir[1] * g_fsx.wmag * dt;
        }
    }

    spacing = (far_d - near_d) / (float)lc;
    {   float d[3], moved, zoom = *(float *)(scr + 0x28), rotm = *(float *)(scr + 0x20);
        for (i = 0; i < 3; i++) d[i] = pos[i] - g_fsx.pos[i];
        moved = fs_dot(d, d);
        if (moved > 25.0f) {   /* teleport / cut: no motion this frame */
            for (i = 0; i < 3; i++) { g_fsx.pos[i] = pos[i]; g_fsx.fwd[i] = fwd[i]; g_fsx.up[i] = up[i]; g_fsx.right[i] = right[i]; d[i] = 0.0f; }
        }
        /* roll of the camera since last frame */
        g_fsx.rotation += fs_atan2(fs_dot(g_fsx.right, up), fs_dot(g_fsx.right, right)) * rotm;
        /* forward motion moves the layers past the camera */
        if (zoom != 0.0f) {
            float fwd_move = fs_dot(d, fwd) - fs_dot(wind, fwd);
            i32 off;
            g_fsx.base_z -= zoom * fwd_move / spacing;
            off = (i32)fs_floor(g_fsx.base_z);
            if (off > lc || off < -lc) { g_fsx.base_z = 0.0f; off = 0; }
            while (off > 0) {   /* moved back: the far layer comes round to the front */
                k = (g_fsx.anim_index + lc - 1) % lc; g_fsx.u[k] = fs_rand(); g_fsx.v[k] = fs_rand();
                g_fsx.anim_index = (g_fsx.anim_index + lc - 1) % lc; g_fsx.base_z -= 1.0f; off--;
            }
            while (off < 0) {   /* moved forward: the near layer goes to the back */
                k = g_fsx.anim_index; g_fsx.u[k] = fs_rand(); g_fsx.v[k] = fs_rand();
                g_fsx.anim_index = (g_fsx.anim_index + 1) % lc; g_fsx.base_z += 1.0f; off++;
            }
        }
    }
    rot_c = fs_cos(g_fsx.rotation); rot_s = fs_sin(g_fsx.rotation);

    /* bitmap frames: each frame holds three noise patterns (red, green, blue), so the animation is
       one long run of patterns (frame 0 red, green, blue, frame 1 red, ...) that every layer walks
       through from its own phase, cross-fading each pattern into the next. The phase belongs to the
       layer, not its depth slot, so nothing jumps when a layer moves to the next slot. */
    {   static const float phase[4] = { 0.0f, 0.7135f, 0.3422f, 0.5798f };
        float period = *(float *)(scr + 0x48), at[4]; i32 ch_a[4], ch_b[4];
        for (j = 0; j < 4; j++) {
            float t, fl; i32 key, kl;
            frames[j] = frames_b[j] = 0; ch_a[j] = 0; ch_b[j] = 1; at[j] = 0.0f;
            if (j >= lc) continue;
            kl = (g_fsx.anim_index + j) % lc;
            t = 3.0f * ((float)count * phase[kl] + (period != 0.0f ? time / period : 0.0f));
            fl = fs_floor(t); at[j] = fs_clamp01(t - fl);
            key = (i32)fl % (3 * count); if (key < 0) key += 3 * count;
            frames[j] = key / 3; ch_a[j] = key % 3;
            key = (key + 1) % (3 * count); frames_b[j] = key / 3; ch_b[j] = key % 3;
        }
        for (j = 0; j < 4; j++) {
            float z, s, dens, q, a, b, c, dd, cx, cy;
            for (i = 0; i < 4; i++) { weights[j][i] = 0.0f; weights_b[j][i] = 0.0f; uvx[j][i] = 0.0f; }
            if (j >= lc) continue;
            k = (g_fsx.anim_index + j) % lc;
            z = ((float)j + g_fsx.base_z) * spacing + near_d;
            q = fs_clamp01((z - near_d) / (far_d - near_d)) * 2.0f - 1.0f; if (q < 0.0f) q = -q;
            dens = 1.0f - q * q * q; dens = dens * dens * eye * far_dens;
            weights[j][ch_a[j]] = (1.0f - at[j]) * dens;
            weights_b[j][ch_b[j]] = at[j] * dens;
            s = *(float *)(scr + 0x34) / far_d * z;     /* map scale, larger for farther layers */
            a = 0.5f * s * rot_c; b = 0.5f * s * rot_s * aspect;
            c = -0.5f * s * rot_s; dd = 0.5f * s * rot_c * aspect;
            /* strafing: last frame's layer centre, carried by the wind, seen from this frame's camera */
            {   float w[4], cl[4], strafe = *(float *)(scr + 0x24);
                for (i = 0; i < 3; i++) w[i] = g_fsx.pos[i] + g_fsx.fwd[i] * z + wind[i];
                w[3] = 1.0f;
                for (i = 0; i < 4; i++) cl[i] = m[i * 4] * w[0] + m[i * 4 + 1] * w[1] + m[i * 4 + 2] * w[2] + m[i * 4 + 3];
                if (cl[3] > 0.001f && strafe != 0.0f) {
                    cx = cl[0] / cl[3]; cy = cl[1] / cl[3];
                    if (cx > -4.0f && cx < 4.0f && cy > -4.0f && cy < 4.0f) {
                        g_fsx.u[k] -= (a * cx + b * cy) * strafe; g_fsx.v[k] -= (c * cx + dd * cy) * strafe;
                    }
                }
                g_fsx.u[k] -= fs_floor(g_fsx.u[k]); g_fsx.v[k] -= fs_floor(g_fsx.v[k]);
            }
            uvx[j][0] = a; uvx[j][1] = b; uvx[j][2] = c; uvx[j][3] = dd;
            weights[j][3] = 0.0f;
        }
    }
    for (i = 0; i < 3; i++) { g_fsx.pos[i] = pos[i]; g_fsx.fwd[i] = fwd[i]; g_fsx.up[i] = up[i]; g_fsx.right[i] = right[i]; }

    /* colour: the screen layers colour, else the planar fog colour */
    {   u32 c = *(u32 *)(scr + 0x1C);
        if (c && !g_fs_planar_color) { color[0] = (float)((c >> 16) & 255) / 255.0f; color[1] = (float)((c >> 8) & 255) / 255.0f; color[2] = (float)(c & 255) / 255.0f; }
        else if (indoor) { color[0] = *(float *)(fog + 4); color[1] = *(float *)(fog + 8); color[2] = *(float *)(fog + 0xC); }
        else { color[0] = *(float *)(fog + 0x30); color[1] = *(float *)(fog + 0x34); color[2] = *(float *)(fog + 0x38); }
        color[3] = 1.0f;
    }

    /* ---- draw ---- */
    {   u32 rs[FS_RS_N], ss[8][5], fvf = 0, stream_off = 0, stream_stride = 0;
        void *tex[8], *ps = 0, *vs = 0, *decl = 0, *vb = 0; float psc[48];
        FsVertex v[4]; float m0 = fs_clamp01(near_dens / far_dens), prev = m0;
        slices = g_fs_slices < 1 ? 1 : g_fs_slices > 32 ? 32 : g_fs_slices;
        for (i = 0; i < FS_RS_N; i++) ((pfnGetRS)VT(dev, 58))(dev, g_fs_rs[i], &rs[i]);
        for (i = 0; i < 8; i++) { tex[i] = 0; ((pfnGetTex)VT(dev, 64))(dev, (u32)i, &tex[i]); for (j = 0; j < 5; j++) ((pfnGetSS)VT(dev, 68))(dev, (u32)i, g_fs_ss[j], &ss[i][j]); }
        ((pfnGetPtr)VT(dev, 108))(dev, &ps); ((pfnGetPtr)VT(dev, 93))(dev, &vs); ((pfnGetPtr)VT(dev, 88))(dev, &decl); ((pfnGetU32)VT(dev, 90))(dev, &fvf);
        ((pfnGetStream)VT(dev, 101))(dev, 0, &vb, &stream_off, &stream_stride);
        ((pfnConstF)VT(dev, 110))(dev, 0, psc, 12);

        for (j = 0; j < 8; j++) {
            i32 slot = (j & 3) < lc ? (j & 3) : 0, ok;
            ok = fs_set_bitmap(map, j, j < 4 ? frames[slot] : frames_b[slot]);
            if (!ok) ((pfnSetTexture)VT(dev, 65))(dev, (u32)j, 0);
            ((pfnSetSamplerState)VT(dev, 69))(dev, (u32)j, 1, 1); ((pfnSetSamplerState)VT(dev, 69))(dev, (u32)j, 2, 1);
            ((pfnSetSamplerState)VT(dev, 69))(dev, (u32)j, 5, 2); ((pfnSetSamplerState)VT(dev, 69))(dev, (u32)j, 6, 2);
            ((pfnSetSamplerState)VT(dev, 69))(dev, (u32)j, 7, 2);
        }
        ((pfnRS)VT(dev, 57))(dev, 7, 1);    ((pfnRS)VT(dev, 57))(dev, 14, 0);  ((pfnRS)VT(dev, 57))(dev, 23, 4);
        ((pfnRS)VT(dev, 57))(dev, 27, 1);   ((pfnRS)VT(dev, 57))(dev, 19, 5);  ((pfnRS)VT(dev, 57))(dev, 20, 6);
        ((pfnRS)VT(dev, 57))(dev, 171, 1);  ((pfnRS)VT(dev, 57))(dev, 15, 0);  ((pfnRS)VT(dev, 57))(dev, 22, 1);
        ((pfnRS)VT(dev, 57))(dev, 168, 7);  ((pfnRS)VT(dev, 57))(dev, 28, 0);  ((pfnRS)VT(dev, 57))(dev, 52, 0);
        ((pfnRS)VT(dev, 57))(dev, 206, 0);  ((pfnRS)VT(dev, 57))(dev, 174, 0);
        ((pfnSetPtr)VT(dev, 92))(dev, 0); ((pfnU32)VT(dev, 89))(dev, 0x404); ((pfnSetPtr)VT(dev, 107))(dev, g_fs_ps);
        ((pfnSetConstF)VT(dev, 109))(dev, 0, &weights[0][0], 4);
        ((pfnSetConstF)VT(dev, 109))(dev, 8, &weights_b[0][0], 4);
        ((pfnSetConstF)VT(dev, 109))(dev, 4, color, 1);

        for (i = 0; i < 4; i++) {   /* corners in normalised screen space and the layers' texture coordinates */
            float sx = (i == 1 || i == 2) ? 1.0f : -1.0f, sy = (i >= 2) ? -1.0f : 1.0f;
            v[i].x = (float)vp.X + (sx > 0 ? (float)vp.Width : 0.0f) - 0.5f;
            v[i].y = (float)vp.Y + (sy < 0 ? (float)vp.Height : 0.0f) - 0.5f;
            for (j = 0; j < 4; j++) {
                i32 kk = j < lc ? (g_fsx.anim_index + j) % lc : 0;
                v[i].t[j * 2] = uvx[j][0] * sx + uvx[j][1] * sy + g_fsx.u[kk];
                v[i].t[j * 2 + 1] = uvx[j][2] * sx + uvx[j][3] * sy + g_fsx.v[kk];
            }
        }
        /* slice 0: everything, at the near-density strength; then slices out to the far distance */
        for (k = 0; k <= slices; k++) {
            float strength, zc, cl[4], w[3]; float sc[4] = { 0, 0, 0, 0 };
            if (k == 0) { strength = m0; zc = 0.0f; }
            else {
                float mk = m0 + (1.0f - m0) * (float)k / (float)slices;
                strength = prev < 0.9999f ? 1.0f - (1.0f - mk) / (1.0f - prev) : 0.0f; prev = mk;
                zc = near_d + (far_d - near_d) * (float)k / (float)slices;
            }
            sc[0] = fs_clamp01(strength * g_fs_intensity);
            if (sc[0] <= 0.0f) continue;
            if (k == 0) { ((pfnRS)VT(dev, 57))(dev, 7, 0); for (i = 0; i < 4; i++) { v[i].z = 0.0f; v[i].rhw = 1.0f; } }
            else {
                ((pfnRS)VT(dev, 57))(dev, 7, 1);
                for (i = 0; i < 3; i++) w[i] = pos[i] + fwd[i] * zc;
                for (i = 0; i < 4; i++) cl[i] = m[i * 4] * w[0] + m[i * 4 + 1] * w[1] + m[i * 4 + 2] * w[2] + m[i * 4 + 3];
                if (cl[3] <= 0.0001f) continue;
                for (i = 0; i < 4; i++) { v[i].z = fs_clamp01(cl[2] / cl[3]); v[i].rhw = 1.0f / cl[3]; }
            }
            ((pfnSetConstF)VT(dev, 109))(dev, 5, sc, 1);
            ((pfnDrawPrimitiveUP)VT(dev, 83))(dev, 6 /*TRIANGLEFAN*/, 2, v, sizeof(FsVertex));
        }

        /* put everything back */
        ((pfnSetConstF)VT(dev, 109))(dev, 0, psc, 12);
        ((pfnSetPtr)VT(dev, 107))(dev, ps); ((pfnSetPtr)VT(dev, 92))(dev, vs);
        if (decl) ((pfnSetPtr)VT(dev, 87))(dev, decl); else ((pfnU32)VT(dev, 89))(dev, fvf);
        ((pfnSetStream)VT(dev, 100))(dev, 0, vb, stream_off, stream_stride);
        for (i = 0; i < 8; i++) { ((pfnSetTexture)VT(dev, 65))(dev, (u32)i, tex[i]); for (j = 0; j < 5; j++) ((pfnSetSamplerState)VT(dev, 69))(dev, (u32)i, g_fs_ss[j], ss[i][j]); }
        for (i = 0; i < FS_RS_N; i++) ((pfnRS)VT(dev, 57))(dev, g_fs_rs[i], rs[i]);
        for (i = 0; i < 8; i++) if (tex[i]) ((pfnRelease)VT(tex[i], 2))(tex[i]);
        if (ps) ((pfnRelease)VT(ps, 2))(ps); if (vs) ((pfnRelease)VT(vs, 2))(vs);
        if (decl) ((pfnRelease)VT(decl, 2))(decl); if (vb) ((pfnRelease)VT(vb, 2))(vb);
    }
}

/* ======================================================================
 *  God rays follow the sun (v0.39). SPV3's volumetric lighting post-process
 *  ("Crepuscular" technique) aims its rays at a fixed point on the screen
 *  (start_pos), so they point the same way whichever way you look. Each frame
 *  this works out where the sky's sun is on screen and gives the shader that
 *  point; the rays fade out as the sun leaves the view.
 *  Sun = the sky light with a lens flare: its marker on the sky model (where
 *  Halo draws the sun's lens flare), else the light's direction.
 * ====================================================================== */
#define GR_GROUP_SHPG 0x73687067u
#define GR_GROUP_SKY  0x736b7920u
typedef void *(WINAPI *pfnFxParamByName)(void *, void *, const char *);
typedef i32(WINAPI *pfnFxSetValue)(void *, void *, const void *, u32);
typedef i32(WINAPI *pfnFxGetValue)(void *, void *, void *, u32);
typedef struct { u8 *data; void *fx, *h_pos, *h_shafts, *h_shadows; float shafts, shadows; i32 ok; } GrFx;
static GrFx g_gr[16]; static i32 g_gr_n = 0; static u32 g_gr_key = 0;
static i32 g_gr_on = 1, g_gr_cutscene_too = 0, g_gr_have_sun = 0, g_gr_logged = 0, g_gr_conj = 0;
static float g_gr_sun[3], g_gr_fade_from = 0.15f, g_gr_fade_to = 0.5f;

static i32 gr_contains(const char *s, const char *w) {
    i32 i, j;
    for (i = 0; s[i] && i < 256; i++) { for (j = 0; w[j] && lower(s[i + j]) == w[j]; j++) ; if (!w[j]) return 1; }
    return 0;
}
static u32 gr_group(u32 tag_id) {
    u32 *h = (u32 *)ADDR_TAG_HEADER; u8 *arr = (u8 *)h[0]; u32 i = tag_id & 0xFFFF;
    if (tag_id == 0xFFFFFFFFu || !rd_ok_ptr(arr) || i >= h[3]) return 0;
    return *(u32 *)(arr + i * 32);
}
static float gr_sqrt(float x) { float r; if (x <= 0.0f) return 0.0f; __asm__("fsqrt" : "=t"(r) : "0"(x)); return r; }
static float gr_sin(float x) { float r; __asm__("fsin" : "=t"(r) : "0"(x)); return r; }
static float gr_cos(float x) { float r; __asm__("fcos" : "=t"(r) : "0"(x)); return r; }
/* the marker's direction from the sky model's centre, in world space */
static i32 gr_marker_dir(u32 model_id, const char *marker, float *out) {
    u8 *mod = rd_tag_data(model_id), *regs, *nodes; i32 r, p, k, nr, nn;
    if (!mod || gr_group(model_id) != 0x6d6f6432u) return 0;   /* 'mod2' gbxmodel */
    nr = *(i32 *)(mod + 0xC4); regs = *(u8 **)(mod + 0xC8);
    nn = *(i32 *)(mod + 0xB8); nodes = *(u8 **)(mod + 0xBC);
    if (nr <= 0 || nr > 64 || !rd_ok_ptr(regs) || nn <= 0 || nn > 64 || !rd_ok_ptr(nodes)) return 0;
    for (r = 0; r < nr; r++) {
        u8 *reg = regs + r * 0x4C; i32 np = *(i32 *)(reg + 0x40); u8 *perms = *(u8 **)(reg + 0x44);
        if (np <= 0 || np > 64 || !rd_ok_ptr(perms)) continue;
        for (p = 0; p < np; p++) {
            u8 *perm = perms + p * 0x58; i32 nm = *(i32 *)(perm + 0x4C); u8 *mks = *(u8 **)(perm + 0x50);
            if (nm <= 0 || nm > 256 || !rd_ok_ptr(mks)) continue;
            for (k = 0; k < nm; k++) {
                u8 *mk = mks + k * 0x50; const char *nmk = (const char *)mk; i32 j, ni; float *loc, *M, *T, d[3], w[3], q[4];
                for (j = 0; j < 31 && marker[j] && lower(nmk[j]) == lower(marker[j]); j++) ;
                if (marker[j] || nmk[j]) continue;
                ni = *(i16 *)(mk + 0x20); if (ni < 0 || ni >= nn) ni = 0;
                loc = (float *)(mk + 0x34);
                M = (float *)(nodes + ni * 0x9C + 0x6C); T = (float *)(nodes + ni * 0x9C + 0x90);
                {   /* node default pose; Halo stores the inverse rotation (ini other_sky_rotation flips this) */
                    float *t = (float *)(nodes + ni * 0x9C + 0x28), x, y, z, s;
                    for (j = 0; j < 4; j++) q[j] = ((float *)(nodes + ni * 0x9C + 0x34))[j];
                    if (!g_gr_conj) { q[0] = -q[0]; q[1] = -q[1]; q[2] = -q[2]; }
                    x = q[0]; y = q[1]; z = q[2]; s = q[3];
                    w[0] = (1 - 2 * (y * y + z * z)) * loc[0] + 2 * (x * y - s * z) * loc[1] + 2 * (x * z + s * y) * loc[2] + t[0];
                    w[1] = 2 * (x * y + s * z) * loc[0] + (1 - 2 * (x * x + z * z)) * loc[1] + 2 * (y * z - s * x) * loc[2] + t[1];
                    w[2] = 2 * (x * z - s * y) * loc[0] + 2 * (y * z + s * x) * loc[1] + (1 - 2 * (x * x + y * y)) * loc[2] + t[2];
                }
                if (M[0] != 0.0f || M[4] != 0.0f || M[8] != 0.0f) {   /* Tool's inverse bind pose: covers parent nodes too */
                    float wm[3]; char line[200];
                    for (j = 0; j < 3; j++) d[j] = loc[j] - T[j];
                    for (j = 0; j < 3; j++) wm[j] = M[j * 3] * d[0] + M[j * 3 + 1] * d[1] + M[j * 3 + 2] * d[2];
                    if (*(i16 *)(nodes + ni * 0x9C + 0x24) >= 0 && !g_gr_conj) for (j = 0; j < 3; j++) w[j] = wm[j];   /* child node */
                    else if (g_gr_logged < 4) {
                        line[0] = 0; scat(line, "god rays: check, sun marker from bind pose ");
                        scat_int(line, (i32)wm[0]); scat(line, " "); scat_int(line, (i32)wm[1]); scat(line, " "); scat_int(line, (i32)wm[2]);
                        scat(line, ", from default pose "); scat_int(line, (i32)w[0]); scat(line, " "); scat_int(line, (i32)w[1]); scat(line, " "); scat_int(line, (i32)w[2]);
                        log_line(line);
                    }
                }
                for (j = 0; j < 3; j++) out[j] = w[j];
                return 1;
            }
        }
    }
    return 0;
}
static void gr_map_setup(void) {
    u32 *h = (u32 *)ADDR_TAG_HEADER; u8 *arr = (u8 *)h[0], *scen; u32 i, n = h[3]; i32 s, l, found = 0; char line[300];
    g_gr_n = 0; g_gr_have_sun = 0;
    if (!rd_ok_ptr(arr) || n > 65535) return;
    for (i = 0; i < n && g_gr_n < 16; i++) {   /* the volumetric lighting shaders */
        u8 *t = arr + i * 32; const char *p = *(const char **)(t + 0x10); u8 *d;
        if (*(u32 *)t != GR_GROUP_SHPG || !rd_ok_ptr(p) || !gr_contains(p, "volumetric_lighting")) continue;
        if (!g_gr_cutscene_too && !gr_contains(p, "_gameplay")) continue;
        d = rd_tag_data(*(u32 *)(t + 0xC)); if (!d) continue;
        g_gr[g_gr_n].data = d; g_gr[g_gr_n].fx = 0; g_gr[g_gr_n].ok = 0; g_gr_n++;
        line[0] = 0; scat(line, "god rays: will aim "); scat(line, p); log_line(line);
    }
    if (!g_gr_n) return;
    scen = rd_tag_data(h[1]);
    if (!scen) return;
    {   i32 ns = *(i32 *)(scen + 0x30); u8 *skies = *(u8 **)(scen + 0x34);
        if (ns <= 0 || ns > 32 || !rd_ok_ptr(skies)) { log_line("god rays: the scenario has no sky; rays left as they are"); return; }
        for (s = 0; s < ns && !found; s++) {
            u32 sky_id = *(u32 *)(skies + s * 16 + 0xC); u8 *sky = rd_tag_data(sky_id), *lights; i32 nl;
            if (!sky || gr_group(sky_id) != GR_GROUP_SKY) continue;
            nl = *(i32 *)(sky + 0xC4); lights = *(u8 **)(sky + 0xC8);
            if (nl <= 0 || nl > 16 || !rd_ok_ptr(lights)) continue;
            for (l = 0; l < nl && !found; l++) {
                u8 *lt = lights + l * 116; float d[3], len;
                if (*(u32 *)(lt + 0xC) == 0xFFFFFFFFu) continue;    /* no lens flare: not the sun */
                if (lt[0x10] && gr_marker_dir(*(u32 *)(sky + 0xC), (const char *)(lt + 0x10), d)) {
                    line[0] = 0; scat(line, "god rays: sun = marker \""); scat(line, (const char *)(lt + 0x10)); scat(line, "\" of ");
                } else {
                    float yaw = *(float *)(lt + 0x68), pitch = *(float *)(lt + 0x6C);
                    d[0] = gr_cos(yaw) * gr_cos(pitch); d[1] = gr_sin(yaw) * gr_cos(pitch); d[2] = gr_sin(pitch);
                    line[0] = 0; scat(line, "god rays: sun = light direction of ");
                }
                len = gr_sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]); if (len < 1e-6f) continue;
                g_gr_sun[0] = d[0] / len; g_gr_sun[1] = d[1] / len; g_gr_sun[2] = d[2] / len;
                scat(line, rd_tag_path(sky_id)); scat(line, " (direction x1000: ");
                scat_int(line, (i32)(g_gr_sun[0] * 1000)); scat(line, " "); scat_int(line, (i32)(g_gr_sun[1] * 1000)); scat(line, " "); scat_int(line, (i32)(g_gr_sun[2] * 1000)); scat(line, ")");
                log_line(line); found = 1; g_gr_have_sun = 1;
            }
        }
    }
    if (!found) log_line("god rays: no sky light with a lens flare; rays left as they are");
}
void __cdecl gr_frame(void) {
    u8 *W = (u8 *)ADDR_WINPARAMS; void *dev; float m[16], cl[4], *fwd = (float *)(W + 0x14), vis, c, uv[2], sp[2], v; i32 i; u32 key;
    if (!g_gr_on || !g_enabled) return;
    if (*(i16 *)(W + 2) != 0) return;
    key = map_key();
    if (key != g_gr_key) { g_gr_key = key; gr_map_setup(); }
    if (!g_gr_n || !g_gr_have_sun) return;
    dev = *(void **)ADDR_DEVICE; if (!dev) return;
    if (((pfnConstF)VT(dev, 95))(dev, 0, m, 4) < 0) return;
    for (i = 0; i < 4; i++) cl[i] = m[i * 4] * g_gr_sun[0] + m[i * 4 + 1] * g_gr_sun[1] + m[i * 4 + 2] * g_gr_sun[2];
    c = fs_dot(fwd, g_gr_sun);
    vis = (c - g_gr_fade_from) / (g_gr_fade_to - g_gr_fade_from); if (vis < 0) vis = 0; if (vis > 1) vis = 1;
    vis = vis * vis * (3 - 2 * vis);
    if (cl[3] > 1e-4f) { uv[0] = cl[0] / cl[3] * 0.5f + 0.5f; uv[1] = 0.5f - cl[1] / cl[3] * 0.5f; }
    else { uv[0] = 0.5f; uv[1] = -1.0f; vis = 0; }
    for (i = 0; i < 2; i++) { if (uv[i] < -1.5f) uv[i] = -1.5f; if (uv[i] > 2.5f) uv[i] = 2.5f; }
    sp[0] = 1.0f - uv[0]; sp[1] = uv[1];   /* the shader aims at (1 - start_pos.x, start_pos.y) */
    for (i = 0; i < g_gr_n; i++) {
        GrFx *g = &g_gr[i]; void *fx = *(void **)(g->data + 0x88);   /* runtime.dx_effect (ID3DXEffect) */
        if (!fx || IsBadReadPtr(fx, 4) || IsBadReadPtr(*(void **)fx, 22 * 4)) { g->fx = 0; continue; }
        if (fx != g->fx) {
            g->fx = fx; g->ok = 0;
            g->h_pos = ((pfnFxParamByName)VT(fx, 9))(fx, 0, "start_pos");
            g->h_shafts = ((pfnFxParamByName)VT(fx, 9))(fx, 0, "sun_shafts");
            g->h_shadows = ((pfnFxParamByName)VT(fx, 9))(fx, 0, "fog_shadows");
            if (!g->h_pos || !g->h_shafts) { if (g_gr_logged < 4) { g_gr_logged++; log_line("god rays: shader has no start_pos / sun_shafts; left as it is"); } continue; }
            if (((pfnFxGetValue)VT(fx, 21))(fx, g->h_shafts, &g->shafts, 4) < 0) continue;
            g->shadows = 0; if (g->h_shadows) ((pfnFxGetValue)VT(fx, 21))(fx, g->h_shadows, &g->shadows, 4);
            g->ok = 1;
            if (g_gr_logged < 4) { g_gr_logged++; log_line("god rays: aiming the volumetric lighting at the sun"); }
        }
        if (!g->ok) continue;
        ((pfnFxSetValue)VT(fx, 20))(fx, g->h_pos, sp, 8);
        v = g->shafts * vis; ((pfnFxSetValue)VT(fx, 20))(fx, g->h_shafts, &v, 4);
        if (g->h_shadows) { v = g->shadows * vis; ((pfnFxSetValue)VT(fx, 20))(fx, g->h_shadows, &v, 4); }
    }
}

__attribute__((naked)) static void fs_stub(void) {
    __asm__ volatile(
        "pushal\n\t"
        "pushfl\n\t"
        "cld\n\t"
        "call _gr_frame\n\t"
        "call _fs_frame\n\t"
        "popfl\n\t"
        "popal\n\t"
        "movl 0x68cd24, %eax\n\t"     /* the instruction we replaced */
        "ret\n\t");
}
static void fog_screen_setup(void) {
    static const u8 orig[5] = { 0xA1, 0x24, 0xCD, 0x68, 0x00 };
    u8 b[5];
    g_fs_on = GetPrivateProfileIntA("fog_screen", "enabled", 1, g_ini);
    g_fs_slices = GetPrivateProfileIntA("fog_screen", "depth_slices", 8, g_ini);
    g_fs_intensity = (float)GetPrivateProfileIntA("fog_screen", "intensity_percent", 100, g_ini) / 100.0f;
    g_fs_planar_color = GetPrivateProfileIntA("fog_screen", "use_planar_fog_colour", 0, g_ini);
    g_fs_indoor = GetPrivateProfileIntA("fog_screen", "indoor_fog_screens", 1, g_ini);
    g_fs_indoor_strength = (float)GetPrivateProfileIntA("fog_screen", "indoor_strength_percent", 100, g_ini) / 100.0f;
    g_gr_on = GetPrivateProfileIntA("god_rays", "follow_sun", 1, g_ini);
    g_gr_cutscene_too = GetPrivateProfileIntA("god_rays", "cutscene_shaders_too", 0, g_ini);
    g_gr_conj = GetPrivateProfileIntA("god_rays", "other_sky_rotation", 0, g_ini);
    g_gr_fade_from = ini_float("god_rays", "fade_out_angle_cos", 0.15f);
    g_gr_fade_to = ini_float("god_rays", "full_strength_angle_cos", 0.5f); if (g_gr_fade_to <= g_gr_fade_from + 0.01f) g_gr_fade_to = g_gr_fade_from + 0.01f;
    if (!g_fs_on) log_line("fog screen: off in the ini");
    if (!g_fs_on && !g_gr_on) return;
    if (!match(ADDR_FS_HOOK, orig, sizeof orig)) { log_line("fog screen / god rays: render code differs at 0x50fd2a (another mod?); both off"); g_gr_on = 0; return; }
    b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)fs_stub - (ADDR_FS_HOOK + 5));
    if (write_bytes(ADDR_FS_HOOK, b, 5)) {
        g_fs_hooked = 1;
        if (g_fs_on) log_line("fog screen: drawing fog screen layers (Xbox feature) after the environment fog");
        if (g_gr_on) log_line("god rays: will follow the sun");
    }
    else { log_line("fog screen: could not patch the render code; fog screen layers off"); g_gr_on = 0; }
}

/* ======================================================================
 *  Controller button pictures in HUD prompts (v0.36)
 *  The Xbox version draws a button picture in prompts like "Hold [X] to pick up". Halo PC writes
 *  the name of the bound input there instead ("Button 3"). While a controller is in use, the
 *  prompt now draws the bound button's picture from hud_globals' button icons, the same way Halo
 *  draws the weapon icon inside the same message. Keyboard and mouse keep Halo's text.
 *  Hook: 0x4b1e36, in Halo's HUD message drawing, where an action slot is turned into text.
 * ====================================================================== */
#define GLY_HUDG        0x6b44a4u   /* hud_globals tag data */
#define GLY_STICK_FLAG  0x6ad4c8u   /* last look input came from a stick (kept by the aim assist fix) */
#define GLY_PAD_BUTTONS 0x6ab426u   /* u16 action per [pad * 32 + button] */
#define GLY_PAD_AXES    0x6ab536u   /* u16 action x2 (direction 1, direction 2) per [pad * 32 + axis] */
static i32 g_gly_on = 1, g_gly_always = 0, g_gly_logs = 0, g_gly_miss_logs = 0;
static float g_gly_scale = 0.25f;
static i32 g_gly_btn[32];
static i32 g_gly_axis_dir1 = 6, g_gly_axis_dir2 = 7;   /* shared trigger axis (Z): LT / RT */
typedef struct { u32 packet; u16 buttons; u8 lt, rt; i16 lx, ly, rx, ry; } GlyXState;
typedef u32(WINAPI *gly_xin_t)(u32, GlyXState *);
static gly_xin_t g_gly_xin; static u32 g_gly_packet[4], g_gly_pad_tick = 0, g_gly_key_tick = 0;
i32 g_gly_action = 0; u32 g_gly_found = 0;
u32 g_gly_fn_draw = 0x4affa0u;

/* Halo's sprite helpers, called with their own register conventions */
__attribute__((naked)) static void gly_get_sprite(u32 tag, u32 seq, i32 frame, u8 **bm, u8 **spr) {
    __asm__ volatile(
        "movl 12(%esp), %eax\n\t"      /* frame */
        "pushl 20(%esp)\n\t"           /* sprite out */
        "pushl 20(%esp)\n\t"           /* bitmap data out */
        "pushl 16(%esp)\n\t"           /* sequence */
        "pushl 16(%esp)\n\t"           /* bitmap tag */
        "movl $0x4aecc0, %ecx\n\t"
        "call *%ecx\n\t"
        "addl $16, %esp\n\t"
        "ret\n\t");
}
__attribute__((naked)) static u32 gly_ensure_loaded(u8 *bm) {
    __asm__ volatile(
        "movl 4(%esp), %eax\n\t"
        "pushl $1\n\t"
        "pushl $0\n\t"
        "movl $0x444eb0, %ecx\n\t"
        "call *%ecx\n\t"
        "addl $8, %esp\n\t"
        "ret\n\t");
}
__attribute__((naked)) static void gly_draw_sprite(u8 *spr, u8 *bm, i16 *pos, u32 scale_bits, u32 color) {
    __asm__ volatile(
        "movl 4(%esp), %eax\n\t"
        "movl 8(%esp), %edx\n\t"
        "pushl 20(%esp)\n\t"           /* colour */
        "pushl $0\n\t"
        "pushl 24(%esp)\n\t"           /* scale */
        "pushl 24(%esp)\n\t"           /* position */
        "pushl $2\n\t"
        "xorl %ecx, %ecx\n\t"
        "call *_g_gly_fn_draw\n\t"
        "addl $20, %esp\n\t"
        "ret\n\t");
}

static i32 gly_pad_mode(void) {
    static u32 last_poll = 0, last_scan = 0; static u8 absent[4];
    GlyXState st; i32 i, vk; u32 now = GetTickCount();
    if (g_gly_always) return 1;
    if (now - last_poll < 50) goto decide;   /* a prompt is drawn every frame; look at the inputs 20 times a second */
    last_poll = now;
    if (now - last_scan > 2000) { last_scan = now; for (i = 0; i < 4; i++) absent[i] = 0; }   /* empty slots are slow to ask */
    if (g_gly_xin) for (i = 0; i < 4; i++) if (!absent[i]) {
        if (g_gly_xin(i, &st) != 0) { absent[i] = 1; continue; }
        if (st.packet != g_gly_packet[i]) { if (g_gly_packet[i]) g_gly_pad_tick = now; g_gly_packet[i] = st.packet; }
    }
    for (vk = 1; vk < 0xFF; vk++) {
        if (vk == 0x10 || vk == 0x11 || vk == 0x12 || (vk >= 0xC3 && vk <= 0xDA)) continue;   /* skip Windows' gamepad keys */
        if (GetAsyncKeyState(vk) & 0x8000) { g_gly_key_tick = now; break; }
    }
    {   /* the aim assist fix keeps this flag: stick look sets it, mouse look clears it */
        static u8 was = 0; u8 f = *(u8 *)GLY_STICK_FLAG;
        if (f && !was) g_gly_pad_tick = now;
        if (!f && was) g_gly_key_tick = now;
        if (f && g_gly_pad_tick == 0) g_gly_pad_tick = now;
        was = f;
    }
decide:
    return g_gly_pad_tick && (i32)(g_gly_pad_tick - g_gly_key_tick) >= 0;
}
static i32 gly_map(i32 type, i32 n, i32 dir) {
    if (type == 0) return (n >= 0 && n < 32) ? g_gly_btn[n] : -1;
    if (type == 1 && n == 2) return dir == 1 ? g_gly_axis_dir1 : g_gly_axis_dir2;
    return -1;
}
static u8 *gly_element(i32 idx) {
    u8 *hg = *(u8 **)GLY_HUDG, *el;
    if (!hg || idx < 0 || idx >= *(i32 *)(hg + 0xC4) || !*(u8 **)(hg + 0xC8)) return 0;
    el = *(u8 **)(hg + 0xC8) + 16 * idx;
    if ((el[0xD] & 1) || *(i16 *)el < 0) return 0;   /* "use text" flag, or no picture */
    return el;
}
static i32 gly_icon_for_action(i32 action, u8 *rec, i32 *how) {
    i32 p, b, idx;
    if (rec && *(u16 *)rec == 3) {
        idx = gly_map(*(i16 *)(rec + 4), *(i16 *)(rec + 6), *(i32 *)(rec + 8));
        if (idx >= 0) { *how = 0; return idx; }
    }
    for (p = 0; p < 4; p++) for (b = 0; b < 32; b++)
        if (*(u16 *)(GLY_PAD_BUTTONS + 2 * (p * 32 + b)) == (u16)action && (idx = gly_map(0, b, 0)) >= 0) { *how = 1 + b; return idx; }
    for (p = 0; p < 4; p++) for (b = 0; b < 32; b++) {
        u16 *e = (u16 *)(GLY_PAD_AXES + 4 * (p * 32 + b));
        if (e[0] == (u16)action && (idx = gly_map(1, b, 1)) >= 0) { *how = 100 + b; return idx; }
        if (e[1] == (u16)action && (idx = gly_map(1, b, 2)) >= 0) { *how = 200 + b; return idx; }
    }
    return -1;
}

/* returns 1 when the picture was drawn (Halo's text for this slot is skipped) */
i32 __cdecl gly_try_draw(i32 action, u32 found, u8 *rec, i16 *cur, u32 color) {
    u8 *hg, *el, *bm = 0, *spr = 0; i32 idx, how = -1, frame = 0, x, y, wo; u32 tag; i16 pos[2]; float s, gs, nx;
    if (!g_gly_on || !gly_pad_mode()) return 0;
    idx = gly_icon_for_action(action, found ? rec : 0, &how);
    el = gly_element(idx);
    if (!el) {
        if (g_gly_miss_logs < 4) {
            char line[160]; line[0] = 0; g_gly_miss_logs++;
            scat(line, "hud prompts: no button picture for action "); scat_int(line, action);
            scat(line, idx < 0 ? " (not bound to a controller button or trigger)" : " (hud_globals has no picture for it)");
            log_line(line);
        }
        return 0;
    }
    hg = *(u8 **)GLY_HUDG; tag = *(u32 *)(hg + 0xB0);
    if (tag == 0xFFFFFFFFu) return 0;
    if ((signed char)el[0xC] > 0 && *(u8 **)0x68cd70) frame = *(i32 *)(*(u8 **)0x68cd70 + 0xC) / (signed char)el[0xC];
    gly_get_sprite(tag, *(u16 *)el, frame, &bm, &spr);
    if (!bm || !gly_ensure_loaded(bm)) {
        if (g_gly_miss_logs < 4) { g_gly_miss_logs++; log_line("hud prompts: the HUD icon bitmap has no picture at that sequence; showing Halo's text"); }
        return 0;
    }
    s = (*(u8 **)0x815918 && *(i16 *)(*(u8 **)0x815918 + 0xC) > 1) ? 0.75f : 1.0f;
    gs = s * g_gly_scale;
    x = (i32)(s * (float)*(i16 *)(el + 4) + (float)cur[1]);
    y = (i32)((float)cur[2] - s * (float)*(i16 *)(el + 6));
    pos[0] = (i16)x; pos[1] = (i16)y;
    gly_draw_sprite(spr, bm, pos, *(u32 *)&gs, (el[0xD] & 2) ? *(u32 *)(el + 8) : color);
    wo = *(i16 *)(el + 2);
    if (el[0xD] & 4) nx = s * (float)wo + (float)x;
    else if (spr) nx = (((float *)spr)[1] - ((float *)spr)[0]) * (float)*(i16 *)(bm + 4) * gs + s * (float)wo + (float)x;
    else nx = (float)*(i16 *)(bm + 4) * gs + s * (float)wo + (float)x;
    cur[1] = (i16)(i32)nx;
    if (g_gly_logs < 6) {
        char line[200]; line[0] = 0; g_gly_logs++;
        scat(line, "hud prompts: drew button picture "); scat_int(line, idx);
        scat(line, " for action "); scat_int(line, action);
        if (how == 0) { scat(line, " (Halo's binding: pad control type "); scat_int(line, *(i16 *)(rec + 4)); scat(line, " number "); scat_int(line, *(i16 *)(rec + 6)); scat(line, " dir "); scat_int(line, *(i32 *)(rec + 8)); scat(line, ")"); }
        else { scat(line, " (found on the controller, code "); scat_int(line, how); scat(line, ")"); }
        scat(line, ", sequence "); scat_int(line, *(u16 *)el);
        log_line(line);
    }
    return 1;
}

/* replaces 0x4b1e36..0x4b1e5b: look up the binding, then picture or Halo's text */
__attribute__((naked)) static void gly_stub(void) {
    __asm__ volatile(
        "movswl %ax, %eax\n\t"
        "movl %eax, _g_gly_action\n\t"
        "leal 0x74(%esp), %ecx\n\t"
        "pushl %ecx\n\t"
        "movl $0x48e990, %ecx\n\t"
        "call *%ecx\n\t"                 /* binding for the action -> [esp+0x74] */
        "addl $4, %esp\n\t"
        "movzbl %al, %eax\n\t"
        "movl %eax, _g_gly_found\n\t"
        "pushl 0x34(%esp)\n\t"           /* text colour */
        "leal 0x18(%esp), %ecx\n\t"      /* text cursor ([esp+0x14]) */
        "pushl %ecx\n\t"
        "leal 0x7c(%esp), %ecx\n\t"      /* binding ([esp+0x74]) */
        "pushl %ecx\n\t"
        "pushl _g_gly_found\n\t"
        "pushl _g_gly_action\n\t"
        "call _gly_try_draw\n\t"
        "addl $20, %esp\n\t"
        "testl %eax, %eax\n\t"
        "jz 1f\n\t"
        "pushl $0x4b205e\n\t"            /* picture drawn: next message element */
        "ret\n\t"
        "1:\n\t"
        "cmpl $0, _g_gly_found\n\t"
        "jne 2f\n\t"
        "pushl $0x4b1fa1\n\t"            /* unbound: Halo's "???" */
        "ret\n\t"
        "2:\n\t"
        "leal 0x80(%esp), %ecx\n\t"
        "leal 0x74(%esp), %eax\n\t"
        "pushl $0x4b1e5b\n\t"            /* Halo's own text, as before */
        "pushl $0x48f3a0\n\t"
        "ret\n\t");
}

static void glyphs_setup(void) {
    static const u8 site[] = {0x8D, 0x4C, 0x24, 0x74, 0x51, 0xE8, 0x50, 0xCB, 0xFD, 0xFF, 0x83, 0xC4, 0x04, 0x84, 0xC0, 0x0F,
                              0x84, 0x56, 0x01, 0x00, 0x00, 0x8D, 0x8C, 0x24, 0x80, 0x00, 0x00, 0x00, 0x8D, 0x44, 0x24, 0x74,
                              0xE8, 0x45, 0xD5, 0xFD, 0xFF};
    static const u8 h_icon[] = {0x83, 0xEC, 0x10, 0xA1, 0xA4, 0x44, 0x6B, 0x00, 0x8B, 0x88, 0xB0, 0x00};
    static const u8 h_spr[] = {0x55, 0x8B, 0x6C, 0x24, 0x08, 0x83, 0xFD, 0xFF};
    static const u8 h_load[] = {0x83, 0xEC, 0x08, 0x53, 0x55, 0x56, 0x8B, 0xF0};
    static const u8 h_draw[] = {0x83, 0xEC, 0x28, 0x84, 0xC9, 0x56, 0x57, 0x8B};
    static const char *dl[] = {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll", 0};
    char buf[160], *p, line[200]; i32 i, n; HANDLE xm = 0;
    g_gly_on = GetPrivateProfileIntA("controller", "button_pictures", 1, g_ini);
    if (!g_gly_on || !GetPrivateProfileIntA("controller", "enabled", 1, g_ini)) { g_gly_on = 0; log_line("controller: button pictures in prompts off (ini)"); return; }
    g_gly_always = GetPrivateProfileIntA("controller", "button_pictures_always", 0, g_ini);
    g_gly_scale = ini_float("controller", "button_picture_size", 0.25f);
    if (g_gly_scale <= 0.01f || g_gly_scale > 4.0f) g_gly_scale = 0.25f;
    /* controller button number (0 = button 1) -> hud_globals button icon:
       0 A, 1 B, 2 X, 3 Y, 4 black (RB), 5 white (LB), 6 LT, 7 RT, 12 Start, 13 Back, 14 LS, 15 RS */
    for (i = 0; i < 32; i++) g_gly_btn[i] = -1;
    GetPrivateProfileStringA("controller", "button_picture_map", "0,1,2,3,5,4,13,12,14,15,6,7", buf, sizeof buf, g_ini);
    for (p = buf, i = 0; *p && i < 32; i++) {
        i32 neg = 0, any = 0; n = 0;
        while (*p == ' ') p++;
        if (*p == '-') { neg = 1; p++; }
        while (*p >= '0' && *p <= '9') { n = n * 10 + (*p++ - '0'); any = 1; }
        g_gly_btn[i] = any ? (neg ? -n : n) : -1;
        while (*p && *p != ',') p++;
        if (*p == ',') p++;
    }
    g_gly_axis_dir1 = GetPrivateProfileIntA("controller", "button_picture_trigger_axis_dir1", 6, g_ini);
    g_gly_axis_dir2 = GetPrivateProfileIntA("controller", "button_picture_trigger_axis_dir2", 7, g_ini);
    if (!match(0x4b1e36u, site, sizeof site) || !match(0x4b0d60u, h_icon, sizeof h_icon) || !match(0x4aecc0u, h_spr, sizeof h_spr) ||
        !match(0x444eb0u, h_load, sizeof h_load) || !match(0x4affa0u, h_draw, sizeof h_draw)) {
        g_gly_on = 0; log_kv("button pictures in prompts", 0); return;
    }
    for (i = 0; dl[i] && !xm; i++) xm = LoadLibraryA(dl[i]);
    if (xm) g_gly_xin = (gly_xin_t)GetProcAddress(xm, "XInputGetState");
    if (!jmp_patch(0x4b1e36u, (void *)gly_stub, 5)) { g_gly_on = 0; log_kv("button pictures in prompts", 0); return; }
    line[0] = 0; scat(line, "controller: button pictures in prompts on (size x100 "); scat_int(line, (i32)(g_gly_scale * 100.0f));
    scat(line, g_gly_always ? ", always)" : ", while a controller is in use)");
    log_line(line);
}

static void install(HANDLE self) {
    char line[400]; i32 i; u32 j; u8 *exe = (u8 *)GetModuleHandleA(NULL);
    GetModuleFileNameA(self, g_dir, sizeof g_dir);
    for (i = slen(g_dir); i > 0 && g_dir[i - 1] != '\\' && g_dir[i - 1] != '/'; i--) ;
    g_dir[i] = 0;
    g_ini[0] = 0; scat(g_ini, g_dir); scat(g_ini, "spv3.4_extras.ini");
    g_log[0] = 0; scat(g_log, g_dir); scat(g_log, "spv3.4_extras.log");
    load_settings();
    gb_setup();
    log_line("---- SPV3.4 Extras v0.47 starting ----");
    crash_catcher_setup();

    if (exe != (u8 *)0x400000 || *(u32 *)(exe + 0x3C) > 0x1000) { log_line("not loaded into a Halo 1.0.10 executable; doing nothing"); return; }
    gamestate_setup();
    dyn_index_patch();
    precision_setup();
    sun_setup();
    crash_fixes_setup();
    controller_setup();
    glyphs_setup();
    start_button_setup();
    transform_watch_setup();
    ragdoll_setup();
    chimera_fixes_setup();
    resume_setup();
    resume_menu_load_setup();
    resume_continue_button_setup();
    fog_screen_setup();
    g_aniso = GetPrivateProfileIntA("fixes", "anisotropic_filtering", 16, g_ini);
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
