/* The driver places voices in the world and adjusts their levels as walls or water muffle them.
   Scripts can fade whole classes of sounds or keep them at full level during a cutscene. */

#ifndef SOUND_DRIVER_VOICES_AND_FADES_H
#define SOUND_DRIVER_VOICES_AND_FADES_H

#include "base_definitions.h"

struct s_sound_driver_volumes;
struct s_sound_driver_voice_parameters;

/* Reserves the fades of all sound classes in the game state and clears them. */
void sound_class_fades_initialize(void);

/* Starts a new map with every class at full volume, which is zero decibels, and no fade running. */
void sound_class_fades_begin_map(void);

/* Mark the fades inactive without clearing their levels. */
void sound_class_fades_end_map(void);

/* Forget the fade table. Its storage belongs to the game state. */
void sound_class_fades_dispose(void);

/* Advance each fade by delta seconds. Ignore zero and negative steps. */
void __fastcall sound_class_fades_update(real delta);

/* Fade named classes containing name, or all named classes for an empty string. target_bits holds
   a real level clamped to -64 through 0 dB. Zero seconds sets it now. Negative time waits one step. */
void __stdcall sound_classes_fade_by_name(char const *name, long target_bits, real time);

/* Allow or prevent a temporary drop in volume for named classes containing name.
   An empty string matches every named class. */
void __fastcall sound_classes_set_ducking(char const *name, bool enable_ducking);

/* Route a standard voice through a 3D buffer to speaker bins 6 through 9 and reverb bin 10.
   Disable device rolloff and Doppler. Return false if the device cannot create the buffer. */
bool __fastcall sound_driver_voice_create_buffer(long voice_index);

/* Clamp volumes to [0, 1] for the next sound_driver_end_frame. Mark each voice for a full update. */
void __fastcall sound_driver_set_volumes(s_sound_driver_volumes const *volumes);

/* Send position changes of at least 0.05 world units on any axis. Update obstruction and occlusion
   separately, bypassing their rate limits when the listener enters or leaves water. */
void __fastcall sound_driver_voice_update(long voice_index, s_sound_driver_voice_parameters const *parameters);

#endif
