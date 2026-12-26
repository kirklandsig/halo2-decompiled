/* A playing sound uses its source callbacks to follow an object, update unit animations and
   release its place when playback stops. */

#ifndef SOUND_SOURCE_CALLBACKS_H
#define SOUND_SOURCE_CALLBACKS_H

struct s_sound_source_callbacks;

/* Object and weapon sounds compare the entire marker byte for byte when sharing a voice.
   Weapons held by the same unit also count as one source for voice limits. */
extern s_sound_source_callbacks const g_sound_source_object_callback_table;
extern s_sound_source_callbacks const g_sound_source_weapon_callback_table;

/* Both apply the definition's placement first. The marker's own stereo gains override it.
   Only the impulse callback releases an impulse slot on completion. */
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table;
extern s_sound_source_callbacks const g_sound_source_directional_callback_table;

#endif
