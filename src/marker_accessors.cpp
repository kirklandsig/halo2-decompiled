// @flags /O2 /Gr
#include "base_definitions.h"
#include "globals.h"

// player_spawn_unit passes a 0x34-byte record; only this prefix is read here.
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
