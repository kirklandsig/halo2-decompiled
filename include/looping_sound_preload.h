/* Scripts can preload a looping sound before it plays. Sound data loads in pieces called chunks,
   and a sound needs its first chunk to start. */

#ifndef LOOPING_SOUND_PRELOAD_H
#define LOOPING_SOUND_PRELOAD_H

/* Requests the first chunk of each track's normal loop sound without waiting for it.
   Each pitch range offers variations called permutations. The request uses the first permutation
   in the first pitch range. A definition index of NONE does nothing. */
void __fastcall looping_sound_definition_request_first_chunks(long definition_index);

#endif
