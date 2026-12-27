/* Declares the functions that select and play dialogue for both sides.
   The last declaration is a separate helper for interpolating four positions. */

#ifndef VOCALIZATION_SELECTION_H
#define VOCALIZATION_SELECTION_H

#include "base_definitions.h"

struct s_vocalization_queue;
union point3f;
struct s_vocalization_table;
struct s_vocalization_selection;

/* Returns the chosen candidate's index or NONE if no candidate wins.
   A lone candidate wins unconditionally. Otherwise the draw sets weights below 80 percent
   of the best to zero and chooses among the remaining positive weights by weight. */
short __fastcall vocalization_choose_weighted_candidate(s_vocalization_selection *entries, short count);

/* Takes the marked lines out of the queue and frees their records. A speaker that still names a freed
   record forgets it. */
void __fastcall vocalization_queue_release_marked(s_vocalization_queue *owner);

/* Returns true if it inserts the new line in order of start tick. It reschedules later lines.
   It rejects a filtered or late line or a same-side reply separated from its parent.
   The first displaced reply is checked against its old predecessor.
   It releases marked lines even if insertion fails. */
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

/* Tests one dialogue rule and appends at most one candidate with positive weight.
   It advances *count when it adds a candidate. The caller supplies room for it.
   request points to an s_vocalization_rule. target_type and source_type are zero-based actor
   behavior classes or NONE. ai_index names a squad or group to search for a speaker, or is NONE.
   previous_index identifies the record being answered or is NONE. */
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

/* Evaluate the cubic through p0 to p3 at parameter. The samples begin at start with nonzero spacing step. */
void __fastcall point3d_interpolate_cubic(
	point3f *out, point3f const *p0, point3f const *p1, point3f const *p2, point3f const *p3, real start,
	real step, real parameter);

#endif
