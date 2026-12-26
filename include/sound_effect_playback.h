/* Sound effects: further sounds and looping sounds that play along with a sound, up to 16 effects at once. */

#ifndef SOUND_EFFECT_PLAYBACK_H
#define SOUND_EFFECT_PLAYBACK_H

#include "base_definitions.h"

/* What an effect does with its entries (sound_effect_play_entries). */
enum e_sound_effect_mode
{
	_sound_effect_starts,
	_sound_effect_goes_on,
	_sound_effect_ends
};

/* Starts the effect of a platform playback on its own, without a sound and without a position. The result
   is NONE if the playback has no effect or no effect is free. */
long __fastcall sound_effect_start_standalone(long platform_playback, real scale, short sound_flags);

/* Tells the entries of an effect to end. The next sound_effects_update deletes the effect. */
void __fastcall sound_effect_stop(long effect_index);

/* Deletes effects marked for removal and continues the others if sound_effect_can_update allows it. */
void __fastcall sound_effects_update(void);

/* Makes the pool of the effects in the static memory pool. */
bool __fastcall sound_effects_initialize(void);

/* Deletes all effects at once, without telling their entries to end. */
void __fastcall sound_effects_delete_all(void);

/* Plays the entries of an effect where it is now; mode is an e_sound_effect_mode. */
void __stdcall sound_effect_play_entries(long effect_index, long mode);

#endif
