/* Starts the timer that keeps a sound from being played again too soon. */

#ifndef SOUND_COOLDOWN_H
#define SOUND_COOLDOWN_H

#include "base_definitions.h"

/* Returns false unless the sound has one pitch range and a separate permutation history. */
bool __fastcall sound_set_cooldown(long definition_index, real seconds);

#endif
