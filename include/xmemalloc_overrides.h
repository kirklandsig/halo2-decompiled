/* The game routes voice allocations to voice pools and type 1 sound driver requests to a static block. */

#ifndef XMEMALLOC_OVERRIDES_H
#define XMEMALLOC_OVERRIDES_H

/* Appends the word xdemo to the launch string when the demo disc's menu started the game. The result is
   always true. */
bool __fastcall launch_data_check_demo(void);

extern void *g_sound_driver_static_block;
extern bool g_sound_driver_static_block_used;

#endif
