/* The pathfinding data of the structure bsp (g_loaded_level_section): the sectors that can be walked on, the
   edges between them and the surface records with the other ways across. src/pathfinding_surfaces.cpp has the
   lookups. */

#ifndef PATHFINDING_SURFACES_H
#define PATHFINDING_SURFACES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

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
	union
	{
		long object_index;
		struct
		{
			word second_vertex;
			short vertical_mode;
		};
	};
	byte portal_edge_indices[0x14 - 0xc];
};

CHECK_SIZE(s_pathfinding_surface, 0x14);
CHECK_OFFSET(s_pathfinding_surface, second_vertex, 8);
CHECK_OFFSET(s_pathfinding_surface, vertical_mode, 0xa);

/* An edge between sectors (16 bytes). nodes are the sectors on its two sides, and surface is the second of
   them. The flags take the first two bytes of flags_and_surface_index, the index of a surface record or NONE
   the last two. */
struct s_pathfinding_edge
{
	word vertices[2];
	union
	{
		byte flags_and_surface_index[4];
		word flags;
	};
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

CHECK_SIZE(s_pathfinding_edge, 0x10);
CHECK_OFFSET(s_pathfinding_edge, flags, 0x4);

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

struct s_motion_adjustment_result;
struct s_motion_adjustment;
struct s_flight_control_input;
struct s_flight_direction_result;
struct s_character_flight_recovery;

/* Scales the requested flight velocity and converts it to world space. The velocity changes by at most the
   acceleration times the tick duration. Each call also counts down one tick of flight recovery. */
void __stdcall character_physics_compute_flight_velocity(
	long *ticks, s_motion_adjustment_result *out, s_motion_adjustment const *state);

/* the up direction of a sector, from its flags: 0x10 is up and 0x20 down, 0x40 and 0x80 are the two
   directions along y, 0x100 and 0x200 those along x. The first bit that is set counts; without one the
   vector is left as it is. */
void __fastcall pathfinding_get_sector_up(vector3f *vector, long flags);

/* Gets the address of the pathfinding data of the current structure, or 0 if it has none. */
long __fastcall pathfinding_get_current_block(void);

/* Chooses the direction of the flight animation from the stronger of the two horizontal controls: 1 idle,
   2 right, 3 left, 4 forward, 5 back. */
void __fastcall character_physics_select_flight_direction(s_flight_control_input const *input, s_flight_direction_result *result);

/* Gives a flying character 1.5 seconds to right itself after a fall, starting without angular velocity. */
void __fastcall character_physics_start_flight_recovery(s_character_flight_recovery *timer);

/* Finds the sector at a collision hit, or NONE. For an object part (node_index) or structure instance
   (structure_index), the surface index is an offset from its first sector. */
long __fastcall pathfinding_find_contact_sector(
	long structure_index, long surface_index, long object_index, long node_index, point3f const *point);

/* Turns a flying biped or creature toward the requested facing, adjusted for vertical input. */
bool __fastcall character_physics_steer_flight(
	long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
	real threshold, real *turn);

/* During recovery, ticks points to an s_character_flight_recovery. */
void __fastcall character_physics_orient_flyer(vector3f *forward, vector3f *up, byte const *state, long *ticks);

#endif
