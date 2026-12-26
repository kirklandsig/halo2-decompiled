// @flags /O2 /Gr

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_search.h"
#include "firing_position_selection.h"

// Collect up to 512 firing positions and select one for the actor.
// Preparation fills in the request's target and movement limits in place.
enum { k_maximum_firing_position_candidates = 0x200 };

// Swarms return no position and leave the outputs untouched. For other actors, path_found
// tells the caller whether scratch holds reusable path data.
// @retail 0x2605d0
s_reference actor_find_firing_position(long actor_index, s_firing_position_request const *request,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *path_found)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_candidate_view entries[k_maximum_firing_position_candidates];

	if (actor->is_swarm)
		return g_firing_position_none;

	firing_position_search_prepare(actor_index, request);

	// Include the squad's search areas until a later selection outside them clears the flag.
	if (actor->is_searching)
		actor->uses_search_areas = true;

	short count = firing_position_collect_candidates(actor_index, entries, k_maximum_firing_position_candidates, request);
	return firing_position_select_best_candidate(actor_index, request, entries, count,
		reported_entry, reported_owner, scratch, path_found);
}
