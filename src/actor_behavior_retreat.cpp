// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "actor_path_movement.h"
#include "actor_firing_position_request.h"
#include "props.h"

/* slot type 0x3a (its first callbacks, from 0x1afde0, precede the region) */

struct s_slot_3a
{
	s_slot_header header;
	byte unknown0c[4];
	s_reference reference;
	byte unknown14;
	bool has_search_failed;
	bool has_reached_safety;
	byte unknown17[0x40 - 0x17];
};

short __stdcall actor_behavior_retreat_priority(long actor_index);
bool __stdcall actor_behavior_retreat_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_reference(long actor_index, s_slot *slot, long index);
long __stdcall actor_behavior_retreat_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_retreat_tick(long actor_index, s_slot *slot);
void __stdcall actor_behavior_3a_update48(long actor_index, s_slot *slot);

// Ends the retreat and prevents another attempt this pass when the search fails or the actor settles.
// @retail 0x1b0270
short __stdcall actor_behavior_retreat_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_3a *state = (s_slot_3a *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->has_search_failed || state->has_reached_safety)
	{
		g_actor_behavior_handler_table[0x3a]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Forgets the retreat destination on a full reset or when it refers to a temporary position.
// @retail 0x1b06f0
void __stdcall actor_behavior_retreat_forget(long actor_index, s_slot *slot, bool active)
{
	s_slot_3a *state = (s_slot_3a *)slot;

	if (!active || (state->reference.block_or_type & 0x8000))
		state->reference = g_firing_position_none;
}

long g_actor_behavior_retreat_mask = 0xfff;

// retail sets mask at start-up from the constant at g_actor_behavior_retreat_mask
s_slot_handler_2 g_actor_behavior_retreat =
{
	{
		0x3a, 2, 0, -2, 0,
		actor_behavior_retreat_priority, actor_behavior_retreat_evaluate, actor_behavior_retreat_start, slot_proc_nothing, 0x38, {0},
		actor_behavior_release_reference, 0, 0, 0, actor_behavior_retreat_forget, 0, 0
	},
	(t_slot_proc)actor_behavior_retreat_move, actor_behavior_retreat_tick, actor_behavior_3a_update48
};
static c_slot_mask_initializer actor_retreat_initialize_mask(g_actor_behavior_retreat.head.mask, g_actor_behavior_retreat_mask);

/* Whether the actor has arrived at its reference and is free of a waiting prop. */
// @retail 0x1b02a0
bool actor_has_reached_retreat_position(long actor_index)
{
	bool result = false;
	s_record_pool *actors = g_actors;
	s_actor_view *actor = (s_actor_view *)(actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));

	if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
	{
		s_path_node_position *target = (s_path_node_position *)firing_position_resolve_reference(actor->claimed_firing_position);

		if (target)
		{
			if (((s_actor_view *)actors->data)[actor_index & 0xffff].route_status == 2 &&
				(actor->goal_type == 4 || actor->goal_type == 6 || actor->goal_type == 5) &&
				REFERENCE_EQUAL(actor->goal_target, actor->claimed_firing_position))
			{
				result = true;
				goto done;
			}

			real radius = actor_get_arrival_radius(actor_index);
			point3f point;
			vector3f offset;

			path_point_get_world_position(target, &point);
			vector3d_from_points3d(&actor->position, &point, &offset);
			if (offset.j * offset.j + offset.i * offset.i + offset.k * offset.k < radius * radius)
			{
				if (actor->threat_prop_index == NONE)
				{
					result = true;
					goto done;
				}
				bool waiting = false;
				s_prop_view_fields *view = prop_view_fields_get(actor->threat_prop_index);

				if (view)
					waiting = view->visibility_rating == 0 || view->visibility_rating == 1;
				result = !waiting;
			}
		}
	}
done:
	return result;
}

struct s_follow_search_state
{
	short count;
	bool flag2;
	bool needs_new_position;
	s_reference reference;
	bool has_position_without_path;
	byte unknown09[0x10 - 9];
	long actor_index;
};

struct s_follow_search_fields
{
	byte unknown00[0x20];
	bool use_point;
	byte unknown21[3];
	point3f point;
	s_path_node_position location;
	long location_index;
	short cluster_index;
	bool uses_path_influence;
	byte unknown47;
	real distance;
	real minimum;
	byte unknown50[2];
	bool flag52;
};

void actor_update_path_location(long actor_index);

// Searches for a position relative to the threat or the saved actor and starts moving there.
// @retail 0x1b0540
void actor_find_retreat_position(long actor_index, s_follow_search_state *state)
{
	s_firing_position_request request;
	memset(&request, 0, sizeof(request));
	s_actor_view *actor = actor_get(actor_index);
	s_follow_search_fields *fields = (s_follow_search_fields *)&request;
	fields->distance = 10.0f;
	fields->minimum = 3.0f;
	request.type = 1;
	fields->uses_path_influence = true;
	request.minimum_travel_distance = 4.0f;
	request.minimum_target_distance = 4.0f;
	request.preferred_target_distance = 7.0f;
	if (actor->threat_prop_index != NONE)
	{
		fields->flag52 = state->flag2;
	}
	else if (state->actor_index != NONE)
	{
		actor_update_path_location(state->actor_index);
		s_actor_view *other = actor_get(state->actor_index);
		s_slot_object_view *unit = object_get(other->unit_index);
		fields->use_point = true;
		fields->point = other->position;
		fields->location_index = other->location.sector_index;
		fields->location = other->location.point;
		fields->cluster_index = *(short *)((byte *)unit + 0x2c);
	}
	if (state->count > 0)
	{
		request.allows_flagged_candidates = true;
		request.allows_random_fallback = true;
	}
	byte *scratch = ai_scratch_buffer_get();
	s_firing_position_candidate_view entry;
	long other_index;
	bool unknown;
	state->reference = actor_find_firing_position(actor_index, &request, &entry, &other_index, scratch, &unknown);
	state->reference = actor_adopt_firing_position(actor_index, state->reference, other_index, scratch, unknown, false);
	state->has_position_without_path = !REFERENCE_EQUAL(state->reference, g_firing_position_none) && !unknown;
	state->needs_new_position = false;
	ai_scratch_buffer_release(scratch);
}


bool unit_submit_entry_request(short fallback_index, short entry_index, long unit_index, long priority, void const *extra);

// Advances the retreat timers and requests another line at random intervals while the unit is quiet.
// @retail 0x1b0020
void __stdcall actor_behavior_retreat_tick(long actor_index, s_slot *slot)
{
    s_actor_view *actor = (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
    ++*(long *)((byte *)slot + 0x18);
    if (*(short *)((byte *)slot + 0xc) > 0)
        --*(short *)((byte *)slot + 0xc);
    long unit_index = actor->unit_index;
    byte *unit = (byte *)((s_object_header_view *)g_object_headers->data)[unit_index & 0xffff].object;
    if (*(short *)(unit + *(short *)(unit + 0x342) + 0xc) <= 0)
    {
        if (*(short *)((byte *)slot + 0x22) > 0)
            --*(short *)((byte *)slot + 0x22);
        else
        {
            unit_submit_entry_request(0xc, NONE, unit_index, 0xd, 0);
            dword *local_0 = &g_random_seeds->deterministic_seed;
            *local_0 = 1664525 * *local_0 + 1013904223;
            real local_1 = (real)(*local_0 >> 16) * (1.f / 65535.f);
            *(short *)((byte *)slot + 0x22) = (short)real_to_long((0.5f + (1.5f - 0.5f) * local_1) * g_game_time_globals->ticks_per_second);
        }
    }
}

short __stdcall structure_find_cluster_above_point(s_match_globals *arg_0, point3f const *arg_1);
void actor_predict_aim_origin(long arg_0, long arg_1, point3f const *arg_2,
    void const *arg_3, void const *arg_4, point3f *arg_5);
long object_get_controlling_parent(long arg_0);
short __stdcall ai_rate_line_of_sight(short arg_2, point3f const *arg_1, point3f const *arg_4, short arg_3,
    long arg_0, long arg_5, bool arg_6, bool arg_7, bool arg_8, long *arg_9);

// Tests whether the chosen retreat position has a clear line of sight to the tracked threat.
// @retail 0x1b0400
bool actor_retreat_position_is_exposed(long arg_0, s_follow_search_state *arg_1)
{
    s_actor_view *local_0 = actor_get(arg_0);
    bool local_1 = false;
    s_actor_object_observation *state;
    s_firing_position_definition_view *entry;
    if (local_0->threat_prop_index != NONE && !REFERENCE_EQUAL(arg_1->reference, g_firing_position_none))
    {
        entry = firing_position_resolve_reference(arg_1->reference);
        if (entry)
        {
            s_prop_node_view *local_3 = prop_node_get(local_0->threat_prop_index);
            state = prop_state_get_from_ref((s_prop_datum *)local_3);
            point3f local_5;
            point3f local_6;
            path_point_get_world_position((s_path_node_position const *)entry, &local_5);
            if (((s_path_node_position const *)entry)->output_index != NONE)
                structure_find_cluster_above_point(g_loaded_level_section, &local_5);
            actor_predict_aim_origin(local_0->unit_index, 2, &local_5, NULL, NULL, &local_6);
            long local_7 = local_3->object_index;
            byte *local_8 = (byte *)object_get(local_7);
            if (!local_8[0xaa] && *(long *)(local_8 + 0x14) != NONE)
                local_7 = *(long *)(local_8 + 0x14);
            local_7 = object_get_controlling_parent(local_7);
            short local_9 = ai_rate_line_of_sight(entry->cluster_index, &local_6,
                (point3f const *)((byte *)state + 0x30), state->location.cluster_index, local_7, 1, false,
                local_0->vehicle_index != NONE, false, NULL);
            if (local_3->state >= 1)
                local_1 = local_9 == 0;
        }
    }
    return local_1;
}
