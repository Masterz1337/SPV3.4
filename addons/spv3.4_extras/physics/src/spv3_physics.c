/* ======================================================================
 *  spv3_physics.dll - Box3D ragdolls for SPV3 (Halo CE 1.0.10 + OpenSauce)
 *
 *  Loaded by spv3.4_extras.dll, which reads Halo's memory and calls the small
 *  C API at the bottom. This file holds no Halo addresses of its own except the
 *  layout of the level collision data it is handed.
 *
 *  Ragdoll construction (bodies from rig hulls, joint types, limits, springs,
 *  frictions) follows the Halo 1 MCC Box3D Physics Mod by jojoxdk and contributors
 *  (MIT licence), rewritten in C for Halo CE PC.
 * ====================================================================== */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include "box3d/box3d.h"
#include "box3d/math_functions.h"

#define SP_API __declspec(dllexport)
typedef struct {
    const char *name; int parent, joint; float vector_range; float hinge_axis[3]; float hinge_lower, hinge_upper;
    int hinge_child; float hinge_bind_bend; unsigned sem; int first_point, point_count;
} SpRigNode;
typedef struct { const char *path; int family, root, first_node, node_count; float limp_radius; } SpRig;
#include "rigs.inc"

/* rigs in use: the MCC mod's (from rigs.inc) followed by ones built from a character's own skeleton */
typedef struct {
    const char *path; int family, root, node_count, autorig;
    const SpRigNode *nodes; const float (*pts)[3];
} RtRig;
#define SP_MAX_RIGS 128
static RtRig g_rt[SP_MAX_RIGS];
static int g_rt_count;
static void rigs_init(void) {
    int r;
    if (g_rt_count) return;
    for (r = 0; r < SP_RIG_COUNT; r++) {
        g_rt[r].path = g_rigs[r].path; g_rt[r].family = g_rigs[r].family; g_rt[r].root = g_rigs[r].root;
        g_rt[r].node_count = g_rigs[r].node_count; g_rt[r].nodes = &g_rig_nodes[g_rigs[r].first_node];
        g_rt[r].pts = g_rig_points; g_rt[r].autorig = 0;
    }
    g_rt_count = SP_RIG_COUNT;
}

enum { F_CREWMAN = 1, F_CYBORG, F_ELITE, F_CARRIER, F_FLOOD_ELITE, F_FLOOD_HUMAN, F_GRUNT, F_HUNTER, F_JACKAL, F_MARINE, F_ARMORED, F_SLUG };
enum { S_LEG = 1, S_LEFT = 2, S_RIGHT = 4, S_LOWERLEG = 8, S_ACCESSORY = 16, S_KNEE = 32, S_ELBOW = 64, S_HIP = 128,
       S_ANKLE = 256, S_NECK = 512, S_WRIST = 1024, S_SACK = 2048, S_FLAP = 4096 };
enum { J_BALL = 1, J_HINGE = 2, J_FIXED = 4 };

#define SP_MAX_NODES 64
#define SP_MAX_RAGDOLLS 64
typedef void(__cdecl *sp_log_fn)(const char *);
static sp_log_fn g_log;
static void logf_(const char *fmt, ...) {
    char b[300]; va_list a; if (!g_log) return; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a); g_log(b);
}

/* settings (the MCC mod's defaults) */
static float g_surface_friction = 0.8f, g_neck_friction = 0.1f, g_wrist_friction = 0.35f;
static float g_gravity = -4.0f, g_max_speed = 40.0f;
static int g_substeps = 4;
static float g_body_density = 11700.0f;    /* kg per cubic world unit: a marine weighs about 80 kg */
static float g_spawn_mass_scale = 1.0f;
static float g_loose = 1.0f;              /* ragdoll looseness: 1 = MCC mod feel; higher = wider joint limits, less joint friction, softer springs */   /* per-body weight multiplier, set by the caller before sp_spawn */
static float g_prop_density = 22600.0f;    /* 800 kg per cubic metre */

typedef struct {
    int used, rig, n, settled;
    int body_for_node[SP_MAX_NODES];
    b3BodyId bodies[SP_MAX_NODES];
    b3Transform local[SP_MAX_NODES];   /* node relative to its parent node at death (for bone-only nodes) */
    float scale[SP_MAX_NODES];
    int quiet_ticks;
    b3Transform root_init;
    float mass;
} SpRagdoll;
static SpRagdoll g_rd[SP_MAX_RAGDOLLS];
static b3WorldId g_world;
static int g_world_ok;
static b3BodyId g_level_body; static b3MeshData *g_level_mesh; static const void *g_level_src; static int g_level_ok;

/* ---- math helpers ---- */
static b3Quat quat_from_axes(b3Vec3 x, b3Vec3 y, b3Vec3 z) {   /* columns of a rotation matrix */
    b3Quat q; float t = x.x + y.y + z.z;
    if (t > 0) { float s = sqrtf(t + 1.0f) * 2; q.s = 0.25f * s; q.v.x = (y.z - z.y) / s; q.v.y = (z.x - x.z) / s; q.v.z = (x.y - y.x) / s; }
    else if (x.x > y.y && x.x > z.z) { float s = sqrtf(1.0f + x.x - y.y - z.z) * 2; q.s = (y.z - z.y) / s; q.v.x = 0.25f * s; q.v.y = (y.x + x.y) / s; q.v.z = (z.x + x.z) / s; }
    else if (y.y > z.z) { float s = sqrtf(1.0f + y.y - x.x - z.z) * 2; q.s = (z.x - x.z) / s; q.v.x = (y.x + x.y) / s; q.v.y = 0.25f * s; q.v.z = (z.y + y.z) / s; }
    else { float s = sqrtf(1.0f + z.z - x.x - y.y) * 2; q.s = (x.y - y.x) / s; q.v.x = (z.x + x.z) / s; q.v.y = (z.y + y.z) / s; q.v.z = 0.25f * s; }
    return b3NormalizeQuat(q);
}
static b3Quat frame_from_z(b3Vec3 z) {     /* a rotation whose local Z points along z */
    b3Vec3 x, y, ref; z = b3Normalize(z);
    ref = fabsf(z.z) < 0.9f ? (b3Vec3){0, 0, 1} : (b3Vec3){1, 0, 0};
    x = b3Normalize(b3Cross(ref, z)); y = b3Cross(z, x);
    return quat_from_axes(x, y, z);
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
/* Halo node matrix: [scale, forward(3), left(3), up(3), position(3)] */
static b3Transform from_halo(const float *m) {
    b3Transform t; t.p = (b3Vec3){m[10], m[11], m[12]};
    t.q = quat_from_axes((b3Vec3){m[1], m[2], m[3]}, (b3Vec3){m[4], m[5], m[6]}, (b3Vec3){m[7], m[8], m[9]});
    return t;
}
static void to_halo(b3Transform t, float scale, float *m) {
    b3Vec3 x = b3RotateVector(t.q, (b3Vec3){1, 0, 0}), y = b3RotateVector(t.q, (b3Vec3){0, 1, 0}), z = b3RotateVector(t.q, (b3Vec3){0, 0, 1});
    m[0] = scale; m[1] = x.x; m[2] = x.y; m[3] = x.z; m[4] = y.x; m[5] = y.y; m[6] = y.z; m[7] = z.x; m[8] = z.y; m[9] = z.z;
    m[10] = t.p.x; m[11] = t.p.y; m[12] = t.p.z;
}
static b3Transform inv_mul(b3Transform a, b3Transform b) {   /* a^-1 * b */
    b3Transform r; r.q = b3InvMulQuat(a.q, b.q); r.p = b3InvRotateVector(a.q, b3Sub(b.p, a.p)); return r;
}
static b3Transform mul(b3Transform a, b3Transform b) {
    b3Transform r; r.q = b3MulQuat(a.q, b.q); r.p = b3Add(b3RotateVector(a.q, b.p), a.p); return r;
}

/* ---- world ---- */
static int ensure_world(void) {
    b3WorldDef d;
    if (g_world_ok) return 1;
    d = b3DefaultWorldDef();
    d.gravity = (b3Vec3){0, 0, g_gravity};
    d.enableSleep = true;
    d.enableContinuous = true;
    d.workerCount = 1;
    g_world = b3CreateWorld(&d);
    if (B3_IS_NULL(g_world)) { logf_("physics: Box3D refused to create a world"); return 0; }
    b3World_SetMaximumLinearSpeed(g_world, g_max_speed);
    g_world_ok = 1;
    return 1;
}

/* Halo CE collision BSP (tag data): 8 reflexives of {count, address, definition} */
typedef struct { int32_t count; void *address; uint32_t def; } Reflexive;
typedef struct { int32_t plane, first_edge; uint8_t flags; int8_t breakable; int16_t material; } CollSurface;
typedef struct { int32_t start, end, forward, reverse, left, right; } CollEdge;
typedef struct { float x, y, z; int32_t first_edge; } CollVertex;

/* Turns a Halo collision BSP (the level's, or one node of an object's collision model) into a Box3D mesh. */
static b3MeshData *build_bsp_mesh(const void *collision_bsp, int *tri_out, int *flipped_out) {
    const Reflexive *r = (const Reflexive *)collision_bsp;
    const CollSurface *surf; const CollEdge *edge; const CollVertex *vert;
    int ns, ne, nv, np, s, i, tri = 0, cap, flip, flipped = 0; const float *planes; b3Vec3 *verts; int32_t *idx; int poly[256];
    b3MeshDef md; b3MeshData *mesh;
    *tri_out = 0; if (flipped_out) *flipped_out = 0;
    if (!collision_bsp) return NULL;
    surf = (const CollSurface *)r[5].address; ns = r[5].count;
    edge = (const CollEdge *)r[6].address; ne = r[6].count;
    vert = (const CollVertex *)r[7].address; nv = r[7].count;
    planes = (const float *)r[1].address; np = r[1].count;
    if (!surf || !edge || !vert || ns <= 0 || ne <= 0 || nv < 3 || ns > 200000 || ne > 600000 || nv > 400000) return NULL;
    verts = malloc(sizeof(b3Vec3) * nv);
    cap = ne * 3 + 16; idx = malloc(sizeof(int32_t) * cap);
    if (!verts || !idx) { free(verts); free(idx); return NULL; }
    for (i = 0; i < nv; i++) verts[i] = (b3Vec3){vert[i].x, vert[i].y, vert[i].z};
    for (s = 0; s < ns; s++) {
        int e = surf[s].first_edge, n = 0, steps, closed = 0;
        if (e < 0 || e >= ne) continue;
        for (steps = 0; steps < ne && n < 256; steps++) {
            const CollEdge *E = &edge[e]; int v;
            if (E->left == s) { v = E->start; e = E->forward; }
            else if (E->right == s) { v = E->end; e = E->reverse; }
            else break;
            if (v < 0 || v >= nv || e < 0 || e >= ne) break;
            poly[n++] = v;
            if (e == surf[s].first_edge) { closed = 1; break; }
        }
        if (!closed || n < 3) continue;
        flip = 0;
        if (planes) {
            int pi = surf[s].plane & 0x7fffffff; b3Vec3 pn, a, b, c;
            if (pi < np) {
                pn = (b3Vec3){planes[pi * 4], planes[pi * 4 + 1], planes[pi * 4 + 2]};
                if (surf[s].plane < 0) pn = b3MulSV(-1, pn);
                a = verts[poly[0]]; b = verts[poly[1]]; c = verts[poly[2]];
                for (i = 2; i < n && b3LengthSquared(b3Cross(b3Sub(b, a), b3Sub(c, a))) < 1e-10f; i++) c = verts[poly[i]];
                if (b3Dot(b3Cross(b3Sub(b, a), b3Sub(c, a)), pn) < 0) { flip = 1; flipped++; }
            }
        }
        for (i = 1; i + 1 < n; i++) {
            if (tri * 3 + 3 > cap) break;
            idx[tri * 3] = poly[0]; idx[tri * 3 + 1] = poly[flip ? i + 1 : i]; idx[tri * 3 + 2] = poly[flip ? i : i + 1]; tri++;
        }
    }
    mesh = NULL;
    if (tri > 0) {
        memset(&md, 0, sizeof md);
        md.vertices = verts; md.indices = idx; md.vertexCount = nv; md.triangleCount = tri;
        md.weldVertices = false; md.useMedianSplit = false; md.identifyEdges = true;
        mesh = b3CreateMesh(&md, NULL, 0);
    }
    free(verts); free(idx);
    *tri_out = tri; if (flipped_out) *flipped_out = flipped;
    return mesh;
}

/* ---- level mesh cache ----
   Building a level's mesh takes a few tens of milliseconds, which shows as a hitch when a map or
   BSP loads. A background thread reads every map in the maps folder once, builds the mesh for
   each of its BSPs and saves it in the cache folder, named by a hash of the collision data.
   When a BSP loads, its mesh is read from the cache instead of being built. */
void *b3Alloc(size_t size);
uint32_t b3Hash(uint32_t hash, const uint8_t *data, int count);
bool b3IsValidMesh(const b3MeshData *meshData);
typedef struct { uint32_t attr, ct[2], at[2], wt[2], size_hi, size_lo, r0, r1; char name[260]; char alt[14]; } FindData;
__declspec(dllimport) void *__stdcall FindFirstFileA(const char *, FindData *);
__declspec(dllimport) int __stdcall FindNextFileA(void *, FindData *);
__declspec(dllimport) int __stdcall FindClose(void *);
__declspec(dllimport) int __stdcall CreateDirectoryA(const char *, void *);
__declspec(dllimport) void *__stdcall CreateThread(void *, size_t, unsigned long(__stdcall *)(void *), void *, unsigned long, unsigned long *);
__declspec(dllimport) int __stdcall SetThreadPriority(void *, int);
__declspec(dllimport) int __stdcall CloseHandle(void *);
__declspec(dllimport) int __stdcall MoveFileExA(const char *, const char *, unsigned long);
__declspec(dllimport) void __stdcall Sleep(unsigned long);
static char g_cache_dir[300], g_maps_dir[300], g_hull_out_name[260];
static volatile int g_cache_state;            /* 0 idle, 1 working, 2 done */
static volatile int g_cache_maps, g_cache_built, g_cache_had, g_cache_skipped, g_cache_logged;
static volatile char g_cache_current[64];
typedef struct { uint32_t magic, version, hash, ns, ne, nv, bytes; } CacheHead;
#define CACHE_MAGIC 0x33425053u   /* "SPB3" */
#define CACHE_VERSION 1


/* ---- shapes of render models, for objects with no collision model ----
   key = hash of the model tag path (lower case) and its node checksum */
typedef struct { uint32_t key; int n; float *pts; } HullRec;
#define SP_MAX_HULLS 16384
static HullRec g_hulls[SP_MAX_HULLS];
static volatile int g_hull_count;
SP_API uint32_t sp_hull_key(const char *path, uint32_t checksum) {
    uint32_t h = 2166136261u; for (; *path; path++) { char c = *path; if (c >= 'A' && c <= 'Z') c += 32; h = (h ^ (uint8_t)c) * 16777619u; }
    return h ^ (checksum * 0x9E3779B1u);
}
static int hull_find(uint32_t key, const float **pts) {
    int i, n = g_hull_count;
    for (i = 0; i < n; i++) if (g_hulls[i].key == key) { *pts = g_hulls[i].pts; return g_hulls[i].n; }
    return 0;
}
static void hull_add(uint32_t key, const float *pts, int n) {   /* background thread only */
    float *copy; const float *dummy;
    if (g_hull_count >= SP_MAX_HULLS || n < 4 || hull_find(key, &dummy)) return;
    if (!(copy = malloc(n * 12))) return;
    memcpy(copy, pts, n * 12);
    g_hulls[g_hull_count].key = key; g_hulls[g_hull_count].n = n; g_hulls[g_hull_count].pts = copy;
    g_hull_count = g_hull_count + 1;   /* published last */
}
/* keep the points that stick out furthest in 96 directions (at most 96 points) */
static int extreme_points(const float *v, int n, float *out) {
    int d, i, m = 0, best[96];
    for (d = 0; d < 96; d++) {
        float y = 1.0f - 2.0f * (d + 0.5f) / 96.0f, r = sqrtf(1.0f - y * y), a = d * 2.39996323f, dx = (float)cos(a) * r, dz = (float)sin(a) * r, bv = -1e30f; int bi = 0;
        for (i = 0; i < n; i++) { float p = v[i * 3] * dx + v[i * 3 + 1] * y + v[i * 3 + 2] * dz; if (p > bv) { bv = p; bi = i; } }
        best[d] = bi;
    }
    for (d = 0; d < 96; d++) {
        int k, dup = 0; for (k = 0; k < d; k++) if (best[k] == best[d]) dup = 1;
        if (!dup) { out[m * 3] = v[best[d] * 3]; out[m * 3 + 1] = v[best[d] * 3 + 1]; out[m * 3 + 2] = v[best[d] * 3 + 2]; m++; }
    }
    return m;
}

static uint32_t bsp_hash(const Reflexive *r) {
    uint32_t h = 5381; int c[4];
    c[0] = r[1].count; c[1] = r[5].count; c[2] = r[6].count; c[3] = r[7].count;
    h = b3Hash(h, (const uint8_t *)c, sizeof c);
    if (r[1].address) h = b3Hash(h, r[1].address, r[1].count * 16);
    h = b3Hash(h, r[5].address, r[5].count * 12);
    h = b3Hash(h, r[6].address, r[6].count * 24);
    h = b3Hash(h, r[7].address, r[7].count * 16);
    return h;
}
static void cache_name(char *out, uint32_t h) {
    static const char hx[] = "0123456789abcdef"; int i, n = (int)strlen(g_cache_dir);
    memcpy(out, g_cache_dir, n); out += n;
    for (i = 7; i >= 0; i--) *out++ = hx[(h >> (i * 4)) & 15];
    memcpy(out, ".b3m", 5);
}
static b3MeshData *cache_load(uint32_t h, const Reflexive *r) {
    char path[340]; FILE *f; CacheHead ch; b3MeshData *m;
    if (!g_cache_dir[0]) return NULL;
    cache_name(path, h);
    if (!(f = fopen(path, "rb"))) return NULL;
    if (fread(&ch, sizeof ch, 1, f) != 1 || ch.magic != CACHE_MAGIC || ch.version != CACHE_VERSION || ch.hash != h ||
        ch.ns != (uint32_t)r[5].count || ch.ne != (uint32_t)r[6].count || ch.nv != (uint32_t)r[7].count || ch.bytes < sizeof(b3MeshData) || ch.bytes > 256u << 20) { fclose(f); return NULL; }
    m = b3Alloc(ch.bytes);
    if (!m) { fclose(f); return NULL; }
    if (fread(m, 1, ch.bytes, f) != ch.bytes || (uint32_t)m->byteCount != ch.bytes || !b3IsValidMesh(m)) { fclose(f); b3DestroyMesh(m); return NULL; }
    fclose(f);
    return m;
}
static void cache_save(uint32_t h, const Reflexive *r, const b3MeshData *m) {
    char path[340], tmp[350]; FILE *f; CacheHead ch; int ok;
    if (!g_cache_dir[0] || !m) return;
    cache_name(path, h);
    memcpy(tmp, path, strlen(path) + 1); strcat(tmp, ".tmp");
    if (!(f = fopen(tmp, "wb"))) return;
    ch.magic = CACHE_MAGIC; ch.version = CACHE_VERSION; ch.hash = h; ch.ns = r[5].count; ch.ne = r[6].count; ch.nv = r[7].count; ch.bytes = m->byteCount;
    ok = fwrite(&ch, sizeof ch, 1, f) == 1 && fwrite(m, 1, m->byteCount, f) == (size_t)m->byteCount;
    fclose(f);
    if (ok) MoveFileExA(tmp, path, 1 /* replace existing */);
}
static int cache_exists(uint32_t h) { char path[340]; FILE *f; cache_name(path, h); if ((f = fopen(path, "rb"))) { fclose(f); return 1; } return 0; }

/* read one map file and cache every BSP's collision mesh */
static void cache_map(const char *path) {
    FILE *f; static uint8_t head[0x800]; uint32_t idx_off, tag_size, *tags, base, scen_id, n_tags, i; uint8_t *tagmem = NULL, *scen; int nb, b;
    if (!(f = fopen(path, "rb"))) return;
    if (fread(head, 1, sizeof head, f) != sizeof head || *(uint32_t *)head != 0x68656164u /* 'head' */ || *(int32_t *)(head + 4) != 609 ||
        *(uint32_t *)(head + 0x7FC) != 0x666F6F74u /* 'foot' */) { fclose(f); g_cache_skipped++; return; }
    idx_off = *(uint32_t *)(head + 0x10); tag_size = *(uint32_t *)(head + 0x14);
    if (tag_size < 0x28 || tag_size > (64u << 20)) { fclose(f); g_cache_skipped++; return; }
    tagmem = malloc(tag_size);
    if (!tagmem || fseek(f, (long)idx_off, SEEK_SET) || fread(tagmem, 1, tag_size, f) != tag_size) { free(tagmem); fclose(f); g_cache_skipped++; return; }
    tags = (uint32_t *)tagmem;
    base = tags[0] - 0x28; scen_id = tags[1]; n_tags = tags[3];
#define TAGPTR(a) (((uint32_t)(a) - base) < tag_size ? tagmem + ((uint32_t)(a) - base) : NULL)
    i = scen_id & 0xFFFF;
    if (i >= n_tags || 0x28 + (i + 1) * 32 > tag_size) { free(tagmem); fclose(f); g_cache_skipped++; return; }
    scen = TAGPTR(*(uint32_t *)(tagmem + 0x28 + i * 32 + 0x14));
    if (!scen || (size_t)(scen - tagmem) + 0x5B0 > tag_size) { free(tagmem); fclose(f); g_cache_skipped++; return; }
    nb = *(int32_t *)(scen + 0x5A4);
    {   uint8_t *refs = TAGPTR(*(uint32_t *)(scen + 0x5A8));
        for (b = 0; refs && b < nb && b < 32; b++) {
            uint8_t *ref = refs + b * 32, *blk; uint32_t off = *(uint32_t *)ref, size = *(uint32_t *)(ref + 4), addr = *(uint32_t *)(ref + 8), sb, cb;
            Reflexive R[8]; int k, ok = 1;
            if (size < 0x18 || size > (128u << 20)) continue;
            if (!(blk = malloc(size))) continue;
            if (fseek(f, (long)off, SEEK_SET) || fread(blk, 1, size, f) != size) { free(blk); continue; }
#define BSPPTR(a) (((uint32_t)(a) - addr) < size ? blk + ((uint32_t)(a) - addr) : NULL)
            sb = *(uint32_t *)blk;   /* structure_bsp_header.bsp */
            if (!BSPPTR(sb) || sb - addr + 0xBC > size) { free(blk); continue; }
            cb = *(uint32_t *)(BSPPTR(sb) + 0xB4);     /* collision_bsp block address (count at 0xB0) */
            if (*(int32_t *)(BSPPTR(sb) + 0xB0) < 1 || !BSPPTR(cb) || cb - addr + 0x60 > size) { free(blk); continue; }
            for (k = 0; k < 8; k++) {
                const uint8_t *rr = BSPPTR(cb) + k * 12; int32_t cnt = *(int32_t *)rr; uint32_t a = *(uint32_t *)(rr + 4);
                R[k].count = cnt; R[k].def = 0; R[k].address = cnt > 0 ? (void *)BSPPTR(a) : NULL;
                if (cnt > 0 && !R[k].address) ok = 0;
            }
            if (ok && R[5].count > 0 && R[6].count > 0 && R[7].count > 2) {
                uint32_t h = bsp_hash(R);
                if (cache_exists(h)) g_cache_had++;
                else { int tri; b3MeshData *m = build_bsp_mesh(R, &tri, NULL); if (m) { cache_save(h, R, m); b3DestroyMesh(m); g_cache_built++; } }
            }
            free(blk);
            Sleep(1);
#undef BSPPTR
        }
    }
    /* render model shapes: every gbxmodel's first-permutation geometry, as at most 96 outline points */
    {   uint32_t model_off = *(uint32_t *)(tagmem + 0x14), t; FILE *hf = NULL; char hpath[600];
        if (g_hull_out_name[0]) { memcpy(hpath, g_cache_dir, strlen(g_cache_dir) + 1); strcat(hpath, g_hull_out_name); strcat(hpath, ".hulls"); hf = fopen(hpath, "wb"); }
        for (t = 0; t < n_tags && 0x28 + (t + 1) * 32 <= tag_size; t++) {
            uint8_t *inst = tagmem + 0x28 + t * 32, *mod, *path, *geo, *parts; int ng, np2, gi = 0, pi, total = 0, cap = 0; float *v = NULL, out[96 * 3]; int m;
            if (*(uint32_t *)inst != 0x6D6F6432u /* 'mod2' */) continue;
            if (!(mod = TAGPTR(*(uint32_t *)(inst + 0x14))) || (size_t)(mod - tagmem) + 0xE8 > tag_size) continue;
            if (!(path = TAGPTR(*(uint32_t *)(inst + 0x10)))) continue;
            ng = *(int32_t *)(mod + 0xD0);
            if (ng <= 0 || !(geo = TAGPTR(*(uint32_t *)(mod + 0xD4)))) continue;
            {   /* region 0, permutation 0, best detail level */
                uint8_t *reg = *(int32_t *)(mod + 0xC4) > 0 ? TAGPTR(*(uint32_t *)(mod + 0xC8)) : NULL, *perm;
                if (reg && *(int32_t *)(reg + 0x40) > 0 && (perm = TAGPTR(*(uint32_t *)(reg + 0x44)))) { int k = *(int16_t *)(perm + 0x40 + 4 * 2); if (k >= 0 && k < ng) gi = k; }
            }
            geo += gi * 0x30;
            np2 = *(int32_t *)(geo + 0x24);
            if (np2 <= 0 || np2 > 64 || !(parts = TAGPTR(*(uint32_t *)(geo + 0x28)))) continue;
            for (pi = 0; pi < np2; pi++) {
                uint8_t *part = parts + pi * 0x84; int vc = *(int32_t *)(part + 0x58); uint32_t vo = *(uint32_t *)(part + 0x64); int k; uint8_t *buf;
                if (vc <= 0 || vc > 65535) continue;
                if (total + vc > cap) { float *nv2; cap = (total + vc) * 2; nv2 = realloc(v, cap * 12); if (!nv2) break; v = nv2; }
                if (!(buf = malloc(vc * 68))) break;
                if (!fseek(f, (long)(model_off + vo), SEEK_SET) && fread(buf, 68, vc, f) == (size_t)vc)
                    for (k = 0; k < vc; k++) { memcpy(v + (total + k) * 3, buf + k * 68, 12); }
                else vc = 0;
                free(buf); total += vc;
            }
            if (total >= 4) {
                uint32_t key = sp_hull_key((const char *)path, *(uint32_t *)(mod + 4));
                m = extreme_points(v, total, out);
                hull_add(key, out, m);
                if (hf) { fwrite(&key, 4, 1, hf); fwrite(&m, 4, 1, hf); fwrite(out, 12, m, hf); }
            }
            free(v);
        }
        if (hf) fclose(hf);
    }
#undef TAGPTR
    free(tagmem); fclose(f);
}
static void hulls_load(const char *map_name) {
    char hpath[600]; FILE *hf; uint32_t key; int m; float pts[96 * 3];
    memcpy(hpath, g_cache_dir, strlen(g_cache_dir) + 1); strcat(hpath, map_name); strcat(hpath, ".hulls");
    if (!(hf = fopen(hpath, "rb"))) return;
    while (fread(&key, 4, 1, hf) == 1 && fread(&m, 4, 1, hf) == 1 && m > 0 && m <= 96 && fread(pts, 12, m, hf) == (size_t)m) hull_add(key, pts, m);
    fclose(hf);
}
static unsigned long __stdcall cache_thread(void *arg) {
    static char pat[340], path[600], done[600]; static FindData fd; void *hf; int pass; (void)arg;
    for (pass = 0; pass < 2; pass++) {
    memcpy(pat, g_maps_dir, strlen(g_maps_dir) + 1); strcat(pat, pass ? "*.yelo" : "*.map");
    hf = FindFirstFileA(pat, &fd);
    if (hf != (void *)-1) {
        do {
            FILE *d; uint32_t stamp[3] = {fd.size_lo, fd.wt[0], fd.wt[1]}, old[3];
            if (fd.attr & 0x10) continue;
            if (!strcmp(fd.name, "bitmaps.map") || !strcmp(fd.name, "sounds.map") || !strcmp(fd.name, "loc.map")) continue;
            g_cache_maps++;
            /* skip maps already done and unchanged since */
            memcpy(done, g_cache_dir, strlen(g_cache_dir) + 1); strcat(done, fd.name); strcat(done, ".done2");
            if ((d = fopen(done, "rb"))) { int same = fread(old, sizeof old, 1, d) == 1 && !memcmp(old, stamp, sizeof old); fclose(d); if (same) { hulls_load(fd.name); continue; } }
            memcpy(path, g_maps_dir, strlen(g_maps_dir) + 1); strcat(path, fd.name);
            strncpy((char *)g_cache_current, fd.name, 63);
            strncpy(g_hull_out_name, fd.name, 250);
            cache_map(path);
            if ((d = fopen(done, "wb"))) { fwrite(stamp, sizeof stamp, 1, d); fclose(d); }
        } while (FindNextFileA(hf, &fd));
        FindClose(hf);
    }
    }
    g_cache_state = 2;
    return 0;
}
/* maps_dir and cache_dir end with a backslash */
SP_API void sp_cache_start(const char *maps_dir, const char *cache_dir) {
    void *t;
    if (g_cache_state) return;
    strncpy(g_maps_dir, maps_dir, 280); strncpy(g_cache_dir, cache_dir, 280);
    CreateDirectoryA(cache_dir, NULL);
    g_cache_state = 1;
    t = CreateThread(NULL, 0, cache_thread, NULL, 0, NULL);
    if (t) { SetThreadPriority(t, -2 /* lowest */); CloseHandle(t); logf_("physics: preparing level collision for every map in the background"); }
    else g_cache_state = 2;
}
/* called now and then from the game thread: reports when the background work is finished */
SP_API void sp_cache_poll(void) {
    if (g_cache_state == 2 && !g_cache_logged) {
        g_cache_logged = 1;
        logf_("physics: level collision ready for %d maps (%d BSPs prepared now, %d already prepared, %d maps not readable), %d model shapes",
              g_cache_maps, g_cache_built, g_cache_had, g_cache_skipped, g_hull_count);
    }
}

SP_API int sp_set_level(const void *collision_bsp) {
    b3BodyDef bd; b3ShapeDef sd; int tri = 0, flipped = 0, cached = 0; uint32_t h = 0;
    if (collision_bsp == g_level_src && g_level_ok) return 1;
    if (!ensure_world()) return 0;
    if (g_level_ok) { b3DestroyBody(g_level_body); b3DestroyMesh(g_level_mesh); g_level_ok = 0; }
    g_level_src = collision_bsp;
    if (!collision_bsp) return 0;
    if (g_cache_dir[0]) { h = bsp_hash((const Reflexive *)collision_bsp); g_level_mesh = cache_load(h, (const Reflexive *)collision_bsp); cached = g_level_mesh != NULL; }
    if (!g_level_mesh) {
        g_level_mesh = build_bsp_mesh(collision_bsp, &tri, &flipped);
        if (g_level_mesh && g_cache_dir[0]) cache_save(h, (const Reflexive *)collision_bsp, g_level_mesh);
    }
    if (!g_level_mesh) { logf_("physics: could not build the level mesh (%d triangles)", tri); return 0; }
    bd = b3DefaultBodyDef();
    g_level_body = b3CreateBody(g_world, &bd);
    sd = b3DefaultShapeDef();
    sd.baseMaterial.friction = 0.75f;
    b3CreateMeshShape(g_level_body, &sd, g_level_mesh, (b3Vec3){1, 1, 1});
    g_level_ok = 1;
    if (cached) logf_("physics: level collision loaded from the cache (%d triangles)", g_level_mesh->triangleCount);
    else logf_("physics: level collision built, %d triangles (%d surfaces turned to face their plane)", tri, flipped);
    return 1;
}

/* ---- objects the bodies can land on: scenery, vehicles, machines ----
   Each tick Extras calls sp_coll_begin, sp_coll_put for every nearby object node with collision,
   then sp_coll_end, which removes the ones no longer listed. */
typedef struct { uint32_t key; const void *bsp; b3BodyId body; int used, touched; b3Transform t; } SpColl;
#define SP_MAX_COLL 768
static SpColl g_coll[SP_MAX_COLL];
typedef struct { const void *bsp; b3MeshData *mesh; } SpMeshCache;
#define SP_MAX_MESHES 512
static SpMeshCache g_meshes[SP_MAX_MESHES]; static int g_mesh_count;
static int g_coll_count_logged;

static b3MeshData *mesh_for(const void *bsp) {
    int i, tri; b3MeshData *m;
    for (i = 0; i < g_mesh_count; i++) if (g_meshes[i].bsp == bsp) return g_meshes[i].mesh;
    m = build_bsp_mesh(bsp, &tri, NULL);
    if (g_mesh_count < SP_MAX_MESHES) { g_meshes[g_mesh_count].bsp = bsp; g_meshes[g_mesh_count].mesh = m; g_mesh_count++; }
    return m;
}
SP_API void sp_coll_begin(void) { int i; for (i = 0; i < SP_MAX_COLL; i++) g_coll[i].touched = 0; }
SP_API int sp_coll_put(uint32_t key, const void *bsp, const float *m, int moving) {
    int i, free_i = -1; SpColl *C = NULL; b3Transform t; float sc;
    if (!g_world_ok || !bsp) return 0;
    t = from_halo(m); sc = m[0] > 0.01f ? m[0] : 1.0f;
    for (i = 0; i < SP_MAX_COLL; i++) {
        if (g_coll[i].used && g_coll[i].key == key && g_coll[i].bsp == bsp) { C = &g_coll[i]; break; }
        if (!g_coll[i].used && free_i < 0) free_i = i;
    }
    if (!C) {
        b3MeshData *mesh; b3BodyDef bd; b3ShapeDef sd;
        if (free_i < 0) return 0;
        mesh = mesh_for(bsp);
        if (!mesh) return 0;
        C = &g_coll[free_i];
        bd = b3DefaultBodyDef();
        bd.type = b3_kinematicBody; bd.position = t.p; bd.rotation = t.q;
        C->body = b3CreateBody(g_world, &bd);
        sd = b3DefaultShapeDef();
        sd.baseMaterial.friction = 0.75f;
        b3CreateMeshShape(C->body, &sd, mesh, (b3Vec3){sc, sc, sc});
        C->used = 1; C->key = key; C->bsp = bsp; C->t = t;
    } else {
        float dp = b3LengthSquared(b3Sub(t.p, C->t.p)), dq = fabsf(t.q.s - C->t.q.s) + fabsf(t.q.v.x - C->t.q.v.x) + fabsf(t.q.v.y - C->t.q.v.y) + fabsf(t.q.v.z - C->t.q.v.z);
        if (dp > 1e-10f || dq > 1e-6f) {
            if (moving && dp < 4.0f) b3Body_SetTargetTransform(C->body, t, 1.0f / 30.0f, true);
            else { b3Body_SetTransform(C->body, t.p, t.q); b3Body_SetLinearVelocity(C->body, (b3Vec3){0, 0, 0}); b3Body_SetAngularVelocity(C->body, (b3Vec3){0, 0, 0}); }
            C->t = t;
        } else if (moving) { b3Body_SetLinearVelocity(C->body, (b3Vec3){0, 0, 0}); b3Body_SetAngularVelocity(C->body, (b3Vec3){0, 0, 0}); }
    }
    C->touched = 1;
    return 1;
}
SP_API int sp_coll_end(void) {
    int i, n = 0;
    for (i = 0; i < SP_MAX_COLL; i++) if (g_coll[i].used) {
        if (!g_coll[i].touched) { b3DestroyBody(g_coll[i].body); g_coll[i].used = 0; }
        else n++;
    }
    if (n > 0 && g_coll_count_logged < 3 && n >= 1) { g_coll_count_logged++; logf_("physics: %d object collision pieces near moving bodies", n); }
    return n;
}


/* ---- loose scenery: small objects that explosions and bodies can knock around ----
   A prop is a dynamic convex body made from the object's collision model. It starts asleep and
   wakes when something hits it or an explosion pushes it. */
typedef struct { int used; uint32_t key; b3BodyId body; b3Transform node_from_obj; float scale, mass, size; int quiet; } SpProp;
#define SP_MAX_PROPS 512
static SpProp g_props[SP_MAX_PROPS];
static float g_prop_min_mass = 20.0f, g_prop_max_mass = 10000.0f;

static b3Transform obj_transform(const float *o) {   /* o: Halo object position (3), forward (3), up (3) */
    b3Vec3 f = (b3Vec3){o[3], o[4], o[5]}, u = (b3Vec3){o[6], o[7], o[8]}, l = b3Cross(u, f); b3Transform t;
    t.p = (b3Vec3){o[0], o[1], o[2]}; t.q = quat_from_axes(f, l, u); return t;
}
/* key: the object; bsp: its collision model's first node; node: that node's Halo matrix; obj: position/forward/up.
   Returns a handle, or -1 if the object is too big, too thin or has no usable shape. */
/* pts: n points in the frame of `node` (unscaled). */
static int prop_from_points(uint32_t key, const b3Vec3 *src, int n, const float *node, const float *obj, float max_size, int awake, float mass_kg) {
    int i, h = -1, free_h = -1; b3Vec3 *pts, lo, hi; b3HullData *hull; b3BodyDef bd; b3ShapeDef sd; b3Transform tn, to; float sc, size, mass; b3MassData md;
    if (!g_world_ok || n < 4) return -1;
    for (i = 0; i < SP_MAX_PROPS; i++) { if (g_props[i].used && g_props[i].key == key) return i; if (!g_props[i].used && free_h < 0) free_h = i; }
    if (free_h < 0) return -1;
    sc = node[0] > 0.01f ? node[0] : 1.0f;
    pts = malloc(sizeof(b3Vec3) * n); if (!pts) return -1;
    lo = (b3Vec3){1e9f, 1e9f, 1e9f}; hi = (b3Vec3){-1e9f, -1e9f, -1e9f};
    for (i = 0; i < n; i++) { b3Vec3 v = b3MulSV(sc, src[i]); pts[i] = v; lo = b3Min(lo, v); hi = b3Max(hi, v); }
    size = fmaxf(hi.x - lo.x, fmaxf(hi.y - lo.y, hi.z - lo.z));
    if (size > max_size || size < 0.02f) { free(pts); return -1; }
    hull = b3CreateHull(pts, n, 64);
    free(pts);
    if (!hull) return -1;
    tn = from_halo(node); to = obj_transform(obj);
    bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody; bd.position = tn.p; bd.rotation = tn.q;
    bd.linearDamping = 0.05f; bd.angularDamping = 0.15f; bd.isAwake = awake != 0; bd.enableSleep = true;
    h = free_h;
    g_props[h].body = b3CreateBody(g_world, &bd);
    sd = b3DefaultShapeDef();
    sd.density = g_prop_density; sd.baseMaterial.friction = 0.6f; sd.baseMaterial.restitution = 0.1f;
    b3CreateHullShape(g_props[h].body, &sd, hull);
    b3DestroyHull(hull);
    md = b3Body_GetMassData(g_props[h].body); mass = md.mass;
    if (mass > 0 && (mass_kg > 0 || mass < g_prop_min_mass || mass > g_prop_max_mass)) {
        float k = (mass_kg > 0 ? mass_kg : clampf(mass, g_prop_min_mass, g_prop_max_mass)) / mass;
        md.mass *= k; md.inertia = b3MulSM(k, md.inertia); b3Body_SetMassData(g_props[h].body, md); mass *= k;
    }
    g_props[h].used = 1; g_props[h].key = key; g_props[h].node_from_obj = inv_mul(to, tn); g_props[h].scale = sc;
    g_props[h].mass = mass; g_props[h].size = size; g_props[h].quiet = 0;
    return h;
}
/* from the first node of a collision model */
SP_API int sp_prop_add(uint32_t key, const void *bsp, const float *node, const float *obj, float max_size, int awake, float mass_kg) {
    const Reflexive *r = (const Reflexive *)bsp; const CollVertex *vert; int nv, i, h; b3Vec3 *pts;
    if (!bsp) return -1;
    vert = (const CollVertex *)r[7].address; nv = r[7].count;
    if (!vert || nv < 4 || nv > 20000) return -1;
    if (!(pts = malloc(sizeof(b3Vec3) * nv))) return -1;
    for (i = 0; i < nv; i++) pts[i] = (b3Vec3){vert[i].x, vert[i].y, vert[i].z};
    h = prop_from_points(key, pts, nv, node, obj, max_size, awake, mass_kg);
    free(pts);
    return h;
}
/* from the render model's shape (prepared by the background thread), for objects without a collision model */
static int hull_find(uint32_t key, const float **pts);
SP_API int sp_prop_add_model(uint32_t key, uint32_t model_key, const float *node, const float *obj, float max_size, int awake, float mass_kg) {
    const float *p; int n = hull_find(model_key, &p);
    if (n < 4) return -1;
    return prop_from_points(key, (const b3Vec3 *)p, n, node, obj, max_size, awake, mass_kg);
}
SP_API int sp_has_model_shape(uint32_t model_key) { const float *p; return hull_find(model_key, &p) >= 4; }
/* speeds in world units (and radians) per tick */
SP_API void sp_prop_set_velocity(int h, const float *v, const float *w) {
    if (h < 0 || h >= SP_MAX_PROPS || !g_props[h].used) return;
    b3Body_SetLinearVelocity(g_props[h].body, (b3Vec3){v[0] * 30.0f, v[1] * 30.0f, v[2] * 30.0f});
    if (w) b3Body_SetAngularVelocity(g_props[h].body, (b3Vec3){w[0] * 30.0f, w[1] * 30.0f, w[2] * 30.0f});
    b3Body_SetAwake(g_props[h].body, true); g_props[h].quiet = 0;
}
SP_API void sp_prop_kick(int h, const float *dv) {
    if (h < 0 || h >= SP_MAX_PROPS || !g_props[h].used) return;
    b3Body_SetLinearVelocity(g_props[h].body, b3Add(b3Body_GetLinearVelocity(g_props[h].body), (b3Vec3){dv[0] * 30.0f, dv[1] * 30.0f, dv[2] * 30.0f}));
    b3Body_SetAwake(g_props[h].body, true); g_props[h].quiet = 0;
}

/* A prop starting partly under the floor (Halo rests items by their origin, the shape can reach lower)
   would fall through the one-sided level surface. Find the floor under it and lift it out. */
typedef struct { b3BodyId self; float frac; } LiftCtx;
static float lift_ray(b3ShapeId shape, b3Pos point, b3Vec3 normal, float fraction, uint64_t mat, int tri, int child, void *ctx) {
    LiftCtx *c = (LiftCtx *)ctx; b3BodyId b = b3Shape_GetBody(shape); (void)point; (void)mat; (void)tri; (void)child;
    if (B3_ID_EQUALS(b, c->self) || normal.z < 0.5f) return -1.0f;   /* skip itself and walls */
    if (fraction < c->frac) c->frac = fraction;
    return fraction;
}
SP_API float sp_prop_lift(int h) {
    b3ShapeId sh; b3AABB box; LiftCtx c; b3Vec3 o, dir; float floor_z, lift;
    if (h < 0 || h >= SP_MAX_PROPS || !g_props[h].used) return 0;
    if (b3Body_GetShapes(g_props[h].body, &sh, 1) < 1) return 0;
    box = b3Shape_GetAABB(sh);
    o = (b3Vec3){0.5f * (box.lowerBound.x + box.upperBound.x), 0.5f * (box.lowerBound.y + box.upperBound.y), box.upperBound.z + 0.05f};
    dir = (b3Vec3){0, 0, -(box.upperBound.z - box.lowerBound.z) - 0.4f};
    c.self = g_props[h].body; c.frac = 2.0f;
    b3World_CastRay(g_world, o, dir, b3DefaultQueryFilter(), lift_ray, &c);
    if (c.frac > 1.0f) return 0;
    floor_z = o.z + dir.z * c.frac;
    lift = floor_z - box.lowerBound.z;
    if (lift <= 0.0f || lift > 0.35f) return 0;
    {   b3Transform t = b3Body_GetTransform(g_props[h].body); t.p.z += lift + 0.003f; b3Body_SetTransform(g_props[h].body, t.p, t.q); }
    return lift;
}

SP_API void sp_set_gravity(float gz) { if (g_world_ok) b3World_SetGravity(g_world, (b3Vec3){0, 0, gz}); g_gravity = gz; }
/* An explosion at center: push the prop away from it (and up a little), weaker towards the edge. */
SP_API void sp_prop_blast(int h, const float *center, float radius, float core, float speed) {
    SpProp *P; b3Vec3 c, com, d; float dist, k, dv; b3Pos point;
    if (h < 0 || h >= SP_MAX_PROPS || !g_props[h].used) return;
    P = &g_props[h]; c = (b3Vec3){center[0], center[1], center[2]};
    com = b3Body_GetWorldCenterOfMass(P->body);
    d = b3Sub(com, c); dist = b3Length(d);
    if (dist > radius + 0.5f * P->size) return;
    k = dist <= core ? 1.0f : 1.0f - clampf((dist - core) / fmaxf(radius - core, 0.01f), 0, 1);
    if (k <= 0) return;
    d = dist > 1e-4f ? b3MulSV(1.0f / dist, d) : (b3Vec3){0, 0, 1};
    d.z += 0.25f; d = b3Normalize(d);
    dv = speed * k * (P->mass > 150.0f ? sqrtf(150.0f / P->mass) : 1.0f);   /* heavier things move less */
    point = b3Add(com, b3MulSV(-0.3f * P->size, d));   /* a little off centre so it tumbles */
    b3Body_ApplyLinearImpulse(P->body, b3MulSV(P->mass * dv, d), point, true);
    P->quiet = 0;
}
/* Writes the object's new position/forward/up (9 floats). Returns 1 while moving, 0 once it has
   been still for a second (the caller then releases it with sp_prop_remove). -1 if gone. */
SP_API int sp_prop_get(int h, float *obj_out) {
    SpProp *P; b3Transform tn, to; b3Vec3 f, u;
    if (h < 0 || h >= SP_MAX_PROPS || !g_props[h].used) return -1;
    P = &g_props[h];
    tn = b3Body_GetTransform(P->body);
    to = mul(tn, (b3Transform){b3InvRotateVector(P->node_from_obj.q, b3MulSV(-1, P->node_from_obj.p)), b3Conjugate(P->node_from_obj.q)});
    f = b3RotateVector(to.q, (b3Vec3){1, 0, 0}); u = b3RotateVector(to.q, (b3Vec3){0, 0, 1});
    obj_out[0] = to.p.x; obj_out[1] = to.p.y; obj_out[2] = to.p.z;
    obj_out[3] = f.x; obj_out[4] = f.y; obj_out[5] = f.z; obj_out[6] = u.x; obj_out[7] = u.y; obj_out[8] = u.z;
    if (!b3Body_IsAwake(P->body)) return 0;
    if (b3LengthSquared(b3Body_GetLinearVelocity(P->body)) < 0.02f * 0.02f && b3LengthSquared(b3Body_GetAngularVelocity(P->body)) < 0.05f * 0.05f) {
        if (++P->quiet > 30) return 0;
    } else P->quiet = 0;
    return 1;
}
SP_API int sp_prop_awake(int h) { return h >= 0 && h < SP_MAX_PROPS && g_props[h].used && b3Body_IsAwake(g_props[h].body); }
SP_API void sp_prop_remove(int h) {
    if (h < 0 || h >= SP_MAX_PROPS || !g_props[h].used) return;
    b3DestroyBody(g_props[h].body); memset(&g_props[h], 0, sizeof g_props[h]);
}

/* ---- plants: trees and bushes that sway when an explosion goes off near them ----
   A plant is a dynamic body pinned at the base of the trunk by a soft weld joint: rigid in position,
   springy in rotation (a damped spring of the given frequency). It has no shape, so it touches nothing;
   explosions set it swinging and the joint brings it back upright. The body's rotation is the tilt. */
typedef struct { int used; uint32_t key; b3BodyId body, anchor; float height, hertz, max_tilt; int quiet; } SpPlant;
#ifndef SP_PLANT_PUSH
#define SP_PLANT_PUSH 1.4f
#endif
#ifndef SP_PLANT_SWING
#define SP_PLANT_SWING 2.4f
#endif
#define SP_MAX_PLANTS 128
static SpPlant g_plants[SP_MAX_PLANTS];
SP_API int sp_plant_add(uint32_t key, const float *base, float height, float hertz, float damping, float max_tilt) {
    int i, h = -1; b3BodyDef bd; b3WeldJointDef j; b3MassData md; float m = 100.0f;
    if (!ensure_world()) return -1;
    for (i = 0; i < SP_MAX_PLANTS; i++) { if (g_plants[i].used && g_plants[i].key == key) return i; if (!g_plants[i].used && h < 0) h = i; }
    if (h < 0) return -1;
    height = clampf(height, 0.1f, 60.0f);
    bd = b3DefaultBodyDef();
    bd.type = b3_staticBody; bd.position = (b3Vec3){base[0], base[1], base[2]};
    g_plants[h].anchor = b3CreateBody(g_world, &bd);
    bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody; bd.position = (b3Vec3){base[0], base[1], base[2]}; bd.gravityScale = 0.0f;
    bd.isAwake = true; bd.enableSleep = false; bd.angularDamping = 0.0f;   /* no sleeping mid-swing; sp_plant_get decides when it has settled */
    g_plants[h].body = b3CreateBody(g_world, &bd);
    memset(&md, 0, sizeof md);   /* a rod of the plant's height standing on the pivot */
    md.mass = m; md.center = (b3Vec3){0, 0, 0.5f * height};
    md.inertia.cx = (b3Vec3){m * height * height / 12.0f, 0, 0};
    md.inertia.cy = (b3Vec3){0, m * height * height / 12.0f, 0};
    md.inertia.cz = (b3Vec3){0, 0, m * 0.01f * height * height};
    b3Body_SetMassData(g_plants[h].body, md);
    j = b3DefaultWeldJointDef();
    j.base.bodyIdA = g_plants[h].anchor; j.base.bodyIdB = g_plants[h].body;
    j.base.localFrameA = b3Transform_identity; j.base.localFrameB = b3Transform_identity;
    j.linearHertz = 0.0f; j.angularHertz = clampf(hertz, 0.1f, 10.0f);
    j.linearDampingRatio = 1.0f; j.angularDampingRatio = clampf(damping, 0.01f, 2.0f);
    b3CreateWeldJoint(g_world, &j);
    g_plants[h].used = 1; g_plants[h].key = key; g_plants[h].height = height; g_plants[h].hertz = j.angularHertz;
    g_plants[h].max_tilt = max_tilt > 0 ? max_tilt : 0.2f; g_plants[h].quiet = 0;
    return h;
}
/* An explosion at center: swing the plant's top away from it, weaker towards the edge of the blast.
   speed: the blast's throw speed (world units per second at the core). */
SP_API void sp_plant_blast(int h, const float *center, float radius, float core, float speed) {
    SpPlant *P; b3Transform t; b3Vec3 top, d, axis, w; float dist, k, w0, wmax, cur;
    if (h < 0 || h >= SP_MAX_PLANTS || !g_plants[h].used) return;
    P = &g_plants[h]; t = b3Body_GetTransform(P->body);
    top = b3Add(t.p, b3RotateVector(t.q, (b3Vec3){0, 0, 0.6f * P->height}));
    d = b3Sub(top, (b3Vec3){center[0], center[1], center[2]}); d.z = 0;
    dist = b3Length(b3Sub(top, (b3Vec3){center[0], center[1], center[2]}));
    if (dist > radius + 0.5f * P->height) return;
    k = dist <= core ? 1.0f : 1.0f - clampf((dist - core) / fmaxf(radius - core, 0.01f), 0, 1);
    if (k <= 0 || b3Length(d) < 1e-4f) return;
    d = b3Normalize(d);
    axis = b3Cross((b3Vec3){0, 0, 1}, d);   /* turning about this tips the top towards d */
    w0 = SP_PLANT_PUSH * speed * k / P->height;
    wmax = P->max_tilt * 6.2831853f * P->hertz * SP_PLANT_SWING;   /* a swing of at most max_tilt radians (SP_PLANT_SWING: measured) */
    w = b3Add(b3Body_GetAngularVelocity(P->body), b3MulSV(w0, axis));
    cur = b3Length(w); if (cur > wmax) w = b3MulSV(wmax / cur, w);
    b3Body_SetAngularVelocity(P->body, w);
    b3Body_SetAwake(P->body, true); P->quiet = 0;
}
/* Writes the plant's tilt as a quaternion (x, y, z, w). Returns 1 while swaying, 0 once it has
   settled upright (the caller then puts the plant back and calls sp_plant_remove), -1 if gone. */
SP_API int sp_plant_get(int h, float *q_out) {
    SpPlant *P; b3Transform t; float ang;
    if (h < 0 || h >= SP_MAX_PLANTS || !g_plants[h].used) return -1;
    P = &g_plants[h]; t = b3Body_GetTransform(P->body);
    q_out[0] = t.q.v.x; q_out[1] = t.q.v.y; q_out[2] = t.q.v.z; q_out[3] = t.q.s;
    if (!b3Body_IsAwake(P->body)) return 0;
    ang = 2.0f * sqrtf(t.q.v.x * t.q.v.x + t.q.v.y * t.q.v.y + t.q.v.z * t.q.v.z);   /* tilt angle, roughly */
    if (ang < 0.001f && b3Length(b3Body_GetAngularVelocity(P->body)) < 0.005f) { if (++P->quiet > 15) return 0; }
    else P->quiet = 0;
    return 1;
}
SP_API int sp_plant_awake(int h) { return h >= 0 && h < SP_MAX_PLANTS && g_plants[h].used && b3Body_IsAwake(g_plants[h].body); }
SP_API void sp_plant_remove(int h) {
    if (h < 0 || h >= SP_MAX_PLANTS || !g_plants[h].used) return;
    b3DestroyBody(g_plants[h].body); b3DestroyBody(g_plants[h].anchor); memset(&g_plants[h], 0, sizeof g_plants[h]);
}

/* ---- rigs ---- */
static int lower_eq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return 0; }
    return *a == *b;
}
/* names: n entries of 32 chars; parents: n shorts. Returns a rig whose bones match by name and parent. */
SP_API int sp_find_rig(const char *names, const int16_t *parents, int n, const char *tag_path) {
    int r, i, best = -1;
    rigs_init();
    for (r = 0; r < SP_RIG_COUNT; r++) {
        const RtRig *R = &g_rt[r];
        if (R->node_count != n) continue;
        for (i = 0; i < n; i++) {
            const SpRigNode *N = &R->nodes[i];
            char nm[33]; memcpy(nm, names + i * 32, 32); nm[32] = 0;
            if (!lower_eq(nm, N->name) || N->parent != parents[i]) break;
        }
        if (i < n) continue;
        if (best < 0) best = r;
        if (tag_path) {
            const char *a = R->path, *b = tag_path, *la = a, *lb = b, *p;
            if (lower_eq(a, b)) { best = r; break; }
            for (p = a; *p; p++) if (*p == '\\') la = p + 1;
            for (p = b; *p; p++) if (*p == '\\') lb = p + 1;
            if (lower_eq(la, lb)) best = r;
        }
    }
    return best;
}
SP_API const char *sp_rig_name(int r) { return r >= 0 && r < g_rt_count ? g_rt[r].path : "?"; }

/* ---- rigs built from a character's own skeleton (for SPV3 characters the MCC mod has no rig for) ----
   One box-shaped body per bone, reaching from the bone to its children (or onward, for end bones),
   with ball joints, and hinges at knees and elbows that only bend the way they were bent at death. */
static int name_has(const char *s, const char *w) {
    int i, j;
    for (i = 0; s[i] && i < 32; i++) {
        for (j = 0; w[j]; j++) { char c = s[i + j]; if (c >= 'A' && c <= 'Z') c += 32; if (c != w[j]) break; }
        if (!w[j]) return 1;
    }
    return 0;
}
/* bones that only carry something (weapon grips, shields, markers): no body, and ignored when sizing the parent */
static int is_helper_bone(const char *b) {
    return name_has(b, "frame") || name_has(b, "grip") || name_has(b, "marker") || name_has(b, "shield") || name_has(b, "gun") ||
           name_has(b, "weapon") || name_has(b, "sword") || name_has(b, "hammer") || name_has(b, "cannon") || name_has(b, "attach");
}
SP_API int sp_auto_rig(const char *names, const int16_t *parents, int n, const float *nodes, const char *path) {
    RtRig *R; SpRigNode *N; float (*pts)[3]; char *nm; char *pathc; b3Transform w[SP_MAX_NODES]; int i, k, np = 0, bodies = 0, root = 0;
    rigs_init();
    if (n < 2 || n > SP_MAX_NODES || g_rt_count >= SP_MAX_RIGS) return -1;
    N = calloc(n, sizeof *N); pts = calloc(n * 48, sizeof *pts); nm = calloc(n, 32); pathc = calloc(1, 260);
    if (!N || !pts || !nm || !pathc) { free(N); free(pts); free(nm); free(pathc); return -1; }
    if (path) { strncpy(pathc, path, 250); }
    for (i = 0; i < n; i++) { w[i] = from_halo(nodes + i * 13); memcpy(nm + i * 32, names + i * 32, 31); }
    for (i = 0; i < n; i++) if (parents[i] < 0) { root = i; break; }
    for (i = 0; i < n; i++) {
        const char *b = nm + i * 32; SpRigNode *X = &N[i];
        b3Vec3 ends[12]; int ne = 0, c, hinge, pa = parents[i]; float len = 0, k_w = 0.22f, cone = 30.0f, wdt; b3Vec3 dir, u, v;
        X->name = b; X->parent = (pa >= 0 && pa < n) ? pa : -1; X->hinge_child = -1; X->first_point = np;
        hinge = name_has(b, "calf") || name_has(b, "forearm") || name_has(b, "lowerarm") || name_has(b, "shin") || name_has(b, "knee") || name_has(b, "elbow");
        if (name_has(b, "neck")) X->sem |= S_NECK;
        if (name_has(b, "hand") || name_has(b, "wrist")) X->sem |= S_WRIST;
        if (is_helper_bone(b)) X->sem |= S_ACCESSORY;
        if (name_has(b, "pelvis") || name_has(b, "spine") || name_has(b, "head") || name_has(b, "chest") || name_has(b, "torso")) { k_w = 0.45f; cone = 15.0f; }
        if (name_has(b, "head")) cone = 35.0f;
        if (name_has(b, "neck")) cone = 30.0f;
        if (name_has(b, "thigh")) { k_w = 0.22f; cone = 50.0f; }
        if (name_has(b, "upperarm") || name_has(b, "upper arm")) { k_w = 0.2f; cone = 75.0f; }
        if (name_has(b, "clavicle")) { k_w = 0.25f; cone = 20.0f; }
        if (hinge) k_w = 0.17f;
        if (name_has(b, "hand") || name_has(b, "foot") || name_has(b, "toe") || name_has(b, "finger")) { k_w = 0.35f; cone = 40.0f; }
        if (name_has(b, "tail")) cone = 35.0f;
        X->joint = hinge ? J_HINGE : J_BALL;
        X->vector_range = 2.0f * cone * B3_PI / 180.0f;
        /* the bone's reach: its children, in its own space */
        for (c = 0; c < n && ne < 11; c++) {
            b3Vec3 lp; const char *cn = nm + c * 32;
            if (parents[c] != i) continue;
            if (is_helper_bone(cn)) continue;   /* weapon grips and similar don't make the body bigger */
            lp = b3InvRotateVector(w[i].q, b3Sub(w[c].p, w[i].p));
            if (b3Length(lp) < 0.004f) continue;
            if (X->hinge_child < 0) X->hinge_child = c;
            ends[ne++] = lp; if (b3Length(lp) > len) len = b3Length(lp);
        }
        if (!ne) {   /* end bone: carry on in the direction its parent pointed */
            float plen = 0.05f; b3Vec3 d = (b3Vec3){1, 0, 0};
            if (X->parent >= 0) {
                b3Vec3 pd = b3Sub(w[i].p, w[X->parent].p); plen = b3Length(pd);
                if (plen > 1e-4f) d = b3InvRotateVector(w[i].q, b3MulSV(1.0f / plen, pd));
            }
            len = (name_has(b, "head") ? 0.9f : 0.5f) * plen;
            if (len < 0.02f) len = 0.02f; if (len > 0.25f) len = 0.25f;
            ends[ne++] = b3MulSV(len, d);
        }
        if ((X->sem & S_ACCESSORY) || len < 0.008f) { X->point_count = 0; continue; }
        wdt = clampf(1.2f * k_w * len, 0.012f, 0.14f);
        /* direction of the longest reach, and two sideways axes */
        dir = ends[0]; for (c = 1; c < ne; c++) if (b3LengthSquared(ends[c]) > b3LengthSquared(dir)) dir = ends[c];
        dir = b3Normalize(dir);
        u = b3Cross(dir, fabsf(dir.z) < 0.9f ? (b3Vec3){0, 0, 1} : (b3Vec3){0, 1, 0}); u = b3Normalize(u); v = b3Cross(dir, u);
        ends[ne++] = b3MulSV(-0.15f * wdt, dir);   /* start a little behind the joint so neighbours overlap */
        for (c = 0; c < ne; c++) {
            b3Vec3 e = ends[c]; int a, bb;
            if (c < ne - 1) e = b3MulSV(0.92f, e);   /* stop just short of the next joint */
            for (a = -1; a <= 1; a += 2) for (bb = -1; bb <= 1; bb += 2) {
                b3Vec3 q = b3Add(e, b3Add(b3MulSV(a * wdt, u), b3MulSV(bb * wdt, v)));
                pts[np][0] = q.x; pts[np][1] = q.y; pts[np][2] = q.z; np++;
            }
        }
        X->point_count = np - X->first_point;
        if (hinge) {   /* fallback bend axis if the limb is dead straight: sideways to the body */
            b3Vec3 side = b3RotateVector(w[root].q, (b3Vec3){0, 1, 0});
            b3Vec3 ax = X->parent >= 0 ? b3InvRotateVector(w[X->parent].q, side) : side;
            X->hinge_axis[0] = ax.x; X->hinge_axis[1] = ax.y; X->hinge_axis[2] = ax.z;
            X->hinge_lower = 0.0f; X->hinge_upper = 150.0f * B3_PI / 180.0f;   /* straight .. fully bent */
        }
        bodies++;
    }
    (void)k;
    if (bodies < 2) { free(N); free(pts); free(nm); free(pathc); return -1; }
    R = &g_rt[g_rt_count];
    R->path = pathc; R->family = 0; R->root = root; R->node_count = n; R->autorig = 1; R->nodes = N; R->pts = (const float (*)[3])pts;
    logf_("physics: built a rig from the skeleton of %s (%d bones, %d bodies)", path ? path : "?", n, bodies);
    return g_rt_count++;
}

/* Halo pushed the body (an explosion): add that change in speed to every part. */
SP_API void sp_kick(int h, const float *dv_wu_per_tick) {
    SpRagdoll *D; int i; b3Vec3 dv;
    if (h < 0 || h >= SP_MAX_RAGDOLLS || !g_rd[h].used) return;
    D = &g_rd[h]; dv = (b3Vec3){dv_wu_per_tick[0] * 30.0f, dv_wu_per_tick[1] * 30.0f, dv_wu_per_tick[2] * 30.0f};
    for (i = 0; i < D->n; i++) if (D->body_for_node[i] >= 0) {
        b3Body_SetLinearVelocity(D->bodies[i], b3Add(b3Body_GetLinearVelocity(D->bodies[i]), dv));
        b3Body_SetAwake(D->bodies[i], true);
    }
    D->quiet_ticks = 0;
}

static int physical_parent(const RtRig *R, const SpRagdoll *D, int node) {
    int p = R->nodes[node].parent, guard = R->node_count;
    while (p >= 0 && guard-- > 0) { if (D->body_for_node[p] >= 0) return p; p = R->nodes[p].parent; }
    return -1;
}

static void destroy_ragdoll(SpRagdoll *D) {
    int i;
    for (i = 0; i < D->n; i++) if (D->body_for_node[i] >= 0 && B3_IS_NON_NULL(D->bodies[i])) b3DestroyBody(D->bodies[i]);
    memset(D, 0, sizeof *D);
}

/* nodes: n Halo node matrices at the moment of death. vel: Halo velocity in world units per tick. */
SP_API int sp_spawn(int rig, const float *nodes, int n, const float *vel, int group) {
    const RtRig *R; SpRagdoll *D = NULL; b3Transform init[SP_MAX_NODES]; int h, i;
    b3Vec3 v; int fam, human, soft, cyborg, armored, elite, hunter, slug, carrier;
    if (rig < 0 || rig >= g_rt_count || !ensure_world()) return -1;
    R = &g_rt[rig];
    if (n != R->node_count || n > SP_MAX_NODES) return -1;
    for (h = 0; h < SP_MAX_RAGDOLLS; h++) if (!g_rd[h].used) { D = &g_rd[h]; break; }
    if (!D) return -1;
    memset(D, 0, sizeof *D);
    D->used = 1; D->rig = rig; D->n = n;
    v = (b3Vec3){vel[0] * 30.0f, vel[1] * 30.0f, vel[2] * 30.0f};
    fam = R->family;
    cyborg = fam == F_CYBORG; armored = fam == F_ARMORED;
    human = cyborg || armored || fam == F_CREWMAN || fam == F_MARINE || fam == F_FLOOD_HUMAN;
    elite = fam == F_ELITE || fam == F_FLOOD_ELITE; hunter = fam == F_HUNTER; slug = fam == F_SLUG; carrier = fam == F_CARRIER;
    soft = elite || fam == F_CREWMAN || fam == F_MARINE || fam == F_FLOOD_HUMAN;
    for (i = 0; i < n; i++) {
        const float *m = nodes + i * 13; int p = R->nodes[i].parent;
        init[i] = from_halo(m); D->scale[i] = m[0];
        D->local[i] = p >= 0 ? inv_mul(init[p], init[i]) : b3Transform_identity;
        D->body_for_node[i] = -1;
    }
    D->root_init = init[0];
    /* one convex body per bone that has a hull in the rig */
    for (i = 0; i < n; i++) {
        const SpRigNode *N = &R->nodes[i];
        b3Vec3 pts[64]; int k; b3HullData *hull; b3BodyDef bd; b3ShapeDef sd; b3BodyId body;
        if (N->point_count < 4 || (N->sem & S_ACCESSORY)) continue;
        for (k = 0; k < N->point_count && k < 64; k++) pts[k] = (b3Vec3){R->pts[N->first_point + k][0], R->pts[N->first_point + k][1], R->pts[N->first_point + k][2]};
        hull = b3CreateHull(pts, k, 64);
        if (!hull) continue;
        bd = b3DefaultBodyDef();
        bd.type = b3_dynamicBody;
        bd.position = init[i].p; bd.rotation = init[i].q;
        bd.linearVelocity = v;
        bd.linearDamping = 0.03f; bd.angularDamping = 0.12f / g_loose;
        bd.enableSleep = true; bd.sleepThreshold *= 0.4f;
        bd.enableContactRecycling = false;
        body = b3CreateBody(g_world, &bd);
        sd = b3DefaultShapeDef();
        sd.density = g_body_density * g_spawn_mass_scale;
        sd.baseMaterial.friction = g_surface_friction;
        sd.baseMaterial.restitution = 0.0f;
        sd.filter.groupIndex = -(group + 1);     /* a body never collides with itself */
        b3CreateHullShape(body, &sd, hull);
        b3DestroyHull(hull);
        D->bodies[i] = body; D->body_for_node[i] = i;
    }
    {   float total = 0; for (i = 0; i < n; i++) if (D->body_for_node[i] >= 0) total += b3Body_GetMass(D->bodies[i]);
        D->mass = total; }
    /* joints */
    for (i = 0; i < n; i++) {
        const SpRigNode *N = &R->nodes[i];
        int pn, ip; b3BodyId pb, cb; b3Transform fa, fb; float friction = 0;
        int knee = N->sem & S_KNEE, elbow = N->sem & S_ELBOW, hip = human && (N->sem & S_HIP), ankle = human && (N->sem & S_ANKLE);
        int neck = N->sem & S_NECK, wrist = N->sem & S_WRIST, sack = N->sem & S_SACK, flap = N->sem & S_FLAP;
        if (D->body_for_node[i] < 0) continue;
        pn = physical_parent(R, D, i);
        if (pn < 0) continue;
        pb = D->bodies[pn]; cb = D->bodies[i];
        fa = inv_mul(init[pn], init[i]); fb = b3Transform_identity;
        if (neck || wrist || ankle || carrier) {
            float ma = b3Body_GetMass(pb), mb = b3Body_GetMass(cb), red = (ma > 0 && mb > 0) ? ma * mb / (ma + mb) : 0;
            friction = red * (neck ? g_neck_friction : ankle ? 0.30f : carrier ? 0.30f : g_wrist_friction) / (g_loose * g_loose);
        }
        if (flap || ((N->joint & J_FIXED) && !sack)) {
            b3WeldJointDef j = b3DefaultWeldJointDef();
            j.base.bodyIdA = pb; j.base.bodyIdB = cb; j.base.localFrameA = fa; j.base.localFrameB = fb;
            b3CreateWeldJoint(g_world, &j);
        } else if (N->joint & J_HINGE) {
            b3Vec3 axis = (b3Vec3){N->hinge_axis[0], N->hinge_axis[1], N->hinge_axis[2]}, bind_axis, world_axis, inc, out;
            float captured = 0, lower, upper, swap; b3Quat wf; int mirror, lock_straight;
            b3RevoluteJointDef j;
            ip = N->parent >= 0 ? N->parent : pn;
            if (b3LengthSquared(axis) < 1e-6f) axis = (b3Vec3){0, 0, 1};
            bind_axis = b3RotateVector(init[ip].q, b3Normalize(axis)); world_axis = bind_axis;
            if (N->hinge_child > i && N->hinge_child < n) {
                inc = b3Sub(init[i].p, init[ip].p); out = b3Sub(init[N->hinge_child].p, init[i].p);
                if (b3LengthSquared(inc) > 1e-8f && b3LengthSquared(out) > 1e-8f) {
                    b3Vec3 ca; inc = b3Normalize(inc); out = b3Normalize(out); ca = b3Cross(inc, out);
                    if (b3LengthSquared(ca) > 1e-6f) {
                        ca = b3Normalize(ca); if (b3Dot(ca, bind_axis) < 0) ca = b3MulSV(-1, ca);
                        world_axis = ca;
                        captured = (float)acos((double)clampf(b3Dot(inc, out), -1, 1)) - N->hinge_bind_bend;
                    }
                }
            }
            fa.q = frame_from_z(b3InvRotateVector(init[pn].q, world_axis));
            wf = b3MulQuat(init[pn].q, fa.q); fb.q = b3InvMulQuat(init[i].q, wf);
            /* knees of humans/hunters/elites and most elbows bend the other way around their axis */
            mirror = (knee && (elite || human || hunter || slug)) || (elbow && !slug);
            lock_straight = knee && (cyborg || armored);
            {
                float sc = mirror ? -captured : captured;
                lower = (mirror ? -N->hinge_upper : N->hinge_lower) - sc;
                upper = (lock_straight ? 0.0f : (mirror ? -N->hinge_lower : N->hinge_upper)) - sc;
                if (lower > upper) { swap = lower; lower = upper; upper = swap; }
                { float margin = 2.5f * B3_PI / 180.0f;
                  if (lower > (lock_straight ? 0.0f : -margin)) lower = lock_straight ? 0.0f : -margin;
                  if (upper < (lock_straight ? 0.0f : margin)) upper = lock_straight ? 0.0f : margin; }
            }
            j = b3DefaultRevoluteJointDef();
            j.base.bodyIdA = pb; j.base.bodyIdB = cb; j.base.localFrameA = fa; j.base.localFrameB = fb;
            j.enableLimit = true;
            j.lowerAngle = clampf(lower, -0.99f * B3_PI, 0.99f * B3_PI); j.upperAngle = clampf(upper, -0.99f * B3_PI, 0.99f * B3_PI);
            if (j.lowerAngle > j.upperAngle) { swap = j.lowerAngle; j.lowerAngle = j.upperAngle; j.upperAngle = swap; }
            j.enableSpring = soft; j.targetAngle = 0; j.hertz = soft ? 0.9f / g_loose : 0; j.dampingRatio = soft ? (neck ? 1.0f : 0.25f) : 0;
            j.enableMotor = friction > 0; j.maxMotorTorque = friction; j.motorSpeed = 0;
            b3CreateRevoluteJoint(g_world, &j);
        } else if (ankle) {
            b3Vec3 world_axis = (b3Vec3){0, 1, 0}, fwd; b3Quat wf; b3RevoluteJointDef j;
            fwd = b3RotateVector(init[R->root < n ? R->root : 0].q, (b3Vec3){0, 0, 1}); fwd.z = 0;
            if (b3LengthSquared(fwd) > 1e-6f) world_axis = b3Normalize(b3Cross((b3Vec3){0, 0, 1}, b3Normalize(fwd)));
            fa.q = frame_from_z(b3InvRotateVector(init[pn].q, world_axis));
            wf = b3MulQuat(init[pn].q, fa.q); fb.q = b3InvMulQuat(init[i].q, wf);
            j = b3DefaultRevoluteJointDef();
            j.base.bodyIdA = pb; j.base.bodyIdB = cb; j.base.localFrameA = fa; j.base.localFrameB = fb;
            j.enableLimit = true; j.lowerAngle = -35.0f * B3_PI / 180; j.upperAngle = 35.0f * B3_PI / 180;
            j.enableSpring = soft; j.targetAngle = 0; j.hertz = soft ? 0.9f / g_loose : 0; j.dampingRatio = soft ? 0.85f : 0;
            j.enableMotor = friction > 0; j.motorSpeed = 0; j.maxMotorTorque = friction;
            b3CreateRevoluteJoint(g_world, &j);
        } else {
            b3SphericalJointDef j; float cone; int left = 0;
            if (hip) {
                int kn = -1, k; b3Vec3 thigh; b3Quat wf;
                left = (N->sem & S_LEFT) != 0;
                for (k = 0; k < n; k++) if (R->nodes[k].parent == i && (R->nodes[k].sem & S_KNEE)) { kn = k; break; }
                if (kn >= 0) {
                    thigh = b3Sub(init[kn].p, init[i].p);
                    if (b3LengthSquared(thigh) > 1e-8f) {
                        fa.q = frame_from_z(b3InvRotateVector(init[pn].q, b3Normalize(thigh)));
                        wf = b3MulQuat(init[pn].q, fa.q); fb.q = b3InvMulQuat(init[i].q, wf);
                    }
                }
            }
            j = b3DefaultSphericalJointDef();
            j.base.bodyIdA = pb; j.base.bodyIdB = cb; j.base.localFrameA = fa; j.base.localFrameB = fb;
            j.enableConeLimit = true;
            cone = clampf(0.5f * N->vector_range, 6.0f * B3_PI / 180, 90.0f * B3_PI / 180);
            if (sack) cone = 20.0f * B3_PI / 180; else if (hip && cone > 45.0f * B3_PI / 180) cone = 45.0f * B3_PI / 180;
            if (!sack) cone = clampf(cone * g_loose, 6.0f * B3_PI / 180, (hip ? 70.0f : 100.0f) * B3_PI / 180);
            j.coneAngle = cone;
            j.enableTwistLimit = true;
            if (hip) { j.lowerTwistAngle = -(left ? 20.0f : 8.0f) * g_loose * B3_PI / 180; j.upperTwistAngle = (left ? 8.0f : 20.0f) * g_loose * B3_PI / 180; }
            else { j.lowerTwistAngle = (sack ? -15.0f : -25.0f * g_loose) * B3_PI / 180; j.upperTwistAngle = (sack ? 15.0f : 25.0f * g_loose) * B3_PI / 180; }
            j.enableSpring = soft || sack; j.hertz = sack ? 0.65f : soft ? 0.9f / g_loose : 0;
            j.dampingRatio = sack ? 0.9f : soft ? (neck ? 1.0f : 0.25f) : 0;
            j.targetRotation = b3Quat_identity;
            j.enableMotor = friction > 0; j.maxMotorTorque = friction; j.motorVelocity = (b3Vec3){0, 0, 0};
            b3CreateSphericalJoint(g_world, &j);
        }
    }
    {   int bodies = 0; for (i = 0; i < n; i++) if (D->body_for_node[i] >= 0) bodies++;
        if (!bodies) { destroy_ragdoll(D); return -1; } }
    return h;
}

SP_API void sp_step(float dt) {
    if (!g_world_ok) return;
    b3World_Step(g_world, dt, g_substeps);
}

/* Writes Halo node matrices. Returns 1 while moving, 0 once asleep. */
SP_API int sp_get(int h, float *nodes) {
    SpRagdoll *D; const RtRig *R; b3Transform cur[SP_MAX_NODES]; int i, awake = 0; float fast = 0;
    if (h < 0 || h >= SP_MAX_RAGDOLLS || !g_rd[h].used) return 0;
    D = &g_rd[h]; R = &g_rt[D->rig];
    for (i = 0; i < D->n; i++) {
        int p = R->nodes[i].parent;
        if (D->body_for_node[i] >= 0) {
            cur[i] = b3Body_GetTransform(D->bodies[i]);
            if (b3Body_IsAwake(D->bodies[i])) {
                b3Vec3 lv = b3Body_GetLinearVelocity(D->bodies[i]);
                awake = 1; if (b3LengthSquared(lv) > fast) fast = b3LengthSquared(lv);
            }
        }
        else if (p >= 0) cur[i] = mul(cur[p], D->local[i]);
        else {   /* a root without its own body follows its first child that has one */
            int c, found = 0;
            for (c = i + 1; c < D->n; c++)
                if (R->nodes[c].parent == i && D->body_for_node[c] >= 0) {
                    b3Transform ct = b3Body_GetTransform(D->bodies[c]), li = D->local[c];
                    b3Transform inv; inv.q = b3Conjugate(li.q); inv.p = b3InvRotateVector(li.q, b3MulSV(-1, li.p));
                    cur[i] = mul(ct, inv); found = 1; break;
                }
            if (!found) cur[i] = D->root_init;
        }
        to_halo(cur[i], D->scale[i], nodes + i * 13);
    }
    /* treat a body that has barely moved for two seconds as settled, even if Box3D keeps it awake */
    if (awake && fast < 0.03f * 0.03f) { if (++D->quiet_ticks > 60) awake = 0; } else D->quiet_ticks = 0;
    return awake;
}
SP_API void sp_remove(int h) { if (h >= 0 && h < SP_MAX_RAGDOLLS && g_rd[h].used) destroy_ragdoll(&g_rd[h]); }
SP_API void sp_clear(void) {
    int i; for (i = 0; i < SP_MAX_RAGDOLLS; i++) if (g_rd[i].used) destroy_ragdoll(&g_rd[i]);
    if (g_world_ok) { b3DestroyWorld(g_world); g_world_ok = 0; }
    if (g_level_mesh) b3DestroyMesh(g_level_mesh);
    g_level_ok = 0; g_level_src = NULL; g_level_mesh = NULL;
    for (i = 0; i < g_mesh_count; i++) if (g_meshes[i].mesh) b3DestroyMesh(g_meshes[i].mesh);
    g_mesh_count = 0; memset(g_coll, 0, sizeof g_coll); g_coll_count_logged = 0; memset(g_props, 0, sizeof g_props); memset(g_plants, 0, sizeof g_plants);
    for (i = SP_RIG_COUNT; i < g_rt_count; i++) { if (g_rt[i].nodes) free((void *)g_rt[i].nodes[0].name); free((void *)g_rt[i].nodes); free((void *)g_rt[i].pts); free((void *)g_rt[i].path); }
    if (g_rt_count > SP_RIG_COUNT) g_rt_count = SP_RIG_COUNT;
}
SP_API int sp_init(sp_log_fn log, float gravity, float surface_friction, int substeps) {
    g_log = log;
    if (gravity < 0) g_gravity = gravity;
    if (surface_friction > 0) g_surface_friction = surface_friction;
    if (substeps > 0 && substeps <= 16) g_substeps = substeps;
    logf_("physics: Box3D ready, %d character rigs", SP_RIG_COUNT);
    return SP_RIG_COUNT;
}
int __stdcall _DllMainCRTStartup(void *h, unsigned r, void *p) { (void)h; (void)r; (void)p; return 1; }
SP_API void sp_set_looseness(float l) { g_loose = (l >= 0.5f && l <= 4.0f) ? l : 1.0f; }
SP_API void sp_set_mass_scale(float s) { g_spawn_mass_scale = (s > 0.05f && s < 20.0f) ? s : 1.0f; }
SP_API float sp_mass(int h) { return (h >= 0 && h < SP_MAX_RAGDOLLS && g_rd[h].used) ? g_rd[h].mass : 0; }

SP_API float sp_prop_mass(int h) { return h >= 0 && h < SP_MAX_PROPS && g_props[h].used ? g_props[h].mass : 0; }
