// @flags /O2 /arch:SSE /Gr
// The bodies and query volumes of a vehicle's physics component, and the search for the height at which a
// body has room.
#include "base_definitions.h"
#include "unit_record.h"
#include "havok_component_query_volumes.h"
#include <float.h>
#include <new>
#include "game_havok_world.h"
#include "havok_component_model_bodies.h"
#include "havok_transform.h"
#include "vehicles.h"
#include "vehicle_contact_bounds.h"
#include "vehicle_tag_definition.h"

#define k_vehicle_fixed_motion_bit 2
#define k_vehicle_query_allow_when_disabled_bit 1
#define k_collision_filter_group_shift 16
#define _collision_layer_vehicle 0xc
#define k_sse_exception_mask_bits 0x1f80
#define k_sse_clear_status_flags_mask 0xffffffc0

enum
{
	_bounds_min_x = 0,
	_bounds_max_x,
	_bounds_min_y,
	_bounds_max_y,
	_bounds_min_z,
	_bounds_max_z,
	k_query_bounds_count
};

enum
{
	k_fpu_default_control_word = 0x9001f,
	k_fpu_exception_mask_bits = 0x8001f,
	k_fpu_control_word_mask = 0xfffff
};

__declspec(noinline) void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result);

// Each set holds up to eight friction point spheres. slot10 returns the number of sets.
class c_havok_vehicle_shape_list
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void slot4() = 0;
	virtual void slot5() = 0;
	virtual void slot6() = 0;
	virtual void slot7() = 0;
	virtual void slot8() = 0;
	virtual void slot9() = 0;
	virtual long slot10() = 0;
};

__declspec(noinline) void havok_component_build_vehicle_bodies(s_havok_component *component);

// Builds a vehicle's bodies from its model. A valid main body allows two optional query volumes
// on the vehicle layer. Sphere sets supply the friction point volume. Damage can suppress the box
// independently. havok_component_add_to_world inserts the volumes later.
// @retail 0x1d56f0
void havok_component_build_vehicle_bodies(s_havok_component *component)
{
	s_vehicle_record *object = (s_vehicle_record *)OBJECT_DATUM_AT(component->object_index);
	byte *definition = g_tag_instances[object->definition_index & 0xffff].bytes;
	bool force_fixed_motion = (bool)((object->vehicle_flags_low >> k_vehicle_fixed_motion_bit) & 1);
	component->maximum_body_level = (byte)havok_component_build_from_model(component, force_fixed_motion, false, true);
	char main_body_index = component->main_rigid_body_index;
	if (main_body_index >= 0 && main_body_index < component->rigid_bodies.size)
	{
		// Written this way to match the original's code.
		short const &converted_index = (short)main_body_index;
		if (converted_index != NONE)
		{
			byte *physics = (byte *)&((s_vehicle_tag_definition *)definition)->physics;
			bool allow_when_disabled = false;
			// definition + 0x2f8 and physics + 0x4c both address geometry_count.
			// The geometry pointer at physics + 0x50 leads to the list and its sphere_set_count at +0x38.
			if (*(long *)(definition + 0x2f8))
			{
				byte *shape = *(byte **)(physics + 0x50);
				if (*(long *)(shape + 0x38) > 0)
				{
					// A single sphere set serves as the shape without its enclosing list.
					if (((c_havok_vehicle_shape_list *)shape)->slot10() <= 1)
						shape += 0x60;
					if (shape)
					{
						c_contact_query_transform_info info;
						transform4x3f matrix;
						havok_component_object_matrix_get(component, &matrix);
						info.collision_shape = shape;
						info.collision_filter = ((component->object_index + 1) << k_collision_filter_group_shift) | _collision_layer_vehicle;
						havok_transform_from_matrix((s_havok_transform *)&info.transform, &matrix);
						component->query_shape_volume = (c_havok_placed_query_shape *)::new (
							contact_query_allocate(sizeof(c_contact_query_transform_volume)))
							c_contact_query_transform_volume(&info);
					}
				}
				if (*(long *)(physics + 0x4c))
				{
					allow_when_disabled = (bool)((*(dword *)(*(byte **)(physics + 0x50) + 0x3c) >>
						k_vehicle_query_allow_when_disabled_bit) & 1);
				}
			}
			// Bit 0 at +0x3c marks a box. Bit 1 allows its use even when damage disables the vehicle.
			if (allow_when_disabled || !vehicle_is_disabled_by_damage(component->object_index))
			{
				real bounds[k_query_bounds_count];
				if (vehicle_get_contact_query_bounds(component, physics, bounds))
				{
					c_contact_query_bounds_info info;
					info.minimum.set(bounds[_bounds_min_x], bounds[_bounds_min_y], bounds[_bounds_min_z]);
					info.maximum.set(bounds[_bounds_max_x], bounds[_bounds_max_y], bounds[_bounds_max_z]);
					info.collision_filter = ((component->object_index + 1) << k_collision_filter_group_shift) | _collision_layer_vehicle;
					component->query_bounds_volume = (long)new c_contact_query_bounds_volume(&info);
				}
			}
		}
	}
}

/* Tests vertical offsets from step_count * step_height back toward zero, excluding zero.
   Moves the body to the first clear position and returns true. On success settled_steps counts
   the tests made, with the sign of step_count. On failure the body stays in place. */
// @retail 0x1d5120
bool s_havok_component::havok_component_adjust_body_height(long rigid_body_index, long collision_layer, long shape_address,
	real step_height, long step_count, long *settled_steps)
{
	bool is_adjusted = false;
	// Floating point exceptions are masked during the tests.
	_control87(k_fpu_default_control_word, k_fpu_exception_mask_bits);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_mask_bits);
	hkTransform pose;
	c_contact_query_transform_volume *volume;
	{
		c_contact_query_transform_info volume_info;
		pose.set(havok_component_rigid_body_get(rigid_body_index, this)->m_motion->m_transform);
		volume_info.transform.set(pose);
		volume_info.collision_shape = (void *)shape_address;
		// The volume starts at the body's current pose. Only the test pose moves to the far end.
		((real *)&pose.m_translation.m_quad)[2] += (real)step_count * step_height;
		volume_info.collision_filter = ((object_index + 1) << k_collision_filter_group_shift) | collision_layer;
		volume = new c_contact_query_transform_volume(&volume_info);
	}
	((c_contact_query_world *)g_physics_simulation_world)->add(volume);
	c_contact_presence presence;
	bool goes_up = step_count > 0;
	// remaining_steps counts the tests left after the current one, with the sign of step_count.
	long remaining_steps = step_count - (goes_up ? 1 : -1);
	while (goes_up ? remaining_steps >= 0 : remaining_steps <= 0)
	{
		presence.found = false;
		((c_havok_placed_query_shape *)volume)->query_shape_set_transform(pose);
		((c_contact_query_dispatch *)volume)->query(&presence);
		if (!presence.found)
		{
			*settled_steps = step_count - remaining_steps;
			hkTransform body_transform;
			body_transform.m_rotation.m_col0.set(pose.m_rotation.m_col0(0), pose.m_rotation.m_col0(1), pose.m_rotation.m_col0(2));
			body_transform.m_rotation.m_col1.set(pose.m_rotation.m_col1(0), pose.m_rotation.m_col1(1), pose.m_rotation.m_col1(2));
			body_transform.m_rotation.m_col2.set(pose.m_rotation.m_col2(0), pose.m_rotation.m_col2(1), pose.m_rotation.m_col2(2));
			hkVector4 translation;
			translation.set(pose.m_translation(0), pose.m_translation(1), pose.m_translation(2));
			body_transform.m_translation = translation;
			rigid_body_transform_set(rigid_body_index, &body_transform);
			is_adjusted = true;
			break;
		}
		((real *)&pose.m_translation.m_quad)[2] += (goes_up ? -1.0f : 1.0f) * step_height;
		if (goes_up)
			remaining_steps--;
		else
			remaining_steps++;
	}
	((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
	havok_reference_remove((c_havok_reference_counted *)volume);
	_mm_setcsr(_mm_getcsr() & k_sse_clear_status_flags_mask);
	_clearfp();
	_control87(k_fpu_default_control_word, k_fpu_control_word_mask);
	return is_adjusted;
}
