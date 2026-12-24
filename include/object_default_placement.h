/* The steps that put an object at the default placement: the origin of the map, facing along the first axis.
   scenery_animation_begin and unit_start_scripted_animation take the same steps when a scripted animation is
   played relative to another object. */

#ifndef OBJECT_DEFAULT_PLACEMENT_H
#define OBJECT_DEFAULT_PLACEMENT_H

#include "base_definitions.h"
#include "globals.h"

void __stdcall object_detach_by_type(long unit_index);
void object_physics_remove_from_world(long unit_index);
struct s_location;
void object_set_position_and_axes(long object_index, point3f const *point, vector3f const *forward, vector3f const *up,
	s_location const *location, bool unknown);
void __stdcall object_change_velocities_and_wake(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity);
void object_wake_with_parents(long object_index);
void __stdcall object_add_to_clusters(long object_index, long unknown);
void object_make_active(long object_index);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void __stdcall object_refresh_nodes_and_bounds(long object_index);

struct s_object_list;
extern s_object_list *g_object_globals;

/* The field named hidden here is bit 7. object_or_parent_hidden tests bit 0. */
struct s_object_default_placement_view
{
	byte unknown000[4];
	dword : 7;
	dword hidden : 1;
	dword is_in_clusters : 1;
	dword : 23;
	byte unknown008[0xc0 - 0x8];
	byte : 6;
	byte physics_active : 1;
	byte : 1;
};

struct s_object_default_placement_header
{
	byte unknown00[8];
	s_object_default_placement_view *object;
};

inline s_object_default_placement_view *object_default_placement_get(long object_index)
{
	return ((s_object_default_placement_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* Detaches the object, resets its transform and wakes it. If the map is connected, the object
   rejoins the clusters before activation unless it is already registered. With reset_velocity set,
   the object also loses its linear and angular velocity. */
__forceinline void object_reset_default_placement(long object_index, s_object_default_placement_view *object,
	bool reset_velocity)
{
	object_detach_by_type(object_index);
	if (TEST_FIELD_BIT(object->physics_active))
		object_physics_remove_from_world(object_index);
	object_set_position_and_axes(object_index, g_real_math_origin3d, g_real_math_forward3d, g_real_math_up3d, NULL, false);
	if (reset_velocity)
		object_change_velocities_and_wake(object_index, g_real_math_zero_vector3d, g_real_math_zero_vector3d);
	object_wake_with_parents(object_index);

	s_object_default_placement_view *placed = object_default_placement_get(object_index);
	placed->hidden = false;
	if (!TEST_FIELD_BIT(placed->is_in_clusters) && g_object_globals && *(byte *)g_object_globals)
		object_add_to_clusters(object_index, 0);
	object_make_active(object_index);
}

#endif
