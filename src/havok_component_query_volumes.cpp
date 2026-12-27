// @flags /O2 /arch:SSE /Gr
// The bodies and query volumes of a vehicle's physics component, and the search for the height at which a
// body has room. A query volume tests for overlaps without pushing the objects it finds.
#include "havok_floating_point.h"
#include "base_definitions.h"
#include "unit_record.h"
#include "tag_links.h"
#include "havok_component_query_volumes.h"
#include "physics_model_body_assembly.h"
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

// These declarations keep the matrix lookup and the vehicle builder out of line.
__declspec(noinline) void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result);

// The list of sphere sets that map loading builds at the start of a vehicle's s_vehicle_contact_geometry.
// Each set holds up to eight friction point spheres, and child_count returns the number of sets. The slots
// before it stand for the list's other functions and keep child_count in its place in the table.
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
	virtual long child_count() = 0;
};

__declspec(noinline) void havok_component_build_vehicle_bodies(s_havok_component *component);

// Builds a vehicle's bodies from its model. A valid main body allows two optional query volumes
// on the vehicle layer. Sphere sets supply the friction point volume. Damage can suppress the box
// independently. havok_component_add_to_world inserts the volumes later.
// @retail 0x1d56f0
void havok_component_build_vehicle_bodies(s_havok_component *component)
{
	s_vehicle_record *object = (s_vehicle_record *)OBJECT_DATUM_AT(component->object_index);
	s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	bool force_fixed_motion = (bool)((object->driving_flags_low >> k_vehicle_fixed_motion_bit) & 1);
	component->maximum_body_level = (byte)havok_component_build_from_model(component, force_fixed_motion, false, true);
	char main_body_index = component->main_rigid_body_index;
	if (main_body_index >= 0 && main_body_index < component->rigid_bodies.size)
	{
		// Written this way to match the original's code.
		short const &converted_index = (short)main_body_index;
		if (converted_index != NONE)
		{
			s_vehicle_physics_definition *physics = &definition->physics;
			bool allow_when_disabled = false;
			if (definition->physics.geometry_count)
			{
				s_vehicle_contact_geometry *shape = physics->geometry;
				if (shape->sphere_set_count > 0)
				{
					// Map loading places the list at the start of the record. A lone sphere set
					// serves as the shape by itself. It follows the record, where children[0].sphere_set
					// points. The byte step matches the original calculation. Incrementing the typed
					// pointer changes the code.
					if (((c_havok_vehicle_shape_list *)shape)->child_count() <= 1)
						shape = (s_vehicle_contact_geometry *)((byte *)shape + (long)sizeof(s_vehicle_contact_geometry));
					if (shape)
					{
						c_contact_query_transform_info info;
						transform4x3f matrix;
						havok_component_object_matrix_get(component, &matrix);
						info.collision_shape = shape;
						info.collision_filter = ((component->object_index + 1) << k_collision_filter_group_shift) | (long)_collision_layer_vehicle;
						havok_transform_from_matrix((s_havok_transform *)&info.transform, &matrix);
						component->query_shape_volume = (c_havok_placed_query_shape *)::new (
							contact_query_allocate(sizeof(c_contact_query_transform_volume)))
							c_contact_query_transform_volume(&info);
					}
				}
				if (physics->geometry_count)
				{
					allow_when_disabled = (bool)((physics->geometry->flags >> k_vehicle_query_allow_when_disabled_bit) & 1);
				}
			}
			// The box can stay active even when damage disables the vehicle.
			if (allow_when_disabled || !vehicle_is_disabled_by_damage(component->object_index))
			{
				s_vehicle_query_bounds bounds;
				if (vehicle_get_contact_query_bounds(component, physics, &bounds))
				{
					c_contact_query_bounds_info info;
					info.minimum.set(bounds.x.lo, bounds.y.lo, bounds.z.lo);
					info.maximum.set(bounds.x.hi, bounds.y.hi, bounds.z.hi);
					info.collision_filter = ((component->object_index + 1) << k_collision_filter_group_shift) | (long)_collision_layer_vehicle;
					component->query_bounds_volume = (long)new c_contact_query_bounds_volume(&info);
				}
			}
		}
	}
}

/* Moves the body to the first clear height and returns true if it finds one. Tests vertical offsets
   from step_count * step_height back toward zero, excluding zero. On success settled_steps counts
   the tests made, with the sign of step_count. On failure the body stays in place. */
// @retail 0x1d5120
bool s_havok_component::havok_component_adjust_body_height(long rigid_body_index, long collision_layer, long shape_address,
	real step_height, long step_count, long *settled_steps)
{
	bool is_adjusted = false;
	// Floating point exceptions stay masked after the tests. The status flags are cleared.
	_control87(k_fpu_default_control, k_fpu_exception_mask);
	_mm_setcsr(_mm_getcsr() | k_sse_exception_mask);
	hkTransform pose;
	c_contact_query_transform_volume *volume;
	{
		c_contact_query_transform_info volume_info;
		pose.set(havok_component_rigid_body_get(rigid_body_index, this)->m_motion->m_transform);
		volume_info.transform.set(pose);
		volume_info.collision_shape = (void *)shape_address;
		// The volume starts at the body's current pose. Only the test pose moves to the far end.
		pose.m_translation.m_quad.m128_f32[2] += (real)step_count * step_height;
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
		((c_contact_query_dispatch *)volume)->query_penetrations(&presence);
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
		pose.m_translation.m_quad.m128_f32[2] += (goes_up ? -1.0f : 1.0f) * step_height;
		if (goes_up)
			remaining_steps--;
		else
			remaining_steps++;
	}
	((c_contact_query_world *)g_physics_simulation_world)->remove(volume);
	havok_reference_remove((c_havok_reference_counted *)volume);
	_mm_setcsr(_mm_getcsr() & k_sse_clear_exception_flags_mask);
	_clearfp();
	_control87(k_fpu_default_control, k_fpu_all_control_mask);
	return is_adjusted;
}
