/* Spawn points and teleporter markers supply a position and facing angle in radians. Either output can be NULL. */

#ifndef MARKER_ACCESSORS_H
#define MARKER_ACCESSORS_H

#include "base_definitions.h"

struct s_marker_position_angle;
union point3f;

/* Starting locations and scenario markers both begin with a position and a facing angle. */
void __fastcall marker_record_get_position_and_angle(
	s_marker_position_angle const *record, point3f *position, real *angle);

/* Reads the marker at the supplied scenario index without checking its range. */
void __fastcall marker_get_position_and_angle(long index, point3f *position, real *angle);

#endif
