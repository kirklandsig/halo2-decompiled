// @flags /O2 /arch:SSE /Gr
/* The scenario's trigger volumes: boxes placed in the world or on a node of an object. Scripts, kill
   volumes and flocks ask whether something is inside one. */

#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_datum.h"
#include "object_tag_definitions.h"
#include "normalize3d.h"
#include "layout_checks.h"
#include "trigger_volumes.h"
#include "object_base_type.h"
#include "render_model_nodes_and_permutations.h"
#include "matrix4x3.h"
#include "matrix_products.h"
#include "object_list_creation.h"
#include "structure_location.h"
#include "object_transforms.h"

enum
{
	k_object_search_all_partitions = 0,
	k_trigger_volume_maximum_objects = 128
};

// Extents run from the position corner along the forward, left and up axes.
// A named object places the box relative to one of its nodes.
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
	short kill_volume_index;
	byte unknown42[2];
};
CHECK_OFFSET(s_trigger_volume, position, 0x24);
CHECK_OFFSET(s_trigger_volume, kill_volume_index, 0x40);
CHECK_SIZE(s_trigger_volume, 0x44);

/* Gets the matrix from the volume's space to the world. Returns false when the object it is placed on does
   not exist or has no such node. The object is looked up twice to match the original's code. */
// @retail 0x11c380
bool trigger_volume_get_matrix(long trigger_volume_index, transform4x3f *matrix)
{
	s_trigger_volume *trigger_volume = &((s_trigger_volume *)g_scenario->trigger_volumes)[trigger_volume_index];
	bool result = false;

	if (trigger_volume->object_name_index != NONE)
	{
		long object_index = object_from_scenario_name(trigger_volume->object_name_index);
		if (object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
			s_object_definition *definition =
				(s_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
			long node_index = model_find_node_by_name(definition->model.tag_index, trigger_volume->node_name);
			if (node_index != NONE)
			{
				matrix4x3_from_position_and_axes(matrix, &trigger_volume->position,
					&trigger_volume->forward, &trigger_volume->up);
				object = OBJECT_DATUM_AT(object_index);
				transform4x3f *node_matrices = (transform4x3f *)((byte *)object + object->node_matrices_offset);
				matrix4x3_concatenate(&node_matrices[(short)node_index], matrix, matrix);
				result = true;
			}
		}
	}
	else
	{
		matrix4x3_from_position_and_axes(matrix, &trigger_volume->position,
			&trigger_volume->forward, &trigger_volume->up);
		result = true;
	}
	return result;
}

// Undo translation, scale and rotation in that order. A point on any face is outside.
// @retail 0x11c470
bool trigger_volume_contains_point(long trigger_volume_index, point3f const *point)
{
	transform4x3f matrix;
	bool result = false;

	if (trigger_volume_get_matrix(trigger_volume_index, &matrix))
	{
		s_trigger_volume *trigger_volume = &((s_trigger_volume *)g_scenario->trigger_volumes)[trigger_volume_index];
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
				trigger_volume->extents.i > local.x &&
				trigger_volume->extents.j > local.y &&
				trigger_volume->extents.k > local.z)
				result = true;
		}
	}
	return result;
}

// Tells whether the center of an object is inside a trigger volume.
// @retail 0x11c5b0
bool trigger_volume_contains_object(long object_index, long trigger_volume_index)
{
	bool result = false;
	if (object_index != NONE &&
		trigger_volume_contains_point(trigger_volume_index, &OBJECT_DATUM_AT(object_index)->bounds_center))
		result = true;
	return result;
}

/* Transforms a point from the box into world space. The sum for x uses this order to match the original's code.
   transform4x3f_apply_point adds the same terms in a different order. */
static inline point3f *trigger_volume_apply_point(transform4x3f const *matrix, point3f const *point, point3f *out)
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

// Take up to 128 objects whose bounding spheres touch the search sphere, then test their centers
// against the box. The list stays empty if the volume cannot be placed or its center has no cluster.
// object_list_create can return NONE if it runs out of lists.
// @retail 0x11c5f0
long trigger_volume_list_objects(long trigger_volume_index, long type_mask)
{
	long list_index = object_list_create();
	transform4x3f matrix;

	if (trigger_volume_get_matrix(trigger_volume_index, &matrix))
	{
		s_trigger_volume *trigger_volume = &((s_trigger_volume *)g_scenario->trigger_volumes)[trigger_volume_index];
		point3f center;
		s_location location;

		vector3f_scale(&trigger_volume->extents, 0.5f, (vector3f *)&center);
		trigger_volume_apply_point(&matrix, &center, &center);
		location_find_for_position(&location, &center);
		if (location.cluster_index != NONE)
		{
			long objects[k_trigger_volume_maximum_objects];
			long count = objects_search_by_radius(k_object_search_all_partitions, type_mask, &location, &center,
				trigger_volume->radius, objects, k_trigger_volume_maximum_objects);
			for (long i = 0; i < count; i++)
			{
				long object_index = objects[i];
				if (object_index != NONE &&
					trigger_volume_contains_point(trigger_volume_index, &OBJECT_DATUM_AT(object_index)->bounds_center))
				{
					object_list_prepend(list_index, object_index);
				}
			}
		}
	}
	return list_index;
}
