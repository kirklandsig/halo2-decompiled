/* Chooses who speaks which line of dialogue for an event and runs the two queues of waiting lines.
   One queue serves the player's side. The other serves all remaining teams and units without a team.
   Each event rule (s_vocalization_rule in vocalization_records.h) names a line, its tests and who may speak it.
   Each rule that passes gives one candidate, a speaker with a line.
   The last declaration is separate from dialogue. point3d_interpolate_cubic in level_wind.cpp
   interpolates four positions for the camera code in unit_cameras.cpp. */

#ifndef VOCALIZATION_SELECTION_H
#define VOCALIZATION_SELECTION_H

#include "base_definitions.h"

struct s_vocalization_queue;
union point3f;
struct s_vocalization_context;
struct s_vocalization_rule;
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
   The reply check starts with the line before the insertion point as the predecessor.
   Each displaced line that stays in the queue becomes the predecessor for the next check.
   It releases marked lines even if insertion fails. */
bool __fastcall vocalization_queue_insert(s_vocalization_queue *owner, long node_index);

/* Returns how well placed the speaker is to be heard by a player, from 0.7 to 1 by distance, facing and visibility.
   The best result across the player units is cached on the speaker's actor.
   Returns zero without an actor or beyond eight units from all players, and one without player units. */
real __fastcall vocalization_get_player_weight(long object_index);

/* Makes the unit object_index look at the subject of its line, pause and gesture as the line starts. The look
   lasts for the queued duration plus one second, or 1.5 seconds with no record. The line can pause either actor's
   movement and start a gesture or animation. A directed gesture can replace the look with a two-second
   turn toward the subject. A queued line holds the speaker's fire for half its duration.
   record_index is NONE for a line that was not queued. A line_type of NONE gives only the look. */
void __fastcall vocalization_on_playback_start(
	long record_index, long object_index, short line_type, s_vocalization_context const *context);

/* An event with no team information has this relation. Zero in a rule accepts any relation. */
enum { _vocalization_no_teams = 0 };

/* Tests one dialogue rule and appends at most one candidate with positive weight.
   It advances *count when it adds a candidate. The caller supplies room for it.
   target_type and source_type are the actors' zero-based behavior classes or NONE. ai_index names a squad or
   group to search for a speaker, or is NONE. previous_index identifies the record being answered or is NONE. */
void __fastcall vocalization_evaluate_rule(
	s_vocalization_table *table, s_vocalization_rule const *rule, long target_index, long source_index, long previous_index,
	long ai_index, short team_relation, short target_type, short source_type, short event_detail,
	s_vocalization_selection *results, short *count);

/* Appends the candidates that an event's rules give, up to maximum_count. group_index is the event's number.
   For a unit's request, the target is the requesting unit and the source is the other object.
   A squad request can leave both indices at NONE. For an event reply, the target is the listener
   and the source is the original speaker.
   The team relation is 0 when neither has a team, 3 for nonenemies, 4 for enemies and 5 for allies
   who have turned hostile. An invalid group clears *count. */
void __fastcall vocalization_collect_event_candidates(
	short group_index, s_vocalization_table *table, long target_index, long source_index,
	long previous_index, long ai_index, short event_detail, s_vocalization_selection *results, short maximum_count,
	short *count);

/* Removes a line from its queue because its unit stops saying it. A record_index of NONE does nothing.
   If the listeners have been told of the line, its replies stay in the queue. Otherwise any pending message is
   sent to them now, and later replies in the same queue go too. */
void __fastcall vocalization_on_dialogue_stop(long speaker_index, long record_index);

/* Starts the queued lines on both sides after their scheduled tick. A busy speaker can defer a line.
   Removes lines that may no longer be spoken and their later replies in the same queue.
   A pending message can still reach listeners. */
void __fastcall vocalization_queues_update(void);

/* Gives the point at parameter on the cubic curve through p0 to p3. The curve passes p0 at start and each next
   point a step later. step must not be zero. */
void __fastcall point3d_interpolate_cubic(
	point3f *out, point3f const *p0, point3f const *p1, point3f const *p2, point3f const *p3, real start,
	real step, real parameter);

#endif
