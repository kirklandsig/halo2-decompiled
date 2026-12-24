// @flags /O2 /arch:SSE /Gr
/* FIRING_POSITION_SELECTION.CPP: scoring an actor's candidate positions and choosing the
   reference to follow */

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

bool firing_position_evaluate_fallback(long actor_index, s_prop_search *search, s_firing_position_candidate_view *entry);
#include "props.h"
#include <string.h>
typedef bool (__stdcall *t_reference_compare)(long, long, const void *);
#include "array_sort.h"
bool __stdcall firing_position_is_ranked_lower(long a, long b, void *unused);
void __stdcall firing_position_classify_visibility(long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);
void path_source_assign_origin(s_path_source *source, s_path_node_position const *point, long node_index);
void path_source_configure_influence(s_path_source *source, point3f const *point, real radius, long object_index, real weight, bool unknown);

struct firing_position_post_evaluator
{
	short flags;
	bool (__stdcall *proc)(long, s_firing_position_search_context *, s_firing_position_candidate *);
};
extern firing_position_post_evaluator g_firing_position_post_evaluator_table[];
extern s_firing_position_candidate *g_firing_position_candidate_table;
short g_firing_position_candidate_count;

struct s_reference_candidate_view;
struct s_reference_direction_request;
real vector3f_normalize_get_length(vector3f *vector);
void firing_position_measure_target_offset(s_reference_candidate_view *entry, s_reference_direction_request const *request);
void firing_position_score_candidates(long actor_index, short count, s_firing_position_search_context *context, s_firing_position_candidate *position);
bool firing_position_finalize_candidate(long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);
long character_movement_settings_get(long index);
long firing_position_lookup_claimant(s_reference reference);
real point_to_segment_distance_squared(point3f const *b, point3f const *a, vector3f const *d);

// Picks the best valid firing position, with an optional random fallback if none are in range.
// @retail 0x260670
s_reference __stdcall firing_position_select_best_candidate(long actor_index, s_firing_position_request const *request,
	s_firing_position_candidate_view *entries_argument, short count, s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *path_found)
{
	s_firing_position_search_context *context = (s_firing_position_search_context *)request;
	s_firing_position_candidate *entries = (s_firing_position_candidate *)entries_argument;
	s_actor_view *actor = actor_get(actor_index);
	s_reference result = g_firing_position_none;
	bool close_enough = false;
	bool reachable = false;
	short best_index = NONE;
	real best_score = 0.0f;

	*path_found = false;
	g_ai_shared_state->unknown03[0] = true;
	if (count == 0)
	{
		s_actor_view *actor_again = actor_get(actor_index);
		actor_again->unknown3fe = 3;
		s_reference_entry *history = actor_again->unknown400;
		for (short i = 0; i < 4; i++, history++)
			history->reference = g_firing_position_none;
		return g_firing_position_none;
	}

	if (request->has_point && request->unknown053)
	{
		if (request->unknown056)
		{
			for (short i = 0; i < count; i++)
				firing_position_measure_target_offset((s_reference_candidate_view *)&entries[i], (s_reference_direction_request const *)request);
		}
		else if (request->node_index != NONE)
		{
			s_path_source source;
			s_path_settings settings;

			path_source_initialize(&source, ((s_path_radius_block *)character_movement_settings_get(actor->unknown054))->radius, actor->unknown3e4[0], NONE, 0.0f);
			path_source_assign_origin(&source, (s_path_node_position const *)request->location, request->node_index);
			source.unknown45 = true;
			source.unknown48 = 20.0f;
			actor_build_path_settings(actor_index, &settings);
			s_path_search_state *point_path = (s_path_search_state *)ai_scratch_buffer_get();
			path_search_initialize(point_path, NULL, &settings, &source, 0);
			path_search_run((byte *)point_path);
			for (short i = 0; i < count; i++)
			{
				s_firing_position_candidate *entry = &entries[i];
				if ((entry->unknown58 && request->unknown05a) || (entry->unknown59 && request->unknown058))
					firing_position_measure_target_offset((s_reference_candidate_view *)entry, (s_reference_direction_request const *)request);
				else
					path_estimate_distance((byte *)point_path, entry->definition->unknown14, (s_actor_point_target const *)entry->definition,
						&entry->unknown28, 0, request->unknown054 ? (long)&entry->unknown34 : 0);
			}
			ai_scratch_buffer_release((byte *)point_path);
		}
	}
	else if (request->unknown054)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *entry = &entries[i];
			vector3d_from_points3d(&request->point, &entry->position, &entry->unknown34);
			vector3f_normalize_get_length(&entry->unknown34);
		}
	}

	if (request->unknown055)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *entry = &entries[i];
			vector3d_from_points3d(&request->point, &entry->position, &entry->unknown40);
			normalize3d(&entry->unknown40);
		}
	}

	if (!request->unknown056)
	{
		s_path_source source;
		s_path_settings settings;

		actor_initialize_path_source(actor_index, &source);
		source.unknown45 = true;
		source.unknown48 = request->maximum_distance;
		if (request->unknown046 && request->has_point)
		{
			long object_index = NONE;
			if (request->prop_index != NONE)
				object_index = prop_node_get(request->prop_index)->object_index;
			path_source_configure_influence(&source, &request->point, request->attractor_radius, object_index, request->pull_weight, !request->unknown050);
		}
		else if (actor->unknown358 > 0)
		{
			path_source_configure_influence(&source, &actor->unknown370, actor->unknown36c, actor->unknown360, 10.0f, true);
		}
		actor_build_path_settings(actor_index, &settings);
		path_search_initialize((s_path_search_state *)scratch, NULL, &settings, &source, 0);
		if (path_search_run(scratch))
			*path_found = true;
	}

	short index = 0;
	while (index < count)
	{
		vector3f delta;

		if (request->has_point)
		{
			vector3f offset;
			vector3d_from_points3d(&request->point, &entries[index].position, &offset);
			entries[index].unknown30 = length_sq3f(&offset);
		}
		vector3d_from_points3d(&actor->position, &entries[index].position, &delta);
		if (length_sq3f(&delta) < request->maximum_distance * request->maximum_distance)
		{
			if (!request->unknown056 && !(entries[index].unknown58 && request->unknown05a) && !(entries[index].unknown59 && request->unknown058))
			{
				path_estimate_distance(scratch, entries[index].definition->unknown14, (s_actor_point_target const *)entries[index].definition,
					&entries[index].unknown18, (long)&entries[index].unknown2c, request->unknown051 ? (long)&entries[index].unknown1c : 0);
			}
			else
			{
				real closest_squared = point_to_segment_distance_squared(&request->point, &actor->position, &delta);
				entries[index].unknown2c = (real)sqrt(closest_squared);
				entries[index].unknown18 = normalize3d(&delta);
				if (request->unknown051)
					entries[index].unknown1c = delta;
			}
		}
		if (request->maximum_distance > entries[index].unknown18)
		{
			close_enough = true;
		}
		else
		{
			entries[index].unknown4c = false;
			if (FLT_MAX > entries[index].unknown18)
				reachable = true;
		}
		index++;
	}

	if (!close_enough && !reachable && !request->unknown056 && !actor->unknown264 &&
		(actor->unknown27c.unknown10 == NONE || (*path_found && count > 0 && ((s_path_search_state *)scratch)->unknownae < 8)))
		actor->unknown5e8++;
	else
		actor->unknown5e8 = 0;

	if (request->unknown015 && !close_enough)
	{
		best_index = random_index(&g_random_seeds->unknown0, count);
		*path_found = false;
		s_actor_view *actor_again = actor_get(actor_index);
		actor_again->unknown3fe = 3;
		s_reference_entry *history = actor_again->unknown400;
		for (short i = 0; i < 4; i++, history++)
			history->reference = g_firing_position_none;
		if (!firing_position_evaluate_fallback(actor_index, (s_prop_search *)request, (s_firing_position_candidate_view *)&entries[best_index]))
			best_index = NONE;
	}
	else
	{
		long order[0x200];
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
		sorter.sort_4byte(order, count, (t_sort_4byte_compare_function)firing_position_is_ranked_lower, NULL);
		bool can_stop = true;
		context->unknown680 = 0.0f;
		firing_position_post_evaluator *evaluator = g_firing_position_post_evaluator_table;
		while (can_stop && evaluator->proc)
		{
			if ((1 << context->type) & evaluator->flags)
				can_stop = evaluator->proc(actor_index, context, NULL);
			evaluator++;
		}
		context->can_stop = can_stop;
		short rank = 0;
		if (count <= 0)
			return result;
		do
		{
			short entry_index = (short)order[rank];
			s_firing_position_candidate *entry = &entries[entry_index];
			if (!entry->unknown4c)
				break;
			if (context->can_stop && best_score >= entry->score + context->unknown680)
				break;
			if (request->has_point)
				firing_position_classify_visibility(actor_index, context, entry);
			entry->unknown50 = entry->score;
			if (firing_position_finalize_candidate(actor_index, context, entry) && entry->score > best_score)
			{
				best_index = entry_index;
				best_score = entry->score;
			}
		} while (++rank < count);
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
	if (actor->unknown3f2 && !actor->unknown220 && !entries[best_index].unknown5b)
		actor->unknown3f2 = false;
	if (!request->unknown056)
		return result;

	s_path_source source;
	actor_initialize_path_source(actor_index, &source);
	path_search_initialize((s_path_search_state *)scratch, NULL, NULL, &source, 0);
	memcpy(((s_path_search_state *)scratch)->unknown140d4, request->history, sizeof(request->history));
	*path_found = true;
	return result;
}
