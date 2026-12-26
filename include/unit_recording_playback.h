/* A scenario recording drives a unit by replaying changes to its controls. The last tick still
   moves the unit before the game returns control to its crew. */

#ifndef UNIT_RECORDING_PLAYBACK_H
#define UNIT_RECORDING_PLAYBACK_H

#include "base_definitions.h"
#include "layout_checks.h"

enum
{
	k_recorded_control_bytes = 0x7c,
	k_recorded_direction_bytes = 0xc
};

/* The playback pool holds one recording. The decoder's end marker decides when it finishes. */
struct s_recorded_animation
{
	short salt;
	byte unknown02[2];
	long object_index;
	word remaining_ticks; /* Countdown from the scenario length, used for the script frame count. */
	/* Bit 0 finished, 1 stopped by script, 2 saved active state, 3 delete unit, 4 fix vehicle motion. */
	word flags;
	long unconsumed_ticks; /* Elapsed ticks left after subtracting event delays. */
	byte const *cursor; /* Next event in the scenario stream. */
	byte control[k_recorded_control_bytes]; /* Current unit input. */
	byte controller[k_recorded_direction_bytes]; /* Running facing, aim and look angles for version 4. */
	short version; /* Decoder table index, one less than the scenario version. */
	byte unknown9e[2];
};
CHECK_SIZE(s_recorded_animation, 0xa0);
CHECK_OFFSET(s_recorded_animation, control, 0x14);
CHECK_OFFSET(s_recorded_animation, controller, 0x90);

struct s_recorded_animation_directions;
struct playback_unit_control_view;

/* Versions 1 to 3 use the legacy reader. Version 4 tracks changes to the angles. */
struct s_recorded_animation_version
{
	/* Read the starting controls using the separate control layout version. */
	void (__stdcall *initialize)(s_recorded_animation_directions *controller,
		playback_unit_control_view *control, byte const **cursor, byte version);
	/* Consume due events. Return false only at the exact delay of the end marker. */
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

/* Start playback or reuse a finished slot. Returns false for a missing unit or recording,
   an active recording or a full pool. At cleanup, flag 8 deletes a unit without a player
   and 0x10 fixes a vehicle in place. Zero requests neither. */
bool recorded_animation_start(long unit_index, short recording_index, long flags);

#endif
