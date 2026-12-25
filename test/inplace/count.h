#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static long n_alloc, n_free;
static void said(void) { fprintf(stderr, " allocs %ld frees %ld\n", n_alloc, n_free); }
__attribute__((constructor)) static void start(void) { atexit(said); }
static inline void *c_malloc(size_t n) { n_alloc++; return malloc(n); }
static inline void *c_realloc(void *p, size_t n) { n_alloc++; return realloc(p, n); }
static inline void c_free(void *p) { if (p) n_free++; free(p); }
#define malloc c_malloc
#define realloc c_realloc
#define free c_free
