/* The voices of the sound driver: their buffers and mix bins, position, volumes, obstruction, occlusion
   and filter. */

#ifndef SOUND_DRIVER_VOICES_AND_FADES_H
#define SOUND_DRIVER_VOICES_AND_FADES_H

#include "base_definitions.h"

struct s_sound_driver_volumes;
struct s_sound_driver_voice_parameters;

/* Reserves the fades of all sound classes in the game state and clears them. */
void sound_class_fades_initialize(void);

/* Starts a new map with every class at full volume, which is zero decibels, and no fade running. */
void sound_class_fades_begin_map(void);

void sound_class_fades_end_map(void);
void sound_class_fades_dispose(void);

/* Moves the level of each class toward its target; delta is the time passed in seconds. One variable holds
   both the fraction of the step and the time left. */
void __fastcall sound_class_fades_update(real delta);

/* Fades named classes containing the search text. */
void __stdcall sound_classes_fade_by_name(char const *name, long target_bits, real time);

/* Chooses for the sound classes whose names contain the text whether an ambience, such as a playing
   cutscene, makes them quieter. */
void __fastcall sound_classes_set_ducking(char const *name, bool enable_ducking);

/* Creates the 3D buffer of a standard voice, into which its stream plays. It goes to the 3D speaker bins 6
   to 9 and the reverb bin 10. The device's own rolloff and Doppler effect are switched off. */
bool __fastcall sound_driver_voice_create_buffer(long voice_index);

/* Stores the volumes the game sets, limited to 0 to 1, hands them to the effects processor with the next
   sound_driver_end_frame and marks every voice, so that its next update sends everything. */
void __fastcall sound_driver_set_volumes(s_sound_driver_volumes const *volumes);

/* Normally a move of 0.05 world units on any axis updates position. */
void __fastcall sound_driver_voice_update(long voice_index, s_sound_driver_voice_parameters const *parameters);

#endif
