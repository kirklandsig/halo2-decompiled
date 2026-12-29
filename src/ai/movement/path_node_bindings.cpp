// @flags /O2 /Ob1 /arch:SSE /Gr
/* Ties points of a path to a node (a moving part) of an object, such as a lift, and converts them to and from
   world space. The stored coordinates of such a point are relative to its node, with the axes reordered so that
   the node axis chosen as vertical becomes z. The comments below also call them pathfinding coordinates.
   g_path_node_bindings lists the nodes. A point holds the index of its node in the list, or NONE if the point is
   in world space. path_rebuild_node_bindings fills the list when a part of the level (a structure BSP) starts.
   path_node_point_to_world shows how a binding turns stored coordinates into a world position for distance and
   direction calculations. */

#include "object_kinds.h"
#include "object_datum.h"
#include "base_definitions.h"
#include "globals.h"
#include "real_math_types.h"
#include "collision_model_lookup.h"
#include "matrix_products.h"
#include "path_point_positions.h"
#include "slot_handler.h"
#include <math.h>
#include <string.h>
#include "pathfinding_object_owners.h"
#include "path_node_bindings.h"
#include "level_limits.h"
#include "port_differences.h"

enum
{
	k_path_object_sector_flag = 4, /* the sector belongs to an object, which can move */
	k_path_placed_object_limit = 2000
};

// A sector of the level (s_pathfinding_sector), read only for the low byte of its flags.
struct s_path_sector_flags
{
	byte flags;
	byte unknown01[7];
};

// The pathfinding data of the loaded part of the level, as far as this file reads it.
struct s_path_object_sector_table
{
	long sector_count;
	s_path_sector_flags *sectors;
	byte unknown08[0x28];
	long object_count;
	s_pathfinding_sector_owner *objects;
};

s_path_node_binding *g_path_node_bindings;

/* Returns the binding at the given index, or an entry with no object if the index is out of range.
   The level supplies the numbers. The console does not check that they have entries. */
static s_path_node_binding *path_node_binding_at(short index)
{
	static s_path_node_binding unbound = { NONE };
	return index >= 0 && index < k_path_node_binding_count ? &g_path_node_bindings[index] : &unbound;
}

// Fills in the node bindings of a placed machine or scenery object and always returns false.
// The object view gives each kind its own field for the index into the table.
// @retail 0x2101d0
bool path_bind_object_nodes(s_path_object_sector_table *table, long object_index)
{
	s_pathfinding_object *object = (s_pathfinding_object *)OBJECT_DATUM_AT(object_index);
	short owner_index = NONE;

	if (object->type == _object_kind_scenery)
	{
		owner_index = object->scenery_pathfinding_owner_index;
	}
	else if (object->type == _object_kind_machine)
	{
		owner_index = object->machine_pathfinding_owner_index;
	}

	if (owner_index >= 0)
	{
		if (owner_index < table->object_count)
		{
			s_pathfinding_sector_owner *entry = &table->objects[owner_index];

			if (TEST_FIELD_BIT(entry->has_node_bindings))
			{
				short i = 0;

				if (entry->node_count > 0)
				{
					do
					{
						s_path_object_node *node = &entry->nodes[i];
						// The console takes the level's number unchecked.
						PORT_ONLY(if (!path_node_binding_has_place(node->binding_index)) { i++; continue; })
						s_path_node_binding *binding = &g_path_node_bindings[node->binding_index];

						binding->node_index = i;
						binding->object_index = object_index;
						binding->vertical_axis = node->vertical_axis;
						binding->projection_side = node->projection_side;
						i++;
					}
					while (i < entry->node_count);

					return false;
				}
			}
		}

		return false;
	}

	return false;
}

// Returns the index in g_path_node_bindings that the level gives an object's node, or NONE on failure.
// The collision model key's low byte selects the node. A key of NONE skips the lookup.
// The lookup only checks that the object has a model and a collision model. Its contents are not used.
// The binding need not be active: its object_index can be NONE.
// @retail 0x210310
short path_get_object_node_binding_index(long object_index, long bsp_key)
{
	short result = NONE;
	s_structure_bsp_tag *structure = g_loaded_level_section;

	if (structure->pathfinding_count > 0 && structure->pathfinding)
	{
		s_path_object_sector_table *table = (s_path_object_sector_table *)structure->pathfinding;
		s_pathfinding_object *object = (s_pathfinding_object *)OBJECT_DATUM_AT(object_index);
		short owner_index = NONE;

		if (object->type == _object_kind_scenery)
		{
			owner_index = object->scenery_pathfinding_owner_index;
		}
		else if (object->type == _object_kind_machine)
		{
			owner_index = object->machine_pathfinding_owner_index;
		}

		if (owner_index >= 0 && owner_index < table->object_count)
		{
			s_pathfinding_sector_owner *entry = &table->objects[owner_index];

			if (TEST_FIELD_BIT(entry->has_node_bindings) && bsp_key != NONE)
			{
				s_collision_model_lookup lookup;

				if (lookup.initialize(object_index))
				{
					short node_index = (short)(bsp_key & k_bsp_key_node_mask);

					if (node_index >= 0 && node_index < entry->node_count)
					{
						result = entry->nodes[node_index].binding_index;
					}
				}
			}
		}
	}

	return result;
}

// Returns the level's binding index for a sector's node, or NONE on failure.
// Uses the first covering object with bindings and its first matching range,
// even if the node is invalid. The binding need not be active.
// @retail 0x2108a0
inline short path_get_sector_binding_index(long sector_index)
{
	short result = NONE;
	s_structure_bsp_tag *structure = g_loaded_level_section;

	if (structure->pathfinding_count > 0 && structure->pathfinding)
	{
		s_path_object_sector_table *table = (s_path_object_sector_table *)structure->pathfinding;

		if (sector_index >= 0 && sector_index < table->sector_count)
		{
			if (table->sectors[sector_index].flags & k_path_object_sector_flag)
			{
				short i;

				for (i = 0; i < table->object_count; i++)
				{
					s_pathfinding_sector_owner *entry = &table->objects[i];

					if (TEST_FIELD_BIT(entry->has_node_bindings) &&
						sector_index >= entry->first_sector && sector_index <= entry->last_sector)
					{
						short j;

						for (j = 0; j < entry->range_count; j++)
						{
							s_pathfinding_sector_range *range = &entry->ranges[j];

							if (sector_index >= range->first_sector && sector_index <= range->last_sector)
							{
								short node_index = range->node_index;

								if (node_index >= 0 && node_index < entry->node_count)
								{
									result = entry->nodes[node_index].binding_index;
								}
								break;
							}
						}
						break;
					}
				}
			}
		}
	}

	return result;
}

enum
{
	k_projection_side_count = 2
};

/* This table reverses the coordinate permutations in g_projection_axis_order_table, row by row.
   Row 2 * axis + side belongs to that axis and side. Each row tells, for x, y and z in turn,
   which of the reordered coordinates (0, 1 or 2) to take. */
extern short const g_projection_inverse_axis_table[k_real_projection_count][k_real_axis_count] =
{
	{ 2, 1, 0 }, { 2, 0, 1 }, { 0, 2, 1 },
	{ 1, 2, 0 }, { 1, 0, 2 }, { 0, 1, 2 }
};

// Reorders the node coordinates so the axis chosen as vertical becomes z for pathfinding.
// The projection side selects the order of the other two axes. Returns out.
// @retail 0x210d10
inline point3f *path_permute_node_axes(short vertical_axis, byte projection_side, real const *in, point3f *out)
{
	long index = vertical_axis * (long)k_projection_side_count + projection_side;
	real z = in[g_projection_axis_order_table[index][2]];
	real y = in[g_projection_axis_order_table[index][1]];

	out->x = in[g_projection_axis_order_table[index][0]];
	out->y = y;
	out->z = z;
	return out;
}

// Restores the object's node coordinates by reversing path_permute_node_axes.
// The pathfinding z coordinate goes back to the selected vertical axis. Returns out.
// @retail 0x210d60
inline point3f *path_restore_node_axes(short vertical_axis, byte projection_side, real const *in, point3f *out)
{
	long index = vertical_axis * (long)k_projection_side_count + projection_side;
	real z = in[g_projection_inverse_axis_table[index][2]];
	real y = in[g_projection_inverse_axis_table[index][1]];

	out->x = in[g_projection_inverse_axis_table[index][0]];
	out->y = y;
	out->z = z;
	return out;
}

/* Four functions convert between stored coordinates and world space: path_node_point_to_world,
   path_node_vector_to_world, path_node_point_from_world and path_node_vector_from_world.
   They find the node transforms in a variable-sized block inside the object.
   node_matrices_size and node_matrices_offset count bytes. The original reads vertical_axis as
   a signed byte. The port checks the binding index before the lookup. The console uses the
   level's index directly. */

// Converts a path point to world space. Binding NONE copies the point and succeeds.
// An object index of NONE or an invalid node copies the point and returns false.
// Other object indices must name live objects.
// @retail 0x2104b0
bool path_node_point_to_world(short binding_index, point3f const *point, point3f *out)
{
	bool success = false;

	if (binding_index != NONE)
	{
		s_path_node_binding *binding = PORT_OR_CONSOLE(path_node_binding_at(binding_index), &g_path_node_bindings[binding_index]);

		if (binding->object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(binding->object_index);
			short node_index = binding->node_index;

			if (node_index >= 0 && node_index < (long)(object->node_matrices_size / sizeof(transform4x3f)))
			{
				point3f local;

				path_restore_node_axes((char)binding->vertical_axis, binding->projection_side, point->n, &local);
				transform4x3f_apply_point(
					(transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index, &local, out);
				success = true;
			}
			else
			{
				*out = *point;
			}
		}
		else
		{
			*out = *point;
		}
	}
	else
	{
		*out = *point;
		success = true;
	}

	return success;
}

// Returns the world position of a path point, falling back to its stored coordinates.
// @retail 0x210850
point3f *path_point_get_world_position(s_path_node_position const *point, point3f *out)
{
	if (point->binding_index != NONE)
	{
		if (!path_node_point_to_world(point->binding_index, &point->point, out))
			*out = point->point;
	}
	else
	{
		*out = point->point;
	}

	return out;
}

// Returns the squared distance between path points. Points with the same binding use stored coordinates.
// Different bindings use world coordinates where available. The distance functions sum squares in different
// orders to match the original's code.
// @retail 0x210a30
real path_point_distance_squared(s_path_node_position const *first, s_path_node_position const *second)
{
	real distance_squared;

	if (first->binding_index == second->binding_index)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, &second->point, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		vector3f difference;
		point3f world_first;
		point3f world_second;

		path_point_get_world_position(first, &world_first);
		path_point_get_world_position(second, &world_second);
		vector3d_from_points3d(&world_first, &world_second, &difference);
		distance_squared = (difference.j * difference.j + difference.k * difference.k) + difference.i * difference.i;
	}

	return distance_squared;
}

// Returns squared distance to a world position, using stored coordinates if conversion fails.
// @retail 0x210b60
inline real path_point_world_distance_squared(s_path_node_position const *first, point3f const *second)
{
	real distance_squared;

	if (first->binding_index == NONE)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, second, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		point3f point;
		vector3f difference;

		path_point_get_world_position(first, &point);
		vector3d_from_points3d(&point, second, &difference);
		distance_squared = (difference.j * difference.j + difference.k * difference.k) + difference.i * difference.i;
	}

	return distance_squared;
}

// Converts a vector to world space. Binding NONE copies the vector and succeeds.
// An object index of NONE or an invalid node copies the vector and returns false.
// Other object indices must name live objects.
// @retail 0x2105b0
bool path_node_vector_to_world(short binding_index, vector3f const *vector, vector3f *out)
{
	bool success = false;

	if (binding_index != NONE)
	{
		s_path_node_binding *binding = PORT_OR_CONSOLE(path_node_binding_at(binding_index), &g_path_node_bindings[binding_index]);

		if (binding->object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(binding->object_index);
			short node_index = binding->node_index;

			if (node_index >= 0 && node_index < (long)(object->node_matrices_size / sizeof(transform4x3f)))
			{
				vector3f local;

				path_restore_node_axes((char)binding->vertical_axis, binding->projection_side, vector->n, &local.xyz);
				matrix4x3_turn_and_scale_vector(
					(transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index, &local, out);
				success = true;
			}
			else
			{
				*out = *vector;
			}
		}
		else
		{
			*out = *vector;
		}
	}
	else
	{
		*out = *vector;
		success = true;
	}

	return success;
}

// Converts a world point to pathfinding coordinates by finding its position relative to the node
// and reordering the axes. Zero scale gives the local origin. Binding NONE copies the point.
// Both succeed. An object index of NONE or an invalid node copies the point and returns false.
// @retail 0x210690
bool path_node_point_from_world(short binding_index, point3f const *point, point3f *out)
{
	bool success = false;

	if (binding_index != NONE)
	{
		s_path_node_binding *binding = PORT_OR_CONSOLE(path_node_binding_at(binding_index), &g_path_node_bindings[binding_index]);

		if (binding->object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(binding->object_index);
			short node_index = binding->node_index;

			if (node_index >= 0 && node_index < (long)(object->node_matrices_size / sizeof(transform4x3f)))
			{
				point3f local;

				matrix4x3_unapply_point(
					(transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index, point, &local);
				path_permute_node_axes((char)binding->vertical_axis, binding->projection_side, local.n, out);
				success = true;
			}
			else
			{
				*out = *point;
			}
		}
		else
		{
			*out = *point;
		}
	}
	else
	{
		*out = *point;
		success = true;
	}

	return success;
}

// Converts a world vector to pathfinding coordinates by expressing it relative to the node
// and reordering the axes. The node must have nonzero scale. Binding NONE copies the vector
// and succeeds. An object index of NONE or an invalid node copies the vector and returns false.
// @retail 0x210770
bool path_node_vector_from_world(short binding_index, vector3f const *vector, vector3f *out)
{
	bool success = false;

	if (binding_index != NONE)
	{
		s_path_node_binding *binding = PORT_OR_CONSOLE(path_node_binding_at(binding_index), &g_path_node_bindings[binding_index]);

		if (binding->object_index != NONE)
		{
			s_object_common_datum *object = OBJECT_DATUM_AT(binding->object_index);
			short node_index = binding->node_index;

			if (node_index >= 0 && node_index < (long)(object->node_matrices_size / sizeof(transform4x3f)))
			{
				vector3f local;

				matrix4x3_unapply_vector(
					(transform4x3f *)((byte *)object + object->node_matrices_offset) + node_index, vector, &local);
				path_permute_node_axes((char)binding->vertical_axis, binding->projection_side, local.n, &out->xyz);
				success = true;
			}
			else
			{
				*out = *vector;
			}
		}
		else
		{
			*out = *vector;
		}
	}
	else
	{
		*out = *vector;
		success = true;
	}

	return success;
}

// Returns the distance between path points. Points with the same binding use stored coordinates.
// Different bindings use world coordinates where available.
// @retail 0x210970
real path_point_distance(s_path_node_position const *first, s_path_node_position const *second)
{
	real distance_squared;

	if (first->binding_index == second->binding_index)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, &second->point, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		vector3f difference;
		point3f world_first;
		point3f world_second;

		path_point_get_world_position(first, &world_first);
		path_point_get_world_position(second, &world_second);
		vector3d_from_points3d(&world_first, &world_second, &difference);
		distance_squared = (difference.j * difference.j + difference.k * difference.k) + difference.i * difference.i;
	}

	return (real)sqrt(distance_squared);
}

// Returns distance to a world position, using stored coordinates if conversion fails.
// @retail 0x210ac0
real path_point_world_distance(s_path_node_position const *first, point3f const *second)
{
	real distance_squared;

	if (first->binding_index == NONE)
	{
		vector3f difference;
		vector3d_from_points3d(&first->point, second, &difference);
		distance_squared = (difference.k * difference.k + difference.i * difference.i) + difference.j * difference.j;
	}
	else
	{
		point3f point;
		vector3f difference;
		path_point_get_world_position(first, &point);
		vector3d_from_points3d(&point, second, &difference);
		distance_squared = (difference.i * difference.i + difference.k * difference.k) + difference.j * difference.j;
	}

	return (real)sqrt(distance_squared);
}

// Gets the vector from the first path point to the second in world space.
// If both points share a binding that fails, the vector stays in their stored coordinates.
// If the bindings differ, each point whose conversion fails keeps its stored coordinates.
// @retail 0x210be0
void path_point_vector_between(s_path_node_position const *first, s_path_node_position const *second, vector3f *out)
{
	if (first->binding_index == second->binding_index)
	{
		vector3d_from_points3d(&first->point, &second->point, out);
		if (first->binding_index != NONE)
			path_node_vector_to_world(first->binding_index, out, out);
	}
	else
	{
		point3f world_first;
		point3f world_second;

		path_point_get_world_position(first, &world_first);
		path_point_get_world_position(second, &world_second);
		vector3d_from_points3d(&world_first, &world_second, out);
	}
}

// Gets the vector from a world position to a path point in world space.
// If the point cannot be converted, it subtracts the start position from the stored coordinates.
// @retail 0x210c90
void path_point_vector_from_world(point3f const *start, s_path_node_position const *end, vector3f *out)
{
	if (end->binding_index == NONE)
	{
		vector3d_from_points3d(start, &end->point, out);
	}
	else
	{
		point3f point;

		path_point_get_world_position(end, &point);
		vector3d_from_points3d(start, &point, out);
	}
}

// Clears the node bindings and rebuilds them from the placed objects in the new BSP.
// @retail 0x210280
void path_rebuild_node_bindings(void)
{
	long objects[k_path_placed_object_limit];
	long count = path_collect_placed_objects((s_path_object_counts *)g_scenario, objects, k_path_placed_object_limit);
	// Empty scenery and machine slots and BSP instances count toward the console's 2,000-entry array limit.
	// Above that limit the console loop reads past the end of objects. The port caps the count.
	PORT_SET_WITH_NOTE_IF(count > k_path_placed_object_limit, count, k_path_placed_object_limit,
		"this level has more than 2,000 placed objects: characters find no way over the rest");
	s_path_object_sector_table *table = NULL;
	s_structure_bsp_tag *structure = g_loaded_level_section;
	if (structure->pathfinding_count > 0)
		table = (s_path_object_sector_table *)structure->pathfinding;
	for (long i = 0; i < k_path_node_binding_count; i++)
		g_path_node_bindings[i].object_index = NONE;
	if (table)
	{
		for (short i = 0; i < count; i++)
		{
			long object_index = objects[i];
			if (object_index != NONE)
				path_bind_object_nodes(table, object_index);
		}
	}
}
