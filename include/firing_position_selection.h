/* Choosing where an actor should move to fire, take cover or search. */

#ifndef FIRING_POSITION_SELECTION_H
#define FIRING_POSITION_SELECTION_H

#include "base_definitions.h"

struct s_reference;
struct s_firing_position_request;
struct s_firing_position_candidate_view;

/* Scores up to 512 entries in place without reordering them. Returns the best positive score's
   reference or g_firing_position_none. With nothing in range the search may try one random entry
   regardless of score. An empty list or a random attempt clears the actor's position history.
   On success the optional outputs receive the winner and its other owner, or NONE for no other owner.
   path_found says whether scratch holds usable path data, including flight points for a flying route. */
s_reference __stdcall firing_position_select_best_candidate(
	long actor_index, s_firing_position_request const *request,
	s_firing_position_candidate_view *entries_argument, short count,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch,
	bool *path_found);

#endif
