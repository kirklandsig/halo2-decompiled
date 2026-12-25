/* The kinds of source that a sound can have. */

#ifndef SOUND_SOURCE_CALLBACKS_H
#define SOUND_SOURCE_CALLBACKS_H

struct s_sound_source_callbacks;

extern s_sound_source_callbacks const g_sound_source_object_callback_table;
extern s_sound_source_callbacks const g_sound_source_weapon_callback_table;
extern s_sound_source_callbacks const g_sound_source_impulse_callback_table;
extern s_sound_source_callbacks const g_sound_source_directional_callback_table;

#endif
