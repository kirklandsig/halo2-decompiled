// @flags /O2 /arch:SSE /Gr
/* The retreat behavior (type 0x3a): the actor runs to a firing position away from its threat, and on to
   another one until it is out of the threat's sight. The start is in actor_behavior_retreat_start.cpp, the
   movement step in actor_retreat_movement.cpp and the control update in actor_behavior.cpp. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "actor_path_movement.h"
#include "actor_firing_position_request.h"
#include "props.h"

/* what the behavior keeps in its slot; reference is the position it runs to */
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

// Ends the retreat when no position was found or the actor is safe, and bars it from starting again in the
// same decision step.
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

// Forgets the retreat position when the actors' claims are released: always when active is false, else only a
// temporary position (bit 0x8000 of its reference).
// @retail 0x1b06f0
void __stdcall actor_behavior_retreat_forget(long actor_index, s_slot *slot, bool active)
{
	s_slot_3a *state = (s_slot_3a *)slot;

	if (!active || (state->reference.block_or_type & 0x8000))
		state->reference = g_firing_position_none;
}

/* The actor states in which the behavior may run: bits 0 to 9 stand for the alert states, bits 10 to 12 for
   an actor on foot, driving or riding along. It is copied into the handler at start-up. */
long g_actor_behavior_retreat_mask = 0xfff;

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

// Tells whether the actor has arrived at the firing position it claimed. The end of its route there always
// counts. Being within the arrival radius does not count while the actor has a clear line to its threat (a
// visibility rating of 0 or 1).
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

/* The bytes of the slot after its header, as the search for a position uses them: count is the ticks left of
   a forced retreat, actor_index the actor to get away from. */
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

/* the fields of s_firing_position_request that only this search names */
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

// Searches for a position away from the threat, or from the remembered actor when there is no threat, and
// claims it. It must be at least 4 units from the actor and from the threat; 7 from the threat is preferred.
// During a forced retreat, positions that the actor used lately and a random choice are allowed as well. The
// control update then moves the actor there.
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

// Advances the retreat timers and, while the unit is quiet, asks it for a line (0xc) every 0.5 to 1.5
// seconds.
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
            dword *seed = &g_random_seeds->deterministic_seed;
            *seed = 1664525 * *seed + 1013904223;
            real random_fraction = (real)(*seed >> 16) * (1.f / 65535.f);
            *(short *)((byte *)slot + 0x22) = (short)real_to_long((0.5f + (1.5f - 0.5f) * random_fraction) * g_game_time_globals->ticks_per_second);
        }
    }
}

short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);
void actor_predict_aim_origin(long object_index, long mode, point3f const *reference,
    void const *facing, void const *offsets, point3f *position);
long object_get_controlling_parent(long object_index);
short __stdcall ai_rate_line_of_sight(short origin_cluster_index, point3f const *origin, point3f const *target, short target_cluster_index,
    long ignore_object_index, long extra_trace_mode, bool ignores_breakable_surfaces, bool is_in_vehicle, bool accepts_any_hit, long *blocking_object_index);

// Tells whether the actor would have a clear line to its threat from the chosen position, so that it would
// not be safe there. A threat that the actor has not noticed yet (state 0) does not count.
// @retail 0x1b0400
bool actor_retreat_position_is_exposed(long actor_index, s_follow_search_state *search_state)
{
    s_actor_view *actor = actor_get(actor_index);
    bool is_exposed = false;
    s_actor_object_observation *state;
    s_firing_position_definition_view *entry;
    if (actor->threat_prop_index != NONE && !REFERENCE_EQUAL(search_state->reference, g_firing_position_none))
    {
        entry = firing_position_resolve_reference(search_state->reference);
        if (entry)
        {
            s_prop_node_view *threat_prop = prop_node_get(actor->threat_prop_index);
            state = prop_state_get_from_ref((s_prop_datum *)threat_prop);
            point3f retreat_point;
            point3f aim_origin;
            path_point_get_world_position((s_path_node_position const *)entry, &retreat_point);
            if (((s_path_node_position const *)entry)->output_index != NONE)
                structure_find_cluster_above_point(g_loaded_level_section, &retreat_point);
            actor_predict_aim_origin(actor->unit_index, 2, &retreat_point, NULL, NULL, &aim_origin);
            long ignored_object_index = threat_prop->object_index;
            byte *threat_object = (byte *)object_get(ignored_object_index);
            if (!threat_object[0xaa] && *(long *)(threat_object + 0x14) != NONE)
                ignored_object_index = *(long *)(threat_object + 0x14);
            ignored_object_index = object_get_controlling_parent(ignored_object_index);
            short sight_rating = ai_rate_line_of_sight(entry->cluster_index, &aim_origin,
                (point3f const *)((byte *)state + 0x30), state->location.cluster_index, ignored_object_index, 1, false,
                actor->vehicle_index != NONE, false, NULL);
            if (threat_prop->state >= 1)
                is_exposed = sight_rating == 0;
        }
    }
    return is_exposed;
}
