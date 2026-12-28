/* These functions handle the parts of a path an actor does not walk. They check jump, climb
   and vault limits, choose markers for vaults, leaps and climbs, and find the endpoints of
   jumps, climbs and vertical moves. A marker is a named place on an object.
   path_build_animation_start_transform finds where the unit, the actor's body, stands when an animation starts.
   path_align_animation_starts gives two animations the same starting position and facing.
   mode and set name an animation: a state of the unit, such as crouched or flying, and an action in it. */

#ifndef PATH_TRANSITIONS_H
#define PATH_TRANSITIONS_H

#include "base_definitions.h"
#include "pathfinding_surfaces.h"

enum { k_maximum_transition_markers = 32 };

// Describes a move from one sector to another, in the bytes of an s_pathfinding_surface.
// A sector is a ground or wall polygon in the path search.
// The four words after next depend on the move. For an ordinary edge the first two form
// the single index in s_pathfinding_surface. For climbs and vertical moves, word 0 holds
// the destination sector. The position and direction are indices into the vertex table.
// Climbs keep them in words 2 and 3, vertical moves in words 1 and 2.
// A binding names the node of a moving object that a jump segment belongs to.
// For jumps, bit 0 of transition_flags skips the trajectory test between different bindings.
// The bit leaves the check of jump_type_mask alone. It also stops the actor before an ordinary jump,
// but not before a jump onto a perch.
// For climbs, bits 0 through 2 select the climb types the surface allows.
struct s_path_surface_link_view
{
	short type;
	short next;
	union
	{
		long edge_index;
		word vertices[4]; /* Takeoff pair then landing pair for jumps. */
		struct
		{
			word takeoff_start_vertex_index;
			word takeoff_end_vertex_index;
			word landing_start_vertex_index;
			word landing_end_vertex_index;
		};
		struct
		{
			word destination_sector;
			word first_vertex;
			word second_vertex;
			union
			{
				word vertical_mode; /* path.cpp lists the modes. Only mode 0 gets its endpoints here. */
				word climb_direction_vertex;
			};
		};
	};
	byte transition_flags;
	signed char jump_type_mask; /* One bit per jump type the surface allows. */
	word jump_destination_sector;
	short source_binding_index; /* The bindings locate the two jump segments on moving objects. NONE means world space. */
	short destination_binding_index;
};

CHECK_OFFSET(s_path_surface_link_view, edge_index, offsetof(s_pathfinding_surface, index));
CHECK_SIZE(s_path_surface_link_view, sizeof(s_pathfinding_surface));
CHECK_OFFSET(s_path_surface_link_view, vertical_mode, offsetof(s_pathfinding_surface, vertical_mode));

union point3f;
struct s_path_settings;
struct s_object_marker;
union vector3f;
struct transform4x3f;
struct s_path_node_position;
struct s_path_search_state;
struct s_pathfinding_data;

/* Returns true if the actor can jump from start to end and between the alternate points if both are supplied.
   It tests the high arc at the jump type's launch speed. A drop must be below the type's limit unless that is zero.
   Zero speed can pass with nonpositive gravity or with horizontal distance and rise both at most 0.0001 units. */
bool __fastcall path_is_jump_feasible(
	short jump_type, point3f const *start, point3f const *alternate_start, point3f const *end,
	point3f const *alternate_end);

/* Returns the launch speed in world units per second for jump types 0 to 5.
   An invalid type or missing AI globals gives zero. */
real __fastcall path_get_jump_speed(short jump_type);

/* Returns true if the change in height from start to end is within the range of an allowed climb type.
   Only types 1 and 2 (bits 11 and 12 of the marker flags) are tested. The mask excludes type 0 (bit 10). */
bool __fastcall path_can_climb_height(
	point3f const *start, point3f const *end, s_path_settings const *settings);

/* Returns true if the end height minus the start height is within the range of an allowed vault type.
   Bits 0 and 1 of the marker flags select the types to test. */
bool __fastcall path_can_vault_height(
	point3f const *start, point3f const *end, s_path_settings const *settings);

/* Returns true if the marker's forward axis is within about 18 degrees of straight up. */
bool __fastcall path_marker_is_upright(s_object_marker const *marker);

/* Collects visible vault markers allowed by bits 0 and 1 and returns their count.
   All three collectors can use a parent's or holder's markers. Provide room for one marker
   even at zero capacity. A failed lookup writes an uncounted fallback in the next free slot. */
short __fastcall path_collect_vault_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Collects visible leap markers allowed by bits 5 to 7 and returns their count.
   The buffer rules for path_collect_vault_markers apply. */
short __fastcall path_collect_leap_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Collects visible climb markers allowed by bits 11 and 12 and returns their count.
   The buffer rules for path_collect_vault_markers apply. */
short __fastcall path_collect_climb_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Returns true if it finds and copies the upright leap marker whose origin is nearest the actor.
   All three choices test the first 32 markers collected and return false if none qualifies.
   Optional point gets the actor's projection onto the span along the marker's up axis.
   Scale gives the span's length. A nonpositive scale gives the origin. The projection
   keeps margin from both ends only if the span is longer than twice margin. */
bool __fastcall path_choose_leap_marker(
	long actor_index, long object_index, real margin, s_object_marker *leap_marker_out, point3f *point);

/* Returns true if it finds and copies the upright climb marker whose span is nearest the actor.
   A span of squared length at most 0.0001 counts as its origin. Only the output point uses margin. */
bool __fastcall path_choose_climb_marker(
	long actor_index, long object_index, real margin, s_object_marker *out, point3f *point);

/* Returns true if it copies the upright vault marker nearest the actor by weighted distance.
   The distance runs to the projection that path_choose_leap_marker describes. The weight ranges
   from 1 along the marker's left axis to 3 perpendicular to it. Distances below 0.0001 count as zero. */
bool __fastcall path_choose_vault_marker(
	long actor_index, long object_index, real margin, s_object_marker *out, point3f *point);

/* Returns true if it writes the unit's world transform at the start of the animation.
   position and the horizontal unit vector forward place the animation's origin in the world.
   The lookup tries "any" entries before idle.
   Returns false if neither the requested animation nor idle is available. */
bool __fastcall path_build_animation_start_transform(
	long unit_index, long mode, long set, point3f const *position, vector3f const *forward,
	transform4x3f *out);

/* Returns true if it aligns both animations' starting position and facing in world space.
   position and the horizontal unit vector forward place the first animation. target_mode and
   target_set name the second. Either animation can fall back to idle.
   All outputs are optional. out_position and out_forward place the second animation.
   location gets the ground hit or the placement on a miss. ground_sector_out gets the sector
   or NONE. A missed probe still counts as success. */
bool __fastcall path_align_animation_starts(
	long actor_index, long mode, long set, long target_mode, long target_set, point3f const *position,
	vector3f const *forward, point3f *out_position, s_path_node_position *location, vector3f *out_forward,
	long *ground_sector_out);

/* Returns true if it writes both endpoints and sectors for a jump, climb or vertical move.
   parent_point is where the route enters parent_sector_index, the sector before the move.
   Despite its const type, entry receives the start. out receives the end.
   state supplies the actor's radius for jumps and the pathfinding data for vertical moves.
   A missed ground probe keeps its input position and gives NONE in start_sector_out.
   end_sector_out gets the surface's destination sector for jumps and climbs or parent_sector_index
   for vertical moves. Unsupported surfaces and jumps without parent_point return false.
   Climbs and vertical moves need parent_point and do not check it. */
bool __fastcall path_build_transition_endpoints(
	long actor_index, s_path_node_position const *entry, s_path_search_state *state,
	s_pathfinding_data *pathfinding, long surface_index, s_path_node_position const *parent_point,
	long parent_sector_index, long *start_sector_out, s_path_node_position *out, long *end_sector_out);

#endif
