/* Finds a recorded animation of the scenario by its name. */

#ifndef RECORDED_ANIMATION_LOOKUP_H
#define RECORDED_ANIMATION_LOOKUP_H

#include "base_definitions.h"
#include "layout_checks.h"

#define k_recorded_animation_name_length 0x20

// The scenario stores the control stream and its duration separately from the playback state.
struct s_scenario_recorded_animation
{
	char name[k_recorded_animation_name_length];
	byte event_version; /* The format of the timed events, 1 to 4 */
	byte unknown21;
	byte control_version; /* The layout of the unit's controls at the start of the stream */
	byte unknown23;
	short length_ticks;
	byte unknown26[0x30 - 0x26];
	byte const *control_stream;
};

CHECK_SIZE(s_scenario_recorded_animation, 0x34);
CHECK_OFFSET(s_scenario_recorded_animation, control_stream, 0x30);

/* The part of s_loaded_scenario (globals.h) that lists the recordings. */
struct s_scenario_recordings_view
{
	byte unknown000[0x110];
	long recorded_animation_count;
	s_scenario_recorded_animation *unit_recordings;
};

CHECK_OFFSET(s_scenario_recordings_view, unit_recordings, 0x114);

/* Returns the index of the first entry with the name, or NONE. Upper and lower case count as the same. */
short __fastcall recorded_animation_find_by_name(s_scenario_recordings_view const *scenario, char const *name);

#endif
