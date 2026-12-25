/* The parts of a path that are not walked: whether a jump, climb or vault is within an actor's limits,
   which marker of an object to vault, leap or climb by, and where such a move starts and ends. */

#ifndef PATH_TRANSITIONS_H
#define PATH_TRANSITIONS_H

#include "base_definitions.h"

union point3f;
struct s_path_settings;
struct s_object_marker;
union vector3f;
struct transform4x3f;
struct s_path_node_position;
struct s_path_search_state;
struct s_pathfinding_data;

bool __fastcall path_is_jump_feasible(
	short type, point3f const *start, point3f const *alternate_start, point3f const *end,
	point3f const *alternate_end);

/* The launch speed of a jump type (0 to 5), or 0 for any other type. */
real __fastcall path_get_jump_speed(short type);

/* Whether the height from start to end is within the range of a climb type that the settings allow. Only
   types 1 and 2 (bits 11 and 12 of the marker flags) are tested; type 0 (bit 10) is masked out. */
bool __fastcall path_can_climb_height(
	point3f const *start, point3f const *end, s_path_settings const *settings);

/* Whether the height from start to end is within the range of a vault type that the settings allow (bits 0
   and 1 of the marker flags). */
bool __fastcall path_can_vault_height(
	point3f const *start, point3f const *end, s_path_settings const *settings);

/* Whether the marker's forward axis is within about 18 degrees of straight up. */
bool __fastcall path_marker_is_upright(s_object_marker const *marker);

/* Collects the object's vault markers of the kinds the flags allow (bits 0 and 1) and returns how many. */
short __fastcall path_collect_vault_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Collects the object's leap markers of the kinds the flags allow (bits 5 to 7) and returns how many. */
short __fastcall path_collect_leap_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Collects the object's climb markers of the kinds the flags allow (bits 11 and 12) and returns how many. */
short __fastcall path_collect_climb_markers(
	long object_index, s_object_marker *markers, short capacity, word flags);

/* Picks the upright leap marker of an object whose start is nearest to the actor and copies it to path,
   which is an s_object_marker. point, if given, gets the point of its span nearest to the actor;
   distance is the margin to keep from the span's ends. */
bool __fastcall path_choose_leap_marker(
	long actor_index, long object_index, real distance, void *path, point3f *point);

/* Picks the upright climb marker of an object whose span is nearest to the actor. The parameters mean the
   same as those of path_choose_leap_marker, and out gets the marker. */
bool __fastcall path_choose_climb_marker(
	long actor_index, long object_index, real distance, s_object_marker *out, point3f *point);

/* Picks the upright vault marker with the lowest weighted distance from the actor to its projection. */
bool __fastcall path_choose_vault_marker(
	long actor_index, long object_index, real distance, s_object_marker *out, point3f *point);

/* The world transform a unit has at the start of an animation that is placed at a position and facing.
   False when the unit has no such animation. */
bool __fastcall path_build_animation_start_transform(
	long object_index, long mode, long set, point3f const *position, vector3f const *forward,
	transform4x3f *out);

/* Places the second animation so the unit starts both animations at the same position and facing. */
bool __fastcall path_align_animation_starts(
	long actor_index, long mode, long set, long target_mode, long target_set, point3f const *position,
	vector3f const *forward, point3f *out_position, long *location, vector3f *out_forward,
	long *node_index);

/* Writes the start point and sector to entry and parent_node_index_out, and the end to out and
   out_node_index. Returns false for unsupported surface types or a jump without a parent point. */
bool __fastcall path_build_transition_endpoints(
	long actor_index, s_path_node_position const *entry, s_path_search_state *state,
	s_pathfinding_data *pathfinding, long surface_index, s_path_node_position const *parent_point,
	long parent_node_index, long *parent_node_index_out, s_path_node_position *out, long *out_node_index);

#endif
