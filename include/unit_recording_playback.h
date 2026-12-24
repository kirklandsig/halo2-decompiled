/* The cutscene recordings that play on units: a recording holds the controls of a unit over time, and
   playing it moves the unit as if it were controlled. scenario_unit_playback.cpp holds the pool and the
   calls. */

#ifndef UNIT_RECORDING_PLAYBACK_H
#define UNIT_RECORDING_PLAYBACK_H

#include "base_definitions.h"

/* One recording that plays on a unit (0xa0 bytes). ticks starts at the length of the recording and counts
   down. remaining_ticks is the time not yet used up by the events of the stream at cursor. version is the
   index in g_recorded_animation_versions_table. flags: bit 0 finished, bit 1 also set when a script stops it,
   bit 2 the value that bit 0 of the unit's own flags gets at the end, bit 3 the unit is deleted at the end,
   bit 4 a vehicle is fixed in place at the end. */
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

/* The reader of one version of the recordings. initialize sets up the controls; apply reads the events
   that are due and returns false when the recording is over. */
struct s_recorded_animation_version
{
	void (__stdcall *initialize)(s_recorded_animation_directions *controller,
		playback_unit_control_view *control, byte const **cursor, byte version);
	bool (__stdcall *apply)(s_recorded_animation_directions *controller,
		playback_unit_control_view *control, long *remaining_ticks, byte const **cursor);
};

extern s_recorded_animation_version const g_recorded_animation_current_version;
extern s_recorded_animation_version const g_recorded_animation_legacy_version;

/* the recording that plays on an object, or null; datum_index may be null, else it gets the index in the
   pool */
s_recorded_animation *recorded_animation_find(long *datum_index, long object_index);
/* the frames (30 a second) left of the object's recording, 0 without one */
__declspec(noinline) long recorded_animation_get_frames(long object_index);
/* Plays a cutscene recording of the scenario on a unit; false if the unit already plays one. flags: 8
   deletes the unit at the end unless it is tied to a player, 0x10 fixes a vehicle in place at the end, 0 does
   neither. */
bool recorded_animation_start(long unit_index, short recording_index, long flags);

#endif
