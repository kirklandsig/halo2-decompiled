/* The pathfinding data of the structure bsp (g_loaded_level_section): the sectors that can be walked on, the
   edges between them and the surface records with the other ways across. src/pathfinding_surfaces.cpp has the
   lookups. */

#ifndef PATHFINDING_SURFACES_H
#define PATHFINDING_SURFACES_H

#include "base_definitions.h"
#include "real_math_types.h"

/* Each 8-byte node represents a sector. Bit 0 marks walkable sectors and bit 1 calls for a broken
   surface check. Bits 4 to 9 select the up direction (+z, -z, +y, -y, +x, -x). A path cannot go directly
   between two sectors with bit 12 set. Without a surface record, first_surface is NONE. */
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

/* A surface record of a node, chained by next (0x14 bytes). Its type says what the rest means: 0 an edge to
   another sector, 1 a jump, 2 a vertical movement, 5 a climb, 6 a jump onto a perch, 7 the breakable surface
   under the sector. */
struct s_pathfinding_surface
{
	short type;
	short next;
	long index;
	long object_index;
	byte portal_edge_indices[0x14 - 0xc];
};

/* An edge between sectors (16 bytes). nodes are the sectors on its two sides, and surface is the second of
   them. The flags take the first two bytes of flags_and_surface_index, the index of a surface record or NONE
   the last two. */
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

/* The edge iterator reads only the edge and surface tables from s_pathfinding_data. */
struct s_pathfinding_edges_view
{
	byte unknown00[0xc];
	s_pathfinding_edge *edges;
	byte unknown10[0x3c - 0x10];
	s_pathfinding_surface *surfaces;
};

/* Walks the edges of a sector: first those of the type 0 records in the chain from surface_index, then the
   ring of next_edges. surface is the sector, forward tells whether it is the edge's second side, and vertex
   is the end of the edge the walk comes to. */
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
