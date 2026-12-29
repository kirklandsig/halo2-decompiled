// @flags /O2 /arch:SSE /Gr
/* Finds a unit's viewpoint and the center of mass of an object's root. A biped's eye height
   follows its crouch except during a fast melee lunge that forces it to crouch. */

#include "collision_flags.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_shared_records.h"
#include "unit_eye_position.h"
#include "simulation_entity_create.h"
#include "vector_angle_and_perpendicular.h"
#include "vector_magnitudes.h"
#include "biped_camera_pitch.h"
#include "unit_record.h"
#include "object_tag_definitions.h"
#include "physlib_components.h"

#define k_eye_trace_backstep -0.25f
#define k_eye_backstep_hit_fraction 0.9f
#define k_eye_wall_clearance 0.05f

// This view of s_biped_record reads _biped_lunge_crouch_bit as a bit field and the fast lunge
// byte in s_biped (bipeds.cpp) as a bool. Both apply only during lunge physics.
struct s_unit_eye_object : s_unit_record
{
	word : 13;
	word is_lunge_crouched : 1;
	word : 2;
	byte unknown34a[0x3dc - 0x34a];
	byte physics_mode;
	byte unknown3dd[0x3f8 - 0x3dd];
	bool is_fast_lunge;
};
CHECK_OFFSET(s_unit_eye_object, physics_mode, 0x3dc);
CHECK_OFFSET(s_unit_eye_object, is_fast_lunge, 0x3f8);

// This view of s_unit_header in unit_record.h points to a unit with the lunge fields used for eye height.
struct s_unit_eye_object_header
{
	byte unknown00[8];
	s_unit_eye_object *object;
};

#define EYE_OBJECT(index) (((s_unit_eye_object_header *)g_object_headers->data)[(index) & k_object_pool_index_mask].object)
#define EYE_DEFINITION(type, index) ((type *)g_tag_instances[(index) & k_tag_index_mask].bytes)

// Tests for a fast melee lunge that has crouched the biped.
// @retail 0xe0dc0
bool biped_is_lunge_crouched(long unit_index)
{
	s_unit_eye_object *unit = EYE_OBJECT(unit_index);
	bool result = false;

	if (unit->physics_mode == _biped_physics_lunge && unit->is_fast_lunge && TEST_FIELD_BIT(unit->is_lunge_crouched))
	{
		result = true;
	}
	return result;
}

/* Finds the topmost parent or returns the object itself if it has no parent. */
static __forceinline long object_find_root_index(long object_index)
{
	long root_index = NONE;
	long index = object_index;

	while (index != NONE)
	{
		root_index = index;
		index = EYE_OBJECT(index)->parent_index;
	}
	return root_index;
}

// Gets the center of the main physics body of an object's topmost parent. If there is no such body, the
// result is the position of the object itself, not of the parent.
// @retail 0xb9ef0
point3f *object_get_center_of_mass(long object_index, point3f *result)
{
	long root_index = object_find_root_index(object_index);
	long physlib_component_index;

	s_unit_eye_object *root_object = EYE_OBJECT(root_index);
	// The root object pointer is stored on the stack to match the original's code.
	s_unit_eye_object *const *root_reference = &root_object;
	physlib_component_index = (*root_reference)->physlib_component_index;
	if (physlib_component_index != NONE)
	{
		s_physlib_component *component = &((s_physlib_component *)g_physlib_components->data)[physlib_component_index & k_record_pool_index_mask];
		long body_index = physlib_component_main_rigid_body_index_get(component);

		if (body_index != NONE)
		{
			point3f const *position = &component->rigid_bodies.data[body_index].rigid_body->m_motion->m_center_of_mass;
			return real_point3d_set(result, position->x, position->y, position->z);
		}
	}
	object_get_world_position(object_index, result);
	return result;
}

/* The barrier used below does nothing in the game. Written this way to match the original's code. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Finds the unit's viewpoint in world space. A living biped without a parent uses the camera heights
// from its tag, adjusted for crouch, pitch and walls. Other units without parents use the gunner's seat
// marker or the head marker. A unit with a parent starts at the center of mass of the topmost parent's
// main body. Without that body, it starts at its immediate parent's world position.
// A seat camera marker on its parent can replace that point.
// A missing marker gives the first node's position.
// @retail 0xcafc0
void unit_get_eye_position(long unit_index, point3f *position)
{
	s_unit_eye_object_header *objects = (s_unit_eye_object_header *)g_object_headers->data;
	s_unit_eye_object *unit = objects[unit_index & k_object_pool_index_mask].object;
	// A second object lookup reads the unit tag before the branch to match the original's code.
	s_unit_definition *definition =
		EYE_DEFINITION(s_unit_definition, objects[unit_index & k_object_pool_index_mask].object->definition_index);

	if (unit->parent_index == NONE && !TEST_FIELD_BIT(unit->body_depleted) && unit->object_type == _object_kind_biped)
	{
		s_biped_definition *unit_tag = EYE_DEFINITION(s_biped_definition, unit->definition_index);
		real crouch;
		point3f desired_eye;
		vector3f aim_or_backstep;
		vector3f offset;
		s_collision_test_result collision;

		/* A fast lunge that crouches the biped keeps the camera at standing height. */
		object_get_world_position(unit_index, position);
		crouch = biped_is_lunge_crouched(unit_index) ? 0.0f : unit->crouch;
		real standing_height = (1.0f - crouch) * unit_tag->biped.standing_camera_height;
		real crouching_height = unit_tag->biped.crouching_camera_height * crouch;
		position->z += (standing_height + crouching_height) * unit->scale;
		_ReadWriteBarrier();

		// Pitch shifts the desired eye away from the point directly above the feet.
		desired_eye = *position;
		collision.material_type = NONE;
		aim_or_backstep = unit->aim_direction;
		{
			vector3f up;

			vector3f_get_up_for_forward(&aim_or_backstep, &up);
			biped_camera_apply_pitch_offset(unit_index, &desired_eye, &aim_or_backstep, &up);
		}

		/* Keep walls from coming between the raised eye and the desired eye. Trace back up to 0.25 units
		   from the raised eye to find a start for the forward trace. After a hit, start 90 percent of the
		   way to it. Then trace one unit toward the desired eye. Keep the eye at least 0.05 units short
		   of a hit on the forward trace. */
		offset.i = desired_eye.x - position->x;
		offset.j = desired_eye.y - position->y;
		offset.k = desired_eye.z - position->z;
		if (vector3f_normalize_get_length(&offset) > g_math_real_zero)
		{
			point3f trace_start;

			vector3f_assign(&aim_or_backstep, offset.i * k_eye_trace_backstep,
				offset.j * k_eye_trace_backstep, offset.k * k_eye_trace_backstep);
			if (collision_trace_line(k_collision_eye_position_mask, position, &aim_or_backstep, NONE, NONE, &collision))
			{
				real backstep_fraction = collision.t * k_eye_backstep_hit_fraction;

				trace_start.x = aim_or_backstep.i * backstep_fraction + position->x;
				trace_start.y = aim_or_backstep.j * backstep_fraction + position->y;
				trace_start.z = aim_or_backstep.k * backstep_fraction + position->z;
			}
			else
			{
				trace_start = collision.point;
			}
			if (collision_trace_line(k_collision_eye_position_mask, &trace_start, &offset, NONE, NONE, &collision))
			{
				vector3f to_desired_eye;
				vector3f to_collision;

				vector3d_from_points3d(&trace_start, &collision.point, &to_collision);
				vector3d_from_points3d(&trace_start, &desired_eye, &to_desired_eye);
				if (dot3f(&to_collision, &offset) < dot3f(&to_desired_eye, &offset) + k_eye_wall_clearance)
				{
					position->x = collision.point.x - offset.i * k_eye_wall_clearance;
					position->y = collision.point.y - offset.j * k_eye_wall_clearance;
					position->z = collision.point.z - offset.k * k_eye_wall_clearance;
					return;
				}
			}
			*position = desired_eye;
		}
	}
	else if (unit->parent_index == NONE)
	{
		s_object_marker marker;

		/* Use the gunner's seat marker if the gunner has a seat, otherwise use the head marker. */
		if (unit->gunner_index != NONE)
		{
			s_unit_eye_object *seated = objects[unit->gunner_index & k_object_pool_index_mask].object;

			if (seated->parent_seat_index != NONE)
			{
				object_find_markers(unit_index,
					((s_unit_seat_definition *)definition->unit.seats.address)[seated->parent_seat_index].marker_name,
					&marker, 1, false);
				*position = marker.matrix.position;
				return;
			}
		}
		object_find_markers(unit_index, _marker_head, &marker, 1, false);
		*position = marker.matrix.position;
	}
	else
	{
		/* Start at the root body's center of mass, or the parent's position without a body.
		   A vehicle seat needs a camera marker name to override this. Other seats always try the lookup. */
		object_get_center_of_mass(unit->parent_index, position);
		if (unit->parent_seat_index != NONE)
		{
			long parent_index = unit->parent_index;
			s_unit_eye_object *parent = EYE_OBJECT(parent_index);
			s_unit_seat_definition *seat =
				&((s_unit_seat_definition *)EYE_DEFINITION(s_unit_definition, parent->definition_index)->unit.seats.address)
					[unit->parent_seat_index];

			if (parent->object_type != _object_kind_vehicle || seat->camera_settings.camera_marker_name)
			{
				s_object_marker marker;

				object_find_markers(parent_index, seat->camera_settings.camera_marker_name, &marker, 1, false);
				*position = marker.matrix.position;
			}
		}
	}
}
#pragma function(_ReadWriteBarrier)
