/* Declares the allocator that supplies no memory and its callback that returns zero.
   virtual_memory.cpp also defines the allocator that gets whole pages from the system. */

#ifndef VIRTUAL_MEMORY_H
#define VIRTUAL_MEMORY_H

/* Its allocation callback returns zero and its release callback does nothing. */
extern const void *g_null_memory_allocator;

/* Ignores its argument and returns 0. It stands in callback tables where nothing is to be done. */
long __stdcall callback_return_zero(long unused);

#endif
