/* The walkable sectors of the current structure BSP, their edges and the surfaces that join them.
   Also how flying characters steer, bank and recover after a fall. */

#ifndef PATHFINDING_SURFACES_H
#define PATHFINDING_SURFACES_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

enum
{
	k_pathfinding_edge_vertex_count = 2,
	k_pathfinding_edge_side_count = 2
};

struct s_contact_surface_owner;

/* The first short of each mapping pair gives the owner of a structure instance, or NONE. */
struct s_contact_surface_table
{
	long count;
	byte unknown04[0x30 - 4];
	long owner_count;
	s_contact_surface_owner *owners;
	byte unknown38[8];
	long mapping_count;
	short (*mapping)[2];
};

CHECK_OFFSET(s_contact_surface_table, mapping_count, 0x40);
CHECK_OFFSET(s_contact_surface_table, mapping, 0x44);

struct s_motion_adjustment_result;
struct s_biped_movement_input;
struct s_flight_control_input;
struct s_flight_direction_result;
struct s_character_flight_recovery;

/* Each 8-byte node represents a sector. Bit 0 marks walkable sectors and bit 1 calls for a broken
   surface check. Bits 4 to 9 select the up direction (+z, -z, +y, -y, +x, -x). A path cannot go directly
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

/* A sector's surface records form a chain. Type 0 leads across an edge to another sector.
   Types 1, 2, 5 and 6 describe a jump, vertical move, climb or jump onto a perch respectively.
   Type 7 names the breakable surface under the sector. linked_edge_or_instance_index is the edge that a
   type 0 portal leads to and the structure instance for type 7 (NONE for the structure itself). For the move types,
   see s_path_surface_link_view in path_transitions.h for the vertex indices and flags in these same bytes. */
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
	byte portal_edge_indices[0x14 - 0xc];
};

CHECK_SIZE(s_pathfinding_surface, 0x14);
CHECK_OFFSET(s_pathfinding_surface, second_vertex, 8);
CHECK_OFFSET(s_pathfinding_surface, vertical_mode, 0xa);

/* A sector edge (16 bytes). nodes gives the sector on each side, 0xffff for a missing sector.
   next_edges gives the next boundary edge for each side.
   flags_and_surface_index holds the flags followed by a short surface record index or NONE. */
struct s_pathfinding_edge
{
	word vertices[k_pathfinding_edge_vertex_count];
	union
	{
		byte flags_and_surface_index[sizeof(word) + sizeof(short)];
		word flags;
	};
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

/* The loaded structure supplies these tables. Each node names its first boundary edge and
   the head of a separate chain of surface records. */
struct s_pathfinding_data
{
	long node_count;
	s_pathfinding_node *nodes;
	byte edge_count[sizeof(long)];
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

/* Returns null at the end of the ring or after 2,000 steps. */
s_pathfinding_edge *pathfinding_edge_iterator_next(s_edge_iterator *iterator);

/* Only the first breakable surface in the sector chain counts. */
bool pathfinding_sector_has_broken_surface(s_pathfinding_data const *pathfinding, s_pathfinding_node const *node);

/* Writes the first up direction set in the sector flags, leaving vector alone if there is none. */
void __fastcall pathfinding_get_sector_up(vector3f *vector, long flags);

/* Gets the address of the pathfinding data of the current structure, or 0 if it has none. */
long __fastcall pathfinding_get_current_block(void);

/* Finds the sector at a collision hit, or NONE. The full BSP key selects an object's collision part.
   For that part or a structure instance, surface_index counts from its first sector. With both
   object_index and structure_index NONE, searches the structure surface's 2D tree using point. */
long __fastcall pathfinding_find_contact_sector(
	long structure_index, long surface_index, long object_index, long bsp_key, point3f const *point);

/* Scales the requested flight velocity and converts it to world space. The velocity changes by at most the
   acceleration times the tick duration. Each call also counts down one tick of flight recovery. */
void __stdcall character_physics_compute_flight_velocity(
	long *ticks, s_motion_adjustment_result *out, s_biped_movement_input const *state);

/* Chooses the direction of the flight animation from the stronger horizontal control. The result is 1 for idle,
   2 for right, 3 for left, 4 for forward and 5 for back. */
void __fastcall character_physics_select_flight_direction(
	s_flight_control_input const *input, s_flight_direction_result *result);

/* Gives a flying character 1.5 seconds to right itself after a fall, starting without angular velocity. */
void __fastcall character_physics_start_flight_recovery(s_character_flight_recovery *timer);

/* Turns the object's forward axis toward facing, correcting for vertical input. settings_pointer
   points to s_biped_movement_flying. Near rest with negligible input, a forward dot product above
   threshold keeps the current heading. Updates the bank angle in turn (radians, positive to the
   right) and always returns true. */
bool __fastcall character_physics_steer_flight(
	long object_index, void const *settings_pointer, vector3f *facing, vector3f const *control,
	real threshold, real *turn);

/* state points to an s_biped_movement_input. Normally its bank angle determines up from forward.
   During recovery, ticks points to an s_character_flight_recovery. The flyer turns upright from
   the axes in state and a zero rotation ends recovery. */
void __fastcall character_physics_orient_flyer(vector3f *forward, vector3f *up, byte const *state, long *ticks);

#endif
