// @flags /O2 /arch:SSE /Gr
/* UNKNOWN_260670.CPP: scoring an actor's candidate positions and choosing the
   reference to follow */

#include "unknown_11c920.h"
#include "globals.h"
#include "slot_handler.h"
#include "unknown_0259a0.h"
#include "unknown_0259d0.h"
#include "vector_products.h"
#include "normalize3d.h"
#include "unknown_2626b0.h"
#include <float.h>
#include "unknown_25fc30.h"
#include "unknown_2605d0.h"
#include "unknown_20fe20.h"
#include "path.h"

bool function_260160(long actor_index, s_prop_search *search, s_261d20_entry *entry);
#include "props.h"
#include <string.h>
typedef bool (__stdcall *t_reference_compare)(long, long, const void *);
#include "array_sort.h"
bool __stdcall function_2600e0(long a, long b, void *unused);
void __stdcall function_25f7b0(long actor_index, s_type_967e20 *context, s_type_b36ac5 *position);
void function_270590(s_path_source *source, s_type_c3b527 const *point, long node_index);
void function_2705c0(s_path_source *source, point3f const *point, real radius, long object_index, real weight, bool unknown);

struct firing_position_post_evaluator
{
	short flags;
	bool (__stdcall *proc)(long, s_type_967e20 *, s_type_b36ac5 *);
};
extern firing_position_post_evaluator g_44adf0[];
extern s_type_b36ac5 *g_51eca0;
short g_51ec9c;

struct s_reference_candidate_view;
struct s_reference_direction_request;
real function_30bf0(vector3f *vector);
void function_260530(s_reference_candidate_view *entry, s_reference_direction_request const *request);
void function_260060(long actor_index, short count, s_type_967e20 *context, s_type_b36ac5 *position);
bool function_2600a0(long actor_index, s_type_967e20 *context, s_type_b36ac5 *position);
long function_1e4a50(long index);
long function_262a30(s_reference reference);
real function_11e000(point3f const *b, point3f const *a, vector3f const *d);

// @retail 0x260670
s_reference __stdcall function_260670(long actor_index, s_2605d0_request const *request,
	s_261d20_entry *entries_argument, short count, s_261d20_entry *reported_entry, long *reported_owner, byte *scratch, bool *path_found)
{
	s_type_967e20 *context = (s_type_967e20 *)request;
	s_type_b36ac5 *entries = (s_type_b36ac5 *)entries_argument;
	s_actor_view *actor = actor_get(actor_index);
	s_reference result = g_470fa0;
	bool close_enough = false;
	bool reachable = false;
	short best_index = NONE;
	real best_score = 0.0f;

	*path_found = false;
	g_4f55d0->unknown03[0] = true;
	if (count == 0)
	{
		s_actor_view *actor_again = actor_get(actor_index);
		actor_again->unknown3fe = 3;
		s_reference_entry *history = actor_again->unknown400;
		for (short i = 0; i < 4; i++, history++)
			history->reference = g_470fa0;
		return g_470fa0;
	}

	if (request->has_point && request->unknown053)
	{
		if (request->unknown056)
		{
			for (short i = 0; i < count; i++)
				function_260530((s_reference_candidate_view *)&entries[i], (s_reference_direction_request const *)request);
		}
		else if (request->node_index != NONE)
		{
			s_path_source source;
			s_path_settings settings;

			path_source_initialize(&source, ((s_path_radius_block *)function_1e4a50(actor->unknown054))->radius, actor->unknown3e4[0], NONE, 0.0f);
			function_270590(&source, (s_type_c3b527 const *)request->location, request->node_index);
			source.unknown45 = true;
			source.unknown48 = 20.0f;
			function_1f9240(actor_index, &settings);
			s_type_f17a25 *point_path = (s_type_f17a25 *)ai_scratch_buffer_get();
			function_271300(point_path, NULL, &settings, &source, 0);
			function_2715a0((byte *)point_path);
			for (short i = 0; i < count; i++)
			{
				s_type_b36ac5 *entry = &entries[i];
				if ((entry->unknown58 && request->unknown05a) || (entry->unknown59 && request->unknown058))
					function_260530((s_reference_candidate_view *)entry, (s_reference_direction_request const *)request);
				else
					function_270750((byte *)point_path, entry->definition->unknown14, (s_actor_point_target const *)entry->definition,
						&entry->unknown28, 0, request->unknown054 ? (long)&entry->unknown34 : 0);
			}
			ai_scratch_buffer_release((byte *)point_path);
		}
	}
	else if (request->unknown054)
	{
		for (short i = 0; i < count; i++)
		{
			s_type_b36ac5 *entry = &entries[i];
			vector3d_from_points3d(&request->point, &entry->position, &entry->unknown34);
			function_30bf0(&entry->unknown34);
		}
	}

	if (request->unknown055)
	{
		for (short i = 0; i < count; i++)
		{
			s_type_b36ac5 *entry = &entries[i];
			vector3d_from_points3d(&request->point, &entry->position, &entry->unknown40);
			normalize3d(&entry->unknown40);
		}
	}

	if (!request->unknown056)
	{
		s_path_source source;
		s_path_settings settings;

		function_1f90f0(actor_index, &source);
		source.unknown45 = true;
		source.unknown48 = request->maximum_distance;
		if (request->unknown046 && request->has_point)
		{
			long object_index = NONE;
			if (request->prop_index != NONE)
				object_index = prop_node_get(request->prop_index)->object_index;
			function_2705c0(&source, &request->point, request->attractor_radius, object_index, request->pull_weight, !request->unknown050);
		}
		else if (actor->unknown358 > 0)
		{
			function_2705c0(&source, &actor->unknown370, actor->unknown36c, actor->unknown360, 10.0f, true);
		}
		function_1f9240(actor_index, &settings);
		function_271300((s_type_f17a25 *)scratch, NULL, &settings, &source, 0);
		if (function_2715a0(scratch))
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
				function_270750(scratch, entries[index].definition->unknown14, (s_actor_point_target const *)entries[index].definition,
					&entries[index].unknown18, (long)&entries[index].unknown2c, request->unknown051 ? (long)&entries[index].unknown1c : 0);
			}
			else
			{
				real closest_squared = function_11e000(&request->point, &actor->position, &delta);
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
		(actor->unknown27c.unknown10 == NONE || (*path_found && count > 0 && ((s_type_f17a25 *)scratch)->unknownae < 8)))
		actor->unknown5e8++;
	else
		actor->unknown5e8 = 0;

	if (request->unknown015 && !close_enough)
	{
		best_index = random_index(&g_4e7408->unknown0, count);
		*path_found = false;
		s_actor_view *actor_again = actor_get(actor_index);
		actor_again->unknown3fe = 3;
		s_reference_entry *history = actor_again->unknown400;
		for (short i = 0; i < 4; i++, history++)
			history->reference = g_470fa0;
		if (!function_260160(actor_index, (s_prop_search *)request, (s_261d20_entry *)&entries[best_index]))
			best_index = NONE;
	}
	else
	{
		long order[0x200];
		c_array_sorter sorter;

		function_260060(actor_index, count, context, entries);
		short position = 0;
		while (position < count)
		{
			order[position] = position;
			position++;
		}
		g_51ec9c = count;
		g_51eca0 = entries;
		sorter.sort_4byte(order, count, (t_sort_4byte_compare_function)function_2600e0, NULL);
		bool can_stop = true;
		context->unknown680 = 0.0f;
		firing_position_post_evaluator *evaluator = g_44adf0;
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
			s_type_b36ac5 *entry = &entries[entry_index];
			if (!entry->unknown4c)
				break;
			if (context->can_stop && best_score >= entry->score + context->unknown680)
				break;
			if (request->has_point)
				function_25f7b0(actor_index, context, entry);
			entry->unknown50 = entry->score;
			if (function_2600a0(actor_index, context, entry) && entry->score > best_score)
			{
				best_index = entry_index;
				best_score = entry->score;
			}
		} while (++rank < count);
	}

	if (best_index == NONE)
		return result;

	if (reported_entry)
		*reported_entry = *(s_261d20_entry *)&entries[best_index];
	result = entries[best_index].reference;
	if (reported_owner)
	{
		long owner = function_262a30(result);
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
	function_1f90f0(actor_index, &source);
	function_271300((s_type_f17a25 *)scratch, NULL, NULL, &source, 0);
	memcpy(((s_type_f17a25 *)scratch)->unknown140d4, request->history, sizeof(request->history));
	*path_found = true;
	return result;
}
