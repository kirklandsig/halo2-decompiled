/* A playing sound uses its source callbacks to follow an object, update unit animations and
   release its place when playback stops. */

#ifndef SOUND_SOURCE_CALLBACKS_H
#define SOUND_SOURCE_CALLBACKS_H

struct s_sound_source_callbacks;

/* Matching object markers allow voice sharing. Weapons can also share a source limit by holder. */
extern s_sound_source_callbacks const g_sound_source_object_callback_table;
extern s_sound_source_callbacks const g_sound_source_weapon_callback_table;

/* Both can use placement from the definition or gains from the marker. Only an impulse releases a slot. */
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table;
extern s_sound_source_callbacks const g_sound_source_directional_callback_table;

#endif
