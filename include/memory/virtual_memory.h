/* Declares the allocator that supplies no memory and its callback that returns zero.
   virtual_memory.cpp also defines the allocator that gets whole pages from the system. */

#ifndef VIRTUAL_MEMORY_H
#define VIRTUAL_MEMORY_H

/* The allocator for a pool that already has its storage. Its allocation callback returns zero and its release callback
   does nothing. Cast the address of this variable to c_data_allocator * (data_array.h), as globals.cpp does for
   g_memory_noop_allocator. */
extern const void *g_null_memory_allocator;

/* Ignores its argument and returns 0. It stands in callback tables where nothing is to be done. */
long __stdcall callback_return_zero(long unused);

#endif
