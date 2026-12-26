// @flags /O2 /arch:SSE /Gr
/* Finding the firing positions an actor may go to: what the search looks for, which positions of the squad's
   areas and of the dynamic sets are candidates, and the fallback to the position the actor already has.
   firing_position_selection.cpp chooses among the candidates. */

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
#include <float.h>
#include "firing_position_scoring.h"

#include "vocalization_selection.h"
#include "firing_position_search.h"
#include "firing_position_selection.h"
#include "ai.h"
#include "path.h"
#include "fullscreen_passes.h"
#include "actor_props.h"
#include "render_light_setup.h"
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

enum
{
	_firing_position_search_combat = 0,
	_firing_position_search_retreat = 1,
	_firing_position_search_cover = 2,
	_firing_position_search_inspection = 3,
	_firing_position_search_squad_area = 4,
	_firing_position_search_search = 5,
	_firing_position_search_avoid_hazard = 6,
	_firing_position_search_reposition = 7,
	_firing_position_search_after_search = 8
};

enum
{
	_area_type_default = 0,
	_area_type_search = 1,
	_area_type_preferred = 2
};

enum
{
	_dynamic_firing_points_cover = 1,
	_aim_origin_standing = 1,
	k_alert_firing_line_minimum = 5,
	k_maximum_firing_lines = 32,
	_firing_line_clump_ally = 0,
	_firing_line_friendly_player = 1
};

#define k_dynamic_firing_position_flag 0x8000
#define k_dynamic_firing_position_index_mask 0x7fff
#define k_dynamic_firing_points_record_size 0x484
#define k_firing_position_perch_bit 5
#define k_firing_position_standing_bit 6
#define k_firing_position_perch_flag 0x20
#define k_firing_position_perch_or_standing_mask 0x60
#define k_area_vehicle_flag 1
#define k_area_perch_bit 1
#define k_order_target_player_flag 0x10
#define k_order_use_squad_areas_flag 0x20
#define k_all_area_types_mask 15
#define k_movement_perch_bit 4
#define k_target_path_distance_limit_squared 400.0f
#define k_claim_takeover_minimum_distance 1.0f
#define k_claim_takeover_distance_ratio 2.0f
#define k_flight_access_probe_height 0.10000000149011612f
#define k_vehicle_driver_travel_score_range 80.0f
#define k_flying_travel_score_range 30.0f
#define k_ground_travel_score_range 15.0f
#define k_minimum_aim_offset_squared 0.0001f
#define k_hazard_clearance_margin 3.0f

bool firing_position_candidate_initialize(s_reference reference, s_firing_position_candidate_view *entry);
__declspec(noinline) bool firing_position_evaluate_fallback(long actor_index, s_firing_position_search *search, s_firing_position_candidate_view *entry);
struct s_reference_filter_view;
bool firing_position_is_eligible(s_reference_filter_view const *filter, long actor_index, s_actor_view *actor, s_reference reference);

// Runs the filters and selection rules on this position alone. A scenario position counts as preferred
// here regardless of the squad's area orders.
// @retail 0x2613d0
bool firing_position_is_suitable(long actor_index, s_reference reference, s_firing_position_search *search)
{
	s_firing_position_request const *request = (s_firing_position_request const *)search;
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_definition_view *definition = firing_position_resolve_reference(reference);
	bool result = false;
	if (definition)
	{
		firing_position_search_prepare(actor_index, request);
		if (firing_position_is_eligible((s_reference_filter_view const *)request, actor_index, actor, reference))
		{
			struct
			{
				s_firing_position_candidate_view entry;
				byte output[sizeof(s_firing_position_candidate_view)];
			} evaluation;
			s_firing_position_candidate_view &entry = evaluation.entry;
			if (firing_position_candidate_initialize(reference, &entry))
			{
				byte *candidate = (byte *)&entry;
				if (reference.block_or_type & k_dynamic_firing_position_flag)
					entry.cover_side = *(short *)(g_ai_dynamic_firing_points->data +
						(reference.block_or_type & k_dynamic_firing_position_index_mask) * k_dynamic_firing_points_record_size + reference.entry_index * 2 + 0x444);
				else
				{
					dword flags = (dword)(long)(short)definition->flags;
					// The scoring rules read these three bytes as the on-foot bonus, perch and skip-landing flags.
					candidate[0x5a] = 1;
					candidate[0x58] = (byte)((flags >> k_firing_position_perch_bit) & 1);
					candidate[0x59] = (byte)(~(flags >> k_firing_position_standing_bit) & 1);
				}
				byte *scratch = ai_scratch_buffer_get();
				long reported_owner;
				bool path_found;
				s_reference selected = firing_position_select_best_candidate(actor_index, request, &entry, 1,
					(s_firing_position_candidate_view *)evaluation.output, &reported_owner, scratch, &path_found);
				if (REFERENCE_EQUAL(selected, reference))
					result = true;
				ai_scratch_buffer_release(scratch);
			}
		}
	}
	return result;
}

/* the search as firing_position_search_with_fallback reads it */
struct s_firing_position_fallback_view
{
	byte unknown000[0x15];
	bool allows_random_fallback;
	byte unknown016[0x618 - 0x16];
	bool has_point;
	byte unknown619[0x620 - 0x619];
	point3f point;
};

PRIVATE __forceinline real point_distance_squared_ordered(point3f const *from, point3f const *to)
{
	vector3f delta;
	vector3d_from_points3d(from, to, &delta);
	real result = delta.k * delta.k;
	result += delta.i * delta.i;
	result += delta.j * delta.j;
	return result;
}

// A reusable claim disables random fallback. If the search fails, the actor keeps that claim unless
// evaluation rejects it. Evaluation requires an output entry that can be initialized.
// Reusing a claim displaces no other actor and leaves the path buffer invalid.
// @retail 0x261280
s_reference firing_position_search_with_fallback(s_firing_position_search *search, long actor_index, s_firing_position_candidate_view *entry, long *displaced_actor_index_out, byte *buffer, bool *has_valid_search_path_out)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_fallback_view *request = (s_firing_position_fallback_view *)search;
	s_reference reference;

	if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) && actor->can_reuse_firing_position)
	{
		request->allows_random_fallback = false;
	}
	else
	{
		request->allows_random_fallback = true;
	}
	reference = actor_find_firing_position(actor_index, (s_firing_position_request const *)search, entry,
		displaced_actor_index_out, buffer, has_valid_search_path_out);

	if (REFERENCE_EQUAL(reference, g_firing_position_none) &&
		!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) && actor->can_reuse_firing_position)
	{
		reference = actor->claimed_firing_position;
		if (entry && firing_position_resolve_reference(reference) && firing_position_candidate_initialize(reference, entry))
		{
			if (request->has_point)
			{
				entry->target_distance_squared = point_distance_squared_ordered(&request->point, &entry->point);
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
		*displaced_actor_index_out = NONE;
		*has_valid_search_path_out = false;
	}
	return reference;
}

/* a candidate (0x78 bytes); s_firing_position_candidate is another view of the same bytes */
struct s_reference_candidate_view
{
	s_path_node_position *location;
	s_reference reference;
	short visibility_type;
	byte unknown0a[2];
	point3f point;
	real actor_path_length;
	vector3f travel_direction;
	real target_distance;
	real path_clearance;
	real distance_squared;
	vector3f target_path_direction;
	vector3f direction_from_target;
	bool is_valid;
	bool is_penalized;
	byte unknown4e[2];
	real score_before_finalization;
	real score;
	bool is_perch;
	bool is_aerial;
	bool is_preferred;
	bool is_in_search_area;
	short cover_side;
	byte unknown5e[0x78 - 0x5e];
};

// Sets up the candidate for a firing position: its world point, distances that are not known yet (FLT_MAX)
// and no score. Returns false if the reference names no position.
// @retail 0x2624d0
bool firing_position_candidate_initialize(s_reference reference, s_firing_position_candidate_view *entry)
{
	bool result = false;
	s_path_node_position *location = (s_path_node_position *)firing_position_resolve_reference(reference);
	if (location)
	{
		s_reference_candidate_view *candidate = (s_reference_candidate_view *)entry;
		candidate->location = location;
		candidate->reference = reference;
		candidate->visibility_type = 0;
		candidate->actor_path_length = FLT_MAX;
		candidate->travel_direction = *g_real_math_zero_vector3d;
		candidate->target_distance = FLT_MAX;
		candidate->direction_from_target = *g_real_math_zero_vector3d;
		candidate->path_clearance = FLT_MAX;
		candidate->target_path_direction = *g_real_math_zero_vector3d;
		candidate->distance_squared = 0.0f;
		candidate->score_before_finalization = 0.0f;
		candidate->score = 0.0f;
		candidate->is_valid = true;
		candidate->is_penalized = false;
		candidate->is_in_search_area = false;
		candidate->is_preferred = false;
		candidate->is_perch = false;
		candidate->is_aerial = false;
		candidate->cover_side = 0;
		path_point_get_world_position(location, &candidate->point);
		result = true;
	}
	return result;
}

struct s_reference_direction_request
{
	byte unknown000[0x54];
	bool has_direction;
	byte unknown055[0x620 - 0x55];
	point3f point;
};

// Stores the straight distance from the target to a candidate, and the direction if the search asks for it.
// It stands in for a path length where the actor flies. A candidate 20 units away or more is left as it is.
// @retail 0x260530
void firing_position_measure_target_offset(s_reference_candidate_view *entry, s_reference_direction_request const *request)
{
	vector3f delta;
	vector3d_from_points3d(&request->point, &entry->point, &delta);
	if (length_sq3f(&delta) < k_target_path_distance_limit_squared)
	{
		entry->target_distance = vector3f_normalize_get_length(&delta);
		if (request->has_direction)
			entry->target_path_direction = delta;
	}
}

/* The flight and perch filters start at offset 0x56 of the firing position request. */
struct s_reference_filter_view
{
	byte unknown00[0x56];
	bool uses_flight_paths;
	bool requires_perch;
	bool can_fly_without_landing;
	bool allows_perches;
};

// Without flight, a position needs a sector and flag 0x20 (perch) or 0x40 (standing).
// Only a teammate's claim can be taken over, and only if that teammate is at least one unit from
// the position and at least twice as far away as the actor. A null filter bypasses all checks.
// @retail 0x2623a0
bool firing_position_is_eligible(s_reference_filter_view const *filter, long actor_index, s_actor_view *actor, s_reference reference)
{
	bool result = true;
	if (filter)
	{
		s_firing_position_source_record *entry = (s_firing_position_source_record *)firing_position_resolve_reference(reference);
		if (entry && (filter->uses_flight_paths || filter->can_fly_without_landing ||
			(entry->sector_index != NONE && (entry->usage_flags & k_firing_position_perch_or_standing_mask))))
		{
			bool is_perch = (entry->usage_flags & k_firing_position_perch_flag) != 0;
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
			long other_index = firing_position_lookup_claimant(reference);
			if (other_index != actor_index && other_index != NONE)
			{
				s_actor_view *other = actor_get(other_index);
				if (other->team == actor->team)
				{
					point3f point;
					path_point_get_world_position((s_path_node_position *)entry, &point);
					real distance = distance3d(&other->position, &point);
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
// Area flag bit 0 marks a vehicle area; with a search context, bit 1 limits the area to actors
// outside vehicles whose search requires or allows perches. Searches that use flight paths also
// collect the area's flight points.
// @retail 0x262180
short __stdcall firing_position_add_area_candidates(long actor_index, long block_index, long range_index,
	s_firing_position_candidate_view *entries, short *count, long maximum_count, s_firing_position_search *search, short area_type)
{
	s_actor_view *actor = actor_get(actor_index);
	bool in_vehicle = actor->vehicle_index != NONE;
	if (block_index != NONE && range_index != NONE)
	{
		s_firing_position_search_context *context = (s_firing_position_search_context *)search;
		if (!context || !context->restricts_to_area ||
			(block_index == context->required_zone_index && range_index == context->required_area_index))
		{
			s_candidate_block *block = &(g_scenario->candidate_zones)[block_index & 0xffff];
			if (block->structure_index == g_scenario_loaded_structure)
			{
				s_candidate_range *range = &block->ranges[range_index];
				dword flags = range->flags;
				if (in_vehicle == ((flags & k_area_vehicle_flag) != 0))
				{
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
						for (short index = range->first; *count < maximum_count && index < range->first + range->count; ++index)
						{
							s_reference reference;
							reference.entry_index = index;
							reference.block_or_type = (short)block_index;
							if (firing_position_is_eligible((s_reference_filter_view const *)context, actor_index, actor, reference))
							{
								s_reference_candidate_view *entry = (s_reference_candidate_view *)&entries[*count];
								if (firing_position_candidate_initialize(reference, (s_firing_position_candidate_view *)entry))
								{
									switch (area_type)
									{
									case _area_type_preferred:
										((s_reference_candidate_view *)&entries[*count])->is_preferred = true;
										break;
									case _area_type_search:
										((s_reference_candidate_view *)&entries[*count])->is_in_search_area = true;
										break;
									}
									((s_reference_candidate_view *)&entries[*count])->is_perch =
										(bool)(((dword)*(char *)((byte *)((s_reference_candidate_view *)&entries[*count])->location + 0xe) >> k_firing_position_perch_bit) & 1);
									((s_reference_candidate_view *)&entries[*count])->is_aerial =
										!(bool)(((dword)*(char *)((byte *)((s_reference_candidate_view *)&entries[*count])->location + 0xe) >> k_firing_position_standing_bit) & 1);
									++*count;
								}
							}
						}
						if (context && context->uses_flight_paths)
							path_collect_area_flight_points(&((s_firing_position_request *)context)->flight_point_cache,
								(short)block_index, (short)range_index);
					}
				}
			}
		}
	}
	return *count;
}

// Scores a single fallback without comparing it with others. A position outside the pathfinding
// sectors fails immediately unless the search uses flight paths.
// @retail 0x260160
bool firing_position_evaluate_fallback(long actor_index, s_firing_position_search *search, s_firing_position_candidate_view *entry)
{
	s_firing_position_candidate *position = (s_firing_position_candidate *)entry;
	s_firing_position_search_context *context = (s_firing_position_search_context *)search;
	byte *structure_bsp = (byte *)g_loaded_level_section;
	long pathfinding_count = *(long *)(structure_bsp + 0xc4);
	long *pathfinding_data = NULL;
	if (pathfinding_count > 0)
		pathfinding_data = *(long **)(structure_bsp + 0xc8);
	position->score = 0.0f;
	position->score_before_finalization = 0.0f;
	position->is_valid = true;
	position->is_flagged = false;
	if (!context->uses_flight_paths && (!pathfinding_data || position->definition->sector_index < 0 ||
		position->definition->sector_index >= *pathfinding_data))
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

struct s_squad_iterator
{
	short squad_index;
	short current;
	short next;
	short palette_index;
	word flags;
	bool flag_a;
	bool flag_b;
	bool flag_c;
	byte unknown0d[3];
	void *definition;
};

// Tells whether the areas of the actor's squad hold a firing position within radius of the point. If
// path_distance is above 0, the path there must be shorter than that. For a flying actor there must be a
// clear flight instead, from 0.1 units above the point.
// @retail 0x2601f0
bool squad_has_nearby_firing_position(long actor_index, s_path_node_position const *point, long sector, real radius, real path_distance)
{
	s_actor_view *actor = actor_get(actor_index);
	long *pathfinding = NULL;
	if (*(long *)((byte *)g_loaded_level_section + 0xc4) > 0)
		pathfinding = *(long **)((byte *)g_loaded_level_section + 0xc8);
	bool result = false;
	if (actor->squad_index != NONE &&
		((sector >= 0 && sector < *pathfinding) || actor->flying))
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
		s_squad_iterator iterator;
		squad_begin_area_search(&iterator, (short)actor->squad_index, k_all_area_types_mask, actor->vehicle_index != NONE);
		while (!result && squad_find_next_area(&iterator) != NONE)
		{
			s_candidate_block *block = &(g_scenario->candidate_zones)[(word)iterator.palette_index];
			s_candidate_range *range = &block->ranges[iterator.current];
			for (short index = range->first; index < range->first + range->count; ++index)
			{
				if (index >= 0 && index < block->count)
				{
					s_candidate_position *candidate = &block->positions[index];
					real distance_squared;
					// Points on the same object node already share a coordinate system.
					if (point->output_index == candidate->point.output_index)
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
					if (distance_squared < radius * radius)
					{
						if (actor->flying)
						{
							point3f raised;
							path_point_get_world_position(point, &raised);
							raised.z += k_flight_access_probe_height;
							if (firing_position_has_flight_access((byte *)&raised, actor->unit_index,
								(s_firing_position_source_record *)candidate, g_firing_position_none, NULL))
							{
								result = true;
								break;
							}
						}
						else if (path_distance > 0.0f)
						{
							real distance;
							path_estimate_distance(buffer, candidate->sector, (s_actor_point_target *)candidate, &distance, 0, 0);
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

// Uses the squad's target areas, or follows its orders, which can refer to another squad.
// Without a target or orders, it tries the starting zone and returns false even if it adds positions.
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
    s_squad_datum *squad = (s_squad_datum *)(g_squads->data + (*squad_reference & 0xffff) * 0x98);
    if (squad->target_object_index != NONE)
    {
        if (squad->area_count >= 0)
        {
            result = true;
            // In target_areas, entry_index is the zone and block_or_type is the area within it.
            for (short index = 0; index < squad->area_count; ++index)
                firing_position_add_area_candidates(*actor_reference, squad->target_areas[index].entry_index,
                    squad->target_areas[index].block_or_type, *entries_reference, *count_reference,
                    *maximum_reference, *search_reference, 0);
        }
    }
    else if (squad->order_index != NONE)
    {
        s_scenario_order *definition = (s_scenario_order *)(g_scenario->order_data + squad->order_index * 0x7c);
        if ((definition->low_flags & k_order_use_squad_areas_flag) && definition->area_squad_index != NONE)
        {
            result = firing_position_collect_squad_candidates(*actor_reference, definition->area_squad_index,
                *entries_reference, *count_reference, *maximum_reference, *search_reference);
        }
        else
        {
            s_actor_view *actor = actor_get(*actor_reference);
            s_candidate_range_list *list = squad->alternate_areas ? (s_candidate_range_list *)((byte *)definition + 0x5c) :
                (s_candidate_range_list *)((byte *)definition + 0x54);
            result = true;
            // Always include preferred areas (2). Include search areas (1) while the actor uses them.
            // Only omit default areas (0) if requested and the list contains a preferred area.
            short area_type_mask = 4;
            if (*((bool *)actor + 0x3f2)) area_type_mask |= 2;
            if (!*search_reference || !*((bool *)*search_reference + 0x69c)) area_type_mask |= 1;
            if ((area_type_mask & 4) && !(area_type_mask & 1))
            {
                bool found = false;
                for (short index = 0; index < list->count; ++index)
                {
                    s_squad_selection *reference = !squad->alternate_areas ?
                        &definition->areas.entries[index] :
                        &definition->alternate_areas.entries[index];
                    if (reference->unsigned_type == 2)
                    {
                        found = true;
                        break;
                    }
                }
                if (!found) area_type_mask |= 1;
            }
            if (*search_reference) *(short *)((byte *)*search_reference + 0x69e) = area_type_mask;
            for (short index = 0; index < list->count; ++index)
            {
                s_squad_selection *reference = !squad->alternate_areas ?
                    &definition->areas.entries[index] :
                    &definition->alternate_areas.entries[index];
                word type = reference->unsigned_type;
                if (area_type_mask & (1 << type))
                    firing_position_add_area_candidates(*actor_reference, reference->palette_index, reference->entry_index,
                        *entries_reference, *count_reference, *maximum_reference, *search_reference, (short)type);
            }
        }
    }
    else
    {
        short block_index = g_scenario->squads[*squad_reference & 0xffff].starting_zone;
        if (block_index != NONE)
        {
            s_candidate_block *block = &(g_scenario->candidate_zones)[(word)block_index];
            for (short index = 0; index < *(long *)((byte *)block + 0x30); ++index)
                firing_position_add_area_candidates(*actor_reference, block_index, index, *entries_reference,
                    *count_reference, *maximum_reference, *search_reference, 0);
        }
    }
    return result;
}

#include "actor_firing_position_request.h"

// Lists the positions the actor may use: those of its squad's areas, then those of its dynamic firing points.
// A squad-area search can leave the dynamic points out when the squad has a target and its areas gave some.
// @retail 0x261d20
short __stdcall firing_position_collect_candidates(long actor_index, s_firing_position_candidate_view *entries, long maximum_count,
	s_firing_position_request const *request)
{
	s_actor_view *actor = actor_get(actor_index);
	long count = 0;
	if (actor->squad_index != NONE)
		firing_position_collect_squad_candidates(actor_index, actor->squad_index, entries, (short *)&count,
			maximum_count, (s_firing_position_search *)request);
	long list_index = actor->location_record_index;
	if (list_index != NONE)
	{
		if (request && request->type == _firing_position_search_squad_area && actor->squad_index != NONE && (short)count > 0)
		{
			s_squad_datum *squad = squad_get(actor->squad_index);
			short order_index = squad->order_index;
			if (order_index != NONE && !actor->is_awaiting_squad)
			{
				s_scenario_order *definition = (s_scenario_order *)(g_scenario->order_data + order_index * (long)sizeof(s_scenario_order));
				dword flags = definition->flags;
				if (((flags & k_order_target_player_flag) ||
					((flags & k_order_use_squad_areas_flag) && definition->area_squad_index != NONE)) &&
					squad->target_object_index != NONE)
					goto done;
			}
		}
		byte *list = g_ai_dynamic_firing_points->data + (list_index & 0xffff) * k_dynamic_firing_points_record_size;
		for (short index = 0; index < *(short *)(list + 8) && (short)count < maximum_count; ++index)
		{
			s_reference reference = { index, (word)(list_index | k_dynamic_firing_position_flag) };
			if (firing_position_is_eligible((s_reference_filter_view const *)request, actor_index, actor, reference) &&
				firing_position_candidate_initialize(reference, &entries[(short)count]))
			{
				if (*(short *)(list + 2) == _dynamic_firing_points_cover)
					entries[(short)count].cover_side = ((short *)(list + 0x444))[index];
				++count;
			}
		}
	}
done:
	return count;
}

#include "props.h"
#include "ai_clumps.h"
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};

// Sets up the target, movement limits and lines of fire used to score positions. The default travel
// limit is 80 units for positive steering modes, 30 for flying actors and 15 otherwise.
// A squad-area search has no target; otherwise an explicit point takes priority over the threat (for retreat) or target.
// @retail 0x261510
void __stdcall firing_position_search_prepare(long actor_index, s_firing_position_request const *request)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_request *parameters = (s_firing_position_request *)request;
	s_firing_position_search_context *context = (s_firing_position_search_context *)request;

	if (actor->steering_mode > _actor_steer_unit)
		context->travel_score_range = k_vehicle_driver_travel_score_range;
	else if (actor->is_flying)
		context->travel_score_range = k_flying_travel_score_range;
	else
		context->travel_score_range = k_ground_travel_score_range;
	if (parameters->maximum_distance == 0.0f)
		parameters->maximum_distance = context->travel_score_range;

	point3f *origin = (point3f *)context->flight_origin;
	long unit_index = actor->vehicle_index;
	if (unit_index == NONE)
		unit_index = actor->unit_index;
	ai_object_get_position(unit_index, origin);

	parameters->needs_target_path = parameters->type == _firing_position_search_search ||
		parameters->type == _firing_position_search_after_search ||
		parameters->type == _firing_position_search_inspection;
	parameters->has_point = false;
	if (parameters->type == _firing_position_search_squad_area)
		parameters->has_point = false;
	else if (parameters->explicit_point_flag)
	{
		parameters->point = parameters->explicit_point;
		memcpy(parameters->location, &parameters->explicit_location.point, sizeof(s_path_node_position));
		parameters->node_index = parameters->explicit_location.sector_index;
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
		long prop_ref_index;
		if (parameters->type == _firing_position_search_retreat)
			prop_ref_index = actor->threat_prop_ref_index;
		else
			prop_ref_index = actor->prop_ref_index;
		if (prop_ref_index != NONE)
		{
			s_prop_node *node = (s_prop_node *)prop_node_get(prop_ref_index);
			s_actor_object_observation *state = prop_state_get_from_ref(node);
#pragma inline_depth(0)
			s_prop_tracking_view *tracking = prop_view_get_from_node(node);
#pragma inline_depth()
			s_slot_object_view *object = object_get(node->object_index);
			prop_update_path_location(prop_ref_index);
			parameters->has_point = true;
			parameters->point = state->position;
			memcpy(parameters->location, &state->path_point, sizeof(s_path_node_position));
			parameters->node_index = state->sector_index;
			parameters->target_cluster_index = state->location.cluster_index;
			context->target_distance = node->distance;
			parameters->prop_ref_index = prop_ref_index;
			parameters->target_aim_origin = state->sight_point;
			parameters->target_root_index = NONE;
			long root;
			if (object->type != _object_kind_biped || (root = object->parent_index) == NONE)
				root = node->object_index;
			parameters->target_root_index = object_get_root(root);
			// For an unseen biped or vehicle, cover searches can test visibility at its last known location.
			// The search point itself stays at the observed position.
			if (parameters->type == _firing_position_search_cover && ((1 << object->type) & k_object_unit_mask) &&
				node->visual_detection_level < _detection_faint && tracking && tracking->last_seen_time >= 0)
			{
				point3f point;
				path_point_get_world_position((s_path_node_position *)tracking->last_seen_position, &point);
				actor_predict_aim_origin(node->object_index, _aim_origin_standing, &point, NULL, NULL, &parameters->visibility_point);
				long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0, &parameters->visibility_point);
				if (leaf != NONE)
					parameters->target_cluster_index = *(short *)(*(byte **)((byte *)g_loaded_level_section + 0x30) + leaf * 8);
			}
			else
				parameters->visibility_point = state->torso_marker_point;
			s_character_vitality_settings *definition = (s_character_vitality_settings *)character_vitality_settings_get(actor->character_index);
			context->character_minimum_range = 0.0f;
			if (definition)
				context->character_minimum_range = definition->minimum_range;
			if (node->state >= _prop_remembered && !context->has_preferred_direction)
			{
				context->has_preferred_direction = true;
				context->preferred_direction = tracking->search_direction;
			}
			context->allows_blocked_views = parameters->type == _firing_position_search_squad_area || parameters->type == _firing_position_search_avoid_hazard;
		}
	}
	if (parameters->has_point &&
		(parameters->type == _firing_position_search_combat || parameters->type == _firing_position_search_inspection ||
			parameters->type == _firing_position_search_cover || parameters->type == _firing_position_search_avoid_hazard))
		parameters->needs_direct_target_direction = true;

	byte *weapon = (byte *)actor_get_current_weapon_settings(actor_index);
	if (weapon)
	{
		vector3f *direction = (vector3f *)(weapon + 0x60);
		if (length_sq3f(direction) > k_minimum_aim_offset_squared)
		{
			context->weapon_aim_offset[0] = 1;
			*(vector3f *)((byte *)parameters + 0x600) = *direction;
			goto weapon_done;
		}
	}
	context->weapon_aim_offset[0] = 0;

weapon_done:
	if (actor->hazard_type > 0)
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

	// A flying actor uses flight paths. A perched actor can also need them to take off.
	((byte *)parameters)[0x56] |= actor->is_flying;
	byte *movement = (byte *)character_movement_settings_get(actor->character_index);
	if (movement)
	{
		dword flags = *(dword *)movement;
		if (flags & k_movement_flight_flag)
		{
			parameters->allows_perches &= (byte)((flags >> k_movement_perch_bit) & 1);
			if (parameters->allows_perches)
				parameters->checks_perch_flight = true;
			parameters->can_fly_without_landing = true;
		}
		else
			parameters->allows_perches = 0;
		if (unit_action_get_pose_mode(actor->unit_index).value == _unit_pose_perch)
		{
			byte *definition = (byte *)character_general_settings_get(actor->character_index);
			if (definition && !(definition[0] & k_character_flying_flag) && (movement[0] & k_movement_flight_flag))
				((byte *)parameters)[0x56] = 1;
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
	// At alert state 5 or higher, these searches in a clump of two or more can avoid up to 32
	// lines of fire from friendly players and other clump members.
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
			s_prop_node *node;
			actor_prop_iterator_begin(actor_index, &iterator);
			while (context->line_count < k_maximum_firing_lines && (node = (s_prop_node *)actor_advance_contact_walk(&iterator)) != NULL)
			{
				s_actor_object_observation *state = prop_state_get_from_ref(node);
				s_ai_prop *prop = prop_get(node->prop_index);
				vector3f direction;
				if (node->state >= _prop_perceived && !state->has_depleted_body &&
					!prop->is_hostile && prop->is_player_controlled &&
					prop_get_firing_direction(actor_index, iterator.index, &direction))
				{
					context->lines[context->line_count].type = _firing_line_friendly_player;
					context->lines[context->line_count].point = state->position;
					context->lines[context->line_count].direction = direction;
					++context->line_count;
					++context->firing_line_count;
				}
			}
			long group_index = actor->clump_index;
			if (group_index != NONE)
			{
				s_clump_member_iterator members;
				s_actor_view *member;
				members.next_index = clump_get_by_index(group_index)->first_actor_index;
				members.index = NONE;
				while (context->line_count < k_maximum_firing_lines && (member = clump_next_member(&members)) != NULL)
				{
					vector3f direction;
					if (member != actor && actor_get_firing_direction(members.index, &direction))
					{
						context->lines[context->line_count].type = _firing_line_clump_ally;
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
