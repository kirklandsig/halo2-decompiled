/* The callback tables for the kinds of source that a sound can have. A playing sound uses them to follow an object,
   update unit animations and release its place when playback stops. */

#ifndef SOUND_SOURCE_CALLBACKS_H
#define SOUND_SOURCE_CALLBACKS_H

struct s_sound_source_callbacks;

/* For sounds on an object and for the sounds of held weapons. A marker (s_sound_marker in sound_sources.h) is the
   source record that holds the node, offset, direction, placement flags, stereo gains and weapon holder. Both kinds
   share a voice only if the entire markers are equal byte for byte.
   Weapons held by the same unit also count as one source for voice limits. */
extern s_sound_source_callbacks const g_sound_source_object_callback_table;
extern s_sound_source_callbacks const g_sound_source_weapon_callback_table;

/* For impulse sounds, which scripts and dialogue play once, and for sounds that play relative to the camera
   (sound_play_relative_to_camera). Both use the definition's placement if the marker asks for it. If the marker asks
   for its own stereo gains, they override that placement.
   Only the impulse callback releases an impulse slot on completion. */
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table;
extern s_sound_source_callbacks const g_sound_source_directional_callback_table;

#endif
