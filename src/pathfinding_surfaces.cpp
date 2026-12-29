// @flags /O2 /arch:SSE /Gr
/* Finds the sector at a collision hit, walks the edges of a sector, and tells which way it faces and whether the
   surface under it is broken. A sector is a patch of the level's surface, and paths lead from one sector to the
   next. pathfinding_surfaces.h explains the records. Start at pathfinding_find_contact_sector, the last function,
   for the sector lookups and at pathfinding_edge_iterator_next for the walk over edges.
   pathfinding_get_current_block gives the tables of the loaded structure. */

#include "base_definitions.h"
#include "globals.h"
#include "bit_vector.h"
#include "real_math_types.h"
#include "pathfinding_surfaces.h"
#include "slot_handler.h"
#include "breakable_surface_groups.h"
#include "collision_flags.h"
#include "structure_cluster_portals.h"
#include "vector_dominant_axis.h"
#include "polygon_clip_and_projection.h"
#include "pathfinding_object_owners.h"

#define k_tree2d_node_flag 0x80000000
#define k_tree2d_index_mask 0x7fffffff

enum
{
	k_edge_iterator_maximum_steps = 2000
};

/* What a collision hit, which decides where its sector is looked up. */
enum e_contact_surface_type
{
	_contact_surface_structure = 1,
	_contact_surface_structure_instance = 3,
	_contact_surface_object = 4
};

/* A node of a 2D tree, which divides a structure surface into its sectors: the line i * x + j * y = d, and the
   children in front of it and behind it. A child with the top bit set is another node, one without it is a sector,
   and NONE is nothing. */
struct s_tree2d_node
{
	real i;
	real j;
	real d;
	long front;
	long back;
};

/* Returns the index of the sector that contains the point, or NONE if the search finds no sector.
   Follows a 2D tree down from index, which is a node or a sector as the children in s_tree2d_node are. */
// @retail 0x1fa590
long pathfinding_find_sector_leaf(long index, point2f const *point, s_pathfinding_data const *pathfinding)
{
	while (index != NONE)
	{
		s_tree2d_node *node;

		if (!(index & k_tree2d_node_flag))
			return index;

		index &= k_tree2d_index_mask;
		if (index < 0 || index >= pathfinding->tree_node_count)
			break;

		node = &pathfinding->tree_nodes[index];
		if (node->i * point->x + node->j * point->y - node->d > 0.0)
			index = node->front;
		else
			index = node->back;
	}

	return NONE;
}

// Gets the place that holds the root of a structure surface's 2D tree, or NULL when there is no such surface.
// With an object hit (object_index != NONE) the result is NULL too.
// @retail 0x1fa5e0
long *pathfinding_get_surface_root(s_pathfinding_data const *pathfinding, long surface_index, long object_index)
{
	long *result = 0;

	if (object_index == NONE && surface_index >= 0 && surface_index < pathfinding->surface_root_count)
		result = &pathfinding->surface_roots[surface_index];
	return result;
}

/* Writes the direction that is up for a sector, away from the surface it lies on. The flags name one of the six
   axes, the first in the order below if there are several. Without one, up stays as it is. */
// @retail 0x1fa600
inline void pathfinding_get_sector_up(vector3f *up, long flags)
{
	if (flags & k_pathfinding_sector_up_positive_z_flag)
	{
		up->i = 0.0f;
		up->j = 0.0f;
		up->k = 1.0f;
	}
	else if (flags & k_pathfinding_sector_up_negative_z_flag)
	{
		up->i = 0.0f;
		up->j = 0.0f;
		up->k = -1.0f;
	}
	else if (flags & k_pathfinding_sector_up_positive_y_flag)
	{
		up->i = 0.0f;
		up->j = 1.0f;
		up->k = 0.0f;
	}
	else if (flags & k_pathfinding_sector_up_negative_y_flag)
	{
		up->i = 0.0f;
		up->j = -1.0f;
		up->k = 0.0f;
	}
	else if (flags & k_pathfinding_sector_up_positive_x_flag)
	{
		up->i = 1.0f;
		up->j = 0.0f;
		up->k = 0.0f;
	}
	else if (flags & k_pathfinding_sector_up_negative_x_flag)
	{
		up->i = -1.0f;
		up->j = 0.0f;
		up->k = 0.0f;
	}
}

// Tells whether the breakable surface that a sector lies on is broken. The first link of the type
// _pathfinding_link_breakable_surface in the sector's chain names it, and any further ones are not read. A mask with
// one bit for each breakable surface that is still intact gives the answer. The link's linked_edge_or_instance_index
// selects the mask of a structure instance, or NONE that of the structure itself.
// @retail 0x1fa6b0
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_sector const *sector)
{
	bool result = false;
	long link_index;

	for (link_index = sector->first_link_index; link_index != NONE; link_index = pathfinding->links[link_index].next)
	{
		s_pathfinding_link *link = &pathfinding->links[link_index];

		if (link->type == _pathfinding_link_breakable_surface)
		{
			s_collision_bsp_surface_view *surface = &g_loaded_level_section->bsp->surfaces[link->index];

			if (surface->flags & (int)k_surface_breakable_flag)
			{
				dword bit = surface->breakable_index;
				// The mask is stored as bytes and tested one 32-bit word at a time.
				dword *bits = (dword *)breakable_surface_intact_mask(link->linked_edge_or_instance_index);

				result = (bits[bit >> k_bit_vector_dword_shift] & (1 << (bit & k_bit_vector_dword_mask))) == 0;
			}
			break;
		}
	}

	return result;
}

// Moves on to the next edge of a sector and returns it, or NULL at the end or after the step limit. The edges of
// the sector's links of type _pathfinding_link_edge come first, then the ring of edges around it.
// Sets iterator->on_second_side to whether the sector is on the edge's second side, and iterator->vertex to the end
// of the edge that the walk comes to: vertices[0] if it is, otherwise vertices[1].
// @retail 0x1fa720
s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator)
{
	s_pathfinding_edge *edge = 0;

	while (iterator->next_link_index != NONE)
	{
		s_pathfinding_link *link;

		iterator->link_index = iterator->next_link_index;
		iterator->edge_index = (word)NONE;
		link = &iterator->pathfinding->links[iterator->link_index];
		iterator->next_link_index = link->next;
		if (link->type == _pathfinding_link_edge)
		{
			iterator->edge_index = (word)link->index;
			edge = &iterator->pathfinding->edges[iterator->edge_index];
			iterator->on_second_side = edge->second_sector_index == iterator->sector_index;
			goto found;
		}
	}

	if (iterator->next_edge_index != (word)NONE)
	{
		iterator->edge_index = iterator->next_edge_index;
		iterator->link_index = NONE;
		edge = &iterator->pathfinding->edges[iterator->edge_index];
		iterator->on_second_side = edge->second_sector_index == iterator->sector_index;
		iterator->next_edge_index = edge->next_edges[iterator->on_second_side];
		if (iterator->next_edge_index == iterator->first_edge_index)
			iterator->next_edge_index = (word)NONE;
found:
		if (iterator->on_second_side)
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

// Finds the sector at a collision hit, or NONE. What was hit decides how:
// An object can have sectors of its own. Its full BSP key says which part was hit and selects the range of that
// part's sectors, and surface_index counts from the first one.
// A structure instance has a single range, and surface_index counts from its first sector.
// A surface of the structure itself can hold many sectors. The point, projected along the main axis of the surface's
// plane, finds the right one in the surface's 2D tree.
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
	long pathfinding_count = structure->pathfinding_count;
	s_pathfinding_data *pathfinding = NULL;
	if (pathfinding_count > 0)
		pathfinding = structure->pathfinding;
	if (pathfinding)
	{
		switch (type)
		{
		case _contact_surface_object:
		{
			// The BSP key identifies which part of the object was hit.
			short owner_index = path_get_object_owner_index(object_index);
			if (owner_index >= 0 && owner_index < pathfinding->owner_count)
			{
				s_pathfinding_sector_owner *owner = &pathfinding->owners[owner_index];
				for (short i = 0; i < owner->range_count; i++)
				{
					s_pathfinding_sector_range *range = &owner->ranges[i];
					if (range->bsp_key == *bsp_key_reference)
					{
						result = range->first_sector;
						if (result == NONE || surface_index < 0 || surface_index > range->last_sector - result)
							result = NONE;
						else
						{
							result += surface_index;
							if (result < 0 || result >= pathfinding->sector_count)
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
			if (instance_index >= 0 && instance_index < pathfinding->instance_count)
			{
				short owner_index = pathfinding->instance_owners[instance_index][0];
				if (owner_index >= 0 && owner_index < pathfinding->owner_count)
				{
					s_pathfinding_sector_owner *owner = &pathfinding->owners[owner_index];
					long first_sector = owner->first_sector;
					if (first_sector == NONE)
						result = NONE;
					else if (surface_index < 0 || surface_index > owner->last_sector - first_sector)
						result = NONE;
					else
					{
						result = first_sector + surface_index;
						if (result < 0 || result >= pathfinding->sector_count)
							result = NONE;
					}
				}
			}
			break;
		case _contact_surface_structure:
		{
			s_bsp3d *bsp = g_structure_collision_bsp;
			if (bsp && surface_index != NONE)
			{
				long *surface_root = pathfinding_get_surface_root(pathfinding, surface_index, object_index);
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
					result = pathfinding_find_sector_leaf(root_reference, &projected, pathfinding);
				}
			}
		}
		break;
		}
	}
	return result;
}
