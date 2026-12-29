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

/* Replaces the effect on track 0 with the one named by the screen response at response_index
   in the damage effect tag. The response's curve sets the scale over time.
   An unknown playback label leaves the track alone. */
void __fastcall sound_effect_start_damage_track(long tag_index, long response_index);

/* Replace track 1 with the effect named by the label's string ID. It starts at scale 1 and has no
   end of its own. A script can change its scale by label. An unknown label leaves the track alone. */
void __fastcall sound_effect_start_script_track(long label);

/* Samples both tracks before adding elapsed seconds. Track 0 stops after a sample past its duration. Only
   the last nonempty parameter buffer goes to the sound processor, so track 1 takes precedence. */
void __stdcall sound_effect_tracks_update(real elapsed);

#endif
