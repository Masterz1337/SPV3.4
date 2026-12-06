/*
 * SPV3 Public Test v1.0 — controls\spv3_public_test.dll
 *
 * Press } (the ] } key) in game: two screenshots are saved to <SPV3 folder>\screenshots_tester,
 * one with SPV3.4 Extras' visual enhancements on and one with them off (sharp text, high-res HUD,
 * filtering, CEnshine shaders, post-processing, fog layers - everything the \| key switches).
 * The enhancements are put back the way they were afterwards.
 *
 * Needs SPV3.4 Extras v0.35+ (exports spv3x_toggle_visuals / spv3x_visuals_state). With an older
 * Extras, or none, one screenshot is saved.
 * Screenshots: Direct3D Present hook; PNG through d3dx9_43.dll, BMP if that isn't available.
 * Settings (optional): controls\spv3_public_test.ini   Log: controls\spv3_public_test.log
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

__declspec(dllimport) HANDLE WINAPI GetModuleHandleA(const char *);
__declspec(dllimport) HANDLE WINAPI LoadLibraryA(const char *);
__declspec(dllimport) void *WINAPI GetProcAddress(HANDLE, const char *);
__declspec(dllimport) u32 WINAPI GetModuleFileNameA(HANDLE, char *, u32);
__declspec(dllimport) BOOL WINAPI VirtualProtect(void *, u32, u32, u32 *);
__declspec(dllimport) HANDLE WINAPI CreateFileA(const char *, u32, u32, void *, u32, u32, HANDLE);
__declspec(dllimport) BOOL WINAPI WriteFile(HANDLE, const void *, u32, u32 *, void *);
__declspec(dllimport) BOOL WINAPI CloseHandle(HANDLE);
__declspec(dllimport) u32 WINAPI SetFilePointer(HANDLE, i32, i32 *, u32);
__declspec(dllimport) BOOL WINAPI CreateDirectoryA(const char *, void *);
__declspec(dllimport) HANDLE WINAPI GetProcessHeap(void);
__declspec(dllimport) void *WINAPI HeapAlloc(HANDLE, u32, u32);
__declspec(dllimport) BOOL WINAPI HeapFree(HANDLE, u32, void *);
__declspec(dllimport) u32 WINAPI GetPrivateProfileIntA(const char *, const char *, i32, const char *);
__declspec(dllimport) BOOL WINAPI DisableThreadLibraryCalls(HANDLE);
__declspec(dllimport) i32 WINAPI IsBadReadPtr(const void *, u32);
__declspec(dllimport) u32 WINAPI GetCurrentProcessId(void);
__declspec(dllimport) HANDLE WINAPI CreateThread(void *, u32, u32(WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) void WINAPI Sleep(u32);
__declspec(dllimport) u32 WINAPI GetTickCount(void);
__declspec(dllimport) void WINAPI GetLocalTime(void *);
__declspec(dllimport) i16 WINAPI GetAsyncKeyState(i32);
__declspec(dllimport) HANDLE WINAPI GetForegroundWindow(void);
__declspec(dllimport) u32 WINAPI GetWindowThreadProcessId(HANDLE, u32 *);
__declspec(dllimport) BOOL WINAPI MessageBeep(u32);

typedef struct { u16 year, month, dow, day, hour, minute, second, ms; } XTime;

/* ---------- small string helpers ---------- */
static i32 slen(const char *s) { i32 n = 0; while (s[n]) n++; return n; }
static void scat(char *d, const char *s) { d += slen(d); while ((*d++ = *s++)) ; }
static void scat_int(char *d, i32 v) {
    char t[16]; i32 n = 0; u32 u;
    if (v < 0) { scat(d, "-"); u = (u32)(-v); } else u = (u32)v;
    do { t[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    d += slen(d); while (n) *d++ = t[--n]; *d = 0;
}
static void scat_2(char *d, i32 v) { char t[3]; t[0] = (char)('0' + v / 10 % 10); t[1] = (char)('0' + v % 10); t[2] = 0; scat(d, t); }

static char g_dir[300], g_root[300], g_ini[320], g_log[320], g_shots[320];

static void log_line(const char *s) {
    HANDLE f = CreateFileA(g_log, 4 /*FILE_APPEND_DATA*/, 3, NULL, 4 /*OPEN_ALWAYS*/, 0x80, NULL);
    u32 w; char t[32]; XTime tm;
    if (f == (HANDLE)-1) return;
    GetLocalTime(&tm); t[0] = 0; scat_2(t, tm.hour); scat(t, ":"); scat_2(t, tm.minute); scat(t, ":"); scat_2(t, tm.second); scat(t, "  ");
    SetFilePointer(f, 0, NULL, 2);
    WriteFile(f, t, (u32)slen(t), &w, NULL); WriteFile(f, s, (u32)slen(s), &w, NULL); WriteFile(f, "\r\n", 2, &w, NULL);
    CloseHandle(f);
}

/* ---------- settings ---------- */
static i32 g_key = 0xDD;      /* VK_OEM_6: the ] } key on US keyboards */
static i32 g_settle_ms = 400; /* wait after the switch so post-processing has reloaded */
static i32 g_beep = 1;

/* ---------- SPV3.4 Extras link ---------- */
typedef void (__cdecl *toggle_t)(void);
typedef i32 (__cdecl *state_t)(void);
static toggle_t x_toggle; static state_t x_state; static i32 g_extras_checked;
static void extras_link(void) {
    HANDLE m;
    if (x_toggle && x_state) return;
    m = GetModuleHandleA("spv3.4_extras.dll");
    if (m) { x_toggle = (toggle_t)GetProcAddress(m, "spv3x_toggle_visuals"); x_state = (state_t)GetProcAddress(m, "spv3x_visuals_state"); }
    if (!g_extras_checked) {
        g_extras_checked = 1;
        log_line(!m ? "SPV3.4 Extras not loaded: one screenshot per press" :
                 (x_toggle && x_state) ? "linked to SPV3.4 Extras: on/off screenshot pairs" :
                 "SPV3.4 Extras is older than v0.35: one screenshot per press");
    }
}

/* ---------- current map name (scenario tag path, from Halo's tag header at 0x40440000) ---------- */
static void map_name(char *out, i32 cap) {
    u8 *hdr = (u8 *)0x40440000u, *arr, *ent; u32 id; const char *path, *b; i32 n = 0;
    out[0] = 0;
    if (IsBadReadPtr(hdr, 8)) goto none;
    arr = *(u8 **)hdr; id = *(u32 *)(hdr + 4);
    if (!arr || id == 0xFFFFFFFFu) goto none;
    ent = arr + (id & 0xFFFF) * 0x20;
    if (IsBadReadPtr(ent, 0x20)) goto none;
    path = *(const char **)(ent + 0x10);
    if (!path || IsBadReadPtr(path, 4)) goto none;
    for (b = path; *path; path++) if (*path == '\\' || *path == '/') b = path + 1;
    for (; b[n] && n < cap - 1; n++) {
        char c = b[n];
        out[n] = (c == ' ' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') ? '_' : c;
    }
    out[n] = 0;
    if (n) return;
none:
    scat(out, "nomap");
}

/* ---------- screenshots ---------- */
#define VT(o, i) ((*(void ***)(o))[i])
typedef i32 (WINAPI *rel_t)(void *);
typedef i32 (WINAPI *getbb_t)(void *, u32, u32, u32, void **);
typedef i32 (WINAPI *desc_t)(void *, void *);
typedef i32 (WINAPI *crt_t)(void *, u32, u32, u32, u32, u32, BOOL, void **, void *);
typedef i32 (WINAPI *stretch_t)(void *, void *, void *, void *, void *, u32);
typedef i32 (WINAPI *offs_t)(void *, u32, u32, u32, u32, void **, void *);
typedef i32 (WINAPI *grtd_t)(void *, void *, void *);
typedef i32 (WINAPI *lock_t)(void *, void *, void *, u32);
typedef i32 (WINAPI *unlock_t)(void *);
typedef i32 (WINAPI *d3dxsave_t)(const char *, u32, void *, void *, void *);
typedef struct { u32 format, type, usage, pool, ms, msq, w, h; } SurfDesc;
typedef struct { i32 pitch; u8 *bits; } LockedRect;
static d3dxsave_t x_save; static i32 g_d3dx_tried;

static i32 save_bmp(const char *path, void *sys, SurfDesc *d) {
    LockedRect lr; HANDLE f; u32 w, y, x, row = (d->w * 3 + 3) & ~3u, size = 54 + row * d->h; u8 h[54], *line; i32 ok = 0;
    if (d->format != 21 && d->format != 22) return 0;   /* A8R8G8B8 / X8R8G8B8 only */
    if (((lock_t)VT(sys, 13))(sys, &lr, NULL, 0x10) < 0) return 0;
    line = (u8 *)HeapAlloc(GetProcessHeap(), 8, row);
    f = CreateFileA(path, 0x40000000, 0, NULL, 2, 0x80, NULL);
    if (line && f != (HANDLE)-1) {
        for (x = 0; x < 54; x++) h[x] = 0;
        h[0] = 'B'; h[1] = 'M'; *(u32 *)(h + 2) = size; *(u32 *)(h + 10) = 54; *(u32 *)(h + 14) = 40;
        *(i32 *)(h + 18) = (i32)d->w; *(i32 *)(h + 22) = (i32)d->h; *(u16 *)(h + 26) = 1; *(u16 *)(h + 28) = 24; *(u32 *)(h + 34) = row * d->h;
        WriteFile(f, h, 54, &w, NULL);
        for (y = d->h; y-- > 0;) {
            u8 *src = lr.bits + y * (u32)lr.pitch;
            for (x = 0; x < d->w; x++) { line[x * 3] = src[x * 4]; line[x * 3 + 1] = src[x * 4 + 1]; line[x * 3 + 2] = src[x * 4 + 2]; }
            WriteFile(f, line, row, &w, NULL);
        }
        ok = 1;
    }
    if (f != (HANDLE)-1) CloseHandle(f);
    if (line) HeapFree(GetProcessHeap(), 0, line);
    ((unlock_t)VT(sys, 14))(sys);
    return ok;
}

/* grabs the finished frame (called just before Present) */
static i32 capture(void *dev, const char *base, const char *suffix) {
    void *bb = NULL, *rt = NULL, *sys = NULL, *src; SurfDesc d; char path[400], line[460]; i32 ok = 0, png = 0;
    if (((getbb_t)VT(dev, 18))(dev, 0, 0, 0, &bb) < 0 || !bb) { log_line("screenshot: no back buffer"); return 0; }
    ((desc_t)VT(bb, 12))(bb, &d);
    src = bb;
    if (d.ms) {   /* anti-aliased back buffer: resolve into a plain render target first */
        if (((crt_t)VT(dev, 28))(dev, d.w, d.h, d.format, 0, 0, 0, &rt, NULL) < 0 || !rt) goto done;
        if (((stretch_t)VT(dev, 34))(dev, bb, NULL, rt, NULL, 0) < 0) goto done;
        src = rt;
    }
    if (((offs_t)VT(dev, 36))(dev, d.w, d.h, d.format, 2 /*SYSTEMMEM*/, &sys, NULL) < 0 || !sys) goto done;
    if (((grtd_t)VT(dev, 32))(dev, src, sys) < 0) goto done;
    if (!g_d3dx_tried) {
        HANDLE m; g_d3dx_tried = 1;
        m = LoadLibraryA("d3dx9_43.dll");
        if (m) x_save = (d3dxsave_t)GetProcAddress(m, "D3DXSaveSurfaceToFileA");
        log_line(x_save ? "saving PNG through d3dx9_43.dll" : "d3dx9_43.dll not found: saving BMP");
    }
    path[0] = 0; scat(path, g_shots); scat(path, base); scat(path, suffix);
    if (x_save) { scat(path, ".png"); png = 1; ok = x_save(path, 3 /*D3DXIFF_PNG*/, sys, NULL, NULL) >= 0; }
    if (!ok) {
        if (png) { path[slen(path) - 4] = 0; }
        scat(path, ".bmp"); ok = save_bmp(path, sys, &d);
    }
    line[0] = 0; scat(line, ok ? "saved " : "could not save "); scat(line, path); log_line(line);
done:
    if (sys) ((rel_t)VT(sys, 2))(sys);
    if (rt) ((rel_t)VT(rt, 2))(rt);
    ((rel_t)VT(bb, 2))(bb);
    return ok;
}

/* ---------- the } sequence, driven from Present ---------- */
enum { IDLE, SHOT1, WAIT, RESTORE };
static volatile i32 g_request;
static i32 g_phase = IDLE, g_first, g_frames;
static u32 g_t0, g_t_settled, g_warned;
static char g_base[160];

static void step(void *dev) {
    i32 s;
    if (g_phase == IDLE) {
        XTime t; char map[80];
        if (!g_request) return;
        g_request = 0;
        GetLocalTime(&t); map_name(map, sizeof map);
        g_base[0] = 0; scat_int(g_base, t.year); scat(g_base, "-"); scat_2(g_base, t.month); scat(g_base, "-"); scat_2(g_base, t.day);
        scat(g_base, "_"); scat_2(g_base, t.hour); scat(g_base, "-"); scat_2(g_base, t.minute); scat(g_base, "-"); scat_2(g_base, t.second);
        scat(g_base, "_"); scat(g_base, map);
        CreateDirectoryA(g_shots, NULL);
        g_phase = SHOT1;
    }
    if (g_phase == SHOT1) {
        extras_link();
        if (!x_toggle || !x_state) { capture(dev, g_base, ""); if (g_beep) MessageBeep(0); g_phase = IDLE; return; }
        s = x_state();
        if (s < 0) return;                      /* a switch is still being applied: wait */
        g_first = s;
        capture(dev, g_base, s ? "_on" : "_off");
        x_toggle();
        g_phase = WAIT; g_t0 = GetTickCount(); g_t_settled = 0; g_frames = 0; g_warned = 0;
        return;
    }
    if (g_phase == WAIT) {
        u32 now = GetTickCount();
        s = x_state();
        if (s == !g_first) {
            if (!g_t_settled) { g_t_settled = now; g_frames = 0; }
            g_frames++;
            if (now - g_t_settled >= (u32)g_settle_ms && g_frames >= 3) {
                capture(dev, g_base, g_first ? "_off" : "_on");
                x_toggle();
                if (g_beep) MessageBeep(0);
                g_phase = RESTORE; g_t0 = now;
            }
        } else if (!g_warned && now - g_t0 > 5000) {
            g_warned = 1; log_line("waiting for the enhancements to switch (game paused?); the second screenshot is taken once it does");
        }
        return;
    }
    if (g_phase == RESTORE) {
        s = x_state();
        if (s == g_first) g_phase = IDLE;
    }
}

typedef i32 (WINAPI *present_t)(void *, const void *, const void *, HANDLE, const void *);
static present_t g_orig_present;
static i32 WINAPI hook_present(void *dev, const void *a, const void *b, HANDLE w, const void *r) {
    step(dev);
    return g_orig_present(dev, a, b, w, r);
}

static void hook_device(void *dev) {
    void **vt = *(void ***)dev; u32 old;
    if (vt[17] == (void *)hook_present) return;
    if (!VirtualProtect(&vt[17], 4, 0x40, &old)) return;
    g_orig_present = (present_t)vt[17]; vt[17] = (void *)hook_present;
    VirtualProtect(&vt[17], 4, old, &old);
    log_line("hooked Direct3D Present");
}

static u32 WINAPI worker(void *p) {
    i32 was = 0;
    (void)p;
    for (;;) {
        void *dev = *(void **)0x6b840cu;
        if (dev) hook_device(dev);
        if (g_key) {
            u32 pid = 0; i32 down = (GetAsyncKeyState(g_key) & 0x8000) != 0;
            HANDLE fg = GetForegroundWindow();
            if (fg) GetWindowThreadProcessId(fg, &pid);
            if (down && !was && pid == GetCurrentProcessId() && g_phase == IDLE) g_request = 1;
            was = down;
        }
        Sleep(15);
    }
    return 0;
}

static void install(HANDLE self) {
    i32 i; u8 *exe = (u8 *)GetModuleHandleA(NULL); char line[200];
    GetModuleFileNameA(self, g_dir, sizeof g_dir);
    for (i = slen(g_dir); i > 0 && g_dir[i - 1] != '\\' && g_dir[i - 1] != '/'; i--) ;
    g_dir[i] = 0;
    g_root[0] = 0; scat(g_root, g_dir);           /* controls\ -> SPV3 folder */
    i = slen(g_root) - 1;
    if (i > 0) { g_root[i] = 0; for (; i > 0 && g_root[i - 1] != '\\' && g_root[i - 1] != '/'; i--) ; g_root[i] = 0; }
    g_ini[0] = 0; scat(g_ini, g_dir); scat(g_ini, "spv3_public_test.ini");
    g_log[0] = 0; scat(g_log, g_dir); scat(g_log, "spv3_public_test.log");
    g_shots[0] = 0; scat(g_shots, g_root); scat(g_shots, "screenshots_tester\\");
    g_key = (i32)GetPrivateProfileIntA("public_test", "screenshot_key", 0xDD, g_ini);
    g_settle_ms = (i32)GetPrivateProfileIntA("public_test", "wait_after_switch_ms", 400, g_ini);
    g_beep = (i32)GetPrivateProfileIntA("public_test", "beep", 1, g_ini);
    log_line("---- SPV3 Public Test v1.0 starting ----");
    if (exe != (u8 *)0x400000 || IsBadReadPtr((void *)0x6b840cu, 4)) { log_line("not loaded into Halo CE 1.0.10; doing nothing"); return; }
    line[0] = 0; scat(line, "screenshots go to "); scat(line, g_shots); scat(line, "  key="); scat_int(line, g_key); log_line(line);
    CreateThread(NULL, 0, worker, NULL, 0, NULL);
}

BOOL WINAPI DllMain(HANDLE self, u32 reason, void *reserved) {
    (void)reserved;
    if (reason == 1) { DisableThreadLibraryCalls(self); install(self); }
    return 1;
}
