/* SPV3 Borderless - lets Halo Custom Edition 1.0.10 run in a borderless window at the screen's own resolution.
 * Written by Claude for the SPV3 team, 2026-12-05. Loaded from controls\ like SPV3's other DLLs.
 *
 * It does nothing unless the SPV3.4 launcher started the game with Display Mode "Borderless" (the launcher sets
 * the environment variable SPV3_BORDERLESS=1 for the game only, and starts it with -window at the screen's size).
 *
 * Why it is needed: in windowed mode Halo refuses any resolution as wide or as tall as the desktop (a window with
 * a frame would not fit) and falls back to 640 x 480 or 800 x 600. When active, this DLL changes three things in
 * Halo's code in memory, before Halo makes its window (nothing on disk is changed):
 *   0x519204  window style WS_OVERLAPPEDWINDOW (0x00CF0000) -> WS_POPUP (0x80000000): no title bar or frame.
 *             Halo centres its window on the desktop, so a window the size of the screen sits at 0,0.
 *   0x4be058  the windowed resolution list skips modes as big as the desktop -> it keeps them.
 *   0x4985d3  the windowed start-up check swaps a desktop-sized mode for 640 x 480 / 800 x 600 -> it keeps it.
 * It also tells Windows the game handles display scaling itself (SetProcessDPIAware), so on a PC with display
 * scaling (125%, 150%...) Halo sees the screen's real size and the picture isn't stretched.
 * Each spot is checked against Halo 1.0.10's original bytes first; if anything differs it changes nothing.
 * Writes controls\spv3_borderless.log (only when active).
 */
typedef unsigned int u32; typedef unsigned char u8; typedef int i32;
#define WINAPI __stdcall
__declspec(dllimport) i32 WINAPI VirtualProtect(void *, u32, u32, u32 *);
__declspec(dllimport) i32 WINAPI FlushInstructionCache(void *, const void *, u32);
__declspec(dllimport) void *WINAPI GetCurrentProcess(void);
__declspec(dllimport) void *WINAPI GetModuleHandleA(const char *);
__declspec(dllimport) u32 WINAPI GetModuleFileNameA(void *, char *, u32);
__declspec(dllimport) u32 WINAPI GetEnvironmentVariableA(const char *, char *, u32);
__declspec(dllimport) i32 WINAPI DisableThreadLibraryCalls(void *);
__declspec(dllimport) void *WINAPI CreateFileA(const char *, u32, u32, void *, u32, u32, void *);
__declspec(dllimport) i32 WINAPI WriteFile(void *, const void *, u32, u32 *, void *);
__declspec(dllimport) i32 WINAPI CloseHandle(void *);
__declspec(dllimport) i32 WINAPI SetProcessDPIAware(void);

static char g_log[300];
static void log_line(const char *s) {
    u32 n = 0, w; void *f;
    while (s[n]) n++;
    f = CreateFileA(g_log, 4 /* FILE_APPEND_DATA */, 1, 0, 4 /* OPEN_ALWAYS */, 0x80, 0);
    if (f == (void *)-1) return;
    WriteFile(f, s, n, &w, 0); WriteFile(f, "\r\n", 2, &w, 0); CloseHandle(f);
}
static i32 same(u32 addr, const u8 *b, u32 n) { u32 i; for (i = 0; i < n; i++) if (((u8 *)addr)[i] != b[i]) return 0; return 1; }
static i32 put(u32 addr, const u8 *b, u32 n) {
    u32 old, i;
    if (!VirtualProtect((void *)addr, n, 0x40, &old)) return 0;
    for (i = 0; i < n; i++) ((u8 *)addr)[i] = b[i];
    VirtualProtect((void *)addr, n, old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)addr, n);
    return 1;
}

static const u8 orig_style[10] = { 0xC7, 0x05, 0x5C, 0x7D, 0x63, 0x00, 0x00, 0x00, 0xCF, 0x00 };   /* mov [0x637d5c],0xCF0000 */
static const u8 orig_list[10]  = { 0x3B, 0x4C, 0x24, 0x20, 0x0F, 0x83, 0xBE, 0x00, 0x00, 0x00 };   /* cmp ecx,[esp+20h]; jae */
static const u8 orig_start[8]  = { 0x8B, 0x44, 0x24, 0x34, 0x3B, 0xE8, 0x73, 0x06 };               /* mov eax,[esp+34h]; cmp ebp,eax; jae */
static const u8 new_style[4]   = { 0x00, 0x00, 0x00, 0x80 };   /* WS_POPUP */
static const u8 new_list[2]    = { 0xEB, 0x12 };               /* jmp 0x4be06c (skip the desktop-size test) */
static const u8 new_start[2]   = { 0xEB, 0x31 };               /* jmp 0x498606 (skip the 640 x 480 fallback) */

static void install(void *self) {
    char v[8]; u32 i; u8 *exe = (u8 *)GetModuleHandleA(0);
    if (GetEnvironmentVariableA("SPV3_BORDERLESS", v, sizeof v) == 0 || v[0] != '1') return;   /* not asked for */
    GetModuleFileNameA(self, g_log, sizeof g_log - 24);
    for (i = 0; g_log[i]; i++) ;
    while (i > 0 && g_log[i - 1] != '\\' && g_log[i - 1] != '/') i--;
    { const char *n = "spv3_borderless.log"; u32 k = 0; while (n[k]) { g_log[i + k] = n[k]; k++; } g_log[i + k] = 0; }
    log_line("---- SPV3 Borderless v1 ----");
    if (exe != (u8 *)0x400000 || !same(0x5191fe, orig_style, 10) || !same(0x4be058, orig_list, 10) || !same(0x4985d3, orig_start, 8)) {
        log_line("not Halo Custom Edition 1.0.10 (or already changed by another mod): nothing changed");
        return;
    }
    SetProcessDPIAware();
    if (put(0x519204, new_style, 4) && put(0x4be058, new_list, 2) && put(0x4985d3, new_start, 2))
        log_line("borderless window on: no frame, desktop-sized windowed modes allowed, display scaling off for the game");
    else log_line("could not change Halo's code (memory protection): nothing changed");
}

i32 WINAPI DllMain(void *self, u32 reason, void *reserved) {
    (void)reserved;
    if (reason == 1) { DisableThreadLibraryCalls(self); install(self); }
    return 1;
}
