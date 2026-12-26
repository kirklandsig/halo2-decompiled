// @flags /O2 /Gr

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_search.h"
#include "firing_position_selection.h"

enum { k_maximum_firing_position_candidates = 0x200 };

// Swarms skip the search. Other actors can reuse the path in scratch when path_found is set.
// @retail 0x2605d0
s_reference actor_find_firing_position(long actor_index, s_firing_position_request const *request,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *path_found)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_candidate_view entries[k_maximum_firing_position_candidates];

	if (actor->is_swarm)
		return g_firing_position_none;

	firing_position_search_prepare(actor_index, request);
	if (actor->is_searching)
		actor->uses_search_areas = true;

	short count = firing_position_collect_candidates(actor_index, entries, k_maximum_firing_position_candidates, request);
	return firing_position_select_best_candidate(actor_index, request, entries, count,
		reported_entry, reported_owner, scratch, path_found);
}
