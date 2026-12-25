/* Player spawns and teleporters take their positions and facing angles from the scenario. */

#ifndef MARKER_ACCESSORS_H
#define MARKER_ACCESSORS_H

#include "base_definitions.h"

struct s_marker_position_angle;
union point3f;

void __fastcall marker_record_get_position_and_angle(
	s_marker_position_angle const *record, point3f *position, real *angle);
void __fastcall marker_get_position_and_angle(long index, point3f *position, real *angle);

#endif
