/* The memory for decoded WMA sound, which the game has only in the shared memory stage. */

#ifndef SOUND_WMA_MEMORY_H
#define SOUND_WMA_MEMORY_H

/* Allocates the two packets of the WMA codec when the shared memory stage starts. */
void __stdcall sound_wma_memory_initialize(long stage);

/* Forgets the packets when a memory stage ends. Their memory is freed with the stage. */
void __fastcall sound_wma_memory_dispose(void);

#endif
