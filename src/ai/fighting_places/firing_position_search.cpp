// @flags /O2 /arch:SSE /Gr
/* Prepares an AI actor's search for a firing position and lists the positions it can choose from.
   A firing position is a place to fight from. Squad areas supply positions placed in the level.
   The actor's dynamic set holds cover markers or rings of positions made around an object
   during play.
   Start at firing_position_search_with_fallback. It calls actor_find_firing_position in
   actor_firing_position_request.cpp. That function returns immediately for a swarm, a group of
   creatures controlled by one actor. For other actors it calls back here.
   firing_position_search_prepare fills in the target and the limits, and
   firing_position_collect_candidates lists the positions. firing_position_selection.cpp then
   chooses one.
   Two tests stand apart and do not need the full candidate list. firing_position_is_suitable
   applies the rules to a single position. squad_has_nearby_firing_position looks for any squad
   position near a point.
   The request, search and scoring context are views of the same storage. Routes use the path
   point at the start of each definition. Scoring reads a longer record there. Straight distances
   use world coordinates when conversion succeeds and stored coordinates otherwise.
   squad_has_nearby_firing_position compares points on the same object node directly. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "squads.h"
#include "actor_datum.h"
#include "actor_movement.h"
#include "actor_path_movement.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "firing_position_ownership.h"
#include "dynamic_firing_points.h"
#include <float.h>
#include "firing_position_scoring.h"

#include "path_node_bindings.h"
#include "firing_position_search.h"
#include "firing_position_selection.h"
#include "ai.h"
#include "path.h"
#include "vector_magnitudes.h"
#include "actor_props.h"
#include "firing_position_approaches.h"
#include "character_tag_accessors.h"
#include "flight_path_reachability.h"
#include "squad_management.h"
#include "actor_unit_management.h"
#include "ai_path_locations.h"
#include "object_queries.h"
#include "unit_actions.h"
#include "ai_clump_iterators.h"
#include "actor_lifecycle.h"
#include "actor_threat_assessment.h"
#include "structure_location.h"
#include "structure_cluster_portals.h"
#include "structure_geometry.h"
#include "actor_path_maneuvers.h"
#include "pathfinding_surfaces.h"
#include "layout_checks.h"
#include "ai_visibility_probes.h"

enum
{
	k_alert_firing_line_minimum = 5
};

#define k_firing_position_zone_index_mask 0xffff
#define k_area_vehicle_flag 1
#define k_area_perch_bit 1
#define k_all_area_types_mask 15
#define k_movement_perch_bit 4
#define k_target_path_distance_limit_squared 400.0f
#define k_claim_takeover_minimum_distance 1.0f
#define k_claim_takeover_distance_ratio 2.0f
#define k_flight_access_probe_height 0.1f
#define k_driver_travel_score_range 80.0f
#define k_flying_travel_score_range 30.0f
#define k_ground_travel_score_range 15.0f
#define k_minimum_aim_offset_squared 0.0001f
#define k_hazard_clearance_margin 3.0f

bool firing_position_candidate_initialize(s_reference reference, s_firing_position_candidate_view *entry);
// Tests whether a fallback position survives the scoring rules.
// This declaration keeps the fallback evaluation out of line in firing_position_search_with_fallback.
__declspec(noinline) bool firing_position_evaluate_fallback(long actor_index, s_firing_position_search *search, s_firing_position_candidate_view *entry);
bool firing_position_is_eligible(s_firing_position_request const *filter, long actor_index, s_actor_view *actor, s_reference reference);

// Returns true if the filters and selection rules choose this position when it is the only candidate.
// On foot, every scenario position gets the preferred area bonus.
// Random fallback clears the actor's position history.
// @retail 0x2613d0
bool firing_position_is_suitable(long actor_index, s_reference reference, s_firing_position_search *search)
{
	s_firing_position_request *request = (s_firing_position_request *)search;
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);
	bool result = false;
	if (definition)
	{
		firing_position_search_prepare(actor_index, request);
		if (firing_position_is_eligible(request, actor_index, actor, reference))
		{
			// The selection copies the winner into output. Only the reference it returns matters here.
			struct
			{
				s_firing_position_candidate_view entry;
				byte output[sizeof(s_firing_position_candidate_view)];
			} evaluation;
			s_firing_position_candidate_view &entry = evaluation.entry;
			if (firing_position_candidate_initialize(reference, &entry))
			{
				// The separate pointer for the scenario flags preserves the original compiler's access pattern.
				s_firing_position_candidate_view *candidate = &entry;
				if (reference.block_or_type & k_dynamic_firing_position_flag)
					entry.cover_side = ((s_dynamic_firing_set *)(g_ai_dynamic_firing_points->data +
						(reference.block_or_type & k_dynamic_firing_set_index_mask) * (long)sizeof(s_dynamic_firing_set)))
						->cover_sides[reference.entry_index];
				else
				{
					dword flags = (dword)(long)(short)definition->flags;
					candidate->has_on_foot_bonus = true;
					// The two bits are stored as bytes to match the original's code.
					*(byte *)&candidate->is_perch = (byte)((flags >> k_firing_position_perch_bit) & 1);
					*(byte *)&candidate->skips_landing = (byte)(~(flags >> k_firing_position_standing_bit) & 1);
				}
				byte *scratch = ai_scratch_buffer_get();
				long reported_owner;
				bool has_reusable_path_data;
				s_reference selected = firing_position_select_best_candidate(actor_index, request, &entry, 1,
					(s_firing_position_candidate_view *)evaluation.output, &reported_owner, scratch, &has_reusable_path_data);
				if (REFERENCE_EQUAL(selected, reference))
					result = true;
				ai_scratch_buffer_release(scratch);
			}
		}
	}
	return result;
}

// Returns squared distance with the vertical term first to match the original's order of addition.
PRIVATE __forceinline real point_distance_squared_ordered(point3f const *from, point3f const *to)
{
	vector3f delta;
	vector3d_from_points3d(from, to, &delta);
	real result = delta.k * delta.k;
	result += delta.i * delta.i;
	result += delta.j * delta.j;
	return result;
}

// Searches for a firing position and falls back on the one the actor already claims if the search finds none.
// Returns the position or g_firing_position_none. Does not change claims.
// Only a reusable claim can serve as the fallback. actor_adopt_firing_position marks a new claim as reusable
// if it came without reusable path data. The claim stands unless evaluation rejects it.
// A reusable claim also disables the random fallback.
// Selection reports any other owner or NONE on success. Failure leaves the owner output alone
// and can still leave reusable ground paths. For swarms, actor_find_firing_position writes neither output.
// Trying the claim always clears the path flag and reports NONE for the owner, even on rejection.
// A null entry or missing definition skips evaluation.
// @retail 0x261280
s_reference firing_position_search_with_fallback(s_firing_position_search *search, long actor_index, s_firing_position_candidate_view *entry,
	long *other_claimant_index_out, byte *buffer, bool *has_valid_search_path_out)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_request *request = (s_firing_position_request *)search;
	s_reference reference;

	if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) && actor->can_reuse_firing_position)
	{
		request->allows_random_fallback = false;
	}
	else
	{
		request->allows_random_fallback = true;
	}
	reference = actor_find_firing_position(actor_index, request, entry,
		other_claimant_index_out, buffer, has_valid_search_path_out);

	if (REFERENCE_EQUAL(reference, g_firing_position_none) &&
		!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) && actor->can_reuse_firing_position)
	{
		reference = actor->claimed_firing_position;
		if (entry && firing_position_resolve_reference(reference) && firing_position_candidate_initialize(reference, entry))
		{
			if (request->has_point)
			{
				entry->target_distance_squared = point_distance_squared_ordered(&request->point, &entry->position);
			}
			else
			{
				entry->target_distance_squared = 0.0f;
			}
			if (!firing_position_evaluate_fallback(actor_index, search, entry))
			{
				reference = g_firing_position_none;
			}
		}
		*other_claimant_index_out = NONE;
		*has_valid_search_path_out = false;
	}
	return reference;
}

// Initializes a candidate and returns true if the reference names a firing position.
// Keeps the stored coordinates if conversion to world coordinates fails.
// Path lengths and clearance start at FLT_MAX. Visibility starts clear, with no cover side.
// Both scores and the squared distance to the target start at zero.
// @retail 0x2624d0
bool firing_position_candidate_initialize(s_reference reference, s_firing_position_candidate_view *entry)
{
	bool result = false;
	// The definition begins with a path point. Scoring uses the same pointer for the longer record.
	s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);
	if (definition)
	{
		s_firing_position_candidate_view *candidate = entry;
		candidate->path_position = &definition->point;
		candidate->reference = reference;
		candidate->visibility_rating = _sight_clear;
		candidate->approach_length = FLT_MAX;
		candidate->initial_travel_direction = *g_real_math_zero_vector3d;
		candidate->target_path_distance = FLT_MAX;
		candidate->direct_target_direction = *g_real_math_zero_vector3d;
		candidate->path_clearance = FLT_MAX;
		candidate->target_path_direction = *g_real_math_zero_vector3d;
		candidate->target_distance_squared = 0.0f;
		candidate->score_before_finalization = 0.0f;
		candidate->score = 0.0f;
		candidate->is_valid = true;
		candidate->is_flagged = false;
		candidate->is_in_search_area = false;
		candidate->has_on_foot_bonus = false;
		candidate->is_perch = false;
		candidate->skips_landing = false;
		candidate->cover_side = 0;
		path_point_get_world_position(&definition->point, &candidate->position);
		result = true;
	}
	return result;
}

// Stores the straight flight distance from the target and, if requested, the direction.
// Below 0.0001 units the distance is zero and the direction is the raw offset.
// A candidate 20 units away or more is left as it is.
// @retail 0x260530
void firing_position_measure_target_offset(s_firing_position_candidate_view *entry, s_firing_position_request const *request)
{
	vector3f delta;
	vector3d_from_points3d(&request->point, &entry->position, &delta);
	if (length_sq3f(&delta) < k_target_path_distance_limit_squared)
	{
		entry->target_path_distance = vector3f_normalize_get_length(&delta);
		if (request->needs_target_path_direction)
			entry->target_path_direction = delta;
	}
}

// Tests whether the actor may use the position under the movement and ownership rules.
// Without flight, a position needs a pathfinding sector (a walkable region) and either
// the perch flag (0x20) or the standing flag (0x40).
// The filter can require, allow or exclude perches even for flyers.
// Only a teammate's claim can be taken over, and only if that teammate is at least one unit from
// the position and at least twice as far away as the actor. A null filter bypasses all checks.
// @retail 0x2623a0
bool firing_position_is_eligible(s_firing_position_request const *filter, long actor_index, s_actor_view *actor, s_reference reference)
{
	bool result = true;
	if (filter)
	{
		s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);
		// The scoring record reads these flags as a signed short.
		if (definition && (filter->uses_flight_paths || filter->can_fly_without_landing ||
			(definition->sector_index != NONE && ((short)definition->flags & k_firing_position_perch_or_standing_mask))))
		{
			bool is_perch = ((short)definition->flags & k_firing_position_perch_flag) != 0;
			if (filter->requires_perch)
				result = is_perch;
			else if (filter->allows_perches)
				result = true;
			else
				result = !is_perch;
		}
		else
			result = false;
		if (result)
		{
			long claimant_index = firing_position_lookup_claimant(reference);
			if (claimant_index != actor_index && claimant_index != NONE)
			{
				s_actor_view *claimant = actor_get(claimant_index);
				if (claimant->team == actor->team)
				{
					point3f point;
					path_point_get_world_position(&definition->point, &point);
					real distance = distance3d(&claimant->position, &point);
					if (distance < k_claim_takeover_minimum_distance ||
						distance3d(&actor->position, &point) * k_claim_takeover_distance_ratio > distance)
						result = false;
				}
				else
					result = false;
			}
		}
	}
	return result;
}

// Adds eligible positions from a matching area in the loaded structure and returns the new total.
// k_area_vehicle_flag marks a vehicle area. With a search context, k_area_perch_bit limits the area
// to actors outside vehicles whose search allows or requires perches.
// Flight searches request the area's linked flight points even with a full candidate array.
// Flight points come in groups. Adding them stops at a group that was in the cache before this call
// or when the cache is full.
// @retail 0x262180
short __stdcall firing_position_add_area_candidates(long actor_index, long zone_index, long area_index,
	s_firing_position_candidate_view *entries, short *count, long maximum_count, s_firing_position_search *search, short area_type)
{
	s_actor_view *actor = actor_get(actor_index);
	bool in_vehicle = actor->vehicle_index != NONE;
	if (zone_index != NONE && area_index != NONE)
	{
		s_firing_position_search_context *context = (s_firing_position_search_context *)search;
		if (!context || !context->restricts_to_area ||
			(zone_index == context->required_zone_index && area_index == context->required_area_index))
		{
			s_scenario_firing_zone *zone = &(g_scenario->candidate_zones)[zone_index & k_firing_position_zone_index_mask];
			if (zone->structure_index == g_scenario_loaded_structure)
			{
				s_firing_area *area = &zone->areas[area_index];
				dword flags = area->flags;
				if (in_vehicle == ((flags & k_area_vehicle_flag) != 0))
				{
					// Check perch restrictions before considering individual positions.
					bool is_perch_area = (bool)((flags >> k_area_perch_bit) & 1);
					bool searchable = true;
					if (context)
					{
						if (in_vehicle)
							searchable = !is_perch_area;
						else if (context->requires_perch)
							searchable = is_perch_area;
						else if (!context->allows_perches)
							searchable = !is_perch_area;
					}
					if (searchable)
					{
						for (short index = area->first; *count < maximum_count && index < area->first + area->count; ++index)
						{
							s_reference reference;
							reference.entry_index = index;
							reference.block_or_type = (short)zone_index;
							if (firing_position_is_eligible((s_firing_position_request const *)context, actor_index, actor, reference))
							{
								s_firing_position_candidate_view *entry = &entries[*count];
								if (firing_position_candidate_initialize(reference, entry))
								{
									// Preferred areas give actors on foot a scoring bonus.
									switch (area_type)
									{
									case _area_type_preferred:
										entries[*count].has_on_foot_bonus = true;
										break;
									case _area_type_search:
										entries[*count].is_in_search_area = true;
										break;
									}
									// The path point starts the definition. Looking it up again through the zone changes the code.
									entries[*count].is_perch =
										(bool)(((dword)(char)((s_firing_position_definition_view *)entries[*count].path_position)->flags_low
											>> k_firing_position_perch_bit) & 1);
									entries[*count].skips_landing =
										!(bool)(((dword)(char)((s_firing_position_definition_view *)entries[*count].path_position)->flags_low
											>> k_firing_position_standing_bit) & 1);
									++*count;
								}
							}
						}
						// Reaching a linked flight point can count as reaching the position.
						if (context && context->uses_flight_paths)
							path_collect_area_flight_points(&((s_firing_position_request *)context)->flight_point_cache,
								(short)zone_index, (short)area_index);
					}
				}
			}
		}
	}
	return *count;
}

// Scores a fallback alone and returns true if it passes, even with a nonpositive score.
// Ground searches require pathfinding data and a sector index within the sector array.
// @retail 0x260160
bool firing_position_evaluate_fallback(long actor_index, s_firing_position_search *search, s_firing_position_candidate_view *entry)
{
	s_firing_position_candidate *position = (s_firing_position_candidate *)entry;
	s_firing_position_search_context *context = (s_firing_position_search_context *)search;
	s_structure_bsp_tag *loaded_section = g_loaded_level_section;
	long pathfinding_count = loaded_section->pathfinding_count;
	s_pathfinding_data *section_pathfinding = NULL;
	if (pathfinding_count > 0)
		section_pathfinding = loaded_section->pathfinding;
	position->score = 0.0f;
	position->score_before_finalization = 0.0f;
	position->is_valid = true;
	position->is_flagged = false;
	if (!context->uses_flight_paths && (!section_pathfinding || position->definition->sector_index < 0 ||
		position->definition->sector_index >= section_pathfinding->sector_count))
	{
		position->is_valid = false;
		position->is_flagged = true;
	}
	if (position->is_valid)
	{
		firing_position_score_candidates(actor_index, 1, context, position);
		if (position->is_valid)
		{
			if (context->has_point)
				firing_position_classify_visibility(actor_index, context, position);
			position->score_before_finalization = position->score;
			position->is_valid = firing_position_finalize_candidate(actor_index, context, position);
		}
	}
	return position->is_valid;
}

// Returns true if a squad firing position lies strictly inside the radius and meets the movement limits.
// Ground actors need a valid starting sector. Only a positive path_distance requires a shorter route.
// Flyers test a straight line from 0.1 units above the point, allowing hits near the destination.
// @retail 0x2601f0
bool squad_has_nearby_firing_position(long actor_index, s_path_node_position const *point, long sector, real radius, real path_distance)
{
	s_actor_view *actor = actor_get(actor_index);
	s_pathfinding_data *pathfinding = NULL;
	if (g_loaded_level_section->pathfinding_count > 0)
		pathfinding = g_loaded_level_section->pathfinding;
	bool result = false;
	if (actor->squad_index != NONE &&
		((sector >= 0 && sector < pathfinding->sector_count) || actor->flying))
	{
		byte *buffer = ai_scratch_buffer_get();
		// For a grounded actor with a path limit, run a path search from the point once.
		if (!actor->flying && path_distance > 0.0f)
		{
			s_path_source source;
			memset(&source, 0, sizeof(source));
			source.radius = ((s_path_radius_block *)character_movement_settings_get(actor->character_index))->radius;
			source.can_cross_broken_surfaces = true;
			source.object_index = NONE;
			source.ignored_object_index = NONE;
			source.link_penalty = 0.0f;
			path_source_assign_origin(&source, point, sector);
			source.distance_limit_valid = true;
			source.distance_limit = path_distance;
			s_path_settings settings;
			actor_build_path_settings(actor_index, &settings);
			path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
			path_search_run(buffer);
		}
		s_squad_area_search iterator;
		squad_begin_area_search(&iterator, (short)actor->squad_index, k_all_area_types_mask, actor->vehicle_index != NONE);
		while (!result && squad_find_next_area(&iterator) != NONE)
		{
			s_scenario_firing_zone *zone = &(g_scenario->candidate_zones)[(word)iterator.zone_index];
			s_firing_area *area = &zone->areas[iterator.current];
			for (short index = area->first; index < area->first + area->count; ++index)
			{
				if (index >= 0 && index < zone->count)
				{
					s_firing_position_definition_view *candidate = &zone->positions[index];
					real distance_squared;
					// Points on the same object node already share a coordinate system.
					if (point->binding_index == candidate->point.binding_index)
					{
						vector3f delta;
						vector3d_from_points3d(&point->point, &candidate->point.point, &delta);
						distance_squared = (delta.j * delta.j + delta.k * delta.k) + delta.i * delta.i;
					}
					else
					{
						point3f start, end;
						vector3f delta;
						path_point_get_world_position(point, &start);
						path_point_get_world_position(&candidate->point, &end);
						vector3d_from_points3d(&start, &end, &delta);
						distance_squared = (delta.j * delta.j + delta.k * delta.k) + delta.i * delta.i;
					}
					// Only positions strictly inside the radius qualify, even without a ground route limit.
					if (distance_squared < radius * radius)
					{
						if (actor->flying)
						{
							// Ignore the actor's unit and hits less than about 0.32 units from the destination.
							// The callee compares the squared distance with 0.1.
							point3f raised;
							path_point_get_world_position(point, &raised);
							raised.z += k_flight_access_probe_height;
							if (firing_position_has_flight_access(&raised, actor->unit_index,
								(s_firing_position_source_record *)candidate, g_firing_position_none, NULL))
							{
								result = true;
								break;
							}
						}
						else if (path_distance > 0.0f)
						{
							// A short straight distance can still mean a long walk.
							real distance;
							path_estimate_distance(buffer, candidate->sector_index, &candidate->point, &distance, 0, 0);
							if (path_distance > distance)
							{
								result = true;
								break;
							}
						}
						else
						{
							result = true;
							break;
						}
					}
				}
			}
		}
		ai_scratch_buffer_release(buffer);
	}
	return result;
}

// Adds the eligible positions from the areas the squad uses. With a target these are the squad's target areas.
// Otherwise they are the areas of its order or, without an order, all areas of its starting zone.
// Returns true for a target with a nonnegative area count or an order with its own area list,
// even if no position qualifies. The starting zone gives false even if it adds positions.
// A target takes precedence over orders even when its area count is negative.
// An order can send the search to another squad, in which case the function returns that squad's result.
// The parameters are read through pointers to match the original's code.
// @retail 0x261ec0
bool __stdcall firing_position_collect_squad_candidates(long actor_index, long squad_index, s_firing_position_candidate_view *entries,
	short *count, long maximum_count, s_firing_position_search *search)
{
	bool result = false;
	long const *actor_reference = &actor_index;
	long const *squad_reference = &squad_index;
	s_firing_position_candidate_view *const *entries_reference = &entries;
	short *const *count_reference = &count;
	long const *maximum_reference = &maximum_count;
	s_firing_position_search *const *search_reference = &search;
	// This lookup stays written out because inlining squad_get can change register allocation.
	s_squad_datum *squad = (s_squad_datum *)(g_squads->data +
		(*squad_reference & k_record_pool_index_mask) * (long)sizeof(s_squad_datum));
	if (squad->target_object_index != NONE)
	{
		if (squad->target_area_count >= 0)
		{
			result = true;
			// In target_areas, entry_index is the zone and block_or_type is the area within it.
			for (short index = 0; index < squad->target_area_count; ++index)
				firing_position_add_area_candidates(*actor_reference, squad->target_areas[index].entry_index,
					squad->target_areas[index].block_or_type, *entries_reference, *count_reference,
					*maximum_reference, *search_reference, (int)_area_type_default);
		}
	}
	else if (squad->order_index != NONE)
	{
		// This is &g_scenario->orders[squad->order_index]. The byte calculation matches the original code.
		s_scenario_order *definition = (s_scenario_order *)(g_scenario->order_data +
			squad->order_index * (long)sizeof(s_scenario_order));
		if ((definition->low_flags & k_order_use_squad_areas_flag) && definition->area_squad_index != NONE)
		{
			result = firing_position_collect_squad_candidates(*actor_reference, definition->area_squad_index,
				*entries_reference, *count_reference, *maximum_reference, *search_reference);
		}
		else
		{
			s_actor_view *actor = actor_get(*actor_reference);
			s_order_area_selection_list *list = squad->uses_alternate_areas ?
				&definition->alternate_areas : &definition->areas;
			result = true;
			// Always include preferred areas (2). Include search areas (1) while the actor uses them.
			// Only omit default areas (0) if requested and the list contains a preferred area.
			short area_type_mask = k_area_type_preferred_flag;
			if (actor->uses_search_areas)
				area_type_mask |= (long)k_area_type_search_flag;
			if (!*search_reference || !(*search_reference)->restricts_default_areas)
				area_type_mask |= (long)k_area_type_default_flag;
			if ((area_type_mask & k_area_type_preferred_flag) && !(area_type_mask & k_area_type_default_flag))
			{
				bool found = false;
				for (short index = 0; index < list->count; ++index)
				{
					s_order_area_selection *reference = !squad->uses_alternate_areas ?
						&definition->areas.entries[index] :
						&definition->alternate_areas.entries[index];
					if (reference->unsigned_type == (int)_area_type_preferred)
					{
						found = true;
						break;
					}
				}
				if (!found) area_type_mask |= (long)k_area_type_default_flag;
			}
			if (*search_reference)
				(*search_reference)->area_type_mask = area_type_mask;
			for (short index = 0; index < list->count; ++index)
			{
				s_order_area_selection *reference = !squad->uses_alternate_areas ?
					&definition->areas.entries[index] :
					&definition->alternate_areas.entries[index];
				word type = reference->unsigned_type;
				if (area_type_mask & (1 << type))
					firing_position_add_area_candidates(*actor_reference, reference->zone_index, reference->entry_index,
						*entries_reference, *count_reference, *maximum_reference, *search_reference, (short)type);
			}
		}
	}
	else
	{
		short zone_index = g_scenario->squads[*squad_reference & k_record_pool_index_mask].starting_zone;
		if (zone_index != NONE)
		{
			s_scenario_firing_zone *zone = &(g_scenario->candidate_zones)[(word)zone_index];
			for (short index = 0; index < zone->area_count; ++index)
				firing_position_add_area_candidates(*actor_reference, zone_index, index, *entries_reference,
					*count_reference, *maximum_reference, *search_reference, (int)_area_type_default);
		}
	}
	return result;
}

#include "actor_firing_position_request.h"

// Lists the squad's positions followed by the actor's dynamic positions and returns the count.
// A squad-area search skips dynamic positions only if it found squad candidates, the squad
// has a target and the actor isn't waiting for the squad. The order must also target a player
// or direct the search to a specified squad's areas.
// @retail 0x261d20
short __stdcall firing_position_collect_candidates(long actor_index, s_firing_position_candidate_view *entries, long maximum_count,
	s_firing_position_request *request)
{
	s_actor_view *actor = actor_get(actor_index);
	// The squad collector updates only the low half of this count.
	long count = 0;
	if (actor->squad_index != NONE)
		firing_position_collect_squad_candidates(actor_index, actor->squad_index, entries, (short *)&count,
			maximum_count, (s_firing_position_search *)request);
	long dynamic_set_index = actor->dynamic_firing_points_index;
	if (dynamic_set_index != NONE)
	{
		if (request && request->type == _firing_position_search_squad_area && actor->squad_index != NONE && (short)count > 0)
		{
			s_squad_datum *squad = squad_get(actor->squad_index);
			short order_index = squad->order_index;
			if (order_index != NONE && !actor->is_awaiting_squad)
			{
				s_scenario_order *definition = &g_scenario->orders[order_index];
				dword flags = definition->flags;
				if (((flags & k_order_target_player_flag) ||
					((flags & k_order_use_squad_areas_flag) && definition->area_squad_index != NONE)) &&
					squad->target_object_index != NONE)
					goto done;
			}
		}
		s_dynamic_firing_set *dynamic_set = (s_dynamic_firing_set *)(g_ai_dynamic_firing_points->data +
			(dynamic_set_index & k_record_pool_index_mask) * (long)sizeof(s_dynamic_firing_set));
		for (short index = 0; index < dynamic_set->count && (short)count < maximum_count; ++index)
		{
			s_reference reference = { index, (word)(dynamic_set_index | k_dynamic_firing_position_flag) };
			if (firing_position_is_eligible(request, actor_index, actor, reference) &&
				firing_position_candidate_initialize(reference, &entries[(short)count]))
			{
				if (dynamic_set->type == _dynamic_firing_set_cover)
					entries[(short)count].cover_side = *(dynamic_set->cover_sides + index);
				++count;
			}
		}
	}
done:
	return count;
}

#include "props.h"
#include "ai_clumps.h"

// Sets up the target, movement limits and lines of fire used to score positions.
// A zero travel limit defaults to 80 units for an actor that drives a vehicle, 30 for other flyers and 15 otherwise.
// Only an actor that drives a vehicle has a steering mode above _actor_steer_unit.
// Squad-area searches have no target. An explicit point overrides the threat for retreat or the current target.
// @retail 0x261510
void __stdcall firing_position_search_prepare(long actor_index, s_firing_position_request *request)
{
	s_actor_view *actor = actor_get(actor_index);
	// Both pointers lead to the request. context names the fields that only the scoring uses.
	s_firing_position_request *parameters = request;
	s_firing_position_search_context *context = (s_firing_position_search_context *)request;

	// How the actor travels sets the default search range.
	if (actor->steering_mode > _actor_steer_unit)
		context->travel_score_range = k_driver_travel_score_range;
	else if (actor->is_flying)
		context->travel_score_range = k_flying_travel_score_range;
	else
		context->travel_score_range = k_ground_travel_score_range;
	if (parameters->maximum_distance == 0.0f)
		parameters->maximum_distance = context->travel_score_range;

	// The flight access test starts at the actor's vehicle or, without one, at its unit.
	point3f *origin = (point3f *)context->flight_origin;
	long unit_index = actor->vehicle_index;
	if (unit_index == NONE)
		unit_index = actor->unit_index;
	ai_object_get_position(unit_index, origin);

	// Some search types need the distance from the target to each position. They look for a lost
	// target, follow a leader, inspect a point or choose a position after a search. To measure it,
	// selection needs the target point and, for ground paths, its sector. Flight distances follow
	// straight lines.
	parameters->needs_target_path = parameters->type == _firing_position_search_target_or_leader ||
		parameters->type == _firing_position_search_after_search ||
		parameters->type == _firing_position_search_inspection;
	parameters->has_point = false;
	if (parameters->type == _firing_position_search_squad_area)
		parameters->has_point = false;
	else if (parameters->explicit_point_flag)
	{
		parameters->point = parameters->explicit_point;
		memcpy(parameters->target_path_point, &parameters->explicit_location.point, sizeof(s_path_node_position));
		parameters->target_sector_index = parameters->explicit_location.sector_index;
		parameters->has_point = true;
		parameters->target_cluster_index = parameters->explicit_cluster_index;
		vector3f delta;
		vector3d_from_points3d(&actor->position, &parameters->point, &delta);
		parameters->prop_ref_index = NONE;
		parameters->target_root_index = NONE;
		context->character_minimum_range = 0.0f;
		context->target_distance = magnitude3d(&delta);
		actor_predict_aim_origin(actor->unit_index, _aim_origin_standing, &parameters->point,
			NULL, NULL, &parameters->target_aim_origin);
		parameters->visibility_point = parameters->target_aim_origin;
	}
	else
	{
		// A prop represents an object or swarm the actor tracks. The actor's reference supplies
		// the observation and may link to a separate tracking record. Retreat uses the threat.
		long prop_ref_index;
		if (parameters->type == _firing_position_search_retreat)
			prop_ref_index = actor->threat_prop_ref_index;
		else
			prop_ref_index = actor->current_target_prop_ref_index;
		if (prop_ref_index != NONE)
		{
			s_prop_ref *node = (s_prop_ref *)prop_node_get(prop_ref_index);
			s_actor_object_observation *state = prop_observation_get_from_ref(node);
			// The tracking lookup stays out of line to match the original code.
#pragma inline_depth(0)
			s_prop_tracking_view *tracking = prop_view_get_from_ref(node);
#pragma inline_depth()
			s_slot_object_view *object = object_get(node->object_index);
			prop_update_path_location(prop_ref_index);
			parameters->has_point = true;
			parameters->point = state->position;
			memcpy(parameters->target_path_point, &state->path_position, sizeof(s_path_node_position));
			parameters->target_sector_index = state->sector_index;
			parameters->target_cluster_index = state->location.cluster_index;
			context->target_distance = node->distance;
			parameters->prop_ref_index = prop_ref_index;
			parameters->target_aim_origin = state->sight_point;
			parameters->target_root_index = NONE;
			long root;
			if (object->type != _object_kind_biped || (root = object->parent_index) == NONE)
				root = node->object_index;
			parameters->target_root_index = object_get_root(root);
			// For an unseen biped or vehicle with a recorded sighting, the cover test looks toward
			// the predicted aim position at the last sighting. Otherwise it uses the observed torso marker.
			// The search point stays at the observed position.
			if (parameters->type == _firing_position_search_cover && ((1 << object->type) & k_object_unit_mask) &&
				node->visual_detection_level < _detection_faint && tracking && tracking->last_seen_time >= 0)
			{
				point3f point;
				path_point_get_world_position(&tracking->last_seen_position, &point);
				actor_predict_aim_origin(node->object_index, _aim_origin_standing, &point, NULL, NULL, &parameters->visibility_point);
				long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0, &parameters->visibility_point);
				if (leaf != NONE)
					parameters->target_cluster_index = g_loaded_level_section->leaves[leaf].cluster_index;
			}
			else
				parameters->visibility_point = state->torso_marker_point;
			s_character_vitality_settings *vitality = (s_character_vitality_settings *)character_vitality_settings_get(actor->character_index);
			context->character_minimum_range = 0.0f;
			if (vitality)
				context->character_minimum_range = vitality->unit_hazard_radius;
			if (node->state >= _prop_remembered && !context->has_preferred_direction)
			{
				context->has_preferred_direction = true;
				// The actor remembers this target or is reacquiring it. Scoring can compare the direction
				// of the search with the bearing from the target to each position.
				// The code expects a tracking record here and does not test for NULL.
				context->preferred_direction = tracking->search_direction;
			}
			context->allows_blocked_views = parameters->type == _firing_position_search_squad_area || parameters->type == _firing_position_search_avoid_hazard;
		}
	}
	if (parameters->has_point &&
		(parameters->type == _firing_position_search_combat || parameters->type == _firing_position_search_inspection ||
			parameters->type == _firing_position_search_cover || parameters->type == _firing_position_search_avoid_hazard))
		parameters->needs_direct_target_direction = true;

	// Sight checks can start at the weapon's aim offset.
	s_character_weapon_settings *weapon = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
	if (weapon)
	{
		vector3f *aim_offset = &weapon->weapon_aim_offset;
		if (length_sq3f(aim_offset) > k_minimum_aim_offset_squared)
		{
			context->has_weapon_aim_offset = 1;
			// The destination is context->aim_offset. The whole vector is copied into the union
			// by byte address to match the original's code.
			*(vector3f *)((byte *)parameters + (long)offsetof(s_firing_position_search_context, aim_offset)) = *aim_offset;
			goto weapon_done;
		}
	}
	context->has_weapon_aim_offset = 0;

weapon_done:
	// Nearby hazards can rule out otherwise suitable approaches.
	if (actor->hazard_type > (int)_hazard_none)
	{
		s_prop_node_view *node = prop_node_get(actor->hazard_prop_ref_index);
		if (node->state >= _prop_perceived && actor->hazard_bounds_radius + k_hazard_clearance_margin > actor->hazard_distance)
			parameters->checks_hazard_clearance = true;
	}
	if (actor->steering_mode == _actor_steer_forward_flight)
	{
		parameters->prefers_forward_positions = true;
		context->requires_forward_approach = true;
	}

	// The byte cast carries all bits of the actor's flying byte into the request.
	*(byte *)&parameters->uses_flight_paths |= actor->is_flying;
	s_path_radius_block *movement = (s_path_radius_block *)character_movement_settings_get(actor->character_index);
	if (movement)
	{
		dword flags = movement->flags;
		if (flags & k_movement_flight_flag)
		{
			parameters->allows_perches &= (byte)((flags >> k_movement_perch_bit) & 1);
			if (parameters->allows_perches)
				parameters->checks_perch_flight = true;
			parameters->can_fly_without_landing = true;
		}
		else
			parameters->allows_perches = 0;
		// A perch pose also enables flight paths when movement permits flight but the
		// character's general settings don't mark it as a flyer.
		if (unit_action_get_pose_mode(actor->unit_index).value == _unit_pose_perch)
		{
			s_actor_creation_definition *general_settings = character_general_settings_get(actor->character_index);
			if (general_settings && !(general_settings->flags & k_character_flying_flag) && ((byte)movement->flags & k_movement_flight_flag))
				parameters->uses_flight_paths = true;
		}
	}
	else
	{
		parameters->allows_perches = 0;
		parameters->can_fly_without_landing = false;
		parameters->checks_perch_flight = false;
	}

	context->line_count = 0;
	context->firing_line_count = 0;
	context->clearance_line_count = 0;
	// At alert state 5 or higher, actors in a clump (a group of at least two here) collect up to 32
	// lines of fire for combat, cover, inspection and hazard avoidance. Staying clear earns a bonus
	// unless the search favors forward positions.
	// An enemy seen a short time ago raises the alert state to 6, enough for this. One that the actor
	// only remembers raises it to 4, which is not.
	// Nonhostile players take priority over other clump members.
	bool avoids_firing_lines = false;
	if (actor->alert_state >= k_alert_firing_line_minimum && actor->clump_index != NONE &&
		clump_get_by_index(actor->clump_index)->member_count > 1)
		avoids_firing_lines = true;
	switch (parameters->type)
	{
	case _firing_position_search_combat:
	case _firing_position_search_cover:
	case _firing_position_search_inspection:
	case _firing_position_search_avoid_hazard:
		if (avoids_firing_lines)
		{
			s_iterator iterator;
			s_prop_ref *node;
			actor_prop_iterator_begin(actor_index, &iterator);
			while (context->line_count < s_firing_position_search_context::k_maximum_firing_lines &&
				(node = actor_prop_iterator_step(&iterator)) != NULL)
			{
				s_actor_object_observation *state = prop_observation_get_from_ref(node);
				s_ai_prop *prop = prop_get(node->prop_index);
				vector3f direction;
				if (node->state >= _prop_perceived && !state->has_depleted_body &&
					!prop->is_hostile && prop->is_player_controlled &&
					prop_get_firing_direction(actor_index, iterator.index, &direction))
				{
					context->lines[context->line_count].type = _search_line_player;
					context->lines[context->line_count].point = state->position;
					context->lines[context->line_count].direction = direction;
					++context->line_count;
					++context->firing_line_count;
				}
			}
			// Fill any remaining slots with the other clump members' firing lines.
			long group_index = actor->clump_index;
			if (group_index != NONE)
			{
				s_clump_member_iterator members;
				s_actor_view *member;
				members.next_index = clump_get_by_index(group_index)->first_actor_index;
				members.index = NONE;
				while (context->line_count < s_firing_position_search_context::k_maximum_firing_lines &&
					(member = clump_next_member(&members)) != NULL)
				{
					vector3f direction;
					if (member != actor && actor_get_firing_direction(members.index, &direction))
					{
						context->lines[context->line_count].type = _search_line_ally;
						context->lines[context->line_count].point = member->position;
						context->lines[context->line_count].direction = direction;
						++context->line_count;
						++context->firing_line_count;
					}
				}
			}
		}
		break;
	}
	parameters->flight_point_cache.point_count = 0;
}
