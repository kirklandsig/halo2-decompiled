/* The scenario places box-shaped trigger volumes in the world or on an object's node. */

#ifndef TRIGGER_VOLUMES_H
#define TRIGGER_VOLUMES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

// Extents run from the position corner along the forward, left and up axes.
// A named object places the box relative to one of its nodes.
struct s_scenario_trigger_volume
{
	byte unknown00[4];
	short object_name_index;
	byte unknown06[2];
	long node_name;
	vector3f forward;
	vector3f up;
	point3f position;
	vector3f extents;
	real radius;
	short kill_volume_index; /* NONE without a kill volume */
	byte unknown42[2];
};
CHECK_OFFSET(s_scenario_trigger_volume, position, 0x24);
CHECK_OFFSET(s_scenario_trigger_volume, extents, 0x30);
CHECK_OFFSET(s_scenario_trigger_volume, kill_volume_index, 0x40);
CHECK_SIZE(s_scenario_trigger_volume, 0x44);

/* Writes the volume-to-world transform and returns true on success.
   Leaves the transform untouched and returns false if the named object or its attachment node is missing. */
bool __fastcall trigger_volume_get_matrix(long trigger_volume_index, transform4x3f *matrix);

/* Test a world point strictly inside the box. A point on a face, a missing transform or zero scale fails. */
bool __fastcall trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* Return true if the center of the object's bounds is strictly inside the trigger volume.
   An object_index of NONE is always outside.
   trigger_volume_index must name a volume in the loaded scenario. */
bool __fastcall trigger_volume_contains_object(long object_index, long trigger_volume_index);

#endif
