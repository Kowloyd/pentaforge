#include "AllocationGuard.h"
#include <cstdlib>

static thread_local bool watching = false;
static thread_local int hits = 0;

AllocationGuard::AllocationGuard()  { hits = 0; watching = true; }
AllocationGuard::~AllocationGuard() { watching = false; }
int AllocationGuard::count() const  { return hits; }

#if defined (__GLIBC__)
// Replacing malloc itself also catches operator new and JUCE's HeapBlock.
extern "C"
{
void* __libc_malloc (size_t);
void* __libc_calloc (size_t, size_t);
void* __libc_realloc (void*, size_t);
void  __libc_free (void*);
void* malloc (size_t n)             { if (watching) ++hits; return __libc_malloc (n); }
void* calloc (size_t a, size_t b)   { if (watching) ++hits; return __libc_calloc (a, b); }
void* realloc (void* p, size_t n)   { if (watching) ++hits; return __libc_realloc (p, n); }
void  free (void* p)                { if (watching && p != nullptr) ++hits; __libc_free (p); }
}
bool AllocationGuard::supported() { return true; }
#else
bool AllocationGuard::supported() { return false; }
#endif
