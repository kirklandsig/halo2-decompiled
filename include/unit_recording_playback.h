#ifndef UNIT_RECORDING_PLAYBACK_H
#define UNIT_RECORDING_PLAYBACK_H

#include "base_definitions.h"

/* one recorded animation playing on an object (0xa0 bytes;
   src/scenario_unit_playback.cpp) */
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

struct s_recorded_animation_directions;
struct playback_unit_control_view;

struct s_recorded_animation_version
{
	void (__stdcall *initialize)(s_recorded_animation_directions *controller,
		playback_unit_control_view *control, byte const **cursor, byte version);
	bool (__stdcall *apply)(s_recorded_animation_directions *controller,
		playback_unit_control_view *control, long *remaining_ticks, byte const **cursor);
};

extern s_recorded_animation_version const g_recorded_animation_current_version;
extern s_recorded_animation_version const g_recorded_animation_legacy_version;

s_recorded_animation *recorded_animation_find(long *datum_index, long object_index);
__declspec(noinline) long recorded_animation_get_frames(long object_index);
/* plays a cutscene recording on a unit (cutscene_play: flags 0;
   cutscene_play_and_free: 8; cutscene_play_and_float: 0x10) */
bool recorded_animation_start(long unit_index, short recording_index, long flags);

#endif
