/* The few C runtime pieces Box3D needs that msvcrt.dll doesn't export in a usable form. */
#include <stddef.h>
#include <stdarg.h>
typedef struct _iobuf FILE;
int _vsnprintf(char *, size_t, const char *, va_list);
double sin(double); double floor(double); double fmod(double, double);
int _fltused = 0;
float sqrtf(float x) { float r; __asm__("sqrtss %1, %0" : "=x"(r) : "x"(x)); return r; }
float sinf(float x) { return (float)sin((double)x); }
float remainderf(float x, float y) {
    double q = (double)x / (double)y, n = floor(q + 0.5);
    if (n - q == 0.5 && fmod(n, 2.0) != 0.0) n -= 1.0;   /* ties to even */
    return (float)((double)x - n * (double)y);
}
int vsnprintf(char *b, size_t n, const char *f, va_list a) { int r; if (!n) return 0; r = _vsnprintf(b, n, f, a); b[n - 1] = 0; return r < 0 ? (int)n - 1 : r; }
int snprintf(char *b, size_t n, const char *f, ...) { va_list a; int r; va_start(a, f); r = vsnprintf(b, n, f, a); va_end(a); return r; }
int strncpy_s(char *d, size_t dn, const char *s, size_t n) { size_t i; if (!d || !dn) return 22; for (i = 0; i + 1 < dn && i < n && s[i]; i++) d[i] = s[i]; d[i] = 0; return 0; }
int fopen_s(FILE **f, const char *p, const char *m) { (void)p; (void)m; *f = 0; return 2; }
int fscanf_s(FILE *f, const char *fmt, ...) { (void)f; (void)fmt; return -1; }

/* Stack probe (the compiler calls this for functions that need more than a page of stack).
   eax = bytes wanted. Touches each page from the current stack top down, in order, so Windows
   grows the stack one guard page at a time, then moves esp down by that many bytes and returns. */
__asm__(
    ".globl __chkstk\n"
    "__chkstk:\n"
    "    pushl %ecx\n"
    "    leal 8(%esp), %ecx\n"        /* esp before the call */
    "    subl %eax, %ecx\n"           /* the new stack top */
    "    movl %esp, %eax\n"
    "1:  subl $0x1000, %eax\n"
    "    cmpl %ecx, %eax\n"
    "    jb 2f\n"
    "    testl %eax, (%eax)\n"
    "    jmp 1b\n"
    "2:  testl %eax, (%ecx)\n"
    "    movl %esp, %eax\n"           /* eax -> saved ecx, then the return address */
    "    movl %ecx, %esp\n"
    "    pushl 4(%eax)\n"
    "    movl (%eax), %ecx\n"
    "    ret\n");
