/* Where characters can walk in the loaded part of the level (the structure BSP). Its surface is divided into
   sectors. A path leads from one sector to the next across their edges or by a surface record, such as a jump. */

#ifndef PATHFINDING_SURFACES_H
#define PATHFINDING_SURFACES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_pathfinding_edge_vertex_count = 2,
	k_pathfinding_edge_side_count = 2,
	k_pathfinding_invalid_index = 0xffff /* no sector or no edge, in the 16-bit indices of s_pathfinding_edge */
};

/* Flags of a sector (s_pathfinding_node::flags). One of the six up directions says which way its surface faces. */
#define k_pathfinding_sector_walkable_flag 1
#define k_pathfinding_sector_breakable_flag 2 /* on a breakable surface, see pathfinding_sector_has_broken_surface */
#define k_pathfinding_sector_ignores_links_flag 8 /* path_find_boundary_corner skips the sector's surface records */
#define k_pathfinding_sector_up_positive_z_flag 0x10
#define k_pathfinding_sector_up_negative_z_flag 0x20
#define k_pathfinding_sector_up_positive_y_flag 0x40
#define k_pathfinding_sector_up_negative_y_flag 0x80
#define k_pathfinding_sector_up_positive_x_flag 0x100
#define k_pathfinding_sector_up_negative_x_flag 0x200

/* Flags of an edge (s_pathfinding_edge::flags). */
#define k_pathfinding_edge_ends_corner_walk_flag 0x40 /* a walk of path_find_boundary_corner that starts here ends here */
#define k_pathfinding_edge_requires_clearance_bit 7 /* the search compares its length with the actor's width */
#define k_pathfinding_edge_requires_clearance_flag 0x80
#define k_pathfinding_edge_jump_transition_flag 0x200 /* see s_sector_trace_result in path_sector_traces.h */

struct s_contact_surface_owner;

/* Reads the owner and instance tables in the same memory as s_pathfinding_data.
   An owner is an object or a structure instance with sectors of its own. A structure instance is
   a piece of geometry placed in the level. Its instance index selects a pair in mapping.
   The first short of that pair is its index in owners, or NONE if it has no owner. */
struct s_contact_surface_table
{
	long node_count; /* the number of sectors */
	byte unknown04[0x30 - 4];
	long owner_count;
	s_contact_surface_owner *owners;
	byte unknown38[8];
	long mapping_count;
	short (*mapping)[2];
};

CHECK_OFFSET(s_contact_surface_table, node_count, 0x0);
CHECK_OFFSET(s_contact_surface_table, mapping_count, 0x40);
CHECK_OFFSET(s_contact_surface_table, mapping, 0x44);

/* Each 8-byte node represents a sector, with the k_pathfinding_sector_ flags above. A path cannot go directly
   between two sectors with bit 12 set. Without a surface record, first_surface is NONE. */
struct s_pathfinding_node
{
	word flags;
	short first_surface;
	union
	{
		byte first_edge_bytes[sizeof(long)];
		long first_edge;
	};
};

enum e_pathfinding_surface_type
{
	_pathfinding_surface_edge = 0,
	_pathfinding_surface_breakable = 7
};

/* A sector's surface records form a chain. Type 0 leads across an edge to another sector.
   Types 1, 2, 5 and 6 describe a jump, vertical move, climb or jump onto a perch respectively.
   Type 7 names the breakable surface under the sector. A type 0 record can act as a portal
   that lets the corner walk continue on another edge. linked_edge_or_instance_index names
   that edge for type 0 and the structure instance for type 7 (NONE for the structure itself).
   For the move types, see s_path_surface_link_view in path_transitions.h for the vertex
   indices and flags in these same bytes. */
struct s_pathfinding_surface
{
	short type;
	short next; /* NONE ends the chain. */
	long index; /* Edge index for type 0, breakable surface index for type 7. */
	union
	{
		long linked_edge_or_instance_index;
		struct
		{
			word second_vertex;
			short vertical_mode;
		};
	};
	long portal_edge_indices[k_pathfinding_edge_side_count]; /* Type 0, right then left in the corner walk. */
};

CHECK_SIZE(s_pathfinding_surface, 0x14);
CHECK_OFFSET(s_pathfinding_surface, second_vertex, 8);
CHECK_OFFSET(s_pathfinding_surface, portal_edge_indices, 0xc);
CHECK_OFFSET(s_pathfinding_surface, vertical_mode, 0xa);

/* A sector edge (16 bytes). nodes gives the sector on each side, k_pathfinding_invalid_index for a missing one.
   next_edges gives the next boundary edge for each side.
   surface_index selects a surface record or is NONE. */
struct s_pathfinding_edge
{
	word vertices[k_pathfinding_edge_vertex_count];
	union
	{
		word flags;
		byte flag_bytes[sizeof(word)];
	};
	short surface_index;
	word next_edges[k_pathfinding_edge_side_count];
	union
	{
		struct
		{
			word first_sector_index;
			word second_sector_index;
		};
		word nodes[k_pathfinding_edge_side_count];
	};
};

CHECK_SIZE(s_pathfinding_edge, 0x10);
CHECK_OFFSET(s_pathfinding_edge, flags, 0x4);
CHECK_OFFSET(s_pathfinding_edge, surface_index, 0x6);

/* The loaded structure supplies these tables. Each node names its first boundary edge and
   the head of a separate chain of surface records. */
struct s_pathfinding_data
{
	long node_count;
	s_pathfinding_node *nodes;
	long edge_count;
	s_pathfinding_edge *edges;
	byte unknown10[0x2c - 0x10];
	point3f *vertices;
	byte unknown30[0x38 - 0x30];
	long surface_count;
	s_pathfinding_surface *surfaces;
};

CHECK_OFFSET(s_pathfinding_data, vertices, 0x2c);
CHECK_OFFSET(s_pathfinding_data, surfaces, 0x3c);

/* The edge iterator reads only the edge and surface tables from s_pathfinding_data. */
struct s_pathfinding_edges_view
{
	byte unknown00[0xc];
	s_pathfinding_edge *edges;
	byte unknown10[0x3c - 0x10];
	s_pathfinding_surface *surfaces;
};

/* Walks the sector edges from type 0 records in the chain at surface_index, then follows the
   ring of next_edges. forward tells whether the sector is the edge's second side, and vertex is the end of
   the edge the walk comes to. */
struct s_edge_iterator
{
	word edge_index;
	word first_edge_index;
	word next_edge_index;
	byte unknown06[2];
	long sector_index;
	long vertex;
	long previous_surface_index; /* NONE on the boundary ring. */
	long surface_index;
	bool forward;
	s_pathfinding_edges_view const *pathfinding;
	short count;
};

/* Moves on to the sector's next edge and returns it, or null at the end of the ring or after 2,000 steps. */
s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator);

/* Tells whether the breakable surface that a sector lies on is broken. Only the first one in the sector's chain
   counts. */
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_node const *node);

/* Writes the first up direction set in the sector flags, leaving vector alone if there is none. */
void __fastcall pathfinding_get_sector_up(vector3f *vector, long flags);

/* Gets the pathfinding data of the current structure, or NULL if it has none. */
s_pathfinding_data *__fastcall pathfinding_get_current_block(void);

/* Finds the sector at a collision hit, or NONE. The full BSP key selects an object's collision part.
   For that part or a structure instance, surface_index counts from its first sector. With both
   object_index and instance_index NONE, searches the structure surface's 2D tree using point. */
long __fastcall pathfinding_find_contact_sector(
	long instance_index, long surface_index, long object_index, long bsp_key, point3f const *point);

#endif
