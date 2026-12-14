/* ======================================================================
 *  G-buffer batching (v0.41)  -  included by spv3_extras.c
 *
 *  OpenSauce fills its G-buffer (depth, velocity, normals, object index) by
 *  drawing every level and object mesh a second time, straight after Halo
 *  draws it. For each of those second draws it switches the graphics card
 *  from the screen to the G-buffer targets and back again. Every switch ends
 *  the card's current batch of work, which is slow on modern drivers and
 *  through DXVK, and OpenSauce does it hundreds of times a frame.
 *
 *  OpenSauce reaches this through two calls in haloce.exe that it points at
 *  its own functions (level: 0x51FB58, objects: 0x51FDD6). We point those two
 *  calls at stubs that call OpenSauce's functions unchanged. While OpenSauce
 *  is doing its G-buffer part:
 *    - every state change still goes to Direct3D exactly as before,
 *    - but its render-target switches are held back, and
 *    - its G-buffer draw is stored, together with a copy of all the state it
 *      depends on (shaders, constants, textures, samplers, render states,
 *      vertex and index buffers), instead of being drawn there and then.
 *  The stored draws are made later in one go ("flush"): targets switched once,
 *  all draws, targets switched back and every state put back as it was.
 *  A flush happens before anything could read the G-buffer or change what the
 *  stored draws depend on: any other render-target change (post-processing),
 *  a depth/stencil change, Clear, copies between surfaces, a G-buffer texture
 *  being bound (OpenSauce's soft particles), the start of a render window
 *  (Halo reuses its dynamic index buffer per window), EndScene and Present.
 *
 *  Each G-buffer draw is made with the same shaders, constants and depth test
 *  as before. The only side effect of the held-back switches (switching
 *  render target 0 resets the viewport and scissor rectangle to the whole
 *  target) is applied when OpenSauce finishes, so Halo carries on as before.
 *
 *  [gbuffer] in the ini: batching=1/0, toggle_key (numpad / by default) to
 *  switch it live for comparing frame rates, log_every_frames for the log.
 * ====================================================================== */

#define GB_RS    256
#define GB_VSC   256
#define GB_PSC   224
#define GB_TEX   16
#define GB_SAMP  16
#define GB_MAXREC 8192
#define GB_ARENA (32u << 20)

typedef struct { void *vb; u32 off, stride; } GbStream;
typedef struct {
    void *tex[GB_TEX]; GbStream st[4]; void *ib, *decl, *vs, *ps; u32 fvf, fvf_last;
} GbMisc;
typedef struct { i32 vsci[16][4], psci[16][4]; i32 vscb[16], pscb[16]; } GbIB;

/* shadow of the real device state, kept up to date by the hooks */
static struct {
    float vsc[GB_VSC][4]; float psc[GB_PSC][4]; GbIB cb;
    u32 rs[GB_RS]; u32 samp[GB_SAMP][16];
    GbMisc m; void *rt[4];
} gs;
static u32 gv_vsc = 1, gv_psc = 1, gv_cb = 1, gv_rs = 1, gv_samp = 1, gv_misc = 1;
static u32 g_vsc_hi = 0, g_psc_hi = 0;   /* registers ever written stay below these */

/* what OpenSauce touched during the current G-buffer section */
static u32 g_gen = 1;
#define TOUCH(stamp) ((stamp) == g_gen)
static struct {
    u32 vsc_s[GB_VSC]; u16 vsc_l[GB_VSC]; i32 vsc_n;
    u32 psc_s[GB_PSC]; u16 psc_l[GB_PSC]; i32 psc_n;
    u32 vs_s, ps_s, cb_s;
    void *rt[4]; u32 rt_s[4];
} go;

typedef struct {
    float (*vsc)[4]; float (*psc)[4]; GbIB *cb; u32 *rs; u32 (*samp)[16]; GbMisc *misc;
    u32 vsc_hi, psc_hi;
    void *rt[4];
    u32 type, minv, numv, start, prim; i32 bvi;
} GbRec;

static i32 g_gb_cfg = 1, g_gb_on = 1, g_gb_key = 111, g_gb_key_down, g_gb_log_every = 3600;
static i32 g_gb_disabled, g_gb_shadow_ok, g_gb_sites_done, g_in_os, g_dip_seen, g_rec, g_bsb, g_flushing;
static void *g_gb_dev, **g_gb_vt, *g_sb;
static void *gb_next[120];
static void *g_real[120];          /* Direct3D's own function for a slot, when we saw it */
static u8 g_depth[120];
static u32 g_d3d9_lo, g_d3d9_hi;
static void gb_loop(i32 s) {
    static i32 logged;
    g_gb_disabled = 1;
    if (!logged) { char line[160]; logged = 1; line[0] = 0; scat(line, "gbuffer batching: another mod's Direct3D hook loops back into ours (slot ");
        scat_int(line, s); scat(line, "); batching off"); log_line(line); }
}
/* call the next function in a slot; if that comes back into our own hook (another mod re-hooked on top
   of us and now calls us), go straight to Direct3D instead of round and round */
#define GB_CALL(S, T, ARGS) do { i32 r_; void *f_ = g_depth[S] ? g_real[S] : gb_next[S]; \
    if (!f_) { gb_loop(S); return 0; } \
    g_depth[S]++; r_ = ((T)f_) ARGS; g_depth[S]--; return r_; } while (0)
static GbRec *g_recs; static u32 g_nrec;
static u8 *g_arena; static u32 g_arena_used;
static GbMisc *g_misc_list[GB_MAXREC]; static u32 g_nmisc;
static void *g_last[6]; static u32 g_lver[6], g_last_vsc_hi, g_last_psc_hi;   /* vsc psc cb rs samp misc */
static void *g_gbtex[4], *g_gbsurf[4]; static i32 g_ngbtex;
static void *g_rtsize_surf; static u32 g_rtsize_w, g_rtsize_h;
/* stats */
static u32 g_st_frames, g_st_recs, g_st_flushes, g_st_logs, g_frame_fl;
static u32 g_ft_last, g_ft_ms[2], g_ft_n[2];
static void gb_unref(void *p);
/* ---- timing: how long the G-buffer takes on the graphics card and in OpenSauce's code ---- */
__declspec(dllimport) i32 WINAPI QueryPerformanceCounter(long long *);
__declspec(dllimport) i32 WINAPI QueryPerformanceFrequency(long long *);
#define GB_TQ 64
static i32 g_tm_cfg = 0, g_tm_off;
static void *g_tq_a[GB_TQ], *g_tq_b[GB_TQ]; static u8 g_tq_state[GB_TQ], g_tq_kind[GB_TQ];   /* state 0 free, 1 open, 2 closed */
static i32 g_tq_win = -1;            /* slot timing the current render window */
static void *g_tq_freq; static unsigned long long g_gpu_freq;
static unsigned long long g_gpu_ticks[2]; static u32 g_gpu_n[2];   /* 0 G-buffer batches, 1 whole render windows */
static long long g_qpf, g_cpu_os, g_cpu_os_gb, g_tm_wall0;
static u32 g_cpu_os_n;
#define QV(q, i) VT(q, i)
static i32 gb_q_issue(void *q, u32 flags) { return ((i32(WINAPI *)(void *, u32))QV(q, 6))(q, flags); }
static i32 gb_q_get(void *q, void *out, u32 size, u32 flags) { return ((i32(WINAPI *)(void *, void *, u32, u32))QV(q, 7))(q, out, size, flags); }
static void *gb_q_make(void *d, u32 type) { void *q = 0; if (((i32(WINAPI *)(void *, u32, void **))VT(d, 118))(d, type, &q) < 0) return NULL; return q; }
/* ---- profiler: graphics card time per shader, sampled every few seconds ---- */
#define PF_Q 4096
#define PF_LBL 400
#define PF_WINDOWS 6
enum { LBL_GAP = 0, LBL_GBUF, LBL_CLEAR, LBL_STRETCH, LBL_FILL, LBL_FIRST };
static i32 g_pf_cfg = 0, g_pf_on, g_pf_wleft, g_pf_wait = 300, g_pf_results, g_pf_pending, g_pf_off;
static void *g_pf_q[PF_Q]; static u16 g_pf_lab[PF_Q]; static u32 g_pf_n; static i32 g_pf_prev = -1;
static struct { void *ps; char name[120]; double ms; u32 n; } g_pf_l[PF_LBL]; static i32 g_pf_nl;
static double g_pf_span_ms;
static void gb_pf_name(void *ps, char *out) {
    static u32 buf[16384]; u32 size = 0, i, nw;
    typedef i32(WINAPI * gf_t)(void *, void *, u32 *);
    out[0] = 0;
    if (!ps) { scat(out, "fixed-function"); return; }
    if (((gf_t)VT(ps, 4))(ps, NULL, &size) < 0 || !size || size > sizeof buf || ((gf_t)VT(ps, 4))(ps, buf, &size) < 0) { scat(out, "pixel shader "); scat_hex(out, (u32)ps); return; }
    nw = size / 4;
    scat(out, "ps_"); scat_int(out, (i32)((buf[0] >> 8) & 0xff)); scat(out, "_"); scat_int(out, (i32)(buf[0] & 0xff));
    for (i = 1; i < nw;) {
        u32 tok = buf[i], len;
        if ((tok & 0xffff) != 0xfffe) break;
        len = tok >> 16;
        if (len >= 8 && i + 1 + len <= nw && buf[i + 1] == 0x42415443u) {   /* 'CTAB' */
            u8 *c = (u8 *)&buf[i + 2]; u32 cb = (len - 1) * 4, n = *(u32 *)(c + 12), off = *(u32 *)(c + 16), k, shown = 0;
            for (k = 0; k < n && shown < 5 && off + k * 20 + 4 <= cb; k++) {
                u32 no = *(u32 *)(c + off + k * 20);
                if (no < cb && slen(out) + 40 < 118) { char nm[40]; u32 j = 0; while (j < 38 && no + j < cb && c[no + j]) { nm[j] = (char)c[no + j]; j++; } nm[j] = 0;
                    scat(out, shown ? ", " : ": "); scat(out, nm); shown++; }
            }
            return;
        }
        i += 1 + len;
    }
    scat(out, " (no names) "); scat_hex(out, (u32)ps);
}
static i32 gb_pf_label(void *ps) {
    i32 i;
    for (i = LBL_FIRST; i < g_pf_nl; i++) if (g_pf_l[i].ps == ps) return i;
    if (g_pf_nl >= PF_LBL) return LBL_GAP;
    g_pf_l[g_pf_nl].ps = ps; gb_pf_name(ps, g_pf_l[g_pf_nl].name); g_pf_l[g_pf_nl].ms = 0; g_pf_l[g_pf_nl].n = 0;
    return g_pf_nl++;
}
static void gb_pf_mark(i32 label) {
    void *q;
    if (!g_pf_on || g_pf_n >= PF_Q) return;
    q = g_pf_q[g_pf_n];
    if (!q) { q = gb_q_make(g_gb_dev, 10); if (!q) { g_pf_on = 0; return; } g_pf_q[g_pf_n] = q; }
    gb_q_issue(q, 1);
    g_pf_lab[g_pf_n] = (u16)(g_pf_prev < 0 ? LBL_GAP : g_pf_prev);
    g_pf_n++; g_pf_prev = label;
}
static void gb_pf_draw(void) { if (g_pf_on) gb_pf_mark(gb_pf_label(gs.m.ps)); }
static void gb_pf_log(void) {
    char line[300]; i32 i, k, used[PF_LBL]; double tot = 0;
    for (i = 0; i < g_pf_nl; i++) { tot += g_pf_l[i].ms; used[i] = 0; }
    if (tot <= 0) return;
    line[0] = 0; scat(line, "gpu profile (graphics card time by shader, "); scat_int(line, g_pf_results); scat(line, " samples):"); log_line(line);
    for (k = 0; k < 16; k++) {
        i32 best = -1;
        for (i = 0; i < g_pf_nl; i++) if (!used[i] && g_pf_l[i].n && (best < 0 || g_pf_l[i].ms > g_pf_l[best].ms)) best = i;
        if (best < 0) break;
        used[best] = 1;
        line[0] = 0; scat(line, "  "); scat_int(line, (i32)(g_pf_l[best].ms * 1000.0 / tot)); scat(line, "/10 %  ");
        scat(line, g_pf_l[best].name); scat(line, "  ("); scat_int(line, (i32)(g_pf_l[best].n / (u32)g_pf_results)); scat(line, " draws per sample)");
        log_line(line);
    }
    for (i = 0; i < g_pf_nl; i++) { g_pf_l[i].ms = 0; g_pf_l[i].n = 0; }
}
static void gb_pf_window(void) {        /* called at each render-window start */
    if (!g_pf_cfg || g_pf_off || !g_gb_dev || !g_gpu_freq) return;
    if (g_pf_nl == 0) {
        static const char *fixed[LBL_FIRST] = {"(time between render windows: present, waiting)", "G-buffer batch (all OpenSauce G-buffer draws)", "Clear", "StretchRect (copies)", "ColorFill"};
        for (g_pf_nl = 0; g_pf_nl < LBL_FIRST; g_pf_nl++) { g_pf_l[g_pf_nl].ps = (void *)(u32)(g_pf_nl + 1); g_pf_l[g_pf_nl].name[0] = 0; scat(g_pf_l[g_pf_nl].name, fixed[g_pf_nl]); }
    }
    if (g_pf_on) {
        gb_pf_mark(LBL_GAP);
        if (--g_pf_wleft <= 0) { g_pf_on = 0; g_pf_pending = 1; }
        return;
    }
    if (g_pf_pending) {      /* read the sample once the card has finished it */
        u32 k; unsigned long long prev = 0, t; double f = (double)(long long)g_gpu_freq;
        for (k = 0; k < g_pf_n; k++) { t = 0; if (gb_q_get(g_pf_q[k], &t, 8, 0) != 0) return; }
        for (k = 0; k < g_pf_n; k++) {
            gb_q_get(g_pf_q[k], &t, 8, 0);
            if (k && t >= prev) { double ms = (double)(long long)(t - prev) * 1000.0 / f; g_pf_l[g_pf_lab[k]].ms += ms; g_pf_l[g_pf_lab[k]].n++; g_pf_span_ms += ms; }
            prev = t;
        }
        g_pf_pending = 0; g_pf_n = 0; g_pf_results++; g_pf_wait = 300;
        if (g_pf_results >= 5) { gb_pf_log(); g_pf_results = 0; g_pf_span_ms = 0; }
        return;
    }
    if (--g_pf_wait > 0) return;
    g_pf_on = 1; g_pf_wleft = PF_WINDOWS; g_pf_n = 0; g_pf_prev = -1;
    gb_pf_mark(LBL_GAP);
}

static void gb_tm_release(void) {
    i32 i;
    for (i = 0; i < GB_TQ; i++) { gb_unref(g_tq_a[i]); gb_unref(g_tq_b[i]); g_tq_a[i] = g_tq_b[i] = 0; g_tq_state[i] = 0; }
    gb_unref(g_tq_freq); g_tq_freq = 0; g_tq_win = -1;
    for (i = 0; i < PF_Q; i++) { gb_unref(g_pf_q[i]); g_pf_q[i] = 0; } g_pf_on = 0; g_pf_pending = 0; g_pf_n = 0;
}
static i32 gb_tm_ready(void *d) {
    if (!g_tm_cfg || g_tm_off || !d) return 0;
    if (!g_qpf) { QueryPerformanceFrequency(&g_qpf); QueryPerformanceCounter(&g_tm_wall0); }
    if (!g_tq_freq) {
        g_tq_freq = gb_q_make(d, 12 /*TIMESTAMPFREQ*/);
        if (!g_tq_freq) { g_tm_off = 1; log_line("gbuffer timing: this graphics driver has no timestamp queries; timing off"); return 0; }
        gb_q_issue(g_tq_freq, 1); g_gpu_freq = 0;
    }
    if (!g_gpu_freq) { unsigned long long f = 0; if (gb_q_get(g_tq_freq, &f, 8, 0) == 0 && f) g_gpu_freq = f; }
    return 1;
}
static i32 gb_tm_open(void *d, u8 kind) {
    i32 i;
    for (i = 0; i < GB_TQ; i++) if (!g_tq_state[i]) {
        if (!g_tq_a[i]) g_tq_a[i] = gb_q_make(d, 10 /*TIMESTAMP*/);
        if (!g_tq_b[i]) g_tq_b[i] = gb_q_make(d, 10);
        if (!g_tq_a[i] || !g_tq_b[i]) return -1;
        gb_q_issue(g_tq_a[i], 1); g_tq_state[i] = 1; g_tq_kind[i] = kind; return i;
    }
    return -1;
}
static void gb_tm_close(i32 i) { if (i >= 0 && g_tq_state[i] == 1) { gb_q_issue(g_tq_b[i], 1); g_tq_state[i] = 2; } }
static void gb_tm_poll(void) {
    i32 i;
    for (i = 0; i < GB_TQ; i++) if (g_tq_state[i] == 2) {
        unsigned long long a = 0, b = 0;
        if (gb_q_get(g_tq_a[i], &a, 8, 0) == 0 && gb_q_get(g_tq_b[i], &b, 8, 0) == 0) {
            if (b > a) { g_gpu_ticks[g_tq_kind[i]] += b - a; g_gpu_n[g_tq_kind[i]]++; }
            g_tq_state[i] = 0;
        }
    }
}

static void gb_tm_window(void) {      /* a new render window starts: close the last one's timer, open a new one */
    void *d = g_gb_dev;
    if (!gb_tm_ready(d)) return;
    gb_tm_poll();
    gb_tm_close(g_tq_win);
    g_tq_win = gb_tm_open(d, 1);
    gb_pf_window();
}
static u32 g_dg_frames, g_dg_calls, g_dg_notready, g_dg_dev, g_dg_sections, g_dg_bsb, g_dg_slot = 999, g_dg_done;
static char g_st_first_reasons[400]; static i32 g_st_reason_frames;

typedef i32 (WINAPI *os_dip_t)(void *, u32, i32, u32, u32, u32, u32);
static os_dip_t g_os_struct, g_os_object;
__attribute__((used)) static u32 g_window_ret = 0x51ae76;

static void cpyw(void *d, const void *s, u32 n) { u32 *a = (u32 *)d; const u32 *b = (const u32 *)s; while (n--) *a++ = *b++; }
static i32 eq4(const void *x, const void *y) { const u32 *a = (const u32 *)x, *b = (const u32 *)y; return a[0] == b[0] && a[1] == b[1] && a[2] == b[2] && a[3] == b[3]; }
static i32 eqw(const void *x, const void *y, u32 n) { const u32 *a = (const u32 *)x, *b = (const u32 *)y; while (n--) if (*a++ != *b++) return 0; return 1; }
static void gb_ref(void *p) { if (p) ((u32(WINAPI *)(void *))VT(p, 1))(p); }
static void gb_unref(void *p) { if (p) ((u32(WINAPI *)(void *))VT(p, 2))(p); }
static void *gb_alloc(u32 n) {
    void *p; n = (n + 15) & ~15u;
    if (!g_arena || g_arena_used + n > GB_ARENA) return NULL;
    p = g_arena + g_arena_used; g_arena_used += n; return p;
}
static i32 gb_rs_valid(u32 s) {
    if (s == 7 || s == 8 || s == 9 || (s >= 14 && s <= 16) || s == 19 || s == 20 || (s >= 22 && s <= 29) || (s >= 34 && s <= 38) || s == 48) return 1;
    if ((s >= 52 && s <= 60) || (s >= 128 && s <= 137) || (s >= 139 && s <= 143) || (s >= 145 && s <= 148) || s == 151 || s == 152) return 1;
    if ((s >= 154 && s <= 163) || (s >= 166 && s <= 168) || (s >= 170 && s <= 176) || (s >= 178 && s <= 195) || (s >= 198 && s <= 209)) return 1;
    return 0;
}

/* ---------- typed calls to the next function in each slot ---------- */
#define N_SETRS(d, s, v)        ((i32(WINAPI *)(void *, u32, u32))gb_next[57])(d, s, v)
#define N_SETTEX(d, s, t)       ((i32(WINAPI *)(void *, u32, void *))gb_next[65])(d, s, t)
#define N_SETSAMP(d, s, t, v)   ((i32(WINAPI *)(void *, u32, u32, u32))gb_next[69])(d, s, t, v)
#define N_SETRT(d, i, s)        ((i32(WINAPI *)(void *, u32, void *))gb_next[37])(d, i, s)
#define N_SETDECL(d, p)         ((i32(WINAPI *)(void *, void *))gb_next[87])(d, p)
#define N_SETFVF(d, f)          ((i32(WINAPI *)(void *, u32))gb_next[89])(d, f)
#define N_SETVS(d, p)           ((i32(WINAPI *)(void *, void *))gb_next[92])(d, p)
#define N_SETPS(d, p)           ((i32(WINAPI *)(void *, void *))gb_next[107])(d, p)
#define N_SETVSCF(d, s, p, n)   ((i32(WINAPI *)(void *, u32, const void *, u32))gb_next[94])(d, s, p, n)
#define N_SETPSCF(d, s, p, n)   ((i32(WINAPI *)(void *, u32, const void *, u32))gb_next[109])(d, s, p, n)
#define N_SETVSCI(d, s, p, n)   ((i32(WINAPI *)(void *, u32, const void *, u32))gb_next[96])(d, s, p, n)
#define N_SETPSCI(d, s, p, n)   ((i32(WINAPI *)(void *, u32, const void *, u32))gb_next[111])(d, s, p, n)
#define N_SETVSCB(d, s, p, n)   ((i32(WINAPI *)(void *, u32, const void *, u32))gb_next[98])(d, s, p, n)
#define N_SETPSCB(d, s, p, n)   ((i32(WINAPI *)(void *, u32, const void *, u32))gb_next[113])(d, s, p, n)
#define N_SETSTREAM(d, i, v, o, s) ((i32(WINAPI *)(void *, u32, void *, u32, u32))gb_next[100])(d, i, v, o, s)
#define N_SETIDX(d, p)          ((i32(WINAPI *)(void *, void *))gb_next[104])(d, p)
#define N_DIP(d, t, b, mi, nv, st, pc) ((i32(WINAPI *)(void *, u32, i32, u32, u32, u32, u32))gb_next[82])(d, t, b, mi, nv, st, pc)
/* Get* slots are not hooked: call the device directly */
#define G_VS(d, pp)             ((i32(WINAPI *)(void *, void **))VT(d, 93))(d, pp)
#define G_PS(d, pp)             ((i32(WINAPI *)(void *, void **))VT(d, 108))(d, pp)
#define G_VSCF(d, s, p, n)      ((i32(WINAPI *)(void *, u32, void *, u32))VT(d, 95))(d, s, p, n)
#define G_PSCF(d, s, p, n)      ((i32(WINAPI *)(void *, u32, void *, u32))VT(d, 110))(d, s, p, n)

/* ---------- shadow ---------- */
static i32 gb_shadow_init(void *d) {
    typedef i32(WINAPI * get2_t)(void *, u32, u32 *);
    typedef i32(WINAPI * get3_t)(void *, u32, u32, u32 *);
    typedef i32(WINAPI * getp_t)(void *, u32, void **);
    typedef i32(WINAPI * get1p_t)(void *, void **);
    typedef i32(WINAPI * getc_t)(void *, u32, void *, u32);
    typedef i32(WINAPI * getst_t)(void *, u32, void **, u32 *, u32 *);
    typedef i32(WINAPI * getfvf_t)(void *, u32 *);
    void **vt = *(void ***)d; u32 s, t; void *p;
    memset(&gs, 0, sizeof gs);
    for (s = 0; s < GB_RS; s++) if (gb_rs_valid(s) && s != 165) if (((get2_t)vt[58])(d, s, &gs.rs[s]) < 0) return 0;
    for (s = 0; s < GB_SAMP; s++) for (t = 1; t <= 13; t++) if (((get3_t)vt[68])(d, s, t, &gs.samp[s][t]) < 0) return 0;
    for (s = 0; s < GB_TEX; s++) { p = 0; if (((getp_t)vt[64])(d, s, &p) < 0) return 0; gs.m.tex[s] = p; gb_unref(p); }
    for (s = 0; s < 4; s++) { p = 0; if (((getst_t)vt[101])(d, s, &p, &gs.m.st[s].off, &gs.m.st[s].stride) < 0) return 0; gs.m.st[s].vb = p; gb_unref(p); }
    p = 0; if (((get1p_t)vt[105])(d, &p) < 0) return 0; gs.m.ib = p; gb_unref(p);
    p = 0; if (((get1p_t)vt[88])(d, &p) < 0) return 0; gs.m.decl = p; gb_unref(p);
    ((getfvf_t)vt[90])(d, &gs.m.fvf); gs.m.fvf_last = (gs.m.decl == NULL);
    p = 0; if (((get1p_t)vt[93])(d, &p) < 0) return 0; gs.m.vs = p; gb_unref(p);
    p = 0; if (((get1p_t)vt[108])(d, &p) < 0) return 0; gs.m.ps = p; gb_unref(p);
    if (((getc_t)vt[95])(d, 0, gs.vsc, GB_VSC) < 0) return 0;
    if (((getc_t)vt[110])(d, 0, gs.psc, GB_PSC) < 0) return 0;
    ((getc_t)vt[97])(d, 0, gs.cb.vsci, 16); ((getc_t)vt[99])(d, 0, gs.cb.vscb, 16);
    ((getc_t)vt[112])(d, 0, gs.cb.psci, 16); ((getc_t)vt[114])(d, 0, gs.cb.pscb, 16);
    for (s = 0; s < 4; s++) { p = 0; if (((getp_t)vt[38])(d, s, &p) >= 0) { gs.rt[s] = p; gb_unref(p); } }
    gv_vsc++; gv_psc++; gv_cb++; gv_rs++; gv_samp++; gv_misc++;
    if (g_vsc_hi < 32) g_vsc_hi = 32;
    if (g_psc_hi < 8) g_psc_hi = 8;
    return 1;
}

/* ---------- releasing what the stored draws hold ---------- */
static void gb_release_all(void) {
    u32 i, k;
    for (i = 0; i < g_nmisc; i++) {
        GbMisc *m = g_misc_list[i];
        for (k = 0; k < GB_TEX; k++) gb_unref(m->tex[k]);
        for (k = 0; k < 4; k++) gb_unref(m->st[k].vb);
        gb_unref(m->ib); gb_unref(m->decl); gb_unref(m->vs); gb_unref(m->ps);
    }
    g_nrec = 0; g_nmisc = 0; g_arena_used = 0;
    for (i = 0; i < 6; i++) g_last[i] = 0;
}

/* ---------- the flush: make every stored G-buffer draw now ---------- */
static float g_cur_vsc[GB_VSC][4], g_cur_psc[GB_PSC][4]; static GbIB g_cur_cb;
static u32 g_cur_rs[GB_RS], g_cur_samp[GB_SAMP][16]; static GbMisc g_cur_m; static void *g_cur_rt[4];

static void gb_apply_consts(void *d, i32 ps, float (*want)[4], float (*cur)[4], u32 hi) {
    u32 s = 0, t;
    while (s < hi) {
        if (eq4(want[s], cur[s])) { s++; continue; }
        t = s + 1; while (t < hi && !eq4(want[t], cur[t])) t++;
        if (ps) N_SETPSCF(d, s, want[s], t - s); else N_SETVSCF(d, s, want[s], t - s);
        cpyw(cur[s], want[s], (t - s) * 4); s = t;
    }
}
static void gb_flush(const char *why) {
    void *d = g_gb_dev; u32 i, r;
    void *lvsc = 0, *lpsc = 0, *lcb = 0, *lrs = 0, *lsamp = 0, *lmisc = 0;
    if (!g_nrec || g_flushing || !d) return;
    g_flushing = 1; g_frame_fl++;
    if (g_st_reason_frames < 2 && slen(g_st_first_reasons) < 340) { scat(g_st_first_reasons, why); scat(g_st_first_reasons, " "); }
    if (!g_sb) {
        typedef i32(WINAPI * csb_t)(void *, u32, void **);
        if (((csb_t)VT(d, 59))(d, 1 /*D3DSBT_ALL*/, &g_sb) < 0 || !g_sb) {
            g_sb = 0; log_line("gbuffer batching: could not create a Direct3D state block; batching off");
            gb_release_all(); g_gb_disabled = 1; g_flushing = 0; return;
        }
    }
    ((i32(WINAPI *)(void *))VT(g_sb, 4))(g_sb);   /* Capture: everything but render targets */
    gb_pf_mark(LBL_GBUF);
    {   i32 tq = gb_tm_ready(d) ? gb_tm_open(d, 0) : -1;
    cpyw(g_cur_vsc, gs.vsc, GB_VSC * 4); cpyw(g_cur_psc, gs.psc, GB_PSC * 4); g_cur_cb = gs.cb;
    cpyw(g_cur_rs, gs.rs, GB_RS); cpyw(g_cur_samp, gs.samp, GB_SAMP * 16); g_cur_m = gs.m;
    for (i = 0; i < 4; i++) g_cur_rt[i] = gs.rt[i];

    for (r = 0; r < g_nrec; r++) {
        GbRec *R = &g_recs[r]; GbMisc *M = R->misc; u32 s, t;
        if (R->vsc != lvsc) { gb_apply_consts(d, 0, R->vsc, g_cur_vsc, R->vsc_hi); lvsc = R->vsc; }
        if (R->psc != lpsc) { gb_apply_consts(d, 1, R->psc, g_cur_psc, R->psc_hi); lpsc = R->psc; }
        if (R->cb != lcb) {
            GbIB *c = R->cb;
            for (s = 0; s < 16; s++) {
                if (!eq4(c->vsci[s], g_cur_cb.vsci[s])) { N_SETVSCI(d, s, c->vsci[s], 1); cpyw(g_cur_cb.vsci[s], c->vsci[s], 4); }
                if (!eq4(c->psci[s], g_cur_cb.psci[s])) { N_SETPSCI(d, s, c->psci[s], 1); cpyw(g_cur_cb.psci[s], c->psci[s], 4); }
                if (c->vscb[s] != g_cur_cb.vscb[s]) { N_SETVSCB(d, s, &c->vscb[s], 1); g_cur_cb.vscb[s] = c->vscb[s]; }
                if (c->pscb[s] != g_cur_cb.pscb[s]) { N_SETPSCB(d, s, &c->pscb[s], 1); g_cur_cb.pscb[s] = c->pscb[s]; }
            }
            lcb = c;
        }
        if (R->rs != lrs) { for (s = 0; s < GB_RS; s++) if (R->rs[s] != g_cur_rs[s] && s != 165) { N_SETRS(d, s, R->rs[s]); g_cur_rs[s] = R->rs[s]; } lrs = R->rs; }
        if (R->samp != lsamp) { for (s = 0; s < GB_SAMP; s++) for (t = 1; t <= 13; t++) if (R->samp[s][t] != g_cur_samp[s][t]) { N_SETSAMP(d, s, t, R->samp[s][t]); g_cur_samp[s][t] = R->samp[s][t]; } lsamp = R->samp; }
        if (M != lmisc) {
            for (s = 0; s < GB_TEX; s++) if (M->tex[s] != g_cur_m.tex[s]) { N_SETTEX(d, s, M->tex[s]); g_cur_m.tex[s] = M->tex[s]; }
            for (s = 0; s < 4; s++) if (M->st[s].vb != g_cur_m.st[s].vb || M->st[s].off != g_cur_m.st[s].off || M->st[s].stride != g_cur_m.st[s].stride) {
                N_SETSTREAM(d, s, M->st[s].vb, M->st[s].off, M->st[s].stride); g_cur_m.st[s] = M->st[s]; }
            if (M->ib != g_cur_m.ib) { N_SETIDX(d, M->ib); g_cur_m.ib = M->ib; }
            if (M->fvf_last) { if (!g_cur_m.fvf_last || M->fvf != g_cur_m.fvf) { N_SETFVF(d, M->fvf); g_cur_m.fvf = M->fvf; g_cur_m.fvf_last = 1; } }
            else if (g_cur_m.fvf_last || M->decl != g_cur_m.decl) { N_SETDECL(d, M->decl); g_cur_m.decl = M->decl; g_cur_m.fvf_last = 0; }
            if (M->vs != g_cur_m.vs) { N_SETVS(d, M->vs); g_cur_m.vs = M->vs; }
            if (M->ps != g_cur_m.ps) { N_SETPS(d, M->ps); g_cur_m.ps = M->ps; }
            lmisc = M;
        }
        for (s = 0; s < 4; s++) if (R->rt[s] != g_cur_rt[s]) { N_SETRT(d, s, R->rt[s]); g_cur_rt[s] = R->rt[s]; }
        N_DIP(d, R->type, R->bvi, R->minv, R->numv, R->start, R->prim);
    }
    /* back to exactly how the card was before the flush */
    for (i = 0; i < 4; i++) if (g_cur_rt[i] != gs.rt[i]) N_SETRT(d, i, gs.rt[i]);
    ((i32(WINAPI *)(void *))VT(g_sb, 5))(g_sb);   /* Apply: states, constants, buffers, viewport, scissor */
    gb_tm_close(tq); }
    g_st_recs += g_nrec; g_st_flushes++;
    gb_release_all();
    g_flushing = 0;
}

/* ---------- storing one G-buffer draw ---------- */
static void gb_learn_target(void *surf) {
    static const u32 iid_tex[4] = {0x85C31227, 0x4F003DE5, 0x1AF13A9B, 0xB5188CC3};  /* IID_IDirect3DTexture9 */
    void *tex = 0; i32 i;
    if (!surf) return;
    for (i = 0; i < g_ngbtex; i++) if (g_gbsurf[i] == surf) return;
    if (g_ngbtex >= 4) return;
    if (((i32(WINAPI *)(void *, const void *, void **))VT(surf, 11))(surf, iid_tex, &tex) >= 0 && tex) {
        g_gbsurf[g_ngbtex] = surf; g_gbtex[g_ngbtex] = tex; g_ngbtex++; gb_unref(tex);
    }
}
static void *gb_snap(i32 k, u32 ver, const void *src, u32 words) {
    void *b;
    if (g_last[k] && g_lver[k] == ver) return g_last[k];
    b = gb_alloc(words * 4); if (!b) return NULL;
    cpyw(b, src, words); g_last[k] = b; g_lver[k] = ver;
    return b;
}
static void gb_record(u32 type, i32 bvi, u32 minv, u32 numv, u32 start, u32 prim) {
    GbRec *R; u32 i;
    if (g_nrec >= GB_MAXREC || g_arena_used + (64u << 10) > GB_ARENA) gb_flush("full");
    R = &g_recs[g_nrec];
    if (g_last[0] && g_lver[0] == gv_vsc && g_last_vsc_hi != g_vsc_hi) g_last[0] = 0;
    if (g_last[1] && g_lver[1] == gv_psc && g_last_psc_hi != g_psc_hi) g_last[1] = 0;
    R->vsc = gb_snap(0, gv_vsc, gs.vsc, g_vsc_hi * 4); R->vsc_hi = g_last_vsc_hi = g_vsc_hi;
    R->psc = gb_snap(1, gv_psc, gs.psc, g_psc_hi * 4); R->psc_hi = g_last_psc_hi = g_psc_hi;
    R->cb = gb_snap(2, gv_cb, &gs.cb, sizeof(GbIB) / 4);
    R->rs = gb_snap(3, gv_rs, gs.rs, GB_RS);
    R->samp = gb_snap(4, gv_samp, gs.samp, GB_SAMP * 16);
    if (!g_last[5] || g_lver[5] != gv_misc) {
        GbMisc *b = gb_alloc(sizeof(GbMisc));
        if (b && g_nmisc < GB_MAXREC) {
            *b = gs.m;
            for (i = 0; i < GB_TEX; i++) gb_ref(b->tex[i]);
            for (i = 0; i < 4; i++) gb_ref(b->st[i].vb);
            gb_ref(b->ib); gb_ref(b->decl); gb_ref(b->vs); gb_ref(b->ps);
            g_misc_list[g_nmisc++] = b; g_last[5] = b; g_lver[5] = gv_misc;
        } else g_last[5] = 0;
    }
    R->misc = (GbMisc *)g_last[5];
    if (!R->vsc || !R->psc || !R->cb || !R->rs || !R->samp || !R->misc) {
        static i32 logged; if (!logged) { logged = 1; log_line("gbuffer batching: out of storage; a G-buffer draw was skipped"); }
        return;
    }
    for (i = 0; i < 4; i++) {
        R->rt[i] = TOUCH(go.rt_s[i]) ? go.rt[i] : gs.rt[i];
        if (TOUCH(go.rt_s[i])) gb_learn_target(go.rt[i]);
    }
    R->type = type; R->bvi = bvi; R->minv = minv; R->numv = numv; R->start = start; R->prim = prim;
    g_nrec++;
}

/* end of OpenSauce's G-buffer part */
static void gb_section_end(void) {
    void *d = g_gb_dev; i32 i; void *p; float tmp[4];
    /* Direct3D effects put shaders (and maybe constants) back through a state block, which our hooks
       don't see: read back what OpenSauce touched */
    if (TOUCH(go.vs_s)) { p = 0; if (G_VS(d, &p) >= 0) { if (p != gs.m.vs) { gs.m.vs = p; gv_misc++; } gb_unref(p); } }
    if (TOUCH(go.ps_s)) { p = 0; if (G_PS(d, &p) >= 0) { if (p != gs.m.ps) { gs.m.ps = p; gv_misc++; } gb_unref(p); } }
    for (i = 0; i < go.vsc_n; i++) { u32 s = go.vsc_l[i]; if (G_VSCF(d, s, tmp, 1) >= 0 && !eq4(tmp, gs.vsc[s])) { cpyw(gs.vsc[s], tmp, 4); gv_vsc++; } }
    for (i = 0; i < go.psc_n; i++) { u32 s = go.psc_l[i]; if (G_PSCF(d, s, tmp, 1) >= 0 && !eq4(tmp, gs.psc[s])) { cpyw(gs.psc[s], tmp, 4); gv_psc++; } }
    if (TOUCH(go.cb_s)) {
        typedef i32(WINAPI * getc_t)(void *, u32, void *, u32);
        ((getc_t)VT(d, 97))(d, 0, gs.cb.vsci, 16); ((getc_t)VT(d, 99))(d, 0, gs.cb.vscb, 16);
        ((getc_t)VT(d, 112))(d, 0, gs.cb.psci, 16); ((getc_t)VT(d, 114))(d, 0, gs.cb.pscb, 16); gv_cb++;
    }
    /* switching render target 0 resets the viewport and scissor rectangle to the whole target:
       OpenSauce switched to its G-buffer and back, so do the same here */
    if (TOUCH(go.rt_s[0]) && gs.rt[0]) {
        void *rt = gs.rt[0];
        if (rt != g_rtsize_surf) {
            u32 desc[8] = {0, 0, 0, 0, 0, 0, 0, 0};
            if (((i32(WINAPI *)(void *, u32 *))VT(rt, 12))(rt, desc) >= 0) { g_rtsize_surf = rt; g_rtsize_w = desc[6]; g_rtsize_h = desc[7]; }
        }
        if (rt == g_rtsize_surf && g_rtsize_w && g_rtsize_h) {
            struct { u32 x, y, w, h; float mn, mx; } vp = {0, 0, g_rtsize_w, g_rtsize_h, 0.0f, 1.0f};
            struct { i32 l, t, r, b; } rc = {0, 0, (i32)g_rtsize_w, (i32)g_rtsize_h};
            ((i32(WINAPI *)(void *, const void *))VT(d, 47))(d, &vp);
            ((i32(WINAPI *)(void *, const void *))VT(d, 75))(d, &rc);
        }
    }
    g_rec = 0;
}

/* ---------- the hooks (state goes through; the shadow follows it) ---------- */
#define REC_ON (g_rec && !g_bsb)
static i32 WINAPI gb_setrs(void *d, u32 s, u32 v) {
    if (!g_bsb && s < GB_RS && gs.rs[s] != v) { gs.rs[s] = v; gv_rs++; }
    GB_CALL(57, i32(WINAPI *)(void *, u32, u32), (d, s, v));
}
static i32 WINAPI gb_settex(void *d, u32 s, void *t) {
    if (!g_bsb && s < GB_TEX) {
        if (t && g_nrec && !g_rec) { i32 i; for (i = 0; i < g_ngbtex; i++) if (g_gbtex[i] == t) { gb_flush("gbuffer-texture-bound"); break; } }
        if (gs.m.tex[s] != t) { gs.m.tex[s] = t; gv_misc++; }
    }
    GB_CALL(65, i32(WINAPI *)(void *, u32, void *), (d, s, t));
}
static i32 WINAPI gb_setsamp(void *d, u32 s, u32 t, u32 v) {
    if (!g_bsb && s < GB_SAMP && t < 16 && gs.samp[s][t] != v) { gs.samp[s][t] = v; gv_samp++; }
    GB_CALL(69, i32(WINAPI *)(void *, u32, u32, u32), (d, s, t, v));
}
static i32 WINAPI gb_setrt(void *d, u32 i, void *surf) {
    i32 r;
    if (i < 4 && !g_bsb) {
        if (g_rec) { go.rt_s[i] = g_gen; go.rt[i] = surf; return 0; }   /* held back */
        if (g_nrec) gb_flush("render-target");
    }
    if (i < 4 && !g_bsb) gs.rt[i] = surf;   /* the call below only fails for bad arguments */
    GB_CALL(37, i32(WINAPI *)(void *, u32, void *), (d, i, surf));
}
static i32 WINAPI gb_setdecl(void *d, void *p) {
    if (!g_bsb && (gs.m.fvf_last || gs.m.decl != p)) { gs.m.decl = p; gs.m.fvf_last = 0; gv_misc++; }
    GB_CALL(87, i32(WINAPI *)(void *, void *), (d, p));
}
static i32 WINAPI gb_setfvf(void *d, u32 f) {
    if (!g_bsb && (!gs.m.fvf_last || gs.m.fvf != f)) { gs.m.fvf = f; gs.m.fvf_last = 1; gv_misc++; }
    GB_CALL(89, i32(WINAPI *)(void *, u32), (d, f));
}
static i32 WINAPI gb_setvs(void *d, void *p) {
    if (!g_bsb) { if (g_rec) go.vs_s = g_gen; if (gs.m.vs != p) { gs.m.vs = p; gv_misc++; } }
    GB_CALL(92, i32(WINAPI *)(void *, void *), (d, p));
}
static i32 WINAPI gb_setps(void *d, void *p) {
    if (!g_bsb) { if (g_rec) go.ps_s = g_gen; if (gs.m.ps != p) { gs.m.ps = p; gv_misc++; } }
    GB_CALL(107, i32(WINAPI *)(void *, void *), (d, p));
}
static i32 WINAPI gb_setvscf(void *d, u32 s, const float *p, u32 n) {
    if (!g_bsb && p && s < GB_VSC) {
        u32 m = s + n > GB_VSC ? GB_VSC - s : n, i;
        if (!eqw(gs.vsc[s], p, m * 4)) { cpyw(gs.vsc[s], p, m * 4); gv_vsc++; }
        if (s + m > g_vsc_hi) g_vsc_hi = s + m;
        if (g_rec) for (i = s; i < s + m; i++) if (!TOUCH(go.vsc_s[i])) { go.vsc_s[i] = g_gen; go.vsc_l[go.vsc_n++] = (u16)i; }
    }
    GB_CALL(94, i32(WINAPI *)(void *, u32, const void *, u32), (d, s, p, n));
}
static i32 WINAPI gb_setpscf(void *d, u32 s, const float *p, u32 n) {
    if (!g_bsb && p && s < GB_PSC) {
        u32 m = s + n > GB_PSC ? GB_PSC - s : n, i;
        if (!eqw(gs.psc[s], p, m * 4)) { cpyw(gs.psc[s], p, m * 4); gv_psc++; }
        if (s + m > g_psc_hi) g_psc_hi = s + m;
        if (g_rec) for (i = s; i < s + m; i++) if (!TOUCH(go.psc_s[i])) { go.psc_s[i] = g_gen; go.psc_l[go.psc_n++] = (u16)i; }
    }
    GB_CALL(109, i32(WINAPI *)(void *, u32, const void *, u32), (d, s, p, n));
}
static void gb_cb_set(i32 *dst, const i32 *p, u32 s, u32 n, u32 per) {
    if (g_bsb || !p || s >= 16) return;
    if (s + n > 16) n = 16 - s;
    if (!eqw(dst + s * per, p, n * per)) { cpyw(dst + s * per, p, n * per); gv_cb++; }
    if (g_rec) go.cb_s = g_gen;
}
static i32 WINAPI gb_setvsci(void *d, u32 s, const i32 *p, u32 n) { gb_cb_set(&gs.cb.vsci[0][0], p, s, n, 4); GB_CALL(96, i32(WINAPI *)(void *, u32, const void *, u32), (d, s, p, n)); }
static i32 WINAPI gb_setpsci(void *d, u32 s, const i32 *p, u32 n) { gb_cb_set(&gs.cb.psci[0][0], p, s, n, 4); GB_CALL(111, i32(WINAPI *)(void *, u32, const void *, u32), (d, s, p, n)); }
static i32 WINAPI gb_setvscb(void *d, u32 s, const i32 *p, u32 n) { gb_cb_set(gs.cb.vscb, p, s, n, 1); GB_CALL(98, i32(WINAPI *)(void *, u32, const void *, u32), (d, s, p, n)); }
static i32 WINAPI gb_setpscb(void *d, u32 s, const i32 *p, u32 n) { gb_cb_set(gs.cb.pscb, p, s, n, 1); GB_CALL(113, i32(WINAPI *)(void *, u32, const void *, u32), (d, s, p, n)); }
static i32 WINAPI gb_setstream(void *d, u32 i, void *vb, u32 off, u32 stride) {
    if (!g_bsb && i < 4 && (gs.m.st[i].vb != vb || gs.m.st[i].off != off || gs.m.st[i].stride != stride)) { gs.m.st[i].vb = vb; gs.m.st[i].off = off; gs.m.st[i].stride = stride; gv_misc++; }
    GB_CALL(100, i32(WINAPI *)(void *, u32, void *, u32, u32), (d, i, vb, off, stride));
}
static i32 WINAPI gb_setidx(void *d, void *ib) {
    if (!g_bsb && gs.m.ib != ib) { gs.m.ib = ib; gv_misc++; }
    GB_CALL(104, i32(WINAPI *)(void *, void *), (d, ib));
}
static i32 WINAPI gb_dip(void *d, u32 t, i32 b, u32 mi, u32 nv, u32 st, u32 pc) {
    if (g_in_os && !g_bsb) {
        if (!g_dip_seen) {   /* Halo's own draw: made now; what follows is OpenSauce's G-buffer part */
            i32 r;
            void *f_ = g_depth[82] ? g_real[82] : gb_next[82];
            gb_pf_draw();
            if (!f_) { gb_loop(82); return 0; }
            g_dip_seen = 1; g_depth[82]++; r = ((i32(WINAPI *)(void *, u32, i32, u32, u32, u32, u32))f_)(d, t, b, mi, nv, st, pc); g_depth[82]--; g_gen++; if (!g_gen) g_gen = 1; go.vsc_n = go.psc_n = 0; g_rec = 1;
            return r;
        }
        if (g_rec) { gb_record(t, b, mi, nv, st, pc); return 0; }
    }
    gb_pf_draw();
    GB_CALL(82, i32(WINAPI *)(void *, u32, i32, u32, u32, u32, u32), (d, t, b, mi, nv, st, pc));
}
static i32 WINAPI gb_dp(void *d, u32 t, u32 sv, u32 pc) { gb_pf_draw(); GB_CALL(81, i32(WINAPI *)(void *, u32, u32, u32), (d, t, sv, pc)); }
static i32 WINAPI gb_dpup(void *d, u32 t, u32 pc, const void *v, u32 st) { gb_pf_draw(); GB_CALL(83, i32(WINAPI *)(void *, u32, u32, const void *, u32), (d, t, pc, v, st)); }
static i32 WINAPI gb_dipup(void *d, u32 t, u32 mi, u32 nv, u32 pc, const void *ix, u32 fmt, const void *v, u32 st) { gb_pf_draw(); GB_CALL(84, i32(WINAPI *)(void *, u32, u32, u32, u32, const void *, u32, const void *, u32), (d, t, mi, nv, pc, ix, fmt, v, st)); }
static i32 WINAPI gb_beginsb(void *d) { g_bsb = 1; GB_CALL(60, i32(WINAPI *)(void *), (d)); }
static i32 WINAPI gb_endsb(void *d, void **sb) { g_bsb = 0; GB_CALL(61, i32(WINAPI *)(void *, void **), (d, sb)); }

/* flush before anything that could read the G-buffer or change what stored draws rely on */
static i32 WINAPI gb_setds(void *d, void *s) { if (g_nrec) gb_flush("depth-buffer"); GB_CALL(39, i32(WINAPI *)(void *, void *), (d, s)); }
static i32 WINAPI gb_clear(void *d, u32 n, const void *r, u32 f, u32 c, float z, u32 s) {
    if (g_nrec) gb_flush("clear");
    gb_pf_mark(LBL_CLEAR);
    GB_CALL(43, i32(WINAPI *)(void *, u32, const void *, u32, u32, float, u32), (d, n, r, f, c, z, s));
}
static i32 WINAPI gb_stretch(void *d, void *a, const void *b, void *c, const void *e, u32 f) {
    if (g_nrec) gb_flush("stretchrect");
    gb_pf_mark(LBL_STRETCH);
    GB_CALL(34, i32(WINAPI *)(void *, void *, const void *, void *, const void *, u32), (d, a, b, c, e, f));
}
static i32 WINAPI gb_colorfill(void *d, void *s, const void *r, u32 c) { if (g_nrec) gb_flush("colorfill"); gb_pf_mark(LBL_FILL); GB_CALL(35, i32(WINAPI *)(void *, void *, const void *, u32), (d, s, r, c)); }
static i32 WINAPI gb_updsurf(void *d, void *a, const void *b, void *c, const void *e) { if (g_nrec) gb_flush("updatesurface"); GB_CALL(30, i32(WINAPI *)(void *, void *, const void *, void *, const void *), (d, a, b, c, e)); }
static i32 WINAPI gb_updtex(void *d, void *a, void *b) { if (g_nrec) gb_flush("updatetexture"); GB_CALL(31, i32(WINAPI *)(void *, void *, void *), (d, a, b)); }
static i32 WINAPI gb_getrtdata(void *d, void *a, void *b) { if (g_nrec) gb_flush("getrendertargetdata"); GB_CALL(32, i32(WINAPI *)(void *, void *, void *), (d, a, b)); }
static void gb_frame(void);
static i32 WINAPI gb_endscene(void *d) { g_bsb = 0; if (g_nrec) gb_flush("endscene"); GB_CALL(42, i32(WINAPI *)(void *), (d)); }
static i32 WINAPI gb_reset(void *d, void *pp) {
    i32 r;
    gb_release_all();
    if (g_sb) { gb_unref(g_sb); g_sb = 0; }
    gb_tm_release();
    g_ngbtex = 0; g_rtsize_surf = 0;
    {   void *f_ = g_depth[16] ? g_real[16] : gb_next[16];
        if (!f_) { gb_loop(16); return 0x8876086C; /* D3DERR_INVALIDCALL */ }
        g_depth[16]++; r = ((i32(WINAPI *)(void *, void *))f_)(d, pp); g_depth[16]--; }
    g_gb_shadow_ok = (r >= 0) ? gb_shadow_init(d) : 0;
    return r;
}
static void gb_frame(void);
__attribute__((used)) void gb_window_begin(void) { if (g_nrec) gb_flush("render-window"); gb_tm_window(); gb_frame(); }
__attribute__((used)) void gb_fp_begin(void) { if (g_nrec) gb_flush("first-person"); }
__attribute__((used)) static u32 g_fp_func = 0x495270;
/* the first-person weapon is drawn at the start of the object pass: draw the stored level
   G-buffer first, so the weapon covers it in the same order as without batching */
__attribute__((naked)) static void gb_fp_stub(void) {
    __asm__ volatile(
        "pushal\n\t"
        "pushfl\n\t"
        "call _gb_fp_begin\n\t"
        "popfl\n\t"
        "popal\n\t"
        "jmp *_g_fp_func\n\t");
}
__attribute__((naked)) static void gb_window_stub(void) {
    __asm__ volatile(
        "pushal\n\t"
        "pushfl\n\t"
        "call _gb_window_begin\n\t"
        "popfl\n\t"
        "popal\n\t"
        "pushl %ebx\n\t"                /* the six bytes we replaced */
        "pushl %ebp\n\t"
        "movl 0xc(%esp), %ebp\n\t"
        "jmp *_g_window_ret\n\t");
}

/* ---------- OpenSauce's two G-buffer call sites ---------- */
static i32 gb_ready(void);
static i32 gb_call(os_dip_t fn, void *d, u32 t, i32 b, u32 mi, u32 nv, u32 st, u32 pc) {
    i32 r;
    g_dg_calls++;
    if (d != g_gb_dev) g_dg_dev++;
    if (g_in_os || d != g_gb_dev || !gb_ready()) {
        long long t0 = 0, t1 = 0;
        g_dg_notready++;
        if (!g_tm_cfg) return fn(d, t, b, mi, nv, st, pc);
        QueryPerformanceCounter(&t0); r = fn(d, t, b, mi, nv, st, pc); QueryPerformanceCounter(&t1);
        g_cpu_os += t1 - t0; return r;
    }
    if (g_bsb) g_dg_bsb++;
    {   long long t0 = 0, t1 = 0;
        if (g_tm_cfg) QueryPerformanceCounter(&t0);
        g_in_os = 1; g_dip_seen = 0; g_rec = 0;
        r = fn(d, t, b, mi, nv, st, pc);
        if (g_rec) { gb_section_end(); g_dg_sections++; }
        if (g_tm_cfg) { QueryPerformanceCounter(&t1); if (g_dip_seen) { g_cpu_os_gb += t1 - t0; g_cpu_os_n++; } }
    }
    g_in_os = 0; g_rec = 0;
    return r;
}
static i32 WINAPI gb_site_struct(void *d, u32 t, i32 b, u32 mi, u32 nv, u32 st, u32 pc) { return gb_call(g_os_struct, d, t, b, mi, nv, st, pc); }
static i32 WINAPI gb_site_object(void *d, u32 t, i32 b, u32 mi, u32 nv, u32 st, u32 pc) { return gb_call(g_os_object, d, t, b, mi, nv, st, pc); }

/* ---------- installing ---------- */
static void *gb_fn[120];
static const u8 g_gb_slots[] = {16, 30, 31, 32, 34, 35, 37, 39, 42, 43, 57, 60, 61, 65, 69, 81, 82, 83, 84, 87, 89, 92, 94, 96, 98, 100, 104, 107, 109, 111, 113};
#define GB_NSLOTS ((i32)sizeof g_gb_slots)
static void gb_fill_fns(void) {
    gb_fn[16] = (void *)gb_reset; gb_fn[30] = (void *)gb_updsurf; gb_fn[31] = (void *)gb_updtex;
    gb_fn[32] = (void *)gb_getrtdata; gb_fn[34] = (void *)gb_stretch; gb_fn[35] = (void *)gb_colorfill; gb_fn[37] = (void *)gb_setrt;
    gb_fn[39] = (void *)gb_setds; gb_fn[42] = (void *)gb_endscene; gb_fn[43] = (void *)gb_clear; gb_fn[57] = (void *)gb_setrs;
    gb_fn[60] = (void *)gb_beginsb; gb_fn[61] = (void *)gb_endsb; gb_fn[65] = (void *)gb_settex; gb_fn[69] = (void *)gb_setsamp;
    gb_fn[81] = (void *)gb_dp; gb_fn[82] = (void *)gb_dip; gb_fn[83] = (void *)gb_dpup; gb_fn[84] = (void *)gb_dipup; gb_fn[87] = (void *)gb_setdecl; gb_fn[89] = (void *)gb_setfvf; gb_fn[92] = (void *)gb_setvs;
    gb_fn[94] = (void *)gb_setvscf; gb_fn[96] = (void *)gb_setvsci; gb_fn[98] = (void *)gb_setvscb; gb_fn[100] = (void *)gb_setstream;
    gb_fn[104] = (void *)gb_setidx; gb_fn[107] = (void *)gb_setps; gb_fn[109] = (void *)gb_setpscf; gb_fn[111] = (void *)gb_setpsci;
    gb_fn[113] = (void *)gb_setpscb;
}
/* the DLL's own hooks for texture, sampler and pixel-constant calls sit in front of ours */
static void *gb_outer_hook(i32 slot) {
    if (slot == 65) return (void *)hook_set_texture;
    if (slot == 69) return g_aniso ? (void *)hook_set_sampler : NULL;
    if (slot == 109) return (void *)hook_set_psconst;
    return NULL;
}
static void *gb_outer_next(i32 slot) {
    if (slot == 65) return (void *)g_orig_set_texture;
    if (slot == 69) return (void *)g_orig_set_sampler;
    if (slot == 109) return (void *)g_orig_set_psconst;
    return NULL;
}
static i32 gb_slot_ok(void **vt, i32 s) {
    void *outer = gb_outer_hook(s);
    if (vt[s] == gb_fn[s]) return 1;
    return outer && vt[s] == outer && gb_outer_next(s) == gb_fn[s];
}
static i32 gb_ready(void) {
    i32 i; void **vt;
    if (!g_gb_cfg || !g_gb_on || g_gb_disabled || !g_gb_shadow_ok || !g_gb_dev || !g_recs || g_flushing) return 0;
    vt = *(void ***)g_gb_dev;
    for (i = 0; i < GB_NSLOTS; i++) if (!gb_slot_ok(vt, g_gb_slots[i])) { g_dg_slot = g_gb_slots[i]; return 0; }
    return 1;
}
static void gb_install_sites(void) {
    static const u8 win[7] = {0x53, 0x55, 0x8b, 0x6c, 0x24, 0x0c, 0x56};
    u8 *base = (u8 *)GetModuleHandleA("dinput8.dll"); u32 size = 0, a1 = 0x51FB58u, a2 = 0x51FDD6u, t1, t2; u8 b[5]; char line[200];
    g_gb_sites_done = 1;
    if (base && *(u16 *)base == 0x5A4D) size = *(u32 *)(base + *(u32 *)(base + 0x3C) + 0x50);
    if (!base || !size || ((u8 *)a1)[0] != 0xE8 || ((u8 *)a2)[0] != 0xE8) { log_line("gbuffer batching: OpenSauce's G-buffer is not hooked in this game; batching off"); g_gb_disabled = 1; return; }
    t1 = a1 + 5 + *(u32 *)(a1 + 1); t2 = a2 + 5 + *(u32 *)(a2 + 1);
    if (t1 < (u32)base || t1 >= (u32)base + size || t2 < (u32)base || t2 >= (u32)base + size) { log_line("gbuffer batching: the G-buffer calls do not lead into OpenSauce (another mod?); batching off"); g_gb_disabled = 1; return; }
    g_os_struct = (os_dip_t)t1; g_os_object = (os_dip_t)t2;
    b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)gb_site_struct - (a1 + 5)); if (!write_bytes(a1, b, 5)) { g_gb_disabled = 1; return; }
    b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)gb_site_object - (a2 + 5)); if (!write_bytes(a2, b, 5)) { g_gb_disabled = 1; return; }
    if (match(0x51ae70u, win, sizeof win)) jmp_patch(0x51ae70u, (void *)gb_window_stub, 6);
    else log_line("gbuffer batching: render-window start is patched by something else; relying on Clear to flush");
    if (((u8 *)0x512298u)[0] == 0xE8 && 0x512298u + 5 + *(u32 *)0x512299u == 0x495270u) {
        b[0] = 0xE8; *(i32 *)(b + 1) = (i32)((u32)gb_fp_stub - (0x512298u + 5)); write_bytes(0x512298u, b, 5);
    } else log_line("gbuffer batching: first-person weapon call is patched by something else; left alone");
    line[0] = 0; scat(line, "gbuffer batching: on (OpenSauce level "); scat_hex(line, t1); scat(line, ", objects "); scat_hex(line, t2);
    scat(line, "), toggle key "); scat_int(line, g_gb_key); log_line(line);
}
static void gb_hook(void *dev) {
    void **vt; i32 i, changed = 0;
    if (!g_gb_cfg || g_gb_disabled || !dev || g_in_os || g_flushing) return;
    if (!gb_fn[82]) gb_fill_fns();
    if (!g_recs) {
        g_recs = (GbRec *)mem_alloc(GB_MAXREC * sizeof(GbRec));
        g_arena = (u8 *)mem_alloc(GB_ARENA);
        if (!g_recs || !g_arena) { log_line("gbuffer batching: not enough memory; batching off"); g_gb_disabled = 1; return; }
    }
    if (dev != g_gb_dev) { if (g_gb_dev) gb_release_all(); g_gb_dev = dev; g_sb = 0; g_gb_shadow_ok = 0; g_ngbtex = 0; g_rtsize_surf = 0; }
    vt = *(void ***)dev;
    if (!g_d3d9_lo) {
        u8 *m = (u8 *)GetModuleHandleA("d3d9.dll");
        if (m && *(u16 *)m == 0x5A4D) { g_d3d9_lo = (u32)m; g_d3d9_hi = (u32)m + *(u32 *)(m + *(u32 *)(m + 0x3C) + 0x50); }
        else g_d3d9_lo = 1;
        for (i = 0; i < 120; i++) if ((u32)vt[i] >= g_d3d9_lo && (u32)vt[i] < g_d3d9_hi) g_real[i] = vt[i];
    }
    for (i = 0; i < GB_NSLOTS; i++) {
        i32 s = g_gb_slots[i]; void *outer = gb_outer_hook(s); u32 old;
        if (gb_slot_ok(vt, s)) continue;
        if (outer && vt[s] == outer) {
            /* the DLL's own hook is in place but leads past us: put us behind it */
            if (gb_outer_next(s) && (u32)gb_outer_next(s) >= g_d3d9_lo && (u32)gb_outer_next(s) < g_d3d9_hi) g_real[s] = gb_outer_next(s);
            if (s == 65) { gb_next[s] = (void *)g_orig_set_texture; g_orig_set_texture = (pfnSetTexture)gb_fn[s]; }
            else if (s == 69) { gb_next[s] = (void *)g_orig_set_sampler; g_orig_set_sampler = (pfnSetSamplerState)gb_fn[s]; g_orig_sampler_fn_ptr = gb_fn[s]; }
            else { gb_next[s] = (void *)g_orig_set_psconst; g_orig_set_psconst = (pfnSetPSConstF)gb_fn[s]; g_orig_psconst_ptr = gb_fn[s]; }
            changed = 1; continue;
        }
        if (!VirtualProtect(&vt[s], 4, 0x40, &old)) { log_line("gbuffer batching: could not hook Direct3D; batching off"); g_gb_disabled = 1; return; }
        gb_next[s] = vt[s]; vt[s] = gb_fn[s];
        if ((u32)gb_next[s] >= g_d3d9_lo && (u32)gb_next[s] < g_d3d9_hi) g_real[s] = gb_next[s];
        VirtualProtect(&vt[s], 4, old, &old);
        changed = 1;
    }
    if (changed || !g_gb_shadow_ok) {
        g_bsb = 0;
        if (g_nrec) gb_release_all();
        g_gb_shadow_ok = gb_shadow_init(dev);
        if (!g_gb_shadow_ok) { log_line("gbuffer batching: could not read Direct3D's state; batching off"); g_gb_disabled = 1; return; }
        if (g_gb_vt) log_line("gbuffer batching: Direct3D hooks re-applied");
        g_gb_vt = vt;
    }
    if (!g_gb_sites_done) gb_install_sites();
}
static void gb_setup(void) {
    g_gb_cfg = GetPrivateProfileIntA("gbuffer", "batching", 1, g_ini);
    g_gb_key = GetPrivateProfileIntA("gbuffer", "toggle_key", 111, g_ini);
    g_gb_log_every = GetPrivateProfileIntA("gbuffer", "log_every_frames", 0, g_ini);
    g_tm_cfg = GetPrivateProfileIntA("gbuffer", "timing", 0, g_ini);
    g_pf_cfg = GetPrivateProfileIntA("gbuffer", "gpu_profile", 0, g_ini);
    if (!g_gb_cfg) log_line("gbuffer batching: off (ini)");
}
static void gb_frame(void) {
    {   u32 now = GetTickCount(), on = (g_gb_on && !g_gb_disabled) ? 1 : 0;
        if (g_ft_last && now - g_ft_last < 1000) { g_ft_ms[on] += now - g_ft_last; g_ft_n[on]++; }
        g_ft_last = now; }
    g_st_frames++;
    if (!g_dg_done && ++g_dg_frames >= 600) {
        char line[400]; g_dg_done = 1; line[0] = 0;
        scat(line, "gbuffer batching check after 600 frames: OpenSauce G-buffer calls "); scat_int(line, (i32)g_dg_calls);
        scat(line, ", passed through "); scat_int(line, (i32)g_dg_notready); scat(line, " (other device "); scat_int(line, (i32)g_dg_dev);
        scat(line, ", last missing hook slot "); scat_int(line, (i32)g_dg_slot); scat(line, "), G-buffer parts stored "); scat_int(line, (i32)g_dg_sections);
        scat(line, ", state-block recording seen "); scat_int(line, (i32)g_dg_bsb); scat(line, ", on="); scat_int(line, g_gb_on);
        scat(line, " disabled="); scat_int(line, g_gb_disabled); scat(line, " shadow="); scat_int(line, g_gb_shadow_ok);
        log_line(line);
    }
    if (g_st_reason_frames < 2 && g_frame_fl) {
        char line[480]; line[0] = 0; scat(line, "gbuffer batching: one frame's batches were drawn at: "); scat(line, g_st_first_reasons); log_line(line);
        g_st_first_reasons[0] = 0; g_st_reason_frames++;
    }
    g_frame_fl = 0;
    if (g_gb_key) {
        i32 down = (GetAsyncKeyState(g_gb_key) & 0x8000) != 0;
        if (down && !g_gb_key_down) { g_gb_on = !g_gb_on; log_line(g_gb_on ? "gbuffer batching: switched ON (key)" : "gbuffer batching: switched OFF (key) - OpenSauce's own way"); }
        g_gb_key_down = down;
    }
    if (g_gb_log_every > 0 && g_st_frames >= (u32)g_gb_log_every) {
        char line[400]; line[0] = 0; scat(line, "gbuffer batching: last "); scat_int(line, (i32)g_st_frames);
        scat(line, " frames: "); scat_int(line, (i32)(g_st_recs / g_st_frames)); scat(line, " G-buffer draws/frame in ");
        scat_int(line, (i32)((g_st_flushes * 10) / g_st_frames)); scat(line, "/10 batches/frame");
        if (g_ft_n[1]) { scat(line, "; batching ON "); scat_int(line, (i32)(g_ft_n[1] * 1000 / (g_ft_ms[1] ? g_ft_ms[1] : 1))); scat(line, " fps ("); scat_int(line, (i32)g_ft_n[1]); scat(line, " frames)"); }
        if (g_tm_cfg && !g_tm_off && g_qpf) {
            long long now = 0; QueryPerformanceCounter(&now);
            if (g_tm_wall0 && now > g_tm_wall0) {
                char t[460]; double wall_s = (double)(now - g_tm_wall0) / (double)g_qpf;
                t[0] = 0; scat(t, "gbuffer timing per second of play: ");
                if (g_gpu_freq) {
                    double f = (double)(long long)g_gpu_freq;
                    double gb_ms = (double)(long long)g_gpu_ticks[0] * 1000.0 / f, win_ms = (double)(long long)g_gpu_ticks[1] * 1000.0 / f;
                    scat(t, "graphics card busy "); scat_int(t, (i32)(win_ms / wall_s)); scat(t, " ms, of which drawing the G-buffer batches ");
                    scat_int(t, (i32)(gb_ms / wall_s)); scat(t, " ms ("); scat_int(t, g_gpu_n[0] ? (i32)(gb_ms * 10.0 / (double)g_gpu_n[0]) : 0); scat(t, "/10 ms per batch)");
                } else scat(t, "graphics card timer not ready");
                scat(t, "; processor time in OpenSauce's G-buffer code "); scat_int(t, (i32)((double)(g_cpu_os_gb + g_cpu_os) * 1000.0 / (double)g_qpf / wall_s)); scat(t, " ms");
                log_line(t);
            }
            g_tm_wall0 = now; g_gpu_ticks[0] = g_gpu_ticks[1] = 0; g_gpu_n[0] = g_gpu_n[1] = 0; g_cpu_os = g_cpu_os_gb = 0; g_cpu_os_n = 0;
        }
        if (g_ft_n[0]) { scat(line, "; batching OFF "); scat_int(line, (i32)(g_ft_n[0] * 1000 / (g_ft_ms[0] ? g_ft_ms[0] : 1))); scat(line, " fps ("); scat_int(line, (i32)g_ft_n[0]); scat(line, " frames)"); }
        log_line(line); g_st_logs++;
        g_st_frames = g_st_recs = g_st_flushes = 0; g_ft_ms[0] = g_ft_ms[1] = g_ft_n[0] = g_ft_n[1] = 0;
    }
}
