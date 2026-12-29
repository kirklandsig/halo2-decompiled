/* The sound driver's reserved memory. */

#ifndef XMEMALLOC_OVERRIDES_H
#define XMEMALLOC_OVERRIDES_H

/* Every XMemAlloc request for the sound driver allocator (0x82) with dwObjectType 1 gets this block,
   reserved at startup by sound_driver_static_block_initialize. It ignores the requested size and whether
   the block is already in use. XMemFree only clears the in-use flag. */
extern void *g_sound_driver_static_block;
extern bool g_sound_driver_static_block_used;

#endif
