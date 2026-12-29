/* Where characters can walk in the loaded part of the level (the structure BSP). Its surface is divided into
   sectors. A path leads from one sector to the next across an edge or by a link, such as a jump.
   Start at s_pathfinding_data, which holds the tables of sectors, edges, vertices and links. The functions here
   walk the edges of a sector, tell which way it faces and find the sector at a collision hit. */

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

/* Flags of a sector (s_pathfinding_sector::flags). One of the six up directions says which way its surface faces.
   Flag 4 marks a sector of a placed object, k_path_object_sector_flag in path_node_bindings.cpp. */
#define k_pathfinding_sector_walkable_flag 1
#define k_pathfinding_sector_breakable_flag 2 /* on a breakable surface, see pathfinding_sector_has_broken_surface */
#define k_pathfinding_sector_ignores_links_flag 8 /* path_find_boundary_corner skips the sector's links */
#define k_pathfinding_sector_up_positive_z_flag 0x10
#define k_pathfinding_sector_up_negative_z_flag 0x20
#define k_pathfinding_sector_up_positive_y_flag 0x40
#define k_pathfinding_sector_up_negative_y_flag 0x80
#define k_pathfinding_sector_up_positive_x_flag 0x100
#define k_pathfinding_sector_up_negative_x_flag 0x200
/* A path cannot go directly between two sectors that both have this flag. */
#define k_pathfinding_sector_blocks_same_kind_bit 12
#define k_pathfinding_sector_blocks_same_kind_flag 0x1000

/* Flags of an edge (s_pathfinding_edge::flags). */
#define k_pathfinding_edge_ends_corner_walk_flag 0x40 /* a walk of path_find_boundary_corner that starts here ends here */
#define k_pathfinding_edge_requires_clearance_bit 7 /* the search compares its length with the actor's width */
#define k_pathfinding_edge_requires_clearance_flag 0x80
#define k_pathfinding_edge_jump_transition_flag 0x200 /* see s_path_trace_result in path_sector_traces.h */

/* A sector: a patch of the level's surface, walkable if its flag says so. Its boundary is a ring of edges. */
struct s_pathfinding_sector
{
	word flags; /* the k_pathfinding_sector_ flags above */
	short first_link_index; /* the start of its chain of links, or NONE */
	union
	{
		byte first_edge_bytes[sizeof(long)];
		long first_edge; /* an edge of its boundary */
	};
};

/* What a link is. The four moves among the types, from jump to perch jump, are also the types of the steps in an
   actor's route (s_actor_point_entry). Nothing in the source handles types 3 and 4. */
enum e_pathfinding_link_type
{
	_pathfinding_link_edge = 0, /* leads across an edge to another sector */
	_pathfinding_link_jump = 1,
	_pathfinding_link_vertical = 2, /* a climb in _animation_mode_vertical, where the animation carries the unit */
	_pathfinding_link_climb = 5, /* onto a ledge, with _animation_climb */
	_pathfinding_link_perch_jump = 6, /* onto a perch, a place where an actor takes _unit_pose_perch */
	_pathfinding_link_breakable_surface = 7 /* leads nowhere, but names the breakable surface under the sector */
};

/* The kinds of vertical move, in vertical_mode. They differ in how the route search treats the move. */
enum
{
	_vertical_with_endpoints = 0, /* The start and the end of the move are separate steps. */
	_vertical_near_entry = 1, /* The route must have entered the sector near the move. */
	_vertical_exit = 2, /* Steps off a climb. The route must have entered the sector near the move here too. */
	_vertical_distinct_entry = 3 /* Entry points far apart get search nodes of their own. */
};

/* A link leads from its sector to another one, or names the breakable surface that the sector lies on.
   The links of a sector form a chain. The jumps, climbs and vertical moves keep their vertices and flags in the
   bytes after next, which s_pathfinding_move_link_view in path_transitions.h names in full.
   An edge link can also be a portal: path_find_boundary_corner follows a boundary to its next corner, and a portal
   lets it go on along another edge. */
struct s_pathfinding_link
{
	short type; /* an e_pathfinding_link_type */
	short next; /* the sector's next link, or NONE at the end of the chain */
	long index; /* the edge of an edge link, the collision surface of a breakable surface link */
	union
	{
		/* The edge to which a portal leads. For a breakable surface the structure instance that it belongs to,
		   or NONE for the structure itself. */
		long linked_edge_or_instance_index;
		struct
		{
			word second_vertex;
			short vertical_mode; /* a _vertical_ value, for a vertical move */
		};
	};
	/* The edges from which a portal is entered, for a walk to the right corner and for one to the left. */
	long portal_edge_indices[k_pathfinding_edge_side_count];
};

CHECK_SIZE(s_pathfinding_link, 0x14);
CHECK_OFFSET(s_pathfinding_link, second_vertex, 8);
CHECK_OFFSET(s_pathfinding_link, portal_edge_indices, 0xc);
CHECK_OFFSET(s_pathfinding_link, vertical_mode, 0xa);

/* An edge between two sectors. sector_indices gives the sector on each side, k_pathfinding_invalid_index for a
   missing one. next_edges gives, for each side, the next edge of the boundary of that side's sector. */
struct s_pathfinding_edge
{
	word vertices[k_pathfinding_edge_vertex_count];
	union
	{
		word flags;
		byte flag_bytes[sizeof(word)];
	};
	short link_index; /* an edge link, or NONE. path_find_boundary_corner looks for an open sector across the link's edge. */
	word next_edges[k_pathfinding_edge_side_count];
	union
	{
		struct
		{
			word sector_index_of_first_side;
			word second_sector_index;
		};
		word sector_indices[k_pathfinding_edge_side_count];
	};
};

CHECK_SIZE(s_pathfinding_edge, 0x10);
CHECK_OFFSET(s_pathfinding_edge, flags, 0x4);
CHECK_OFFSET(s_pathfinding_edge, link_index, 0x6);

struct s_tree2d_node;
struct s_pathfinding_sector_owner;

/* The pathfinding tables of the loaded structure.
   An owner is an object or a structure instance with sectors of its own (pathfinding_object_owners.h).
   A structure instance is a piece of geometry placed in the level. */
struct s_pathfinding_data
{
	long sector_count;
	s_pathfinding_sector *sectors;
	long edge_count;
	s_pathfinding_edge *edges;
	/* The 2D trees that find the sector at a point of a structure surface. surface_roots has the root of the tree
	   of each surface, tree_nodes the nodes of all trees. */
	long surface_root_count;
	long *surface_roots;
	long tree_node_count;
	s_tree2d_node *tree_nodes;
	byte unknown20[0x2c - 0x20];
	point3f *vertices;
	long owner_count;
	s_pathfinding_sector_owner *owners;
	long link_count;
	s_pathfinding_link *links;
	long instance_count;
	short (*instance_owners)[2]; /* The first short is the instance's index in owners, or NONE without an owner. */
};

CHECK_OFFSET(s_pathfinding_data, surface_root_count, 0x10);
CHECK_OFFSET(s_pathfinding_data, tree_nodes, 0x1c);
CHECK_OFFSET(s_pathfinding_data, vertices, 0x2c);
CHECK_OFFSET(s_pathfinding_data, owners, 0x34);
CHECK_OFFSET(s_pathfinding_data, links, 0x3c);
CHECK_OFFSET(s_pathfinding_data, instance_count, 0x40);
CHECK_OFFSET(s_pathfinding_data, instance_owners, 0x44);

/* A walk over the edges of one sector. With include_links set, it visits the edges of the sector's edge links
   before the boundary ring. Otherwise it walks only the ring.
   edge_iterator_new in path_sector_traces.cpp starts one. An unused edge index is NONE as a word. */
struct s_edge_iterator
{
	word edge_index; /* the edge returned last */
	word first_edge_index; /* the edge at which the ring starts and ends */
	word next_edge_index; /* the next edge of the ring */
	byte unknown06[2];
	long sector_index;
	long vertex; /* the end of the edge that the walk comes to */
	long link_index; /* the link that gave the edge, or NONE for an edge of the ring */
	long next_link_index;
	/* The sector is on the edge's second side. The walk then goes from vertices[1] to vertices[0],
	   otherwise from vertices[0] to vertices[1]. */
	bool on_second_side;
	s_pathfinding_data const *pathfinding;
	short count; /* steps so far, also those that found no edge */
};

/* Moves on to the sector's next edge and returns it, or NULL at the end of the ring or after 2,000 steps. */
s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator);

/* Tells whether the breakable surface that a sector lies on is broken. Only the first one in the sector's chain
   counts. */
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_sector const *sector);

/* Writes the first up direction set in the sector's flags, leaving up alone if they name none.
   The order is positive Z, negative Z, positive Y, negative Y, positive X, negative X. */
void __fastcall pathfinding_get_sector_up(vector3f *up, long flags);

/* Gets the pathfinding data of the current structure, or NULL if it has none. */
s_pathfinding_data *__fastcall pathfinding_get_current_block(void);

/* Finds the sector at a collision hit, or NONE. The full BSP key selects an object's collision part.
   For that part or a structure instance, surface_index counts from its first sector. With both
   object_index and instance_index NONE, searches the structure surface's 2D tree using point. */
long __fastcall pathfinding_find_contact_sector(
	long instance_index, long surface_index, long object_index, long bsp_key, point3f const *point);

#endif
