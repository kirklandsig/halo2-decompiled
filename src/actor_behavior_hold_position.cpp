// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"

/* slot type 5, the slot test 0x6e and the slot group 0x6a */

struct s_slot_05
{
	s_slot_header header;
	byte unknown0c;
	bool has_custom_settings;
	byte unknown0e[2];
	short position_mode;
	bool ends_on_arrival;
	byte unknown13;
	s_reference reference;
	byte unknown18[0x40 - 0x18];
};

bool __stdcall actor_behavior_hold_position_move(long actor_index, s_slot *slot);

// Saves the current firing position and resets movement before the actor takes its post.
// @retail 0x1b1eb0
bool __stdcall actor_behavior_hold_position_start(long actor_index, s_slot *slot)
{
	s_slot_05 *state = (s_slot_05 *)slot;
	s_actor_view *actor = actor_get(actor_index);

	if (!state->has_custom_settings)
		state->position_mode = 3;
	state->reference = actor->claimed_firing_position;
	actor->uses_search_areas = false;
	actor_reset_state(actor_index);
	return true;
}

// Ends when the actor arrives if the behavior was set to stop there.
// @retail 0x1b1f30
short __stdcall actor_behavior_hold_position_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_05 *state = (s_slot_05 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->ends_on_arrival && actor_get(actor_index)->route_status == 2)
		result = g_actor_behavior_result_none;
	return result;
}

// Allows fire on a visible target and enables idle animations otherwise.
// @retail 0x1b21f0
void __stdcall actor_behavior_hold_position_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->alert_state > 1 && actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);

		if (node->state >= 1 && node->state <= 2)
		{
			actor->aiming_direction_type = 2;
			actor->wants_to_fire = true;
			actor->aiming_mode = 3;
			return;
		}

		s_prop_view_fields *view = prop_node_view(node);

		if (view)
		{
			if (view->threat_level >= 5)
			{
				actor->aiming_mode = 2;
				actor->aiming_direction_type = 2;
			}
			else if (view->is_search_finished && view->has_search_failed)
			{
				actor->aiming_mode = 2;
				actor->aiming_direction_type = 2;
			}
		}
		actor->allows_idle_animation = true;
		actor->wants_weapon_lowered = true;
		return;
	}
	actor->allows_idle_animation = true;
	actor->wants_weapon_lowered = true;
}

// Clears the saved firing position on a full reset or when the position is temporary.
// @retail 0x1b22e0
void __stdcall actor_behavior_hold_position_forget(long actor_index, s_slot *slot, bool active)
{
	s_slot_05 *state = (s_slot_05 *)slot;

	if (!active || (state->reference.block_or_type & 0x8000))
		state->reference = g_firing_position_none;
}

// Returns no behavior whenever the trigger is tested.
// @retail 0x1b2300
short __stdcall actor_behavior_never_trigger(long actor_index, s_slot *slot)
{
	return g_actor_behavior_result_none;
}

// Sets the actor to an intermediate level of awareness when the standby group starts.
// @retail 0x1b2310
bool __stdcall actor_behavior_standby_start(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->activity_mode = 3;
	return true;
}

s_slot_handler_2 g_actor_behavior_hold_position =
{
	{
		5, 2, NONE, -2, 0,
		actor_behavior_priority_minimum, actor_behavior_hold_position_evaluate, actor_behavior_hold_position_start, 0, NONE, {0},
		0, 0, 0, 0, actor_behavior_hold_position_forget, 0, 0
	},
	(t_slot_proc)actor_behavior_hold_position_move, 0, actor_behavior_hold_position_control
};

s_slot_handler_0 g_actor_behavior_never_trigger =
{
	0x6e, 0, NONE, -2, 0, actor_behavior_never_trigger
};

/* the children of slot group 0x6a */
s_slot_child g_actor_behavior_standby_child_table[5] =
{
	{0x6e, 1, NONE, {0}, 0, 0, 0},
	{0x6d, 1, NONE, {0}, 0, 0, 0},
	{0x6b, 1, NONE, {0}, 0, 0, 0},
	{5, 1, NONE, {0}, 0, 0, 0},
	{2, 1, NONE, {0}, 0, 0, 0},
};

long g_actor_behavior_standby_mask = 0x1c03;

// retail sets mask at start-up from the constant at g_actor_behavior_standby_mask
s_slot_handler_1 g_actor_behavior_standby =
{
	{
		0x6a, 1, 0, -2, 0,
		actor_behavior_priority_minimum, actor_behavior_evaluate_continue, actor_behavior_standby_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_choose_prioritized, 5, g_actor_behavior_standby_child_table
};
static c_slot_mask_initializer actor_standby_initialize_mask(g_actor_behavior_standby.head.mask, g_actor_behavior_standby_mask);

bool squad_has_firing_position(long actor_index, s_reference reference, bool unknown);
bool firing_position_is_in_history(long actor_index, s_reference reference);
bool actor_is_following_path(long actor_index);
real actor_get_arrival_radius(long actor_index);

struct s_slot_05_data
{
    byte needs_new_position;
    bool has_custom_settings;
    byte preferred_position_flags[2];
    short position_mode;
    bool unknown06;
    byte unknown07;
    s_reference reference;
    byte unknown0c[0x34 - 0xc];
};

// Dword alignment for the selected reference reproduces all 634 retail bytes.
// @retail 0x1b1f70
bool __stdcall actor_behavior_hold_position_move(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    s_slot_05_data *state = (s_slot_05_data *)slot->local_variables;
    if (actor->is_swarm)
    {
        state->position_mode = 1;
        return true;
    }
    if (!actor->is_passenger)
    {
        bool allowed = actor->threat_level <= 2;
        if (!state->needs_new_position && state->position_mode == 3)
        {
            if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
                state->needs_new_position = !squad_has_firing_position(actor_index, actor->claimed_firing_position, allowed);
            else
                state->needs_new_position = true;
        }
        if (actor->steering_mode == 4 && !actor_is_following_path(actor_index))
            state->needs_new_position = true;
        else if (!state->needs_new_position && !actor_is_following_path(actor_index) && state->position_mode == 3 &&
            !REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none))
        {
            s_firing_position_definition_view *target = firing_position_resolve_reference(actor->claimed_firing_position);
            if (target && path_point_world_distance_squared((s_path_node_position *)target, &actor->position) > 2.0f * actor_get_arrival_radius(actor_index))
                state->needs_new_position = true;
        }
        if (actor->can_update_path && (state->needs_new_position || !actor->has_reached_firing_position))
        {
            long other_index = NONE;
            if (!state->has_custom_settings)
                *(short *)state->preferred_position_flags = actor->alert_state >= 2 ? 2 : 0xff;
            s_firing_position_request request;
            memset(&request, 0, sizeof(request));
            request.type = 4;
            request.allows_random_fallback = true;
            request.preferred_flags = *(short *)state->preferred_position_flags;
            request.uses_flag_bonus = true;
            request.restricts_default_areas = allowed;
            *((byte *)&request + 0x59) = true;
            byte *scratch = ai_scratch_buffer_get();
            bool unknown = false;
            union
            {
                s_reference reference;
                dword bits;
            } selected;
            if (state->needs_new_position)
            {
                selected.reference = actor_find_firing_position(actor_index, &request, 0, &other_index, scratch, &unknown);
                if (!unknown)
                {
                    if (!REFERENCE_EQUAL(state->reference, g_firing_position_none) &&
                        squad_has_firing_position(actor_index, state->reference, allowed) && !firing_position_is_in_history(actor_index, state->reference))
                        selected.reference = state->reference;
                    else
                        state->reference = selected.reference;
                }
            }
            else
                selected.reference = actor->claimed_firing_position;
            if (!REFERENCE_EQUAL(actor_adopt_firing_position(actor_index, selected.reference, other_index, scratch, unknown, true), g_firing_position_none))
            {
                state->needs_new_position = false;
            }
            else if (actor->path_exclusion_mask >= 0x20 && REFERENCE_EQUAL(selected.reference, state->reference))
                state->reference = g_firing_position_none;
            ai_scratch_buffer_release(scratch);
        }
    }
    return true;
}
