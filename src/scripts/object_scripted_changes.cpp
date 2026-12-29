// @flags /O2 /arch:SSE /Gr
/* Changes that scripts make to objects: attaching an object to another's marker, scaling an object and its
   children, and setting an object's velocity along its own axes. A new scale applies at once, but the pose
   on screen can blend from the old size over time. */

#include "object_kinds.h"
#include "object_datum.h"
#include "items.h"
#include "object_velocity_change.h"
#include "object_script_values.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "object_attachment.h"
#include "object_transforms.h"
#include "game_physlib_world.h"
#include "simulation_entity_create.h"
#include "object_memory_and_update.h"

// Attachment tests the whole first dword of an item even though the carried bit is in its low byte.
struct s_script_item
{
	s_object_common_datum object;
	dword item_flags;
};
CHECK_OFFSET(s_script_item, item_flags, 0x12c);

// Returns the common object record for a live object index.
// Forced inline in the recursive scale change to match the original's code.
PRIVATE __forceinline s_object_common_datum *scripted_object_get(long object_index)
{
	return OBJECT_DATUM_AT(object_index);
}

// Tries to attach other_object_index to object_index by bringing two named points on their models together.
// marker_name selects the point on the parent. other_marker_name selects the point on the child.
// With NONE or zero for the child's marker, the child's origin goes to the parent's marker.
// Does nothing if either index is NONE or the child already has a parent or is a carried item.
// Otherwise it deactivates and moves the child, even if the link is then rejected because it would
// make an object its own ancestor.
// @retail 0x10af20
void object_attach_at_markers(long object_index, long marker_name, long other_object_index, long other_marker_name)
{
	if (object_index != NONE && other_object_index != NONE)
	{
		s_object_common_datum *other = scripted_object_get(other_object_index);

		if (other->parent_index == NONE &&
			(!((1 << other->object_type) & k_object_item_mask) || !(((s_script_item *)other)->item_flags & k_item_carried_flag)))
			object_attach_by_markers(object_index, marker_name, other_object_index, other_marker_name);
	}
}

/* Sets the scale of an object and all its descendants immediately. Ignores a scale of zero or less. An object
   that stores its node orientations blends its pose from the old size over ticks, at 30 ticks a second. */
// @retail 0x10af80
void __stdcall object_scale_with_children(long object_index, real scale, short ticks)
{
	if (object_index != NONE)
	{
		long child_index = scripted_object_get(object_index)->first_child_index;

		object_change_scale(object_index, scale, (real)ticks * (1.0f / k_object_script_frames_per_second));
		while (child_index != NONE)
		{
			s_object_common_datum *child = scripted_object_get(child_index);

			object_scale_with_children(child_index, scale, ticks);
			child_index = child->next_sibling_index;
		}
	}
}

// Multiplies a vector by a number. The component stands first in each product to match the original's code.
PRIVATE __forceinline void scripted_vector_scale(vector3f const *vector, real scale, vector3f *result)
{
	result->i = vector->i * scale;
	result->j = vector->j * scale;
	result->k = vector->k * scale;
}

/* Sets an object's linear velocity from speeds along its forward, left and up axes. A squared speed
   above 0.0001 also wakes the object and its parents and requests a late update, the one after physics. */
// @retail 0x10b010
void object_set_velocity_along_axes(long object_index, real forward_speed, real left_speed, real up_speed)
{
	if (object_index != NONE)
	{
		s_object_common_datum *object = scripted_object_get(object_index);
		vector3f left;
		vector3f forward_part;
		vector3f up_part;
		vector3f forward_left_part;
		vector3f velocity;

		cross3f_staged(&object->up, &object->forward, &left);
		scripted_vector_scale(&object->forward, forward_speed, &forward_part);
		scripted_vector_scale(&left, left_speed, &velocity);
		scripted_vector_scale(&object->up, up_speed, &up_part);
		vector3f_add(&forward_part, &velocity, &forward_left_part);
		vector3f_add(&forward_left_part, &up_part, &velocity);
		object_store_velocities(object_index, &velocity, NULL, false);
		physlib_object_set_velocity(object_index, &velocity, NULL, true);
		real speed_squared = velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k;

		if (speed_squared > k_object_wake_speed_squared)
		{
			object_set_physics_at_rest(object_index, false);
			object_wake_with_parents(object_index);
			object_request_late_update(object_index);
		}
	}
}
