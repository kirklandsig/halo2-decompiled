/* Choosing among candidate firing positions. */

#ifndef FIRING_POSITION_SELECTION_H
#define FIRING_POSITION_SELECTION_H

#include "base_definitions.h"

struct s_reference;
struct s_firing_position_request;
struct s_firing_position_candidate_view;

/* Ranks candidates within maximum_distance by path or direct flight. */
s_reference __stdcall firing_position_select_best_candidate(
	long actor_index, s_firing_position_request const *request,
	s_firing_position_candidate_view *entries_argument, short count,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch,
	bool *path_found);

#endif
