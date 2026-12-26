/* Gives the allocators whole pages of memory from the system, and the allocator that gives no memory. */

#ifndef VIRTUAL_MEMORY_H
#define VIRTUAL_MEMORY_H

/* Its allocation callback returns zero and its release callback does nothing. */
extern const void *g_null_memory_allocator;

/* Ignores its argument and returns 0. It stands in callback tables where nothing is to be done. */
long __stdcall callback_return_zero(long unused);

#endif
