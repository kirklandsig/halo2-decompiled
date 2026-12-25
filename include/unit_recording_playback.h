/* The cutscene recordings that play on units: a recording holds the controls of a unit over time, and
   playing it moves the unit as if it were controlled. scenario_unit_playback.cpp holds the pool and the
   calls. */

#ifndef UNIT_RECORDING_PLAYBACK_H
#define UNIT_RECORDING_PLAYBACK_H

#include "base_definitions.h"

/* One recording that plays on a unit (0xa0 bytes). remaining_ticks starts at the length of the recording and counts
   down. unconsumed_ticks is the time not yet used up by the events of the stream at cursor. version is the
   index in g_recorded_animation_versions_table. flags: bit 0 finished, bit 1 also set when a script stops it,
   bit 2 the saved active state copied to unit flag 0 before unit_set_active runs, bit 3 a request to delete
   the unit unless tied to a player, bit 4 a request to fix a vehicle in place at the end. */
struct s_recorded_animation
{
	short salt;
	byte unknown02[2];
	long object_index;
	word remaining_ticks;
	word flags;
	long unconsumed_ticks;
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
		playback_unit_control_view *control, long *unconsumed_ticks, byte const **cursor);
};

extern s_recorded_animation_version const g_recorded_animation_current_version;
extern s_recorded_animation_version const g_recorded_animation_legacy_version;

/* Finds the object's recording, even if it has finished and awaits cleanup. Returns null if absent.
   If supplied, datum_index receives the pool index or NONE. */
s_recorded_animation *recorded_animation_find(long *datum_index, long object_index);
/* Returns the ticks left as frames at 30 per second, or zero without a recording. */
__declspec(noinline) long recorded_animation_get_frames(long object_index);
/* Starts a scenario recording unless the unit already plays one. At the end, flag 8 requests deletion
   unless the unit is tied to a player, and 0x10 fixes a vehicle in place. Passing 0 adds neither flag. */
bool recorded_animation_start(long unit_index, short recording_index, long flags);

#endif
