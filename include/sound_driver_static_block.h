/* The sound driver reserves one 0xcc-byte block from the static memory pool at startup.
   Every type 1 request to the sound driver allocator gets this same block, even while it is in use. */

#ifndef SOUND_DRIVER_STATIC_BLOCK_H
#define SOUND_DRIVER_STATIC_BLOCK_H

/* Takes the block, aligned to 16 bytes, from the static memory pool and marks it free. */
void __fastcall sound_driver_static_block_initialize(void);

#endif
