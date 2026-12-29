// @flags /O2 /arch:SSE /Gr
/* Chooses a firing position from the candidates listed for an actor.
   Start with firing_position_select_best_candidate. It measures routes, ranks candidates
   with the rules in firing_position_scoring.cpp and tests visibility in rank order.
   With nothing in range it can try one random candidate instead. */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "real_math_types.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "firing_position_ownership.h"
#include <float.h>
#include "firing_position_scoring.h"
#include "actor_firing_position_request.h"
#include "path_point_positions.h"
#include "path.h"
#include <string.h>
#include "firing_position_selection.h"
#include "firing_position_search.h"
#include "vector_magnitudes.h"
#include "character_tag_accessors.h"
#include "quaternion_and_segment_math.h"
#include "ai.h"
#include "array_sort.h"

enum { k_isolated_search_minimum_nodes = 8 };

#define k_target_path_distance_limit 20.0f
#define k_hazard_avoidance_weight 10.0f

short g_firing_position_candidate_count;

// Returns the winning position's reference or g_firing_position_none. Candidates within
// maximum_distance by path or direct flight compete on positive scores. With none in range,
// a random fallback can win even outside that limit.
// On success reported_owner gets the other actor claiming the position, or NONE.
// An empty list or random fallback clears the actor's position history.
// @retail 0x260670
s_reference __stdcall firing_position_select_best_candidate(long actor_index, s_firing_position_request *request,
	s_firing_position_candidate_view *candidates, short count, s_firing_position_candidate_view *reported_entry,
	long *reported_owner, byte *scratch, bool *has_reusable_path_data)
{
	// Scoring uses the same request and entries through views that expose the scoring fields.
	// entries[i].definition and candidates[i].path_position point to the same address.
	// The distance estimates read the path point at the start of the definition.
	// The path points and the reported entry are read through entries, with casts, to match the original's code.
	s_firing_position_search_context *context = (s_firing_position_search_context *)request;
	s_firing_position_candidate *entries = (s_firing_position_candidate *)candidates;
	s_actor_view *actor = actor_get(actor_index);
	s_reference result = g_firing_position_none;
	bool has_candidate_in_range = false;
	bool has_route_at_or_beyond_limit = false;
	short best_index = NONE;
	real best_score = 0.0f;

	// A ground search can leave reusable paths even if no position wins.
	// A flying route supplies cached flight points only after a winner is chosen.
	*has_reusable_path_data = false;
	g_ai_shared_state->searched_firing_positions = true;

	// Let the next search reconsider old positions when this one found no candidates.
	if (count == 0)
	{
		s_actor_view *history_owner = actor_get(actor_index);
		history_owner->position_history_index = k_firing_position_history_count - 1;
		s_reference_entry *history = history_owner->firing_position_history;
		for (short i = 0; i < k_firing_position_history_count; i++, history++)
			history->reference = g_firing_position_none;
		return g_firing_position_none;
	}

	// Measure routes outward from the target. A search with flight paths uses straight lines. A ground search
	// also uses them for perches and for positions without the standing flag, if the actor can fly there.
	if (request->has_point && request->needs_target_path)
	{
		if (request->uses_flight_paths)
		{
			for (short i = 0; i < count; i++)
				firing_position_measure_target_offset(&candidates[i], request);
		}
		else if (request->target_sector_index != NONE)
		{
			s_path_source source;
			s_path_settings settings;

			path_source_initialize(&source,
				((s_path_radius_block *)character_movement_settings_get(actor->character_index))->radius,
				actor->can_cross_broken_surfaces[0], NONE, 0.0f);
			// The request stores the full path point as bytes, including its supporting node.
			path_source_assign_origin(&source, (s_path_node_position const *)request->target_path_point, request->target_sector_index);
			source.distance_limit_valid = true;
			source.distance_limit = k_target_path_distance_limit;
			actor_build_path_settings(actor_index, &settings);
			s_path_search_state *target_path = (s_path_search_state *)ai_scratch_buffer_get();
			path_search_initialize(target_path, NULL, &settings, &source, 0);
			path_search_run((byte *)target_path);
			for (short i = 0; i < count; i++)
			{
				s_firing_position_candidate *entry = &entries[i];
				if ((entry->is_perch && request->checks_perch_flight) ||
					(entry->skips_landing && request->can_fly_without_landing))
					firing_position_measure_target_offset(&candidates[i], request);
				else
					path_estimate_distance((byte *)target_path, entry->definition->sector_index,
						(s_actor_point_target const *)entry->definition, &entry->target_path_distance, 0,
						request->needs_target_path_direction ? (long)&entry->target_path_direction : 0);
			}
			ai_scratch_buffer_release((byte *)target_path);
		}
	}
	else if (request->needs_target_path_direction)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *entry = &entries[i];
			vector3d_from_points3d(&request->point, &entry->position, &entry->target_path_direction);
			vector3f_normalize_get_length(&entry->target_path_direction);
		}
	}

	// Cover, search-direction and behind-ally rules need the direct bearing from the target.
	if (request->needs_direct_target_direction)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *entry = &entries[i];
			vector3d_from_points3d(&request->point, &entry->position, &entry->direct_target_direction);
			normalize3d(&entry->direct_target_direction);
		}
	}

	// Search once from the actor for all ground approaches. A repeller makes nearby routes more costly.
	// The target takes priority over a hazard as the repeller.
	if (!request->uses_flight_paths)
	{
		s_path_source source;
		s_path_settings settings;

		actor_initialize_path_source(actor_index, &source);
		source.distance_limit_valid = true;
		source.distance_limit = request->maximum_distance;
		if (request->uses_target_repeller && request->has_point)
		{
			long object_index = NONE;
			if (request->prop_ref_index != NONE)
				object_index = prop_node_get(request->prop_ref_index)->object_index;
			path_source_set_repeller(&source, &request->point, request->repeller_radius, object_index,
				request->repeller_weight, !request->allows_traversing_repeller);
		}
		else if (actor->hazard_type > _hazard_none)
		{
			path_source_set_repeller(&source, &actor->hazard_position, actor->hazard_radius,
				actor->hazard_object_index, k_hazard_avoidance_weight, true);
		}
		actor_build_path_settings(actor_index, &settings);
		path_search_initialize((s_path_search_state *)scratch, NULL, &settings, &source, 0);
		if (path_search_run(scratch))
			*has_reusable_path_data = true;
	}

	// Only measure approaches inside the straight-line limit. Others keep their initial FLT_MAX.
	// Where the actor flies, path_clearance measures the distance from request->point to the straight approach,
	// even without a target. An approach 0.01 units long or shorter counts as its start point.
	// A measured route at or beyond the limit still shows that the actor is not isolated. See
	// isolated_search_count below.
	short index = 0;
	while (index < count)
	{
		vector3f delta;

		if (request->has_point)
		{
			vector3f offset;
			vector3d_from_points3d(&request->point, &entries[index].position, &offset);
			entries[index].target_distance_squared = length_sq3f(&offset);
		}
		vector3d_from_points3d(&actor->position, &entries[index].position, &delta);
		if (length_sq3f(&delta) < request->maximum_distance * request->maximum_distance)
		{
			if (!request->uses_flight_paths &&
				!(entries[index].is_perch && request->checks_perch_flight) &&
				!(entries[index].skips_landing && request->can_fly_without_landing))
			{
				path_estimate_distance(scratch, entries[index].definition->sector_index,
					(s_actor_point_target const *)entries[index].definition, &entries[index].approach_length,
					(long)&entries[index].path_clearance,
					request->checks_hazard_clearance ? (long)&entries[index].initial_travel_direction : 0);
			}
			else
			{
				real closest_squared = point_to_segment_distance_squared(&request->point, &actor->position, &delta);
				entries[index].path_clearance = (real)sqrt(closest_squared);
				entries[index].approach_length = normalize3d(&delta);
				if (request->checks_hazard_clearance)
					entries[index].initial_travel_direction = delta;
			}
		}
		if (request->maximum_distance > entries[index].approach_length)
		{
			has_candidate_in_range = true;
		}
		else
		{
			entries[index].is_valid = false;
			if (FLT_MAX > entries[index].approach_length)
				has_route_at_or_beyond_limit = true;
		}
		index++;
	}

	// Count consecutive nonempty searches with no finite approach for a grounded actor outside
	// the pathfinding sectors or with fewer than eight nodes in a successful path search.
	if (!has_candidate_in_range && !has_route_at_or_beyond_limit && !request->uses_flight_paths && !actor->is_airborne &&
		(actor->path_location.sector_index == NONE ||
			(*has_reusable_path_data && count > 0 && ((s_path_search_state *)scratch)->node_count < k_isolated_search_minimum_nodes)))
		actor->isolated_search_count++;
	else
		actor->isolated_search_count = 0;

	// With nothing in range, this option clears the history and tests one random candidate.
	// Evaluation restores its validity before applying the rules. The distance limit no longer
	// disqualifies it and its score need not be positive.
	if (request->allows_random_fallback && !has_candidate_in_range)
	{
		best_index = random_index(&g_random_seeds->deterministic_seed, count);
		*has_reusable_path_data = false;
		// Both history resets repeat the actor lookup for the original compiler.
		s_actor_view *history_owner = actor_get(actor_index);
		history_owner->position_history_index = k_firing_position_history_count - 1;
		s_reference_entry *history = history_owner->firing_position_history;
		for (short i = 0; i < k_firing_position_history_count; i++, history++)
			history->reference = g_firing_position_none;
		if (!firing_position_evaluate_fallback(actor_index, (s_firing_position_search *)request,
			&candidates[best_index]))
			best_index = NONE;
	}
	else
	{
		long order[k_maximum_firing_position_candidates];
		c_array_sorter sorter;

		firing_position_score_candidates(actor_index, count, context, entries);
		short position = 0;
		while (position < count)
		{
			order[position] = position;
			position++;
		}
		g_firing_position_candidate_count = count;
		g_firing_position_candidate_table = entries;

		// Rank valid candidates first, then unflagged ones, then higher scores.
		sorter.sort_4byte(order, count, (t_sort_4byte_compare_function)firing_position_is_ranked_lower, NULL);
		bool can_stop = true;

		// Called without a candidate, a rule adds the most it could give to remaining_score_bonus, or
		// returns false if the search must rate every valid candidate.
		context->remaining_score_bonus = 0.0f;
		firing_position_post_evaluator *evaluator = g_firing_position_post_evaluator_table;
		while (can_stop && evaluator->proc)
		{
			if ((1 << context->type) & evaluator->flags)
				can_stop = evaluator->proc(actor_index, context, NULL);
			evaluator++;
		}
		context->can_stop = can_stop;

		// Run visibility and final rules in rank order, stopping early when can_stop allows it.
		short rank = 0;
		if (count <= 0)
			return result;
		do
		{
			short entry_index = (short)order[rank];
			s_firing_position_candidate *entry = &entries[entry_index];
			if (!entry->is_valid)
				break;
			if (context->can_stop && best_score >= entry->score + context->remaining_score_bonus)
				break;
			if (request->has_point)
				firing_position_classify_visibility(actor_index, context, entry);
			entry->score_before_finalization = entry->score;
			if (firing_position_finalize_candidate(actor_index, context, entry) && entry->score > best_score)
			{
				best_index = entry_index;
				best_score = entry->score;
			}
		}
		while (++rank < count);
	}

	if (best_index == NONE)
		return result;

	if (reported_entry)
		*reported_entry = *(s_firing_position_candidate_view *)&entries[best_index];
	result = entries[best_index].reference;
	if (reported_owner)
	{
		long owner = firing_position_lookup_claimant(result);
		if (owner != actor_index)
			*reported_owner = owner;
		else
			*reported_owner = NONE;
	}
	if (actor->uses_search_areas && !actor->is_searching && !entries[best_index].is_in_search_area)
		actor->uses_search_areas = false;
	if (!request->uses_flight_paths)
		return result;

	// The route search starts with the flight points collected from squad areas before selection.
	// The copy includes points that selection never tested.
	s_path_source source;
	actor_initialize_path_source(actor_index, &source);
	path_search_initialize((s_path_search_state *)scratch, NULL, NULL, &source, 0);
	memcpy(&((s_path_search_state *)scratch)->flight_point_cache, &request->flight_point_cache,
		sizeof(request->flight_point_cache));
	*has_reusable_path_data = true;
	return result;
}
