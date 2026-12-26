/* The sound driver's reserved memory and the startup check for a launch from the disc's demo menu. */

#ifndef XMEMALLOC_OVERRIDES_H
#define XMEMALLOC_OVERRIDES_H

/* Startup reserves one block for all type 1 requests. Freeing it only clears the in-use flag. */
extern void *g_sound_driver_static_block;
extern bool g_sound_driver_static_block_used;

/* Appends "xdemo " to the launch arguments if the demo menu started the game and space permits.
   Always returns true. */
bool __fastcall launch_data_check_demo(void);

#endif
