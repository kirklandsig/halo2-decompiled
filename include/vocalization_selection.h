/* Chooses who speaks which line of dialogue for an event, and runs the two queues in which the lines wait
   for their turn. */

#ifndef VOCALIZATION_SELECTION_H
#define VOCALIZATION_SELECTION_H

#include "base_definitions.h"

struct s_vocalization_weighted_entry;
struct s_vocalization_queue;
struct s_pair_table;
union point3f;
struct s_path_node_position;
union vector3f;
struct s_vocalization_table;
struct s_vocalization_selection;
struct s_output_entry;

/* Prepares the portals of a new BSP: opens all 512, gives the machines the portals they control, and
   closes those that start closed. */
void machine_portals_initialize_for_bsp(void);

/* Picks a candidate at random by weight and returns its index, or -1 without candidates. */
short __fastcall vocalization_choose_weighted_candidate(s_vocalization_weighted_entry *entries, short count);

/* Takes the marked lines out of the queue and frees their records. A speaker that still names a freed
   record forgets it. */
void __fastcall vocalization_queue_release_marked(s_vocalization_queue *owner);

/* Inserts a line by start time and delays later lines as needed. */
bool __fastcall vocalization_queue_insert(s_vocalization_queue *owner, long node_index);

/* Fills in the bindings of the nodes of a placed machine or scenery object. The result is always false. */
bool __fastcall path_bind_object_nodes(s_pair_table *table, long object_index);

/* Returns the index in g_path_node_bindings of an object's node, or -1 if the node has none. Unless a is
   NONE, its low byte selects the node. */
short __fastcall path_get_object_node_index(long object_index, long a);

/* Returns the index in g_path_node_bindings of the object node that a sector moves with, or -1 for a
   sector that belongs to no object. */
short __fastcall path_get_sector_node_index(long index);

/* Converts a point that is relative to an object node into the world. Without a node (index -1) the point
   is in the world already. If the object or node is missing, the point is copied and the result is
   false. */
bool __fastcall path_node_point_to_world(short output_index, point3f const *point, point3f *out);

/* Returns the world position of a path point, falling back to its stored coordinates. */
point3f *__fastcall path_point_get_world_position(s_path_node_position const *point, point3f *out);

/* Clears the portal references on every machine without changing which portals are open. */
void __fastcall machine_portals_clear_references(void);

/* Gets the wind of a source at a position: its direction mixed with noise. Bit 0 of flags keeps the
   direction at full strength under the noise, bit 1 applies the tag's damping. A source that is not
   active gives zero. */
void __fastcall level_wind_sample_cell(short index, real const *position, byte flags, vector3f *out);

/* Gets the wind at a position from the source that belongs to the cluster of its location. The result is
   always false. */
bool __fastcall level_wind_sample_location(
	byte const *location, real const *position, byte flags, vector3f *out);

/* Advances the wind by one update: moves the noise on and lets the strength, yaw and pitch of each source
   wander by a small random step within the limits of its tag. */
void __fastcall level_wind_update(void);

/* Each of three noise bands has eight rows of eight samples. Sample 0 is a random direction. Samples 1 to
   7 follow a cubic curve through the first samples of the previous, current and next two rows, wrapping
   within the band. */
void __fastcall level_wind_initialize_noise(void);

/* Evaluates the cubic curve through four points. a is the parameter at the first point, b the step of the
   parameter from point to point, and c the parameter to evaluate at. */
void __fastcall point3d_interpolate_cubic(
	point3f *out, point3f const *p0, point3f const *p1, point3f const *p2, point3f const *p3, real a,
	real b, real c);

/* Converts a vector that is relative to an object node into the world, as path_node_point_to_world does
   for a point. */
bool __fastcall path_node_vector_to_world(short output_index, vector3f const *vector, vector3f *out);

/* The reverse of path_node_point_to_world: makes a point in the world relative to an object node. */
bool __fastcall path_node_point_from_world(short output_index, point3f const *point, point3f *out);

/* The reverse of path_node_vector_to_world: makes a vector in the world relative to an object node. */
bool __fastcall path_node_vector_from_world(short output_index, vector3f const *vector, vector3f *out);

/* Returns the distance from a path point to a world position. */
real __fastcall path_point_world_distance(s_path_node_position const *a, point3f const *b);

/* Clears the node bindings and rebuilds them from the placed objects in the new BSP. */
void __fastcall path_rebuild_node_bindings(void);

/* Caches the best weight across player units on the actor. */
real __fastcall vocalization_get_player_weight(long object_index);

/* Requests a look at target[1] for the queued duration plus 1 second, or 1.5 seconds without a record. */
void __fastcall vocalization_on_playback_start(
	long record_index, long object_index, short type, long const *target);

void __fastcall vocalization_evaluate_rule(
	s_vocalization_table *table, byte const *request, long target_index, long source, long previous_index,
	long ai_index, short team_relation, short target_type, short source_type, short event_detail,
	s_vocalization_selection *results, short *count);

/* Collects the lines of all rules of an event type (group_index) that fit the target and the source. The
   rules are told how the two teams stand: 0 neither has one, 3 not hostile, 4 hostile, 5 allies who
   have fallen out. */
void __fastcall vocalization_collect_event_candidates(
	short group_index, s_vocalization_table *table, long target_index, long source_index,
	long previous_index, long ai_index, short category, s_vocalization_selection *results, short maximum_count,
	short *count);

/* Removes a line from the queue because its unit stops saying it. If the listeners have not been told yet,
   its message is sent to them now and the lines that reply to it are removed as well. */
void __fastcall vocalization_on_dialogue_stop(long speaker_index, long record_index);

/* Starts lines on both sides once their scheduled tick has passed. */
void __fastcall vocalization_queues_update(void);

extern s_output_entry *g_path_node_bindings;

#endif
