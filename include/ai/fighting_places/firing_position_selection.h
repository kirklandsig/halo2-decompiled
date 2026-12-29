/* Choosing where an actor should move to fire, take cover or search. */

#ifndef FIRING_POSITION_SELECTION_H
#define FIRING_POSITION_SELECTION_H

#include "base_definitions.h"

/* Lines considered when choosing where to stand. An ally or a friendly player
   can fire along a line. A clearance line rewards positions away from its path. */
enum e_search_line_type
{
	_search_line_ally = 0,
	_search_line_player = 1,
	_search_line_clearance = 2
};

struct s_reference;
struct s_firing_position_request;
struct s_firing_position_candidate_view;

/* Selects a firing position and returns its reference, or g_firing_position_none if none wins.
   Normally the highest positive score wins. The actor's route must be shorter than maximum_distance.
   If no route qualifies and allows_random_fallback is set, the search tries one random candidate
   without the distance limit. It must pass the rules but needs no positive score.
   An empty list or a random attempt clears the actor's position history.
   Requires count from 0 to k_maximum_firing_position_candidates (512). Scores the candidates in place
   without reordering them. Normal ranking updates can_stop and remaining_score_bonus in
   s_firing_position_search_context. An empty list or a random fallback leaves both unchanged.
   On success the optional outputs receive the winner and its other owner, or NONE for no other owner.
   scratch holds an s_path_search_state. The required output has_reusable_path_data says whether
   the next movement can reuse it, including flight points for a flying route.
   A ground search can find a path yet select no position. */
s_reference __stdcall firing_position_select_best_candidate(
	long actor_index, s_firing_position_request *request,
	s_firing_position_candidate_view *candidates, short count,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch,
	bool *has_reusable_path_data);

#endif
