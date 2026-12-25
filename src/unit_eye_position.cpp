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
#include "render_light_setup.h"
#include "biped_camera_pitch.h"

/* The unit as this file reads it. type is 0 for a biped and 1 for a vehicle, body_depleted is set on a dead
   unit, and crouch goes from 0 (standing) to 1 (crouched). */
struct s_unit_eye_object
{
	long definition_index;
	byte unknown04[0x14 - 0x4];
	long parent_index;
	byte unknown18[0xa0 - 0x18];
	real scale;
	byte unknowna4[0xaa - 0xa4];
	byte type;
	byte unknownab[0xb4 - 0xab];
	long havok_component_index;
	byte unknownb8[0x10a - 0xb8];
	word flags10a_0 : 1;
	word flags10a_1 : 1;
	word body_depleted : 1;
	word : 13;
	byte unknown10c[0x168 - 0x10c];
	vector3f forward;
	byte unknown174[0x1fc - 0x174];
	short seat_index;
	byte unknown1fe[0x24c - 0x1fe];
	long gunner_index;
	byte unknown250[0x2c4 - 0x250];
	real crouch;
	byte unknown2c8[0x348 - 0x2c8];
	word : 13;
	word is_lunge_crouched : 1;
	word : 2;
	byte unknown34a[0x3dc - 0x34a];
	byte physics_mode;
	byte unknown3dd[0x3f8 - 0x3dd];
	bool is_melee_lunging;
};

struct s_unit_eye_object_header
{
	byte unknown00[8];
	s_unit_eye_object *object;
};

/* Each 0xb0-byte seat record names the seat marker and the camera marker separately. */
struct s_unit_eye_seat
{
	byte unknown00[8];
	long marker_name;
	byte unknown0c[0x60 - 0xc];
	long camera_marker_name;
	byte unknown64[0xb0 - 0x64];
};

/* A unit's tag. The two heights are those of a biped's camera above its position. */
struct s_unit_eye_definition
{
	byte unknown00[0x1c8];
	long seat_count;
	s_unit_eye_seat *seats;
	byte unknown1d0[0x218 - 0x1d0];
	real standing_height;
	real crouching_height;
};

/* Each entry in g_havok_components occupies 0xa0 bytes. */
struct s_unit_eye_attachment
{
	byte unknown00[0x18];
	char index;
	byte unknown19[0x70 - 0x19];
	struct s_unit_eye_attachment_element
	{
		byte unknown00[0x40];
		struct
		{
			byte unknown00[0x3c];
			struct
			{
				byte unknown00[0x70];
				point3f position;
			} *data;
		} *definition;
		byte unknown44[0x60 - 0x44];
	} *elements;
	long element_count;
	byte unknown78[0xa0 - 0x78];
};

#define EYE_OBJECT(index) (((s_unit_eye_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define EYE_DEFINITION(index) ((s_unit_eye_definition *)g_tag_instances[(index) & 0xffff].bytes)

// Tests for a fast melee lunge (physics mode 6) that has crouched the biped.
// @retail 0xe0dc0
bool biped_is_lunge_crouched(long unit_index)
{
	s_unit_eye_object *unit = EYE_OBJECT(unit_index);
	bool result = false;

	if (unit->physics_mode == 6 && unit->is_melee_lunging && TEST_FIELD_BIT(unit->is_lunge_crouched))
	{
		result = true;
	}
	return result;
}

/* Returns the component's main body index, or NONE if it is out of range. */
static __forceinline short havok_component_primary_body_index(s_unit_eye_attachment const *attachment)
{
	if (attachment->index >= 0 && attachment->index < attachment->element_count)
		return attachment->index;
	return NONE;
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
	long havok_component_index;

	s_unit_eye_object *root_object = EYE_OBJECT(root_index);
	s_unit_eye_object *const *root_reference = &root_object;
	havok_component_index = (*root_reference)->havok_component_index;
	if (havok_component_index != NONE)
	{
		s_unit_eye_attachment *attachment = &((s_unit_eye_attachment *)g_havok_components->data)[havok_component_index & 0xffff];
		long element_index = havok_component_primary_body_index(attachment);

		if (element_index != NONE)
		{
			point3f const *position = &attachment->elements[element_index].definition->data->position;
			return real_point3d_set(result, position->x, position->y, position->z);
		}
	}
	object_get_world_position(object_index, result);
	return result;
}

/* The barrier used below does nothing in the game. Written this way to match the original's code. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// A living biped without a parent uses its eyes. Other units without parents use a seat or head
// marker. A unit with a parent starts at the parent's center of mass and may use a seat camera marker.
// @retail 0xcafc0
void unit_get_eye_position(long unit_index, point3f *position)
{
	s_unit_eye_object_header *objects = (s_unit_eye_object_header *)g_object_headers->data;
	s_unit_eye_object *unit = objects[unit_index & 0xffff].object;
	s_unit_eye_definition *definition = EYE_DEFINITION(objects[unit_index & 0xffff].object->definition_index);

	if (unit->parent_index == NONE && !TEST_FIELD_BIT(unit->body_depleted) && !unit->type)
	{
		s_unit_eye_definition *unit_tag = EYE_DEFINITION(unit->definition_index);
		real crouch;
		point3f origin;
		vector3f forward;
		vector3f offset;
		s_collision_test_result collision;

		/* A fast lunge that crouches the biped keeps the camera at standing height. */
		object_get_world_position(unit_index, position);
		crouch = biped_is_lunge_crouched(unit_index) ? 0.0f : unit->crouch;
		real standing_height = (1.0f - crouch) * unit_tag->standing_height;
		real crouching_height = unit_tag->crouching_height * crouch;
		position->z += (standing_height + crouching_height) * unit->scale;
		_ReadWriteBarrier();
		origin = *position;
		collision.surface_type_index = NONE;
		forward = unit->forward;
		{
			vector3f up;

			vector3f_get_up_for_forward(&forward, &up);
			biped_camera_apply_pitch_offset(unit_index, &origin, &forward, &up);
		}
		/* Trace back up to 0.25 units from the raised eye, then one unit toward the pitch-adjusted
		   origin. Keep the eye at least 0.05 units short of any obstruction along that line. */
		offset.i = origin.x - position->x;
		offset.j = origin.y - position->y;
		offset.k = origin.z - position->z;
		if (vector3f_normalize_get_length(&offset) > g_math_real_zero)
		{
			point3f point;

			vector3f_assign(&forward, offset.i * -0.25f, offset.j * -0.25f, offset.k * -0.25f);
			if (collision_trace_line(k_collision_eye_position_mask, position, &forward, NONE, NONE, &collision))
			{
				real t = *(real *)&collision.type_and_fraction[4] * 0.9f;

				point.x = forward.i * t + position->x;
				point.y = forward.j * t + position->y;
				point.z = forward.k * t + position->z;
			}
			else
			{
				point = collision.point;
			}
			if (collision_trace_line(k_collision_eye_position_mask, &point, &offset, NONE, NONE, &collision))
			{
				vector3f to_origin;
				vector3f to_collision;

				vector3d_from_points3d(&point, &collision.point, &to_collision);
				vector3d_from_points3d(&point, &origin, &to_origin);
				if (dot3f(&to_collision, &offset) < dot3f(&to_origin, &offset) + 0.05f)
				{
					position->x = collision.point.x - offset.i * 0.05f;
					position->y = collision.point.y - offset.j * 0.05f;
					position->z = collision.point.z - offset.k * 0.05f;
					return;
				}
			}
			*position = origin;
		}
	}
	else if (unit->parent_index == NONE)
	{
		s_object_marker marker;

		/* Use the gunner's seat marker if the gunner has a seat, otherwise use the head marker. */
		if (unit->gunner_index != NONE)
		{
			s_unit_eye_object *seated = objects[unit->gunner_index & 0xffff].object;

			if (seated->seat_index != NONE)
			{
				object_find_markers(unit_index, definition->seats[seated->seat_index].marker_name, &marker, 1, false);
				*position = marker.matrix.position;
				return;
			}
		}
		object_find_markers(unit_index, _marker_head, &marker, 1, false);
		*position = marker.matrix.position;
	}
	else
	{
		/* Use the parent's center if the unit has no seat or if its vehicle seat names
		   no camera marker. */
		object_get_center_of_mass(unit->parent_index, position);
		if (unit->seat_index != NONE)
		{
			long parent_index = unit->parent_index;
			s_unit_eye_object *parent = EYE_OBJECT(parent_index);
			s_unit_eye_seat *seat = &EYE_DEFINITION(parent->definition_index)->seats[unit->seat_index];

			if (parent->type != _object_kind_vehicle || seat->camera_marker_name)
			{
				s_object_marker marker;

				object_find_markers(parent_index, seat->camera_marker_name, &marker, 1, false);
				*position = marker.matrix.position;
			}
		}
	}
}
#pragma function(_ReadWriteBarrier)
