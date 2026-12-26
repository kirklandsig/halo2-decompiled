/* The sound driver's reserved memory and the startup check for a launch from the disc's demo menu. */

#ifndef XMEMALLOC_OVERRIDES_H
#define XMEMALLOC_OVERRIDES_H

/* Every type 1 sound driver request gets the same block reserved at startup, regardless of the
   requested size or whether the block is already in use. Freeing it only clears the in-use flag. */
extern void *g_sound_driver_static_block;
extern bool g_sound_driver_static_block_used;

/* A title launch with the payload "XDEMOS" appends as much of "xdemo " as fits in the launch
   arguments. The trailing space matters because main_play_intro_movie tests for "xdemo".
   Always returns true. */
bool __fastcall launch_data_check_demo(void);

#endif
