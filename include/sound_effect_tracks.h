/* Damage to a local player drives one sound effect track. Scripts control a second track that can
   override the first track's settings on the sound processor. */

#ifndef SOUND_EFFECT_TRACKS_H
#define SOUND_EFFECT_TRACKS_H

#include "base_definitions.h"

struct s_sound_effect_tracks;

extern s_sound_effect_tracks *g_sound_effect_tracks;

/* Allocates space in the game state for the two sound effect tracks. */
void sound_effect_tracks_allocate(void);

/* Clears both sound effect tracks at the start of a map. */
void sound_effect_tracks_reset(void);

/* Starts track 0 with a screen response of a damage effect, in place of what it plays. Does nothing if the
   effect's name is not found. */
void __fastcall sound_effect_start_damage_track(long tag_index, long entry_index);

/* Starts track 1 at full scale with the effect of the given name, in place of what it plays. The track has
   no end of its own. An unknown label leaves it alone. */
void __fastcall sound_effect_start_script_track(long label);

/* Samples both tracks before adding elapsed seconds. Track 0 stops after a sample past its duration. Only
   the last nonempty parameter buffer goes to the sound processor, so track 1 takes precedence. */
void __stdcall sound_effect_tracks_update(real elapsed);

#endif
