/* Scripts can preload a looping sound before it plays. */

#ifndef LOOPING_SOUND_PRELOAD_H
#define LOOPING_SOUND_PRELOAD_H

/* Requests the first chunk of the main loop sound on each track. A definition index of NONE does nothing. */
void __fastcall looping_sound_definition_request_first_chunks(long definition_index);

#endif
