/* The parts of a path that are not walked: whether a jump, climb or vault is within an actor's limits,
   which marker (a named place on an object) to vault, leap or climb by, and where such a move starts and ends.
   path_align_animation_starts places two animations so the unit starts both at the same position
   and faces the same way. */

#ifndef PATH_TRANSITIONS_H
#define PATH_TRANSITIONS_H

#include "base_definitions.h"
#include "pathfinding_surfaces.h"

enum { k_maximum_transition_markers = 32 };

// Describes a move from one sector of the walkable ground to another, in the bytes of an s_pathfinding_surface.
// The four words after next depend on the move. For an ordinary edge the first two form
// the single index in s_pathfinding_surface. For climbs and vertical moves, word 0 holds
// the destination sector. The position and direction are indices into the vertex table.
// Climbs keep them in words 2 and 3, vertical moves in words 1 and 2.
// For jumps, bit 0 of transition_flags skips the jump feasibility test.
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
				word vertical_mode;
				word climb_direction_vertex;
			};
		};
	};
	byte transition_flags;
	signed char jump_type_mask;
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

/* Returns true if a jump of this type can carry the actor from start to end and between both alternate
   points when supplied. Tests the high arc at the type's launch speed and any nonzero drop limit.
   A drop equal to the limit fails. */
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

/* Collects the object's vault markers of the kinds the flags allow (bits 0 and 1) and returns how many.
   All three collectors need room for one marker even at zero capacity. A failed lookup writes
   a fallback marker there and does not count it. */
short __fastcall path_collect_vault_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Collects the object's leap markers of the kinds the flags allow (bits 5 to 7) and returns how many. */
short __fastcall path_collect_leap_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Collects the object's climb markers of the kinds the flags allow (bits 11 and 12) and returns how many. */
short __fastcall path_collect_climb_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Returns true if it finds and copies the upright leap marker whose origin is nearest to the actor
   among the markers collected.
   All three choices consider only the first 32 markers collected for the allowed kinds.
   They test whether the markers are upright after collection and return false if none qualifies.
   On success they copy the chosen marker and, if point is supplied, project the actor onto its span.
   The span runs from the marker origin along its up axis for the length of its scale.
   The projection keeps margin from each end only if the span is longer than twice margin. */
bool __fastcall path_choose_leap_marker(
	long actor_index, long object_index, real margin, s_object_marker *leap_marker_out, point3f *point);

/* Returns true if it finds and copies the object's upright climb marker whose span is nearest to the actor. */
bool __fastcall path_choose_climb_marker(
	long actor_index, long object_index, real margin, s_object_marker *out, point3f *point);

/* Returns true if it finds and copies the upright vault marker with the lowest weighted distance
   from the actor to its projection. The projection keeps the margin from both ends when the span
   permits it. Distance counts once along the marker's left axis and three times as much
   perpendicular to it. */
bool __fastcall path_choose_vault_marker(
	long actor_index, long object_index, real margin, s_object_marker *out, point3f *point);

/* Returns true if it writes the unit's world transform at the start of the animation for the given
   position and facing. Tries idle if the mode lacks the requested animation. Returns false if the
   unit has neither. */
bool __fastcall path_build_animation_start_transform(
	long unit_index, long mode, long set, point3f const *position, vector3f const *forward,
	transform4x3f *out);

/* Returns true if it places the second animation so the unit starts both at the same world position
   and faces the same way.
   Idle stands in for either animation if its mode lacks it. Returns false if one lookup finds neither.
   All four outputs are optional. out_position and out_forward give the second animation's placement.
   location receives the ground hit as an s_path_node_position and ground_sector_out its sector.
   A missed probe still counts as success. It gives the placement in location and NONE in ground_sector_out. */
bool __fastcall path_align_animation_starts(
	long actor_index, long mode, long set, long target_mode, long target_set, point3f const *position,
	vector3f const *forward, point3f *out_position, s_path_node_position *location, vector3f *out_forward,
	long *ground_sector_out);

/* Returns true if it writes both endpoints and their sectors for a jump, climb or vertical move.
   entry gets the start point despite its const type. The caller passes the entry point of its own
   search node. start_sector_out gets the starting sector and out the destination point.
   end_sector_out gets the surface's destination sector for jumps and climbs, but parent_sector_index
   for vertical moves. Climbs and vertical moves require parent_point. A jump without it or an
   unsupported surface returns false. */
bool __fastcall path_build_transition_endpoints(
	long actor_index, s_path_node_position const *entry, s_path_search_state *state,
	s_pathfinding_data *pathfinding, long surface_index, s_path_node_position const *parent_point,
	long parent_sector_index, long *start_sector_out, s_path_node_position *out, long *end_sector_out);

#endif
