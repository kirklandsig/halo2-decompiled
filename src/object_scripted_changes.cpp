// @flags /O2 /arch:SSE /Gr
/* Changes that scripts make to objects: attaching an object to another's marker, scaling an object and its
   children over time, and setting an object's velocity along its own axes. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "vector_products.h"

/* The parts of an object read here. */
struct s_scripted_object
{
	long definition_index;
	byte unknown004[0xc - 4];
	long next_object_index;
	long first_child_index;
	long parent_index;
	byte unknown018[0x70 - 0x18];
	vector3f forward;
	vector3f up;
	byte unknown088[0xaa - 0x88];
	byte type;
	byte unknown0ab[0x12c - 0xab];
	dword item_flags;
};

struct s_scripted_object_header
{
	byte unknown00[8];
	s_scripted_object *object;
};

PRIVATE __forceinline s_scripted_object *scripted_object_get(long object_index)
{
	s_record_pool *data = g_object_headers;
	long absolute_index = object_index & 0xffff;
	s_scripted_object_header *header = &((s_scripted_object_header *)data->data)[absolute_index];
	return header->object;
}

void __stdcall object_attach_by_markers(long parent_index, long marker_name, long object_index, long a);
void object_change_scale(long object_index, real scale, real seconds);
void object_store_velocities(long object_index, vector3f const *linear_velocity, vector3f const *angular_velocity,
	bool unknown);
void havok_object_set_velocity(long object_index, void *a, void *b, bool c);
void __stdcall object_set_physics_at_rest(long object_index, bool disable);
void object_wake_with_parents(long object_index);
void object_request_late_update(long object_index);

/* Attaches other_object_index to a marker of object_index. It does nothing if the other object has a parent
   already, or is a weapon, equipment or garbage (types 2 to 4) with bit 0 of its item flags set. */
// @retail 0x10af20
void object_attach_at_markers(long object_index, long marker_name, long other_object_index, long other_marker_name)
{
	if (object_index != NONE && other_object_index != NONE)
	{
		s_scripted_object *other = scripted_object_get(other_object_index);

		if (other->parent_index == NONE && (!((1 << other->type) & 0x1c) || !(other->item_flags & 1)))
			object_attach_by_markers(object_index, marker_name, other_object_index, other_marker_name);
	}
}

/* Scales an object and its children over a number of ticks, at 30 ticks a second. */
// @retail 0x10af80
void __stdcall object_scale_with_children(long object_index, real scale, short ticks)
{
	if (object_index != NONE)
	{
		long child_index = scripted_object_get(object_index)->first_child_index;

		object_change_scale(object_index, scale, (real)ticks * (1.0f / 30.0f));
		while (child_index != NONE)
		{
			s_scripted_object *child = scripted_object_get(child_index);

			object_scale_with_children(child_index, scale, ticks);
			child_index = child->next_object_index;
		}
	}
}

PRIVATE __forceinline void scripted_vector_scale(vector3f const *vector, real scale, vector3f *result)
{
	result->i = vector->i * scale;
	result->j = vector->j * scale;
	result->k = vector->k * scale;
}

/* Sets an object's linear velocity from speeds along its forward, left and up axes. The object is woken
   unless the new velocity is almost zero. */
// @retail 0x10b010
void object_set_velocity_along_axes(long object_index, real forward_speed, real left_speed, real up_speed)
{
	if (object_index != NONE)
	{
		s_scripted_object *object = scripted_object_get(object_index);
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
		havok_object_set_velocity(object_index, &velocity, NULL, true);
		real speed_squared = velocity.i * velocity.i + velocity.j * velocity.j + velocity.k * velocity.k;

		if (speed_squared > 0.0001f)
		{
			object_set_physics_at_rest(object_index, false);
			object_wake_with_parents(object_index);
			object_request_late_update(object_index);
		}
	}
}
