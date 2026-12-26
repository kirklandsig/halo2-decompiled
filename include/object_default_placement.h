/* Scripted animations can reset an object to the map origin, facing along the first axis, before
   playing a motion relative to another object. */

#ifndef OBJECT_DEFAULT_PLACEMENT_H
#define OBJECT_DEFAULT_PLACEMENT_H

#include "base_definitions.h"
#include "globals.h"
#include "object_attachment.h"
#include "object_datum.h"
#include "object_transforms.h"
#include "object_velocity_change.h"
#include "simulation_entity_create.h"

/* The reset reads placement and physics bits directly from this view of s_object_common_datum.
   Placement controls entry into clusters. The separate visibility bit is tested by object_or_parent_hidden. */
struct s_object_default_placement_view
{
	byte unknown000[4];
	dword : 7;
	dword is_placement_hidden : 1;
	dword is_in_clusters : 1;
	dword : 23;
	byte unknown008[0xc0 - 0x8];
	byte : 6;
	byte physics_active : 1;
	byte : 1;
};

/* The object pointer in s_object_header_datum selects the placement view above. */
struct s_object_default_placement_header
{
	byte unknown00[8];
	s_object_default_placement_view *object;
};

struct s_object_globals;

extern s_object_globals *g_object_globals;

/* Requires a live index. Read the slot again after a move. */
inline s_object_default_placement_view *object_default_placement_get(long object_index)
{
	return ((s_object_default_placement_header *)g_object_headers->data)[
		object_index & k_object_pool_index_mask].object;
}

/* Detaches the object, removes it from active physics, resets its transform and wakes it.
   Clears the placement hiding flag and rejoins the clusters if the map is connected and the object
   is unregistered. Activation requires a cluster. reset_velocity clears both velocities. */
__forceinline void object_reset_default_placement(long object_index, s_object_default_placement_view *object,
	bool reset_velocity)
{
	object_detach_by_type(object_index);
	if (TEST_FIELD_BIT(object->physics_active))
		object_physics_remove_from_world(object_index);
	object_set_position_and_axes(object_index, g_real_math_origin3d, g_real_math_forward3d,
		g_real_math_up3d, NULL, false);
	if (reset_velocity)
		object_change_velocities_and_wake(object_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
	object_wake_with_parents(object_index);

	s_object_default_placement_view *placed = object_default_placement_get(object_index);
	placed->is_placement_hidden = false;
	if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
		object_add_to_clusters(object_index, 0);
	object_make_active(object_index);
}

#endif
