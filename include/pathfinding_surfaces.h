/* PATHFINDING_SURFACES.H: the pathfinding data of the structure bsp (g_loaded_level_section
   +0xc4) and the lookups of src/pathfinding_surfaces.cpp on it */

#ifndef PATHFINDING_SURFACES_H
#define PATHFINDING_SURFACES_H

#include "base_definitions.h"
#include "real_math_types.h"

/* a node: flags in the first word, then the first of its surfaces (8 bytes) */
struct s_pathfinding_node
{
	word flags;
	short first_surface;
	union
	{
		byte unknown4[4];
		long first_edge;
	};
};

/* a surface of a node, chained by next (0x14 bytes) */
struct s_pathfinding_surface
{
	short type;
	short next;
	long index;
	long object_index;
	byte portal_edge_indices[0x14 - 0xc];
};

/* an edge of the pathfinding data (16 bytes, from +0xc): nodes are the
   nodes on its two sides */
struct s_pathfinding_edge
{
	word vertices[2];
	byte flags_and_surface_index[4];
	word next_edges[2];
	union
	{
		struct
		{
			word unknown0c;
			word surface;
		};
		word nodes[2];
	};
};

struct s_pathfinding_data
{
	long node_count;
	s_pathfinding_node *nodes;
	byte edge_count[4];
	s_pathfinding_edge *edges;
	byte unknown10[0x2c - 0x10];
	point3f *vertices;
	byte unknown30[0x38 - 0x30];
	long surface_count;
	s_pathfinding_surface *surfaces;
};

struct s_pathfinding_edges_view
{
	byte unknown00[0xc];
	s_pathfinding_edge *edges;
	byte unknown10[0x3c - 0x10];
	s_pathfinding_surface *surfaces;
};

/* walks the edges around a vertex: first those of the surfaces chained from
   surface_index, then around the ring of next_edges */
struct s_edge_iterator
{
	word edge_index;
	word first_edge_index;
	word next_edge_index;
	byte unknown06[2];
	long surface;
	long vertex;
	long previous_surface_index;
	long surface_index;
	bool forward;
	s_pathfinding_edges_view const *pathfinding;
	short count;
};

s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator);
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_node const *node);

#endif
