// @flags /O2 /Gr
/* Builds the collision shape of a vehicle's friction points in the memory of its definition: sets of up to
   eight spheres, joined in one list. */

#include "base_definitions.h"
#include <new>
#include "shape_child_list.h"

#include "sphere_set_shape.h"
#include "vehicle_sphere_shapes.h"
#include "vehicle_tag_definition.h"

enum { k_first_vehicle_sphere_set = 1 };  /* the sets are numbered from 1 in their user data */

CHECK_LAYOUT(sizeof(c_physics_model_shape_list) == offsetof(s_vehicle_contact_geometry, sphere_set_count));
CHECK_OFFSET(c_physlib_shape_list, inline_children, 0x18);

// Initializes a shape list that uses the vehicle definition's array of sphere sets.
// The definition owns the array even though it occupies the list's inline storage.
// k_physlib_array_unowned_flag keeps the list from freeing it. The volatile stores match the order of the original's code.
inline c_physlib_shape_list::c_physlib_shape_list(s_vehicle_sphere_set_child *list, long count)
{
	*(long volatile *)&user_value = 0;
	*(long volatile *)&this->count = count;
	*(s_vehicle_sphere_set_child *volatile *)&sphere_set_children = list;
	*(dword volatile *)&capacity_and_flags = count | k_physlib_array_unowned_flag;
}

// The list lies in the tag's own storage. k_tag_shape_reference_count is high enough that no release frees it.
inline c_physics_model_shape_list::c_physics_model_shape_list(s_vehicle_sphere_set_child *list, long count)
	: c_physlib_shape_list(list, count)
{
	reference_count = c_bsp_surface_collection::k_tag_shape_reference_count;
}

// Builds the collision shape for the vehicle's friction points. Map loading builds the list
// in place in the physics part of the vehicle definition and numbers its sphere sets from 1.
// The loaded sphere sets lie right after the geometry entry, at geometry + 1. Their constructors
// leave the sphere count and the spheres alone.
// When a sphere hits a shape whose user data is a number from 1 through 16, c_query_batch_collector::collect
// adds eight times the number of preceding sets to the sphere index to find the friction point.
// @retail 0x205550
void vehicle_construct_sphere_shapes(void *vehicle_physics)
{
	s_vehicle_physics_definition *definition = (s_vehicle_physics_definition *)vehicle_physics;
	if (definition->geometry_count)
	{
		s_vehicle_contact_geometry *geometry = definition->geometry;
		for (long i = 0; i < geometry->sphere_set_count; i++)
		{
			new ((byte *)(geometry + 1) + i * (long)sizeof(c_physics_model_sphere_set)) c_physics_model_sphere_set;
		}
		if (geometry->sphere_set_count > 0)
		{
			s_vehicle_sphere_set_child *children = geometry->children;
			for (long child_index = 0; child_index < geometry->sphere_set_count; child_index++)
			{
				c_physics_model_sphere_set *sphere_set = (c_physics_model_sphere_set *)
					((byte *)(geometry + 1) + child_index * (long)sizeof(c_physics_model_sphere_set));
				children[child_index].sphere_set = sphere_set;
				children[child_index].collision_filter = 0;
				sphere_set->user_value = child_index + k_first_vehicle_sphere_set;
			}
			new (geometry) c_physics_model_shape_list(children, geometry->sphere_set_count);
		}
	}
}
