#ifndef UNKNOWN_1FB360_H
#define UNKNOWN_1FB360_H

#include "unknown_11c920.h"

/* one recorded animation playing on an object (0xa0 bytes;
   src/unknown_1fb350.cpp) */
struct s_recorded_animation
{
	short salt;
	byte unknown02[2];
	long object_index;
	word ticks;
	word flags;
	long remaining_ticks;
	byte const *cursor;
	byte control[0x90 - 0x14];
	byte controller[0x9c - 0x90];
	short version;
	byte unknown9e[2];
};

struct s_type_339e8b;
struct playback_unit_control_view;

struct s_recorded_animation_version
{
	void (__stdcall *initialize)(s_type_339e8b *controller,
		playback_unit_control_view *control, byte const **cursor, byte version);
	bool (__stdcall *apply)(s_type_339e8b *controller,
		playback_unit_control_view *control, long *remaining_ticks, byte const **cursor);
};

extern s_recorded_animation_version const g_46fd4c;
extern s_recorded_animation_version const g_46fd54;

s_recorded_animation *recorded_animation_find(long *datum_index, long object_index);
__declspec(noinline) long recorded_animation_get_frames(long object_index);
/* plays a cutscene recording on a unit (cutscene_play: flags 0;
   cutscene_play_and_free: 8; cutscene_play_and_float: 0x10) */
bool function_1fb360(long unit_index, short recording_index, long flags);

#endif
