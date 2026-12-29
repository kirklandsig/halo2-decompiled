/* Only the shared memory stage provides buffers for decoded WMA sound. The menus, multiplayer
   and distributed campaigns use this stage (e_game_memory_stage in game_memory_stage_callbacks.h). */

#ifndef SOUND_WMA_MEMORY_H
#define SOUND_WMA_MEMORY_H

/* Allocates the two packets of the WMA codec when the shared memory stage starts. */
void __stdcall sound_wma_memory_initialize(long stage);

/* Forgets the packets when a memory stage ends. Their memory is freed with the stage. */
void __fastcall sound_wma_memory_dispose(void);

#endif
