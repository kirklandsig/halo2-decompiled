/* Dialogue selection and playback for both sides. This file also covers moving path nodes, doors that
   open and close portals, and the wind in each cluster. */

#ifndef VOCALIZATION_SELECTION_H
#define VOCALIZATION_SELECTION_H

#include "base_definitions.h"

struct s_vocalization_queue;
struct s_pair_table;
union point3f;
struct s_path_node_position;
union vector3f;
struct s_vocalization_table;
struct s_vocalization_selection;

enum { k_path_node_binding_count = 100 };

/* Each of the 100 entries in g_path_node_bindings identifies the object and node that path points follow. */
struct s_output_entry
{
	long object_index;
	short unknown04;
	short node_index;
	byte unknown08[2];
	byte vertical_axis;
	byte projection_side;
	byte unknown0c[4];
};

/* Maps path points to the objects and nodes they move with. */
extern s_output_entry *g_path_node_bindings;

/* A lone candidate wins unconditionally. Otherwise zero weights below 80 percent of the best, then
   draw by weight. Returns the chosen index, or NONE if no positive weight wins. */
short __fastcall vocalization_choose_weighted_candidate(s_vocalization_selection *entries, short count);

/* Takes the marked lines out of the queue and frees their records. A speaker that still names a freed
   record forgets it. */
void __fastcall vocalization_queue_release_marked(s_vocalization_queue *owner);

/* Insert by start tick and reschedule later lines. Reject a filtered or late line or a same-side reply
   separated from its parent. The first displaced reply is checked against its old predecessor.
   Release marked lines even if insertion fails. Return true if the new line was inserted. */
bool __fastcall vocalization_queue_insert(s_vocalization_queue *owner, long node_index);

/* Cache the best weight for the speaker across player units, using distance, facing and visibility.
   Returns zero without an actor or beyond eight units from all players, and one without player units. */
real __fastcall vocalization_get_player_weight(long object_index);

/* Ask the speaker to look at the subject for the queued duration plus one second, or 1.5 seconds
   with no record. context points to an s_vocalization_context. The line can pause either actor's
   movement and start a gesture or animation. A directed gesture can replace the look with a two-second
   turn toward the subject. A queued line holds the speaker's fire for half its duration. */
void __fastcall vocalization_on_playback_start(
	long record_index, long object_index, short type, long const *context);

/* request points to an s_vocalization_rule. target_type and source_type are zero-based actor behavior
   classes or NONE. ai_index names a squad or group to search for a speaker, or is NONE. previous_index
   identifies the record being answered or is NONE. Append at most one positive-weight candidate and
   advance *count. The caller supplies room for it. */
void __fastcall vocalization_evaluate_rule(
	s_vocalization_table *table, byte const *request, long target_index, long source_index, long previous_index,
	long ai_index, short team_relation, short target_type, short source_type, short event_detail,
	s_vocalization_selection *results, short *count);

/* Append matches for the event's rules up to maximum_count. The target is the requesting unit and the
   source is the other object. The team relation is 0 when neither has a team, 3 for nonenemies,
   4 for enemies and 5 for allies who have turned hostile. An invalid group clears *count. */
void __fastcall vocalization_collect_event_candidates(
	short group_index, s_vocalization_table *table, long target_index, long source_index,
	long previous_index, long ai_index, short event_detail, s_vocalization_selection *results, short maximum_count,
	short *count);

/* Remove the stopped line unless record_index is NONE. Before listener notification, send any pending
   event and discard replies in the same queue. */
void __fastcall vocalization_on_dialogue_stop(long speaker_index, long record_index);

/* Try lines on both sides after their scheduled tick. A busy speaker can defer a line. Invalid lines
   are removed with their replies, but a pending message can still reach listeners. */
void __fastcall vocalization_queues_update(void);

/* Fills in the bindings of the nodes of a placed machine or scenery object. The result is always false. */
bool __fastcall path_bind_object_nodes(s_pair_table *table, long object_index);

/* Returns the index in g_path_node_bindings of an object's node, or NONE if the node has none. Unless bsp_key is
   NONE, its low byte selects the node. */
short __fastcall path_get_object_node_index(long object_index, long bsp_key);

/* Returns the index in g_path_node_bindings of the object node that a sector moves with, or NONE for a
   sector that belongs to no object. */
short __fastcall path_get_sector_node_index(long sector_index);

/* Transform a path point into world space. All four node conversions copy the input for NONE and
   return true. A missing object or invalid node also copies the input but returns false. */
bool __fastcall path_node_point_to_world(short output_index, point3f const *point, point3f *out);

/* Write the world position to out and return out. A missing binding leaves the stored coordinates. */
point3f *__fastcall path_point_get_world_position(s_path_node_position const *point, point3f *out);

/* Converts a vector that is relative to an object node into the world, as path_node_point_to_world does
   for a point. */
bool __fastcall path_node_vector_to_world(short output_index, vector3f const *vector, vector3f *out);

/* Express a world point relative to an object node. */
bool __fastcall path_node_point_from_world(short output_index, point3f const *point, point3f *out);

/* Express a world vector relative to an object node. */
bool __fastcall path_node_vector_from_world(short output_index, vector3f const *vector, vector3f *out);

/* Return the distance in world units from a path point to a world position. */
real __fastcall path_point_world_distance(s_path_node_position const *first, point3f const *second);

/* Clears the node bindings and rebuilds them from the placed objects in the new BSP. */
void __fastcall path_rebuild_node_bindings(void);

/* Set every bit in the open portal mask, assign the new BSP's portals to their machines and clear
   the bits for portals that start closed. */
void machine_portals_initialize_for_bsp(void);

/* Clears the portal references on every machine without changing which portals are open. */
void __fastcall machine_portals_clear_references(void);

/* Mix the source direction with noise at position. Bit 0 of flags keeps the direction at full strength
   under the noise. Bit 1 applies the tag's damping. An inactive source gives zero. */
void __fastcall level_wind_sample_cell(short cell_index, real const *position, byte flags, vector3f *out);

/* location points to an s_location. Use its cluster's weather index and the flags of level_wind_sample_cell.
   A cluster of NONE or an invalid or inactive source gives zero wind. Always returns false. */
bool __fastcall level_wind_sample_location(
	byte const *location, real const *position, byte flags, vector3f *out);

/* Advance the noise and vary each source's strength, yaw and pitch by a small random step within
   the limits of its tag. */
void __fastcall level_wind_update(void);

/* Each of three noise bands has eight rows of eight samples. Sample 0 is a random direction. Samples 1 to
   7 follow a cubic curve through the first samples of the previous, current and next two rows, wrapping
   within the band. */
void __fastcall level_wind_initialize_noise(void);

/* Evaluate the cubic through p0 to p3 at parameter. The samples begin at start with nonzero spacing step. */
void __fastcall point3d_interpolate_cubic(
	point3f *out, point3f const *p0, point3f const *p1, point3f const *p2, point3f const *p3, real start,
	real step, real parameter);

#endif
