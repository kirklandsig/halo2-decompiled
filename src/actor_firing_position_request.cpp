// @flags /O2 /Gr

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_search.h"
#include "firing_position_selection.h"

// Collect up to 512 firing positions and select one for the actor.
// Preparation fills in the request's target and movement limits in place.

// Finds a firing position for the actor or returns g_firing_position_none.
// Swarms leave the outputs untouched. Otherwise path_found tells whether scratch holds reusable path data.
// No candidates or a random fallback clears the actor's position history.
// @retail 0x2605d0
s_reference actor_find_firing_position(long actor_index, s_firing_position_request *request,
	s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *path_found)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_candidate_view entries[k_maximum_firing_position_candidates];

	if (actor->is_swarm)
		return g_firing_position_none;

	firing_position_search_prepare(actor_index, request);

	// uses_search_areas includes firing positions in the squad's search areas. After the actor stops
	// searching for a target, choosing a position outside those areas clears uses_search_areas.
	if (actor->is_searching)
		actor->uses_search_areas = true;

	short count = firing_position_collect_candidates(actor_index, entries, k_maximum_firing_position_candidates, request);
	return firing_position_select_best_candidate(actor_index, request, entries, count,
		reported_entry, reported_owner, scratch, path_found);
}
