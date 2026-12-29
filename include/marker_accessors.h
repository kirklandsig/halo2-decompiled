/* Reads the position and facing angle of a starting location or scenario marker. Angles are in radians.
   The caller can pass NULL for either output. */

#ifndef MARKER_ACCESSORS_H
#define MARKER_ACCESSORS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

struct s_marker_position_angle
{
	point3f position;
	real angle;
};
CHECK_SIZE(s_marker_position_angle, 0x10);

/* Copies the requested position and facing angle from the record.
   Starting locations and scenario markers both begin with these fields. */
void __fastcall marker_record_get_position_and_angle(
	s_marker_position_angle const *record, point3f *position, real *angle);

/* Reads the position and facing angle from g_scenario->marker_entries[index].
   The caller must supply a valid index. */
void __fastcall marker_get_position_and_angle(long index, point3f *position, real *angle);

#endif
