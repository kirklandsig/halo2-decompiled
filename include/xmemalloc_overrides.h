/* The sound driver's reserved memory. */

#ifndef XMEMALLOC_OVERRIDES_H
#define XMEMALLOC_OVERRIDES_H

/* Every type 1 sound driver request gets the same block reserved at startup, regardless of the
   requested size or whether the block is already in use. Freeing it only clears the in-use flag. */
extern void *g_sound_driver_static_block;
extern bool g_sound_driver_static_block_used;

#endif
