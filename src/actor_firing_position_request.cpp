// @flags /O2 /Gr
/* The search for a firing position from start to end: prepare it, list the candidates, pick the best. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"

void __stdcall firing_position_search_prepare(long actor_index, s_firing_position_request const *request);
s_reference __stdcall firing_position_select_best_candidate(long actor_index, s_firing_position_request const *request, s_firing_position_candidate_view *entries, short count, s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *unknown3);

// Picks a firing position for the actor from up to 512 candidates, or g_firing_position_none. A swarm actor
// never gets one. A searching actor keeps to the search areas from here on.
// @retail 0x2605d0
s_reference actor_find_firing_position(long actor_index, s_firing_position_request const *request, s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *unknown3)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_candidate_view entries[0x200];

	if (actor->is_swarm)
		return g_firing_position_none;

	firing_position_search_prepare(actor_index, request);
	if (actor->is_searching)
		actor->uses_search_areas = true;

	short count = firing_position_collect_candidates(actor_index, entries, 0x200, request);
	return firing_position_select_best_candidate(actor_index, request, entries, count, reported_entry, reported_owner, scratch, unknown3);
}
