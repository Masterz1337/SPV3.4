/* Single-threaded stand-ins for Box3D's timer/thread helpers (SPV3 runs Box3D on Halo's game thread). */
#include <stdint.h>
#include <stddef.h>
typedef union { struct { unsigned long Lo; long Hi; } s; long long QuadPart; } LI;
__declspec(dllimport) int __stdcall QueryPerformanceCounter(LI *);
__declspec(dllimport) int __stdcall QueryPerformanceFrequency(LI *);
__declspec(dllimport) void __stdcall Sleep(unsigned long);
static double s_inv = 0.0;
uint64_t b3GetTicks(void) { LI c; QueryPerformanceCounter(&c); return (uint64_t)c.QuadPart; }
static void init_freq(void) { if (s_inv == 0.0) { LI f; QueryPerformanceFrequency(&f); s_inv = f.QuadPart > 0 ? 1000.0 / (double)f.QuadPart : 1.0; } }
float b3GetMilliseconds(uint64_t t) { init_freq(); return (float)(s_inv * (double)(b3GetTicks() - t)); }
float b3GetMillisecondsAndReset(uint64_t *t) { uint64_t n; float ms; init_freq(); n = b3GetTicks(); ms = (float)(s_inv * (double)(n - *t)); *t = n; return ms; }
void b3Yield(void) { Sleep(0); }
void b3Sleep(int ms) { Sleep((unsigned long)ms); }
typedef struct b3Mutex { int dummy; } b3Mutex;
static b3Mutex s_mutex;
b3Mutex *b3CreateMutex(void) { return &s_mutex; }
void b3DestroyMutex(b3Mutex *m) { (void)m; }
void b3LockMutex(b3Mutex *m) { (void)m; }
void b3UnlockMutex(b3Mutex *m) { (void)m; }
typedef struct b3Semaphore { int dummy; } b3Semaphore;
static b3Semaphore s_sem;
b3Semaphore *b3CreateSemaphore(int n) { (void)n; return &s_sem; }
void b3DestroySemaphore(b3Semaphore *s) { (void)s; }
void b3WaitSemaphore(b3Semaphore *s) { (void)s; }
void b3SignalSemaphore(b3Semaphore *s) { (void)s; }
typedef void b3ThreadFunction(void *);
typedef struct b3Thread { int dummy; } b3Thread;
static b3Thread s_thread;
b3Thread *b3CreateThread(b3ThreadFunction *fn, void *ctx, const char *name) { (void)name; fn(ctx); return &s_thread; }
void b3JoinThread(b3Thread *t) { (void)t; }
#include <string.h>
// the hash value is identical across endianness (preserving cross-platform determinism).
// Equivalent to byte-wise djb2 only in spirit; values differ from the original recurrence.
uint32_t b3Hash( uint32_t hash, const uint8_t* data, int count )
{
	uint32_t result = hash;
	int i = 0;

	while ( i + 8 <= count )
	{
		uint64_t word;
		memcpy( &word, data + i, sizeof( word ) );
		result = ( result << 5 ) + result + (uint32_t)word;
		result = ( result << 5 ) + result + (uint32_t)( word >> 32 );
		i += 8;
	}

	while ( i < count )
	{
		result = ( result << 5 ) + result + data[i];
		i++;
	}

	return result;
}
