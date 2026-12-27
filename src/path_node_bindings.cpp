// @flags /O2 /Ob1 /arch:SSE /Gr
/* Points of a path that move with a node of an object, such as those on a lift. g_path_node_bindings lists the
   nodes, and a point names its place in the list or is in world space. path_rebuild_node_bindings fills the
   list when a part of the level (a structure BSP) starts. path_node_point_to_world shows how a
   binding turns stored coordinates into a world position for distance and direction calculations. */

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
	k_path_object_sector_flag = 4,
	k_path_placed_object_limit = 2000
};

struct s_path_sector_flags
{
	byte flags;
	byte unknown01[7];
};

// Each node moves the sectors (patches of navigable surface) from lower through upper, inclusive.
struct s_path_node_sector_range
{
	dword unknown00;
	long lower;
	long upper;
	short node_index;
	short unknown0e;
};

// The binding specifies how to permute the node coordinates into pathfinding space.
struct s_path_object_node
{
	short binding_index;
	byte vertical_axis;
	byte projection_side;
};

/* Each placed object lists its sectors from lower through upper and the nodes they move with. */
struct s_path_object_sectors
{
	dword has_node_bindings : 1;
	dword unknown : 31;
	long lower;
	long upper;
	long range_count;
	s_path_node_sector_range *ranges;
	long node_count;
	s_path_object_node *nodes;
};

// The pathfinding data of the loaded part of the level, as far as this file reads it.
struct s_path_object_sector_table
{
	long sector_count;
	s_path_sector_flags *sectors;
	byte unknown08[0x28];
	long object_count;
	s_path_object_sectors *objects;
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
	short pathfinding_index = NONE;

	if (object->type == _object_kind_scenery)
	{
		pathfinding_index = object->scenery_pathfinding_index;
	}
	else if (object->type == _object_kind_machine)
	{
		pathfinding_index = object->machine_pathfinding_index;
	}

	if (pathfinding_index >= 0)
	{
		if (pathfinding_index < table->object_count)
		{
			s_path_object_sectors *entry = &table->objects[pathfinding_index];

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

// Returns the index in g_path_node_bindings of an object's node, or NONE if the lookup fails.
// The low byte of the collision model key selects the node. A key of NONE skips the lookup.
// @retail 0x210310
short path_get_object_node_binding_index(long object_index, long bsp_key)
{
	short result = NONE;
	s_structure_bsp_tag *structure = g_loaded_level_section;

	if (structure->pathfinding_count > 0 && structure->pathfinding)
	{
		s_path_object_sector_table *table = (s_path_object_sector_table *)structure->pathfinding;
		s_pathfinding_object *object = (s_pathfinding_object *)OBJECT_DATUM_AT(object_index);
		short pathfinding_index = NONE;

		if (object->type == _object_kind_scenery)
		{
			pathfinding_index = object->scenery_pathfinding_index;
		}
		else if (object->type == _object_kind_machine)
		{
			pathfinding_index = object->machine_pathfinding_index;
		}

		if (pathfinding_index >= 0 && pathfinding_index < table->object_count)
		{
			s_path_object_sectors *entry = &table->objects[pathfinding_index];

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

// Returns the index in g_path_node_bindings of the node that a sector moves with, or NONE if no binding
// is found. A sector can belong to an object that has no node bindings.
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
					s_path_object_sectors *entry = &table->objects[i];

					if (TEST_FIELD_BIT(entry->has_node_bindings) &&
						sector_index >= entry->lower && sector_index <= entry->upper)
					{
						short j;

						for (j = 0; j < entry->range_count; j++)
						{
							s_path_node_sector_range *range = &entry->ranges[j];

							if (sector_index >= range->lower && sector_index <= range->upper)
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

/* This table reverses the coordinate permutations in g_projection_axis_order_table. */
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

/* The four conversions find the node transforms in a variable-sized block inside the object.
   node_matrices_size and node_matrices_offset count bytes. The original reads vertical_axis as
   a signed byte. The port checks the binding index before the lookup. The console uses the
   level's index directly. */

// Converts a path point to world space and returns true if the conversion succeeds or the point is already
// in world space (index -1). A missing object or invalid node leaves the coordinates unchanged and returns false.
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

// Returns the squared distance between two path points. They are changed to the world only if their nodes
// differ. The distance functions sum the squares in different orders to match the original code.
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

// Returns the squared distance from a path point to a world position.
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

// Converts a vector to world space and returns true if the conversion succeeds or the vector is already
// in world space (index -1). As in path_node_point_to_world, a missing object or invalid node leaves the
// coordinates unchanged and returns false.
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

// Converts a world point to pathfinding coordinates and returns true if the conversion succeeds
// or the binding is NONE. It finds the point relative to the object node and reorders the axes.
// This reverses path_node_point_to_world. NONE copies the point unchanged.
// A missing object or invalid node copies the point and returns false.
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

// Converts a world vector to pathfinding coordinates and returns true if the conversion succeeds
// or the binding is NONE. It expresses the vector relative to the object node and reorders the axes.
// This reverses path_node_vector_to_world. NONE copies the vector unchanged.
// A missing object or invalid node copies the vector and returns false.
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

// Returns the distance between two path points. They are changed to the world only if their nodes differ.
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

// Returns the distance from a path point to a world position.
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
	// The count includes all scenery and machine slots, even empty ones, plus BSP instances.
	// If it exceeds the array capacity, the console's loop below reads past the end of objects.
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
