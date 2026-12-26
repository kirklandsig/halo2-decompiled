// @flags /O2 /Gr
// Player spawns and teleporters take their positions and facing angles from the scenario.
// Angles are in radians. Callers can pass NULL for either output.

#include "base_definitions.h"
#include "globals.h"
#include "marker_accessors.h"

// Starting locations and teleporter markers both begin with a position and facing angle.
struct s_marker_position_angle
{
	point3f position;
	real angle;
};

// @retail 0x11c7d0
void marker_record_get_position_and_angle(s_marker_position_angle const *record,
	point3f *position, real *angle)
{
	if (position)
		*position = record->position;
	if (angle)
		*angle = record->angle;
}

// @retail 0x11c800
void marker_get_position_and_angle(long index, point3f *position, real *angle)
{
	s_marker_entry const *entry = &g_scenario->marker_entries[index];
	if (position)
		*position = entry->position;
	if (angle)
		*angle = *(real const *)entry->facing_angle;
}
