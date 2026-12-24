// @flags /O2 /arch:SSE /Gr
/* The point a unit sees from: its eyes, the camera marker of its seat or its head marker. Also the center of
   an object's physics body, and the test for a biped that a fast melee lunge has crouched. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "actor_shared_records.h"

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
	long attachment_index;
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

/* a seat of a unit's tag (0xb0 bytes) */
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

/* an entry of g_havok_components (0xa0 bytes) */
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

point3f *object_get_world_position(long object_index, point3f *result);
vector3f *vector3f_get_up_for_forward(vector3f const *v, vector3f *out);
real vector3f_normalize_get_length(vector3f *v);
void biped_camera_apply_pitch_offset(long unit_index, point3f *origin, vector3f *forward, vector3f *up);

// Whether a biped is in a fast melee lunge (physics mode 6) that has crouched it.
// @retail 0xe0dc0
bool biped_is_grabbing(long unit_index)
{
	s_unit_eye_object *unit = EYE_OBJECT(unit_index);
	bool result = false;

	if (unit->physics_mode == 6 && unit->is_melee_lunging && TEST_FIELD_BIT(unit->is_lunge_crouched))
	{
		result = true;
	}
	return result;
}

/* the index of the component's main body, or NONE if it is out of range */
static __forceinline short havok_component_primary_body_index(s_unit_eye_attachment const *attachment)
{
	if (attachment->index >= 0 && attachment->index < attachment->element_count)
		return attachment->index;
	return NONE;
}

/* the topmost parent of an object, which is the object itself if it has no parent */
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
	long attachment_index;

	s_unit_eye_object *root_object = EYE_OBJECT(root_index);
	s_unit_eye_object *const *root_reference = &root_object;
	attachment_index = (*root_reference)->attachment_index;
	if (attachment_index != NONE)
	{
		s_unit_eye_attachment *attachment = &((s_unit_eye_attachment *)g_havok_components->data)[attachment_index & 0xffff];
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

// Finds the point a unit sees from. For a living biped without a parent these are its eyes, for any other
// unit without a parent a marker on it, and for a unit with a parent the camera marker of its seat.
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

		/* The camera height follows the crouch, but a lunge that crouches the biped counts as standing. */
		object_get_world_position(unit_index, position);
		crouch = biped_is_grabbing(unit_index) ? 0.0f : unit->crouch;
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
		/* origin is now the place for the eye that biped_camera_apply_pitch_offset gives. The eye goes
		   there, or to 0.05 units in front of what is in the way. The test starts up to 0.25 units behind
		   the raised eye. */
		offset.i = origin.x - position->x;
		offset.j = origin.y - position->y;
		offset.k = origin.z - position->z;
		if (vector3f_normalize_get_length(&offset) > g_math_real_zero)
		{
			point3f point;

			vector3f_assign(&forward, offset.i * -0.25f, offset.j * -0.25f, offset.k * -0.25f);
			if (collision_trace_line(0x4808c2d, position, &forward, NONE, NONE, &collision))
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
			if (collision_trace_line(0x4808c2d, &point, &offset, NONE, NONE, &collision))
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

		/* the marker of the gunner's seat, else the head marker */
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
		object_find_markers(unit_index, 0x4000095, &marker, 1, false);
		*position = marker.matrix.position;
	}
	else
	{
		/* The center of the parent is used if the unit has no seat, or if the parent is a vehicle and the
		   seat names no camera marker. */
		object_get_center_of_mass(unit->parent_index, position);
		if (unit->seat_index != NONE)
		{
			long parent_index = unit->parent_index;
			s_unit_eye_object *parent = EYE_OBJECT(parent_index);
			s_unit_eye_seat *seat = &EYE_DEFINITION(parent->definition_index)->seats[unit->seat_index];

			if (parent->type != 1 || seat->camera_marker_name)
			{
				s_object_marker marker;

				object_find_markers(parent_index, seat->camera_marker_name, &marker, 1, false);
				*position = marker.matrix.position;
			}
		}
	}
}
#pragma function(_ReadWriteBarrier)
