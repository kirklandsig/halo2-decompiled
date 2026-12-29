/* The voices of the sound driver and the volume fades of whole sound classes.
   A standard voice uses a 3D buffer to place sounds around the listener.
   An extra effect voice can use a submix buffer alone.
   The driver muffles voices behind walls and doors.
   Scripts and the game can fade whole classes of sounds. Scripts can also prevent a cutscene from lowering
   their volume. */

#ifndef SOUND_DRIVER_VOICES_AND_FADES_H
#define SOUND_DRIVER_VOICES_AND_FADES_H

#include "base_definitions.h"

enum { k_default_filter_cutoff_hz = 8000 };

struct s_sound_driver_volumes;
struct s_sound_driver_voice_parameters;

/* Reserves the fades of all sound classes in the game state and clears them. */
void sound_class_fades_initialize(void);

/* Activate the class fades for a new map and reset every class to full volume, or zero decibels.
   No fade is running. Each class keeps its setting for whether a cutscene can lower its volume. */
void sound_class_fades_begin_map(void);

/* Mark the fades inactive without clearing their levels. */
void sound_class_fades_end_map(void);

/* Forget the fade table. Its storage belongs to the game state. */
void sound_class_fades_dispose(void);

/* Advance each fade by delta seconds. Ignore zero and negative steps. */
void __fastcall sound_class_fades_update(real delta);

/* Fade named classes containing name, or all named classes for an empty string.
   target_bits holds a real level clamped to -64 through 0 dB. Zero seconds sets it now.
   Negative time sets it on the next update with positive delta. */
void __stdcall sound_classes_fade_by_name(char const *name, long target_bits, real time);

/* Allow or prevent a temporary drop in volume for named classes containing name.
   An empty string matches every named class. */
void __fastcall sound_classes_set_ducking(char const *name, bool enable_ducking);

/* Create a standard voice's 3D buffer and return true if the device creates it.
   Route the buffer to the mix bins of the four speakers and the reverb, 6 through 10 in e_sound_mixbin.
   A mix bin is one of the device's 32 mixing buses.
   The game computes how distance lowers volume and motion changes pitch.
   Disable both device effects, called rolloff and Doppler. Return false if creation fails. */
bool __fastcall sound_driver_voice_create_buffer(long voice_index);

/* Store the game's volume and filter settings and mark each voice for a full update.
   Clamp all four linear gains to [0, 1]. Only the first three affect the mix.
   Copy the filter cutoff in hertz and gain in decibels. At frame end, update the left,
   right and reverb sends. Each send routes a copy of the sound to a mixing bus. */
void __fastcall sound_driver_set_volumes(s_sound_driver_volumes const *volumes);

/* Update a voice's position and how much its surroundings muffle it.
   Normally a move of at least 0.05 world units on any axis updates the position.
   Obstruction measures blockage along the sound path, such as walls. Occlusion measures loss through doors.
   If either level differs by at least 0.001 from its last value sent, both update. Each positive
   rate limits its level's change per update. A reverb gain change alone does nothing.
   A voice marked for a full update takes everything at once, without thresholds or rate limits. So does
   every voice during driver startup. A change in the submerged flag bypasses both rate limits and the
   threshold for the two levels, but not the one for the position.
   The flag tells whether the listener is inside its cluster's fog zone. */
void __fastcall sound_driver_voice_update(long voice_index, s_sound_driver_voice_parameters const *parameters);

#endif
