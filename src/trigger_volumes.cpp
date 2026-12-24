// @flags /O2 /arch:SSE /Gr
/* The scenario's trigger volumes: boxes placed in the world or on a node of an object. Scripts, kill
   volumes and flocks ask whether something is inside one. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_queries.h"

/* A trigger volume of the scenario. position is a corner of the box, and extents its size along the
   forward, left and up axes from there. object_name_index is NONE for a volume placed in the world;
   otherwise the box is placed on the node node_name of that object. radius is how far
   trigger_volume_list_objects searches around the center. */
struct s_trigger_volume
{
	byte unknown00[4];
	short object_name_index;
	byte unknown06[2];
	long node_name;
	vector3f forward;
	vector3f up;
	point3f position;
	vector3f extents;
	real radius;
	byte unknown40[0x44 - 0x40];
};

struct s_trigger_volume_list_view
{
	byte unknown000[0x108];
	long trigger_volume_count;
	s_trigger_volume *trigger_volumes;
};

struct s_trigger_volume_object_view
{
	long definition_index;
	byte unknown004[0x30 - 4];
	point3f center;
	byte unknown03c[0x116 - 0x3c];
	short node_matrices_offset;
};

struct s_trigger_volume_object_header
{
	byte unknown00[8];
	s_trigger_volume_object_view *object;
};

struct s_trigger_volume_object_definition_view
{
	byte unknown00[0x38];
	long model_index;
};

#define OBJECT_GET_11C380(index) (((s_trigger_volume_object_header *)g_object_headers->data)[(index) & 0xffff].object)

long object_from_scenario_name(short index);
long render_model_find_named_entry(long render_model_index, long name);
void matrix4x3_from_position_and_axes(transform4x3f *out, point3f const *position, vector3f const *forward, vector3f const *up);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

/* Gets the matrix from the volume's space to the world. Returns false when the object it is placed on does
   not exist or has no such node. The object is looked up twice to match the original's code. */
// @retail 0x11c380
bool trigger_volume_get_matrix(long trigger_volume_index, transform4x3f *matrix)
{
	s_trigger_volume *trigger_volume = &((s_trigger_volume_list_view *)g_scenario)->trigger_volumes[trigger_volume_index];
	bool result = false;

	if (trigger_volume->object_name_index != NONE)
	{
		long object_index = object_from_scenario_name(trigger_volume->object_name_index);
		if (object_index != NONE)
		{
			s_trigger_volume_object_view *object = OBJECT_GET_11C380(object_index);
			s_trigger_volume_object_definition_view *definition = (s_trigger_volume_object_definition_view *)g_tag_instances[object->definition_index & 0xffff].bytes;
			long node_index = render_model_find_named_entry(definition->model_index, trigger_volume->node_name);
			if (node_index != NONE)
			{
				matrix4x3_from_position_and_axes(matrix, &trigger_volume->position, &trigger_volume->forward, &trigger_volume->up);
				object = OBJECT_GET_11C380(object_index);
				transform4x3f *field_50 = (transform4x3f *)((byte *)object + object->node_matrices_offset);
				matrix4x3_concatenate(&field_50[(short)node_index], matrix, matrix);
				result = true;
			}
		}
	}
	else
	{
		matrix4x3_from_position_and_axes(matrix, &trigger_volume->position, &trigger_volume->forward, &trigger_volume->up);
		result = true;
	}
	return result;
}

PRIVATE __forceinline vector3f *trigger_volume_scale_extents(real factor, vector3f const *extents, vector3f *result)
{
	result->i = factor * extents->i;
	result->j = factor * extents->j;
	result->k = factor * extents->k;
	return result;
}

/* Tells whether a point is inside a trigger volume; a point on a face is outside. The point is brought into
   the volume's space as matrix4x3_unapply_point does. */
// @retail 0x11c470
bool trigger_volume_contains_point(long trigger_volume_index, point3f const *point)
{
	transform4x3f matrix;
	bool result = false;

	if (trigger_volume_get_matrix(trigger_volume_index, &matrix))
	{
		s_trigger_volume *trigger_volume = &((s_trigger_volume_list_view *)g_scenario)->trigger_volumes[trigger_volume_index];
		if (matrix.scale != 0.0f)
		{
			real x = point->x - matrix.position.x;
			real y = point->y - matrix.position.y;
			real z = point->z - matrix.position.z;
			if (matrix.scale != 1.0f)
			{
				real inverse = 1.0f / matrix.scale;
				x = inverse * x;
				y = inverse * y;
				z = inverse * z;
			}
			point3f local;
			local.x = matrix.forward.k * z + matrix.forward.j * y + matrix.forward.i * x;
			local.y = matrix.left.k * z + matrix.left.j * y + matrix.left.i * x;
			local.z = matrix.up.k * z + matrix.up.j * y + matrix.up.i * x;
			if (local.x > 0.0f && local.y > 0.0f && local.z > 0.0f &&
				trigger_volume->extents.i > local.x && trigger_volume->extents.j > local.y && trigger_volume->extents.k > local.z)
				result = true;
		}
	}
	return result;
}

long object_list_create(void);

// Tells whether the center of an object is inside a trigger volume.
// @retail 0x11c5b0
bool trigger_volume_contains_object(long object_index, long trigger_volume_index)
{
	bool result = false;
	if (object_index != NONE && trigger_volume_contains_point(trigger_volume_index, &OBJECT_GET_11C380(object_index)->center))
		result = true;
	return result;
}

void object_list_prepend(long list_index, long object_index);
void location_find_for_position(s_location *location, point3f const *point);
short __stdcall objects_search_by_radius(long a, unsigned long type_mask, void const *location, point3f const *position, float radius, long *objects, short maximum_count);

/* This copy of transform4x3f_apply_point from matrix4x3.cpp matches the original's code. */
static inline point3f *transform4x3f_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out)
{
	real x = point->x;
	real y = point->y;
	real z = point->z;

	if (matrix->scale != 1.0f)
	{
		x = matrix->scale * x;
		y = matrix->scale * y;
		z = matrix->scale * z;
	}
	real result_x = matrix->left.i * y;
	result_x += matrix->forward.i * x;
	result_x += matrix->up.i * z;
	out->x = result_x + matrix->position.x;
	out->y = matrix->up.j * z + matrix->left.j * y + matrix->forward.j * x + matrix->position.y;
	out->z = matrix->up.k * z + matrix->left.k * y + matrix->forward.k * x + matrix->position.z;
	return out;
}

/* Makes a new object list of the objects whose center is inside a trigger volume. type_mask chooses the
   object types, NONE all of them. The radius search returns at most 128 candidates. The list stays
   empty if the volume has no world transform or its center has no cluster. */
// @retail 0x11c5f0
long trigger_volume_list_objects(long trigger_volume_index, long type_mask)
{
	long list_index = object_list_create();
	transform4x3f matrix;

	if (trigger_volume_get_matrix(trigger_volume_index, &matrix))
	{
		s_trigger_volume *trigger_volume = &((s_trigger_volume_list_view *)g_scenario)->trigger_volumes[trigger_volume_index];
		point3f center;
		s_location location;

		trigger_volume_scale_extents(0.5f, &trigger_volume->extents, (vector3f *)&center);
		transform4x3f_apply_point(&matrix, &center, &center);
		location_find_for_position(&location, &center);
		if (location.cluster_index != NONE)
		{
			long objects[128];
			long count = objects_search_by_radius(0, type_mask, &location, &center, trigger_volume->radius, objects, 128);
			for (long i = 0; i < count; i++)
			{
				long object_index = objects[i];
				if (object_index != NONE &&
					trigger_volume_contains_point(trigger_volume_index, &OBJECT_GET_11C380(object_index)->center))
				{
					object_list_prepend(list_index, object_index);
				}
			}
		}
	}
	return list_index;
}
