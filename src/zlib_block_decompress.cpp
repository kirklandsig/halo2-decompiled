// @flags /O2 /Gr /arch:SSE
/* UNKNOWN_199740.CPP: unpacking a compressed data block (0x199740); its own
   file because retail compares floats with fcomi here (/arch:SSE) */

#include "unknown_11c920.h"
#include "physical_memory.h"
#include "loop_allocator.h"
#include "unknown_080e10.h"
#include <xtl.h>

__declspec(noinline) dword function_199560(void *data, dword size);

void function_12d520(long address);
void *__stdcall loop_allocator_zalloc(void *opaque, long count, long size);
void __stdcall loop_allocator_zfree(void *opaque, void *address);
typedef void *(__stdcall *block_allocate)(void *, long, long);
typedef void (__stdcall *block_free)(void *, void *);
long __stdcall function_2cb5b0(byte *destination, long *destination_size, byte const *source, long source_size, block_allocate allocate, block_free release, void *opaque);

// @retail 0x199740
bool __stdcall function_199740(byte *buffer, long size, byte *destination, long *decompressed_size)
{
    bool result = false;
    s_loop_allocator *pool = (s_loop_allocator *)function_80e14(0x10000, 0, 0, 0, 90, 1.0f);
    if (pool)
    {
        function_18e250(pool, 0xffb0, "zlib pool", NULL);
        pool->field3c = true;
        pool->field3d = true;
        s_loop_allocator *allocator = pool;
        *decompressed_size = function_199560(buffer, size);
        if (function_2cb5b0(destination, decompressed_size, buffer + 4, size, loop_allocator_zalloc, loop_allocator_zfree, &allocator) == 0)
            result = true;
        function_12d520((long)pool);
    }
    return result;
}
