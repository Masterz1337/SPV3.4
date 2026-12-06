/* SPV3 Discord Status - shows what you're playing in SPV3 on your Discord profile ("Rich Presence").
 * Written by Claude for the SPV3 team, 2026-12-05. Replaces the old haloce_presence.dll. Loaded from controls\.
 *
 * What it shows: the mission or firefight map you are on, the difficulty, and how long you have been on it
 * (or "Main Menu"). Nothing else.
 *
 * How: it reads two values from the running game - the map name (Halo's map header at 0x643044, name at
 * 0x643064) and the difficulty (game options at [0x64bab0]+0x0E) - and sends them to the Discord app on this PC
 * through Discord's local pipe (\\.\pipe\discord-ipc-0..9). It does not use the internet itself, reads no files
 * except its own settings, and sends nothing when Discord isn't running. Turn it off with enabled=0 in
 * controls\spv3_discord.ini, or by deleting this DLL.
 *
 * Settings (controls\spv3_discord.ini, all optional):
 *   [general] enabled=1, client_id=<Discord application ID>, show_difficulty=1, show_time=1
 *   [names]   <map>=<name shown>          e.g. spv3a10=The Pillar of Autumn
 *   [images]  <map>=<image key>           image names uploaded to the Discord application (Rich Presence art)
 */
typedef unsigned int u32; typedef unsigned short u16; typedef unsigned char u8; typedef int i32; typedef short i16;
typedef struct { u32 lo, hi; } FILETIME;
#define WINAPI __stdcall
__declspec(dllimport) void *WINAPI CreateFileA(const char *, u32, u32, void *, u32, u32, void *);
__declspec(dllimport) i32 WINAPI WriteFile(void *, const void *, u32, u32 *, void *);
__declspec(dllimport) i32 WINAPI ReadFile(void *, void *, u32, u32 *, void *);
__declspec(dllimport) i32 WINAPI PeekNamedPipe(void *, void *, u32, u32 *, u32 *, u32 *);
__declspec(dllimport) i32 WINAPI CloseHandle(void *);
__declspec(dllimport) void *WINAPI CreateThread(void *, u32, u32 (WINAPI *)(void *), void *, u32, u32 *);
__declspec(dllimport) void WINAPI Sleep(u32);
__declspec(dllimport) u32 WINAPI GetCurrentProcessId(void);
__declspec(dllimport) u32 WINAPI GetModuleFileNameA(void *, char *, u32);
__declspec(dllimport) u32 WINAPI GetPrivateProfileIntA(const char *, const char *, i32, const char *);
__declspec(dllimport) u32 WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, u32, const char *);
__declspec(dllimport) void WINAPI GetSystemTimeAsFileTime(FILETIME *);
__declspec(dllimport) i32 WINAPI DisableThreadLibraryCalls(void *);
__declspec(dllimport) i32 WINAPI IsBadReadPtr(const void *, u32);
__declspec(dllimport) void *WINAPI GetModuleHandleA(const char *);

#define INVALID ((void *)-1)
static char g_ini[300];
static char g_client[32];
static i32 g_show_diff = 1, g_show_time = 1;

/* ---------- small string helpers (no C runtime) */
static u32 slen(const char *s) { u32 n = 0; while (s[n]) n++; return n; }
static i32 seq(const char *a, const char *b) { while (*a && *a == *b) { a++; b++; } return *a == *b; }
typedef struct { char b[1600]; u32 n; } Buf;
static void put(Buf *o, const char *s) { while (*s && o->n < sizeof o->b - 1) o->b[o->n++] = *s++; o->b[o->n] = 0; }
static void put_json(Buf *o, const char *s) {           /* string value, escaped */
    put(o, "\"");
    for (; *s && o->n < sizeof o->b - 8; s++) {
        u8 c = (u8)*s;
        if (c == '"' || c == '\\') { o->b[o->n++] = '\\'; o->b[o->n++] = (char)c; }
        else if (c >= 0x20) o->b[o->n++] = (char)c;
    }
    o->b[o->n] = 0; put(o, "\"");
}
static void put_u32(Buf *o, u32 v) { char t[12]; i32 i = 11; t[i] = 0; do { t[--i] = (char)('0' + v % 10); v /= 10; } while (v); put(o, t + i); }

/* seconds since 1970 (FILETIME counts 100 ns since 1601); long division keeps it to 32-bit maths */
static u32 unix_time(void) {
    FILETIME ft; u32 hi, lo, q_hi = 0, q_lo = 0, r = 0; i32 bit;
    GetSystemTimeAsFileTime(&ft);
    lo = ft.lo; hi = ft.hi;
    /* subtract 116444736000000000 = 0x019DB1DE_D53E8000 */
    { u32 sl = 0xD53E8000u, sh = 0x019DB1DEu; u32 nl = lo - sl; hi = hi - sh - (lo < sl); lo = nl; }
    for (bit = 63; bit >= 0; bit--) {                       /* (hi:lo) / 10000000 */
        u32 b = bit >= 32 ? (hi >> (bit - 32)) & 1 : (lo >> bit) & 1;
        r = (r << 1) | b;
        if (r >= 10000000u) { r -= 10000000u; if (bit >= 32) q_hi |= 1u << (bit - 32); else q_lo |= 1u << bit; }
    }
    (void)q_hi; return q_lo;
}

/* ---------- what is being played */
typedef struct { const char *map, *name, *image; } MapInfo;
static const MapInfo g_maps[] = {
    { "spv3a05", "Discovery", "spv3a05" },                 { "spv3a10", "The Pillar of Autumn", "spv3a10" },
    { "spv3a30", "Halo", "spv3a30" },                      { "spv3a50", "The Truth and Reconciliation", "spv3a50" },
    { "spv3b30", "The Silent Cartographer", "spv3b30" },   { "spv3b30_evolved", "The Silent Cartographer: Evolved", "spv3b30_evolved" },
    { "spv3b40", "Assault on the Control Room", "spv3b40" }, { "spv3c10", "343 Guilty Spark", "spv3c10" },
    { "spv3c20", "The Library", "spv3c20" },               { "spv3c20_evolved", "The Library: Evolved", "spv3c20" },
    { "spv3c40", "Two Betrayals", "spv3c40" },             { "spv3d20", "Keyes", "spv3d20" },
    { "spv3d25", "None Left Behind", "spv3d25" },          { "spv3d30", "The Commander", "spv3d30" },
    { "spv3d30_evolved", "The Commander: Evolved", "spv3d30_evolved" }, { "spv3d40", "The Maw", "spv3d40" },
    { "spv3_lumoria_a", "Lumoria Landfall", "spv3_lumoria_a" }, { "spv3_lumoria_b", "Valley Battle", "spv3_lumoria_b" },
    { "spv3_lumoria_cd", "Fight for the Future", "spv3_lumoria_cd" },
    { "spv3_rockslide_spartan", "Rockslide (UNSC/Covenant)", "spv3_rockslide_spartan" },
    { "spv3_rockslide_flood", "Rockslide (UNSC/Flood)", "spv3_rockslide_flood" },
    { "spv3_rockslide_covenant", "Rockslide (Covenant/Flood)", "spv3_rockslide_elite" },
    { "spv3_engine_spartan", "Engine Room (UNSC/Covenant)", "spv3_engine_spartan" },
    { "spv3_engine_flood", "Engine Room (UNSC/Flood)", "spv3_engine_flood" },
    { "spv3_engine_covenant", "Engine Room (Covenant/Flood)", "spv3_engine_elite" },
    { "spv3_lobby_spartan", "Lobby (UNSC/Covenant)", "spv3_lobby_spartan" },
    { "spv3_lobby_flood", "Lobby (UNSC/Flood)", "spv3_lobby_flood" },
    { "spv3_lobby_covenant", "Lobby (Covenant/Flood)", "spv3_lobby_covenant" },
    { "spv3_covieship_spartan", "Covenant Ship (UNSC/Covenant)", "spv3_covieship_spartan" },
    { "spv3_covieship_flood", "Covenant Ship (UNSC/Flood)", "spv3_covieship_flood" },
    { "spv3_covieship_covenant", "Covenant Ship (Covenant/Flood)", "spv3_covieship_covenant" },
    { "spv3_swamptower_spartan", "Swamp Tower (UNSC/Covenant)", "spv3_swamptower_spartan" },
    { "spv3_swamptower_flood", "Swamp Tower (UNSC/Flood)", "spv3_swamptower_flood" },
    { "spv3_swamptower_covenant", "Swamp Tower (Covenant/Flood)", "spv3_swamptower_covenant" },
};
static const char *g_diff_name[4] = { "Noble", "Normal", "Heroic", "Legendary" };
static const char *g_diff_key[4]  = { "noble", "normal", "heroic", "legendary" };

static i32 read_map(char *out) {                         /* current map name, "" while none is loaded */
    const u8 *h = (const u8 *)0x643044; u32 i;
    out[0] = 0;
    if (*(const u32 *)h != 0x68656164u) return 0;          /* 'head' */
    for (i = 0; i < 31 && h[0x20 + i]; i++) out[i] = (char)h[0x20 + i];
    out[i] = 0; return i > 0;
}
static i32 read_difficulty(void) {
    u8 *g = *(u8 **)0x64bab0; i16 d;
    if (!g || IsBadReadPtr(g + 0x0E, 2)) return -1;
    d = *(i16 *)(g + 0x0E);
    return d >= 0 && d <= 3 ? d : -1;
}

/* ---------- Discord's local pipe: frames of [opcode u32][length u32][JSON] */
static void *g_pipe = INVALID;
static i32 send_frame(u32 op, const char *json) {
    u8 hdr[8]; u32 n = slen(json), w;
    *(u32 *)hdr = op; *(u32 *)(hdr + 4) = n;
    if (!WriteFile(g_pipe, hdr, 8, &w, 0) || w != 8) return 0;
    if (!WriteFile(g_pipe, json, n, &w, 0) || w != n) return 0;
    return 1;
}
static void drain(void) {                                 /* read and drop Discord's replies so the pipe never fills */
    u8 tmp[512]; u32 avail = 0, r;
    while (PeekNamedPipe(g_pipe, 0, 0, 0, &avail, 0) && avail) {
        if (!ReadFile(g_pipe, tmp, avail < sizeof tmp ? avail : sizeof tmp, &r, 0) || !r) break;
        avail = 0;
    }
}
static void disconnect(void) { if (g_pipe != INVALID) CloseHandle(g_pipe); g_pipe = INVALID; }
static i32 connect_discord(void) {
    char name[32] = "\\\\.\\pipe\\discord-ipc-0"; i32 i; Buf o;
    for (i = 0; i < 10 && g_pipe == INVALID; i++) {
        name[slen(name) - 1] = (char)('0' + i);
        g_pipe = CreateFileA(name, 0xC0000000u /* read | write */, 0, 0, 3 /* OPEN_EXISTING */, 0, 0);
    }
    if (g_pipe == INVALID) return 0;
    o.n = 0; o.b[0] = 0;
    put(&o, "{\"v\":1,\"client_id\":"); put_json(&o, g_client); put(&o, "}");
    if (!send_frame(0, o.b)) { disconnect(); return 0; }
    Sleep(500); drain();
    return 1;
}

static u32 WINAPI worker(void *arg) {
    char map[32], last[32] = "?"; i32 diff, last_diff = -2; u32 started = 0, nonce = 1, tick = 0;
    (void)arg;
    Sleep(5000);
    for (;; Sleep(2000), tick++) {
        Buf o; const char *shown = 0, *image = 0; u32 i; char nm[96], im[64];
        if (!read_map(map)) continue;
        diff = read_difficulty();
        if (!seq(map, last)) { started = unix_time(); for (i = 0; i <= slen(map); i++) last[i] = map[i]; last_diff = -2; }
        if (g_pipe == INVALID) {
            if (tick % 8) continue;                          /* Discord not running: try again every ~16 s */
            if (!connect_discord()) continue;
            last_diff = -2;
        }
        if (diff == last_diff && tick % 15) { drain(); continue; }   /* nothing changed: refresh every ~30 s */
        last_diff = diff;

        for (i = 0; i < sizeof g_maps / sizeof g_maps[0]; i++) if (seq(map, g_maps[i].map)) { shown = g_maps[i].name; image = g_maps[i].image; }
        GetPrivateProfileStringA("names", map, shown ? shown : map, nm, sizeof nm, g_ini);
        GetPrivateProfileStringA("images", map, image ? image : map, im, sizeof im, g_ini);
        o.n = 0; o.b[0] = 0;
        put(&o, "{\"cmd\":\"SET_ACTIVITY\",\"nonce\":\""); put_u32(&o, nonce++); put(&o, "\",\"args\":{\"pid\":");
        put_u32(&o, GetCurrentProcessId()); put(&o, ",\"activity\":{\"details\":");
        if (seq(map, "ui")) {
            put_json(&o, "Main Menu");
            GetPrivateProfileStringA("images", "ui", "spv3", im, sizeof im, g_ini);
            put(&o, ",\"assets\":{\"large_image\":"); put_json(&o, im); put(&o, ",\"large_text\":\"SPV3\"}");
        } else {
            put_json(&o, nm);
            if (g_show_diff && diff >= 0) { put(&o, ",\"state\":"); put_json(&o, g_diff_name[diff]); }
            if (g_show_time) { put(&o, ",\"timestamps\":{\"start\":"); put_u32(&o, started); put(&o, "}"); }
            put(&o, ",\"assets\":{\"large_image\":"); put_json(&o, im); put(&o, ",\"large_text\":"); put_json(&o, nm);
            if (g_show_diff && diff >= 0) { put(&o, ",\"small_image\":"); put_json(&o, g_diff_key[diff]); put(&o, ",\"small_text\":"); put_json(&o, g_diff_name[diff]); }
            put(&o, "}");
        }
        put(&o, "}}}");
        if (!send_frame(1, o.b)) { disconnect(); continue; }
        drain();
    }
    return 0;
}

i32 WINAPI DllMain(void *self, u32 reason, void *reserved) {
    (void)reserved;
    if (reason == 1) {
        u32 i, t;
        DisableThreadLibraryCalls(self);
        if (GetModuleHandleA(0) != (void *)0x400000) return 1;
        GetModuleFileNameA(self, g_ini, sizeof g_ini - 24);
        for (i = slen(g_ini); i > 0 && g_ini[i - 1] != '\\' && g_ini[i - 1] != '/'; i--) ;
        g_ini[i] = 0;
        { const char *n = "spv3_discord.ini"; u32 k = 0; while (n[k]) { g_ini[i + k] = n[k]; k++; } g_ini[i + k] = 0; }
        if (!GetPrivateProfileIntA("general", "enabled", 1, g_ini)) return 1;
        GetPrivateProfileStringA("general", "client_id", "911489645446062091", g_client, sizeof g_client, g_ini);
        g_show_diff = GetPrivateProfileIntA("general", "show_difficulty", 1, g_ini);
        g_show_time = GetPrivateProfileIntA("general", "show_time", 1, g_ini);
        CreateThread(0, 0, worker, 0, 0, &t);
    }
    return 1;
}
