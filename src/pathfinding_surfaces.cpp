// @flags /O2 /arch:SSE /Gr
/* Finds the sector at a collision hit, walks the edges of a sector, and tells which way it faces and whether the
   surface under it is broken. A sector is a patch of the level's surface, and paths lead from one sector to the
   next. Start at pathfinding_find_contact_sector for the sector lookups. */

#include "base_definitions.h"
#include "globals.h"
#include "bit_vector.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include "slot_handler.h"
#include "breakable_surface_groups.h"
#include "structure_cluster_portals.h"
#include "vector_dominant_axis.h"
#include "polygon_clip_and_projection.h"
#include "pathfinding_object_owners.h"

#define k_tree2d_node_flag 0x80000000
#define k_tree2d_index_mask 0x7fffffff

#define k_collision_surface_breakable_flag 8

enum
{
	k_edge_iterator_maximum_steps = 2000
};

enum e_contact_surface_type
{
	_contact_surface_structure = 1,
	_contact_surface_structure_instance = 3,
	_contact_surface_object = 4
};

/* a node of a 2d tree: the line i * x + j * y = d, and the children in front of it and behind it. A child
   with the top bit set is another node, one without it is a sector, and NONE is nothing. */
struct s_tree2d_node
{
	real i;
	real j;
	real d;
	long front;
	long back;
};

/* the 2d trees of the pathfinding data: surface_roots holds the root of the tree of each structure surface,
   nodes the nodes of all trees */
struct s_tree2d
{
	byte unknown00[0x10];
	long surface_root_count;
	long *surface_roots;
	long node_count;
	s_tree2d_node *nodes;
};

/* Returns the index of the sector containing the point, or NONE if the search finds no sector.
   Follows the 2D tree from index, which encodes a child as described in s_tree2d_node. */
// @retail 0x1fa590
long pathfinding_find_sector_leaf(long index, point2f const *point, s_tree2d const *tree)
{
	while (index != NONE)
	{
		s_tree2d_node *node;

		if (!(index & k_tree2d_node_flag))
			return index;

		index &= k_tree2d_index_mask;
		if (index < 0 || index >= tree->node_count)
			break;

		node = &tree->nodes[index];
		if (node->i * point->x + node->j * point->y - node->d > 0.0)
			index = node->front;
		else
			index = node->back;
	}

	return NONE;
}

// Gets the place of the tree root of a structure surface, or null when there is no such surface.
// With an object hit (object_index != NONE) the result is null too.
// @retail 0x1fa5e0
long *pathfinding_get_surface_root(s_tree2d const *tree, long index, long object_index)
{
	long *result = 0;

	if (object_index == NONE && index >= 0 && index < tree->surface_root_count)
		result = &tree->surface_roots[index];
	return result;
}

/* Sets the up direction of a sector from the first matching direction flag; leaves vector unchanged if none
   is set. */
// @retail 0x1fa600
inline void pathfinding_get_sector_up(vector3f *vector, long flags)
{
	if (flags & k_pathfinding_sector_up_positive_z_flag)
	{
		vector->i = 0.0f;
		vector->j = 0.0f;
		vector->k = 1.0f;
	}
	else if (flags & k_pathfinding_sector_up_negative_z_flag)
	{
		vector->i = 0.0f;
		vector->j = 0.0f;
		vector->k = -1.0f;
	}
	else if (flags & k_pathfinding_sector_up_positive_y_flag)
	{
		vector->i = 0.0f;
		vector->j = 1.0f;
		vector->k = 0.0f;
	}
	else if (flags & k_pathfinding_sector_up_negative_y_flag)
	{
		vector->i = 0.0f;
		vector->j = -1.0f;
		vector->k = 0.0f;
	}
	else if (flags & k_pathfinding_sector_up_positive_x_flag)
	{
		vector->i = 1.0f;
		vector->j = 0.0f;
		vector->k = 0.0f;
	}
	else if (flags & k_pathfinding_sector_up_negative_x_flag)
	{
		vector->i = -1.0f;
		vector->j = 0.0f;
		vector->k = 0.0f;
	}
}

// Checks whether the breakable surface that a sector lies on is broken. Only the first breakable surface
// record in the sector's chain counts. Its linked_edge_or_instance_index selects the instance's intact mask,
// or the structure's mask for NONE.
// @retail 0x1fa6b0
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_node const *node)
{
	bool result = false;
	long index;

	for (index = node->first_surface; index != NONE; index = pathfinding->surfaces[index].next)
	{
		s_pathfinding_surface *record = &pathfinding->surfaces[index];

		if (record->type == _pathfinding_surface_breakable)
		{
			s_collision_bsp_surface_view *surface = &g_loaded_level_section->bsp->surfaces[record->index];

			if (surface->flags & k_collision_surface_breakable_flag)
			{
				dword bit = surface->breakable_index;
				// The mask is stored as bytes and tested one 32-bit word at a time.
				dword *bits = (dword *)breakable_surface_intact_mask(record->linked_edge_or_instance_index);

				result = (bits[bit >> k_bit_vector_dword_shift] & (1 << (bit & k_bit_vector_dword_mask))) == 0;
			}
			break;
		}
	}

	return result;
}

// Moves on to the next edge of a sector and returns it, or null at the end or after the step limit. The edges in
// the sector's surface records come first, then the ring of edges around it. The iterator gives the direction and
// the vertex reached along each edge.
// @retail 0x1fa720
s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator)
{
	s_pathfinding_edge *edge = 0;

	while (iterator->surface_index != NONE)
	{
		s_pathfinding_surface *surface;

		iterator->previous_surface_index = iterator->surface_index;
		iterator->edge_index = (word)NONE;
		surface = &iterator->pathfinding->surfaces[iterator->previous_surface_index];
		iterator->surface_index = surface->next;
		if (surface->type == _pathfinding_surface_edge)
		{
			iterator->edge_index = (word)surface->index;
			edge = &iterator->pathfinding->edges[iterator->edge_index];
			iterator->forward = edge->second_sector_index == iterator->sector_index;
			goto found;
		}
	}

	if (iterator->next_edge_index != (word)NONE)
	{
		iterator->edge_index = iterator->next_edge_index;
		iterator->previous_surface_index = NONE;
		edge = &iterator->pathfinding->edges[iterator->edge_index];
		iterator->forward = edge->second_sector_index == iterator->sector_index;
		iterator->next_edge_index = edge->next_edges[iterator->forward];
		if (iterator->next_edge_index == iterator->first_edge_index)
			iterator->next_edge_index = (word)NONE;
found:
		if (iterator->forward)
			iterator->vertex = edge->vertices[0];
		else
			iterator->vertex = edge->vertices[1];
	}

	if (++iterator->count > k_edge_iterator_maximum_steps)
		edge = 0;
	return edge;
}

// Gets the pathfinding data of the current structure, or NULL if it has none.
// @retail 0x1fa7f0
s_pathfinding_data *pathfinding_get_current_block(void)
{
	s_structure_bsp_tag *structure = g_loaded_level_section;
	s_pathfinding_data *result = NULL;

	if (structure->pathfinding_count > 0)
		result = structure->pathfinding;
	return result;
}

/* Gives the collision part's key and its first and last sectors. The same record appears as
   s_path_node_sector_range in path_node_bindings.cpp. node_index selects the object node that moves these sectors. */
struct s_contact_surface_range
{
	long key;
	long first;
	long last;
	short node_index;
	short unknown0e;
};

CHECK_SIZE(s_contact_surface_range, 0x10);
CHECK_OFFSET(s_contact_surface_range, node_index, 0xc);

struct s_path_object_node;

/* Describes the sectors of an object or a structure instance. An instance uses first and last.
   An object uses one range per collision part. path_node_bindings.cpp reads this record as
   s_path_object_sectors and uses nodes to tie each range to a moving part of the object. */
struct s_contact_surface_owner
{
	dword has_node_bindings : 1;
	dword : 31;
	long first;
	long last;
	long range_count;
	s_contact_surface_range *ranges;
	long node_count;
	s_path_object_node *nodes;
};
CHECK_SIZE(s_contact_surface_owner, 0x1c);
CHECK_OFFSET(s_contact_surface_owner, ranges, 0x10);
CHECK_OFFSET(s_contact_surface_owner, nodes, 0x18);

// Finds the sector at a collision hit, or NONE. The full BSP key identifies the collision part
// hit on an object and selects its sector range.
// For that range or a structure instance, surface_index counts from its first sector. For the structure itself,
// the point projects along the plane's dominant axis for a search in the surface's 2D tree.
// @retail 0x1fa3a0
long pathfinding_find_contact_sector(long instance_index, long surface_index, long object_index,
	long bsp_key, point3f const *point)
{
	/* The references to bsp_key and the tree root match the original's code. */
	long const *bsp_key_reference = &bsp_key;
	long result = NONE;
	long type = object_index != NONE ? _contact_surface_object :
		(instance_index != NONE ? _contact_surface_structure_instance : _contact_surface_structure);
	s_structure_bsp_tag *structure = g_loaded_level_section;
	long table_count = structure->pathfinding_count;
	// The same pathfinding data holds the owner tables and the structure's 2D trees.
	s_contact_surface_table *table = NULL;
	if (table_count > 0)
		table = (s_contact_surface_table *)structure->pathfinding;
	if (table)
	{
		switch (type)
		{
		case _contact_surface_object:
		{
			// The BSP key identifies which part of the object was hit.
			short owner_index = path_get_object_owner_index(object_index);
			if (owner_index >= 0 && owner_index < table->owner_count)
			{
				s_contact_surface_owner *owner = &table->owners[owner_index];
				for (short i = 0; i < owner->range_count; i++)
				{
					s_contact_surface_range *range = &owner->ranges[i];
					if (range->key == *bsp_key_reference)
					{
						result = range->first;
						if (result == NONE || surface_index < 0 || surface_index > range->last - result)
							result = NONE;
						else
						{
							result += surface_index;
							if (result < 0 || result >= table->node_count)
								result = NONE;
						}
						break;
					}
				}
			}
		}
		break;
		case _contact_surface_structure_instance:
			// An instance has one sector range for all its surfaces.
			if (instance_index >= 0 && instance_index < table->mapping_count)
			{
				short owner_index = table->mapping[instance_index][0];
				if (owner_index >= 0 && owner_index < table->owner_count)
				{
					s_contact_surface_owner *owner = &table->owners[owner_index];
					long first = owner->first;
					if (first == NONE)
						result = NONE;
					else if (surface_index < 0 || surface_index > owner->last - first)
						result = NONE;
					else
					{
						result = first + surface_index;
						if (result < 0 || result >= table->node_count)
							result = NONE;
					}
				}
			}
			break;
		case _contact_surface_structure:
		{
			s_bsp3d *bsp = (s_bsp3d *)g_structure_collision_bsp;
			if (bsp && surface_index != NONE)
			{
				long *surface_root = pathfinding_get_surface_root((s_tree2d *)table, surface_index, object_index);
				if (surface_root)
				{
					// The projected hit selects a sector within the structure surface.
					s_collision_bsp_surface_view *surfaces = bsp->surfaces;
					plane3f plane;
					short axis = vector3f_get_dominant_axis(&bsp3d_get_plane(bsp,
						surfaces[surface_index].plane_index, &plane)->n);
					byte side = plane.n.n[axis] > 0.0f;
					point2f projected;
					point3f_project_along_axis(point->n, axis, side, &projected.x);
					long root_index = *surface_root;
					long const &root_reference = root_index;
					result = pathfinding_find_sector_leaf(root_reference, &projected, (s_tree2d *)table);
				}
			}
		}
		break;
		}
	}
	return result;
}
