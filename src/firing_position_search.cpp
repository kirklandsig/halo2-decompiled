// @flags /O2 /arch:SSE /Gr
/* FIRING_POSITION_SEARCH.CPP: choosing a reference for an actor to follow, falling
   back to the one it already follows */

#include "base_definitions.h"
#include "globals.h"
#include "slot_handler.h"
#include "actor_shared_records.h"
#include "firing_position_ownership.h"
#include <float.h>
#include "firing_position_scoring.h"

bool firing_position_candidate_initialize(s_reference reference, s_firing_position_candidate_view *entry);
__declspec(noinline) bool firing_position_evaluate_fallback(long actor_index, s_prop_search *search, s_firing_position_candidate_view *entry);
struct s_reference_filter_view;
bool firing_position_is_eligible(s_reference_filter_view const *filter, long actor_index, s_actor_view *actor, s_reference reference);
void __stdcall firing_position_search_prepare(long actor_index, s_firing_position_request const *request);
s_reference __stdcall firing_position_select_best_candidate(long actor_index, s_firing_position_request const *request,
	s_firing_position_candidate_view *entries, short count, s_firing_position_candidate_view *reported_entry, long *reported_owner, byte *scratch, bool *has_path);
byte *ai_scratch_buffer_get();
void ai_scratch_buffer_release(byte *buffer);

// Tests whether a given firing position passes the filters and scoring rules for the actor.
// @retail 0x2613d0
bool firing_position_is_suitable(long actor_index, s_reference reference, s_prop_search *search)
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
			struct { s_firing_position_candidate_view entry; byte output[0x78]; } evaluation;
			s_firing_position_candidate_view &entry = evaluation.entry;
			if (firing_position_candidate_initialize(reference, &entry))
			{
				byte *candidate = (byte *)&entry;
				if (reference.unknown2 & 0x8000)
					*(short *)(candidate + 0x5c) = *(short *)(g_ai_dynamic_firing_points->data +
						(reference.unknown2 & 0x7fff) * 0x484 + reference.unknown0 * 2 + 0x444);
				else
				{
					dword flags = (dword)(long)(short)definition->flags;
					candidate[0x5a] = 1;
					candidate[0x58] = (byte)((flags >> 5) & 1);
					candidate[0x59] = (byte)(~(flags >> 6) & 1);
				}
				byte *scratch = ai_scratch_buffer_get();
				long reported_entry;
				bool path_found;
				s_reference selected = firing_position_select_best_candidate(actor_index, request, &entry, 1,
					(s_firing_position_candidate_view *)evaluation.output, &reported_entry, scratch, &path_found);
				if (REFERENCE_EQUAL(selected, reference))
					result = true;
				ai_scratch_buffer_release(scratch);
			}
		}
	}
	return result;
}

/* the request as firing_position_search_with_fallback reads it */
struct s_prop_search_request_view
{
	byte unknown000[0x15];
	bool unknown015;
	byte unknown016[0x618 - 0x16];
	bool unknown618;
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

// Searches for a firing position and falls back to the current one when the actor can keep it.
// @retail 0x261280
s_reference firing_position_search_with_fallback(s_prop_search *search, long actor_index, s_firing_position_candidate_view *entry, long *b, byte *buffer, bool *c)
{
	s_actor_view *actor = actor_get(actor_index);
	s_prop_search_request_view *request = (s_prop_search_request_view *)search;
	s_reference reference;

	if (!REFERENCE_EQUAL(actor->unknown418, g_firing_position_none) && actor->unknown3f0)
	{
		request->unknown015 = false;
	}
	else
	{
		request->unknown015 = true;
	}
	reference = actor_find_firing_position(actor_index, (s_firing_position_request const *)search, entry, b, buffer, c);
	if (REFERENCE_EQUAL(reference, g_firing_position_none) && !REFERENCE_EQUAL(actor->unknown418, g_firing_position_none) && actor->unknown3f0)
	{
		reference = actor->unknown418;
		if (entry && firing_position_resolve_reference(reference) && firing_position_candidate_initialize(reference, entry))
		{
			if (request->unknown618)
			{
				entry->distance_squared = point_distance_squared_ordered(&request->point, &entry->point);
			}
			else
			{
				entry->distance_squared = 0.0f;
			}
			if (!firing_position_evaluate_fallback(actor_index, search, entry))
			{
				reference = g_firing_position_none;
			}
		}
		*b = NONE;
		*c = false;
	}
	return reference;
}


struct s_reference_candidate_view
{
	s_path_node_position *location;
	s_reference reference;
	short field08;
	byte unknown0a[2];
	point3f point;
	real distance18;
	vector3f vector1c;
	real distance28;
	real distance2c;
	real distance_squared;
	vector3f vector34;
	vector3f vector40;
	bool flag4c;
	bool flag4d;
	byte unknown4e[2];
	real value50;
	real value54;
	bool flag58;
	bool flag59;
	bool flag5a;
	bool flag5b;
	short field5c;
	byte unknown5e[0x78 - 0x5e];
};

// Resolves a firing position, stores its world point and initializes its distances, flags and scores.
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
		candidate->field08 = 0;
		candidate->distance18 = FLT_MAX;
		candidate->vector1c = *g_real_math_zero_vector3d;
		candidate->distance28 = FLT_MAX;
		candidate->vector40 = *g_real_math_zero_vector3d;
		candidate->distance2c = FLT_MAX;
		candidate->vector34 = *g_real_math_zero_vector3d;
		candidate->distance_squared = 0.0f;
		candidate->value50 = 0.0f;
		candidate->value54 = 0.0f;
		candidate->flag4c = true;
		candidate->flag4d = false;
		candidate->flag5b = false;
		candidate->flag5a = false;
		candidate->flag58 = false;
		candidate->flag59 = false;
		candidate->field5c = 0;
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

real vector3f_normalize_get_length(vector3f *vector);

// Stores the distance and optional direction from the target to a candidate less than 20 units away.
// @retail 0x260530
void firing_position_measure_target_offset(s_reference_candidate_view *entry, s_reference_direction_request const *request)
{
	vector3f delta;
	vector3d_from_points3d(&request->point, &entry->point, &delta);
	if (length_sq3f(&delta) < 400.0f)
	{
		entry->distance28 = vector3f_normalize_get_length(&delta);
		if (request->has_direction)
			entry->vector34 = delta;
	}
}


long firing_position_lookup_claimant(s_reference reference);

struct s_reference_filter_view
{
	byte unknown00[0x56];
	bool allow_a;
	bool require_flag;
	bool allow_b;
	bool allow_any;
};

// Checks the requested position flags and whether the actor can take the position from its current owner.
// @retail 0x2623a0
bool firing_position_is_eligible(s_reference_filter_view const *filter, long actor_index, s_actor_view *actor, s_reference reference)
{
	bool result = true;
	if (filter)
	{
		s_firing_position_source_record *entry = (s_firing_position_source_record *)firing_position_resolve_reference(reference);
		if (entry && (filter->allow_a || filter->allow_b ||
			(entry->unknown14 != NONE && (entry->flags0e & 0x60))))
		{
			bool flag = (entry->flags0e & 0x20) != 0;
			if (filter->require_flag)
				result = flag;
			else if (filter->allow_any)
				result = true;
			else
				result = !flag;
		}
		else
			result = false;
		if (result)
		{
			long other_index = firing_position_lookup_claimant(reference);
			if (other_index != actor_index && other_index != NONE)
			{
				s_actor_view *other = actor_get(other_index);
				if (other->unknown024 == actor->unknown024)
				{
					point3f point;
					path_point_get_world_position((s_path_node_position *)entry, &point);
					real distance = distance3d((point3f *)((byte *)other + 0x238), &point);
					if (distance < 1.0f || distance3d((point3f *)((byte *)actor + 0x238), &point) * 2.0f > distance)
						result = false;
				}
				else
					result = false;
			}
		}
	}
	return result;
}

struct s_candidate_range
{
    byte unknown00[0x20];
    dword flags;
    byte unknown24[0x38 - 0x24];
    short first;
    short count;
    byte unknown3c[0x88 - 0x3c];
};

struct s_candidate_block
{
    byte unknown00[0x24];
    short structure_index;
    byte unknown26[0xe];
    s_candidate_range *ranges;
};

struct s_flight_point_list;
void path_collect_area_flight_points(s_flight_point_list *list, short block_index, short range_index);

// Appends eligible firing positions from one area in the active structure and records visits when requested.
// @retail 0x262180
short __stdcall firing_position_add_area_candidates(long actor_index, long block_index, long range_index,
    s_firing_position_candidate_view *entries, short *count, long maximum_count, s_prop_search *search, short type)
{
    s_actor_view *actor = actor_get(actor_index);
    bool special = actor->unknown26c != NONE;
    if (block_index != NONE && range_index != NONE)
    {
        s_firing_position_search_context *context = (s_firing_position_search_context *)search;
        if (!context || !context->unknown68c ||
            (block_index == context->unknown68e && range_index == context->unknown690))
        {
            s_candidate_block *block = &(*(s_candidate_block **)((byte *)g_scenario + 0x16c))[block_index & 0xffff];
            if (block->structure_index == g_scenario_loaded_structure)
            {
                s_candidate_range *range = &block->ranges[range_index];
                dword flags = range->flags;
                if (special == ((flags & 1) != 0))
                {
                    bool allowed = (bool)((flags >> 1) & 1);
                    bool searchable = true;
                    if (context)
                    {
                        if (special)
                            searchable = !allowed;
                        else if (context->unknown57)
                            searchable = allowed;
                        else if (!context->unknown59)
                            searchable = !allowed;
                    }
                    if (searchable)
                    {
                        for (short index = range->first; *count < maximum_count && index < range->first + range->count; ++index)
                        {
                            s_reference reference;
                            reference.unknown0 = index;
                            reference.unknown2 = (short)block_index;
                            if (firing_position_is_eligible((s_reference_filter_view const *)context, actor_index, actor, reference))
                            {
                                s_reference_candidate_view *entry = (s_reference_candidate_view *)&entries[*count];
                                if (firing_position_candidate_initialize(reference, (s_firing_position_candidate_view *)entry))
                                {
                                    switch (type)
                                    {
                                    case 2: ((s_reference_candidate_view *)&entries[*count])->flag5a = true; break;
                                    case 1: ((s_reference_candidate_view *)&entries[*count])->flag5b = true; break;
                                    }
                                    ((s_reference_candidate_view *)&entries[*count])->flag58 =
                                        (bool)(((dword)*(char *)((byte *)((s_reference_candidate_view *)&entries[*count])->location + 0xe) >> 5) & 1);
                                    ((s_reference_candidate_view *)&entries[*count])->flag59 =
                                        !(bool)(((dword)*(char *)((byte *)((s_reference_candidate_view *)&entries[*count])->location + 0xe) >> 6) & 1);
                                    ++*count;
                                }
                            }
                        }
                        if (context && context->unknown56)
                            path_collect_area_flight_points((s_flight_point_list *)((byte *)context + 0x6a0), (short)block_index, (short)range_index);
                    }
                }
            }
        }
    }
    return *count;
}

void firing_position_score_candidates(long actor_index, short mode, s_firing_position_search_context *context, s_firing_position_candidate *position);
bool firing_position_finalize_candidate(long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);
void __stdcall firing_position_classify_visibility(long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);

// Checks the sector, scores one fallback position and tests visibility when the search has a target.
// @retail 0x260160
bool firing_position_evaluate_fallback(long actor_index, s_prop_search *search, s_firing_position_candidate_view *entry)
{
    s_firing_position_candidate *position = (s_firing_position_candidate *)entry;
    s_firing_position_search_context *context = (s_firing_position_search_context *)search;
    byte *header = (byte *)g_loaded_level_section;
    long count = *(long *)(header + 0xc4);
    long *data = NULL;
    if (count > 0)
        data = *(long **)(header + 0xc8);
    position->score = 0.0f;
    position->unknown50 = 0.0f;
    position->unknown4c = true;
    position->unknown4d = false;
    if (!context->unknown56 && (!data || position->definition->unknown14 < 0 || position->definition->unknown14 >= *data))
    {
        position->unknown4c = false;
        position->unknown4d = true;
    }
    if (position->unknown4c)
    {
        firing_position_score_candidates(actor_index, 1, context, position);
        if (position->unknown4c)
        {
            if (context->unknown618)
                firing_position_classify_visibility(actor_index, context, position);
            position->unknown50 = position->score;
            position->unknown4c = firing_position_finalize_candidate(actor_index, context, position);
        }
    }
    return position->unknown4c;
}

byte *ai_scratch_buffer_get(void);
void ai_scratch_buffer_release(byte *buffer);
long character_movement_settings_get(long index);
bool firing_position_has_flight_access(byte *point, long target_index, s_firing_position_source_record *definition, s_reference reference, long *list);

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

void squad_begin_area_search(s_squad_iterator *iterator, short squad_index, short flags, short mode);
short squad_find_next_area(s_squad_iterator *iterator);

struct s_candidate_position
{
    s_path_node_position point;
    byte unknown10[4];
    long sector;
    byte unknown18[8];
};

struct s_candidate_positions_block
{
    byte unknown00[0x28];
    long count;
    s_candidate_position *positions;
    long range_count;
    s_candidate_range *ranges;
};

void path_source_assign_origin(s_path_source *source, s_path_node_position const *point, long node_index);

// Checks for a squad firing position within the given radius and any applicable path distance limit.
// @retail 0x2601f0
bool squad_has_nearby_firing_position(long actor_index, s_path_node_position const *point, long sector, real radius, real path_distance)
{
    s_actor_view *actor = actor_get(actor_index);
    long *pathfinding = NULL;
    if (*(long *)((byte *)g_loaded_level_section + 0xc4) > 0)
        pathfinding = *(long **)((byte *)g_loaded_level_section + 0xc8);
    bool result = false;
    if (actor->unknown030 != NONE &&
        ((sector >= 0 && sector < *pathfinding) || *((bool *)actor + 0x229)))
    {
        byte *buffer = ai_scratch_buffer_get();
        if (!*((bool *)actor + 0x229) && path_distance > 0.0f)
        {
            s_path_source source;
            memset(&source, 0, sizeof(source));
            source.radius = *(real *)((byte *)character_movement_settings_get(actor->unknown054) + 4);
            source.unknown04 = true;
            source.object_index = NONE;
            source.unknown0c = NONE;
            source.unknown4c = 0.0f;
            path_source_assign_origin(&source, point, sector);
            source.unknown45 = true;
            source.unknown48 = path_distance;
            s_path_settings settings;
            actor_build_path_settings(actor_index, &settings);
            path_search_initialize((s_path_search_state *)buffer, NULL, &settings, &source, 0);
            path_search_run(buffer);
        }
        s_squad_iterator iterator;
        squad_begin_area_search(&iterator, (short)actor->unknown030, 15, actor->unknown26c != NONE);
        while (!result && squad_find_next_area(&iterator) != NONE)
        {
            s_candidate_positions_block *block = &(*(s_candidate_positions_block **)((byte *)g_scenario + 0x16c))[(word)iterator.palette_index];
            s_candidate_range *range = &block->ranges[iterator.current];
            for (short index = range->first; index < range->first + range->count; ++index)
            {
                if (index >= 0 && index < block->count)
                {
                    s_candidate_position *candidate = &block->positions[index];
                    real distance_squared;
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
                        if (*((bool *)actor + 0x229))
                        {
                            point3f raised;
                            path_point_get_world_position(point, &raised);
                            raised.z += 0.10000000149011612f;
                            if (firing_position_has_flight_access((byte *)&raised, actor->unknown018, (s_firing_position_source_record *)candidate, g_firing_position_none, NULL))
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


struct s_candidate_range_reference
{
    word type;
    word unknown02;
    short block_index;
    short range_index;
};

struct s_candidate_range_list
{
    long count;
    s_candidate_range_reference *entries;
};

// Adds firing positions from assigned areas, squad orders, a linked squad or the default zone.
// @retail 0x261ec0
bool __stdcall firing_position_collect_squad_candidates(long actor_index, long squad_index, s_firing_position_candidate_view *entries,
    short *count, long maximum_count, s_prop_search *search)
{
    bool result = false;
    long const *actor_reference = &actor_index;
    long const *squad_reference = &squad_index;
    s_firing_position_candidate_view *const *entries_reference = &entries;
    short *const *count_reference = &count;
    long const *maximum_reference = &maximum_count;
    s_prop_search *const *search_reference = &search;
    byte *squad = g_squads->data + (*squad_reference & 0xffff) * 0x98;
    if (*(long *)(squad + 0x80) != NONE)
    {
        if (*(char *)(squad + 0x30) >= 0)
        {
            result = true;
            for (short index = 0; index < *(char *)(squad + 0x30); ++index)
                firing_position_add_area_candidates(*actor_reference, ((short *)(squad + 0x32))[index * 2],
                    ((short *)(squad + 0x34))[index * 2], *entries_reference, *count_reference,
                    *maximum_reference, *search_reference, 0);
        }
    }
    else if (*(short *)(squad + 0x2a) != NONE)
    {
        byte *definition = *(byte **)((byte *)g_scenario + 0x244) + *(short *)(squad + 0x2a) * 0x7c;
        if ((*(byte *)(definition + 0x24) & 0x20) && *(short *)(definition + 0x4e) != NONE)
        {
            result = firing_position_collect_squad_candidates(*actor_reference, *(short *)(definition + 0x4e),
                *entries_reference, *count_reference, *maximum_reference, *search_reference);
        }
        else
        {
            s_actor_view *actor = actor_get(*actor_reference);
            s_candidate_range_list *list = *(byte *)(squad + 0x60) ? (s_candidate_range_list *)(definition + 0x5c) :
                (s_candidate_range_list *)(definition + 0x54);
            result = true;
            short flags = 4;
            if (*((bool *)actor + 0x3f2)) flags |= 2;
            if (!*search_reference || !*((bool *)*search_reference + 0x69c)) flags |= 1;
            if ((flags & 4) && !(flags & 1))
            {
                bool found = false;
                for (short index = 0; index < list->count; ++index)
                {
                    s_candidate_range_reference *reference = !*(byte *)(squad + 0x60) ?
                        &((s_candidate_range_list *)(definition + 0x54))->entries[index] :
                        &((s_candidate_range_list *)(definition + 0x5c))->entries[index];
                    if (reference->type == 2)
                    {
                        found = true;
                        break;
                    }
                }
                if (!found) flags |= 1;
            }
            if (*search_reference) *(short *)((byte *)*search_reference + 0x69e) = flags;
            for (short index = 0; index < list->count; ++index)
            {
                s_candidate_range_reference *reference = !*(byte *)(squad + 0x60) ?
                    &((s_candidate_range_list *)(definition + 0x54))->entries[index] :
                    &((s_candidate_range_list *)(definition + 0x5c))->entries[index];
                word type = reference->type;
                if (flags & (1 << type))
                    firing_position_add_area_candidates(*actor_reference, reference->block_index, reference->range_index,
                        *entries_reference, *count_reference, *maximum_reference, *search_reference, (short)type);
            }
        }
    }
    else
    {
        short block_index = *(short *)(*(byte **)((byte *)g_scenario + 0x164) +
            (*squad_reference & 0xffff) * 0x74 + 0x38);
        if (block_index != NONE)
        {
            s_candidate_block *block = &(*(s_candidate_block **)((byte *)g_scenario + 0x16c))[(word)block_index];
            for (short index = 0; index < *(long *)((byte *)block + 0x30); ++index)
                firing_position_add_area_candidates(*actor_reference, block_index, index, *entries_reference,
                    *count_reference, *maximum_reference, *search_reference, 0);
        }
    }
    return result;
}

#include "actor_firing_position_request.h"

// Builds a list of eligible firing positions from squad areas and the dynamic points assigned to the actor.
// @retail 0x261d20
short __stdcall firing_position_collect_candidates(long actor_index, s_firing_position_candidate_view *entries, long maximum_count,
    s_firing_position_request const *request)
{
    s_actor_view *actor = actor_get(actor_index);
    long count = 0;
    if (actor->unknown030 != NONE)
        firing_position_collect_squad_candidates(actor_index, actor->unknown030, entries, (short *)&count, maximum_count, (s_prop_search *)request);
    long list_index = *(long *)((byte *)actor + 0x3f4);
    if (list_index != NONE)
    {
        if (request && *(short const *)request == 4 && actor->unknown030 != NONE && (short)count > 0)
        {
            byte *squad = g_squads->data + (actor->unknown030 & 0xffff) * 0x98;
            short definition_index = *(short *)(squad + 0x2a);
            if (definition_index != NONE && !*((bool *)actor + 0x3c))
            {
                byte *definition = *(byte **)((byte *)g_scenario + 0x244) + definition_index * 0x7c;
                dword flags = *(dword *)(definition + 0x24);
                if (((flags & 0x10) || ((flags & 0x20) && *(short *)(definition + 0x4e) != NONE)) &&
                    *(long *)(squad + 0x80) != NONE)
                    goto done;
            }
        }
        byte *list = g_ai_dynamic_firing_points->data + (list_index & 0xffff) * 0x484;
        for (short index = 0; index < *(short *)(list + 8) && (short)count < maximum_count; ++index)
        {
            s_reference reference = { index, (word)(list_index | 0x8000) };
            if (firing_position_is_eligible((s_reference_filter_view const *)request, actor_index, actor, reference) &&
                firing_position_candidate_initialize(reference, &entries[(short)count]))
            {
                if (*(short *)(list + 2) == 1)
                    *(short *)((byte *)&entries[(short)count] + 0x5c) = ((short *)(list + 0x444))[index];
                ++count;
            }
        }
    }
done:
    return count;
}


#include "props.h"
void ai_object_get_position(long object_index, point3f *position);
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference, void const *unknown0, void const *unknown1, point3f *position);
void __stdcall prop_update_path_location(long prop_index);
long object_get_root(long object_index);
long character_vitality_settings_get(long index);
long character_general_settings_get(long index);
void *actor_get_character_weapon_settings(long actor_index, long key);
void *actor_get_current_weapon_settings(long actor_index);
#include "ai_clumps.h"
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);
struct s_node_view;
void actor_prop_iterator_begin(long actor_index, s_iterator *iterator);
s_node_view *actor_advance_contact_walk(s_iterator *iterator);
long actor_find_active_weapon(long actor_index);
bool actor_get_firing_direction(long actor_index, vector3f *direction);
bool prop_get_firing_direction(long actor_index, long prop_index, vector3f *direction);
struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

// Sets the search range, target, movement limits and nearby lines of fire for the actor.
// @retail 0x261510
void __stdcall firing_position_search_prepare(long actor_index, s_firing_position_request const *request)
{
	s_actor_view *actor = actor_get(actor_index);
	s_firing_position_request *parameters = (s_firing_position_request *)request;
	s_firing_position_search_context *context = (s_firing_position_search_context *)request;

	if (actor->unknown270 > 0) context->range18 = 80.0f;
	else if (actor->unknown229) context->range18 = 30.0f;
	else context->range18 = 15.0f;
	if (parameters->maximum_distance == 0.0f) parameters->maximum_distance = context->range18;

	point3f *origin = (point3f *)context->unknown60c;
	long unit_index = actor->unknown26c;
	if (unit_index == NONE) unit_index = actor->unknown018;
	ai_object_get_position(unit_index, origin);
	parameters->unknown053 = parameters->type == 5 || parameters->type == 8 || parameters->type == 3;
	parameters->has_point = false;
	if (parameters->type == 4) parameters->has_point = false;
	else if (parameters->unknown020[0])
	{
		parameters->point = *(point3f *)((byte *)parameters + 0x24);
		memcpy(parameters->location, (byte *)parameters + 0x30, 0x10);
		parameters->node_index = *(long *)((byte *)parameters + 0x40);
		parameters->has_point = true;
		*(short *)parameters->unknown660 = *(short *)((byte *)parameters + 0x44);
		vector3f delta;
		vector3d_from_points3d(&actor->position, &parameters->point, &delta);
		parameters->prop_index = NONE;
		*(long *)((byte *)parameters + 0x648) = NONE;
		context->unknown678 = 0.0f;
		context->unknown61c = magnitude3d(&delta);
		actor_predict_aim_origin(actor->unknown018, 1, &parameters->point, NULL, NULL, (point3f *)parameters->unknown62c);
		*(point3f *)((byte *)parameters + 0x638) = *(point3f *)parameters->unknown62c;
	}
	else
	{
		long prop_index;
		if (parameters->type == 1) prop_index = actor->unknown344;
		else prop_index = actor->prop_index;
		if (prop_index != NONE)
		{
			s_prop_node *node = (s_prop_node *)prop_node_get(prop_index);
			s_actor_object_observation *state = prop_state_get_from_ref(node);
#pragma inline_depth(0)
			s_prop_tracking_view *tracking = prop_view_get_from_node(node);
#pragma inline_depth()
			s_slot_object_view *object = object_get(node->object_index);
			prop_update_path_location(prop_index);
			parameters->has_point = true;
			parameters->point = state->position;
			memcpy(parameters->location, &state->unknown48, 0x10);
			parameters->node_index = state->unknown44;
			*(short *)parameters->unknown660 = state->location.cluster_index;
			context->unknown61c = node->unknown28;
			parameters->prop_index = prop_index;
			*(point3f *)parameters->unknown62c = *(point3f *)((byte *)state + 0x30);
			*(long *)((byte *)parameters + 0x648) = NONE;
			long root;
			if (object->type || (root = object->parent_index) == NONE) root = node->object_index;
			*(long *)((byte *)parameters + 0x648) = object_get_root(root);
			if (parameters->type == 2 && ((1 << object->type) & 3) && node->unknown27 < 1 && tracking && tracking->unknown10 >= 0)
			{
				point3f point;
				path_point_get_world_position((s_path_node_position *)tracking->unknown18, &point);
				actor_predict_aim_origin(node->object_index, 1, &point, NULL, NULL, (point3f *)((byte *)parameters + 0x638));
				long leaf = bsp3d_find_leaf(g_structure_bsp3d, 0, (point3f *)((byte *)parameters + 0x638));
				if (leaf != NONE) *(short *)parameters->unknown660 = *(short *)(*(byte **)((byte *)g_loaded_level_section + 0x30) + leaf * 8);
			}
			else *(point3f *)((byte *)parameters + 0x638) = *(point3f *)state->unknown10;
			byte *definition = (byte *)character_vitality_settings_get(actor->unknown054);
			context->unknown678 = 0.0f;
			if (definition) context->unknown678 = *(real *)(definition + 0x64);
			if (node->state >= 3 && !context->unknown668)
			{
				context->unknown668 = true;
				context->unknown66c = tracking->unknown94;
			}
			context->unknown644 = parameters->type == 4 || parameters->type == 6;
		}
	}
	if (parameters->has_point && (parameters->type == 0 || parameters->type == 3 || parameters->type == 2 || parameters->type == 6)) parameters->unknown055 = true;

	byte *weapon = (byte *)actor_get_current_weapon_settings(actor_index);
	if (weapon)
	{
		vector3f *direction = (vector3f *)(weapon + 0x60);
		if (length_sq3f(direction) > 0.0001f)
		{
			context->unknown5fc[0] = 1;
			*(vector3f *)((byte *)parameters + 0x600) = *direction;
			goto weapon_done;
		}
	}
	context->unknown5fc[0] = 0;

weapon_done:
	if (actor->unknown358 > 0)
	{
		s_prop_node_view *node = prop_node_get(actor->unknown368);
		if (node->unknown24 >= 1 && actor->unknown39c + 3.0f > *(real *)((byte *)actor + 0x394)) parameters->unknown051 = true;
	}
	if (actor->unknown270 == 4) { parameters->unknown05b = true; context->unknown5c = true; }
	((byte *)parameters)[0x56] |= actor->unknown229;
	byte *movement = (byte *)character_movement_settings_get(actor->unknown054);
	if (movement)
	{
		dword flags = *(dword *)movement;
		if (flags & 0x20)
		{
			parameters->unknown059 &= (byte)((flags >> 4) & 1);
			if (parameters->unknown059) parameters->unknown05a = true;
			parameters->unknown058 = true;
		}
		else parameters->unknown059 = 0;
		if (unit_action_get_pose_mode(actor->unknown018).value == 5)
		{
			byte *definition = (byte *)character_general_settings_get(actor->unknown054);
			if (definition && !(definition[0] & 2) && (movement[0] & 0x20)) ((byte *)parameters)[0x56] = 1;
		}
	}
	else { parameters->unknown059 = 0; parameters->unknown058 = false; parameters->unknown05a = false; }

	context->line_count = 0;
	context->unknown276 = 0;
	context->unknown278 = 0;
	bool group = false;
	if (actor->unknown086 >= 5 && actor->unknown07c != NONE &&
		element_502420_get(actor->unknown07c)->member_count > 1)
		group = true;
	switch (parameters->type)
	{
	case 0: case 2: case 3: case 6:
		if (group)
		{
			s_iterator iterator;
			s_prop_node *node;
			actor_prop_iterator_begin(actor_index, &iterator);
			while (context->line_count < 32 && (node = (s_prop_node *)actor_advance_contact_walk(&iterator)) != NULL)
			{
				s_actor_object_observation *state = prop_state_get_from_ref(node);
				s_ai_prop *prop = prop_get(node->prop_index);
				vector3f direction;
				if (node->state >= 1 && !state->unknown5e && !prop->unknown23 && prop->unknown25 && prop_get_firing_direction(actor_index, iterator.index, &direction))
				{
					context->lines[context->line_count].type = 1;
					context->lines[context->line_count].point = state->position;
					context->lines[context->line_count].direction = direction;
					++context->line_count;
					++context->unknown276;
				}
			}
			long group_index = actor->unknown07c;
			if (group_index != NONE)
			{
				s_clump_member_iterator members;
				s_actor_view *member;
				members.next_index = element_502420_get(group_index)->first_actor_index;
				members.index = NONE;
				while (context->line_count < 32 && (member = element_502420_member_next(&members)) != NULL)
				{
					vector3f direction;
					if (member != actor && actor_get_firing_direction(members.index, &direction))
					{
						context->lines[context->line_count].type = 0;
						context->lines[context->line_count].point = member->position;
						context->lines[context->line_count].direction = direction;
						++context->line_count;
						++context->unknown276;
					}
				}
			}
		}
		break;
	}
	*(short *)((byte *)parameters + 0x754) = 0;
}
