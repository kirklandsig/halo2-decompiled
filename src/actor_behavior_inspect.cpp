// @flags /O2 /arch:SSE /Gr
/* The inspect behavior (type 0x23): an actor that has lost its target goes to a position that overlooks the
   place where the target is believed to be, or to a corner from which it can peek at it. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"

/* The behavior's state with its slot header. s_slot_23_data is the same state without the header. */
struct s_slot_23
{
	s_slot_header header;
	bool is_finished;
	bool has_move_goal;
	short look_ahead_delay_ticks;
	byte unknown10[0x1b - 0x10];
	bool unknown1b;
	bool unknown1c;
	char unknown1d;
	byte unknown1e[2];
	s_path_node_position point;
	vector3f facing;
	byte unknown3c[0x40 - 0x3c];
};

struct s_slot_23_data
{
    bool is_finished;
    bool has_move_goal;
    short look_ahead_delay_ticks;
    real maximum_distance;
    byte unknown08[0x0f - 0x08];
    bool has_cover_goal;
    bool has_requested_pose;
    char cover_pose_type;
    byte unknown12[2];
    s_path_node_position point;
    vector3f facing;
    byte unknown30[0x34 - 0x30];
};

short __stdcall actor_behavior_inspect_priority(long actor_index);
bool __stdcall actor_behavior_inspect_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_inspect_tick(long actor_index, s_slot *slot);
void __stdcall actor_behavior_inspect_check_position_look(long actor_index, s_slot *slot);
bool prop_is_last_position_checked(s_prop_node_view *node);

// With close approach disabled, a lost target gets priority three if its last position is unchecked.
// Search mode 1 also qualifies when that position has already been checked.
// @retail 0x1b84a0
short __stdcall actor_behavior_inspect_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_index != NONE && !actor->is_close_approach_enabled)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->state >= 3 && (view->search_mode == 1 || !prop_is_last_position_checked(node)))
			result = 3;
	}
	return result;
}

// Starts only with a target whose visibility is below 2. Clears the finish flag, move goal flag and
// look-ahead delay.
// @retail 0x1b8540
bool __stdcall actor_behavior_inspect_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && prop_node_get(actor->prop_index)->visibility < 2)
	{
		s_slot_23 *state = (s_slot_23 *)slot;

		state->is_finished = false;
		state->has_move_goal = false;
		state->look_ahead_delay_ticks = 0;
		result = true;
	}
	return result;
}

real actor_get_remaining_path_length(long actor_index);
void *actor_get_character_tracking_settings(long actor_index);

/* The part of the character's tracking settings read here. Bit 1 of flags keeps the actor at half throttle
   while its alert state is at most 3; the distances go into the search for a position. */
struct s_character_db0_flags
{
	byte flags;
	byte unknown01[0xc - 1];
	real minimum_inspection_distance;
	real full_score_distance;
};

bool actor_has_arrived(long index);
bool actor_request_cover_pose(long actor_index, short unknown, s_path_node_position const *point, bool face_prop, vector3f const *facing);
void actor_remember_firing_position(long actor_index, s_reference reference, bool unknown);

// Finishes on arrival, allowing one request for a cover pose first. In search mode 0, checking the last
// position can also end the search early and add the firing position to the actor's history.
// @retail 0x1b89d0
void __stdcall actor_behavior_inspect_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_23_data *state = (s_slot_23_data *)slot->local_variables;

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (!view)
		{
			state->is_finished = true;
			return;
		}
		if (state->is_finished)
			return;

		state->is_finished = state->has_move_goal && actor_has_arrived(actor_index);
		if (state->is_finished)
		{
			if (!state->has_cover_goal || !state->cover_pose_type || state->has_requested_pose)
				return;

			actor_request_cover_pose(actor_index, state->cover_pose_type, &state->point, true, &state->facing);
			state->has_requested_pose = true;
			state->is_finished = false;
		}

		if (view->search_mode != 0 || !prop_is_last_position_checked(node))
			return;

		actor_remember_firing_position(actor_index, actor->claimed_firing_position, false);
		state->is_finished = true;
	}
	else
		state->is_finished = true;
}

// Looks toward the target in search mode 0 or the investigation point in mode 1. With at least two units
// of path left, the actor looks ahead instead unless delayed. The delay starts at zero and resets to one
// second whenever the visibility rating differs from 2.
// @retail 0x1b8ae0
void __stdcall actor_behavior_inspect_check_position_look(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));
		s_slot_23_data *state = (s_slot_23_data *)slot->local_variables;

		actor->wants_weapon_raised = true;
		if (view->visibility_rating != 2)
			state->look_ahead_delay_ticks = g_game_time_globals->ticks_per_second;
		else if (state->look_ahead_delay_ticks > 0)
			state->look_ahead_delay_ticks--;

		s_actor_view *current = actor_get(actor_index);
		if (current->has_valid_path && current->route_status == 1 &&
			!(actor_get_remaining_path_length(actor_index) < 2.0f) && state->look_ahead_delay_ticks <= 0)
		{
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 0;
		}
		else if (view->search_mode == 0)
		{
			actor->aiming_direction_type = 2;
			actor->aiming_mode = 4;
		}
		else if (view->search_mode == 1)
		{
			point3f point;

			path_point_get_world_position(&view->investigation_destination, &point);
			actor->aiming_direction_type = 3;
			actor->aiming_target.point = point;
			actor->aiming_mode = 4;
		}

		if (actor->is_flying)
			actor->can_flight_boost = true;

		s_character_db0_flags *character = (s_character_db0_flags *)actor_get_character_tracking_settings(actor_index);

		if (character && (character->flags & 2) && actor->alert_state <= 3)
			actor->uses_half_throttle = true;
	}
}

// Ends the behavior once its finished flag is set.
// @retail 0x1b8c60
short __stdcall actor_behavior_inspect_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_23 *state = (s_slot_23 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->is_finished)
		result = g_actor_behavior_result_none;
	return result;
}

long g_actor_behavior_inspect_mask = 0xffc;

// The mask stays zero until g_actor_behavior_inspect_mask is copied in at start-up.
s_slot_handler_2 g_actor_behavior_inspect =
{
	{
		0x23, 2, 0, -2, 0,
		actor_behavior_inspect_priority, actor_behavior_inspect_evaluate, actor_behavior_inspect_start, slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_inspect_move, actor_behavior_inspect_tick, actor_behavior_inspect_check_position_look
};
static c_slot_mask_initializer actor_inspect_initialize_mask(g_actor_behavior_inspect.head.mask, g_actor_behavior_inspect_mask);

void *actor_get_character_crouch_settings(long actor_index);
bool __stdcall actor_collect_object_cover_positions(long actor_index, point3f const *point,
    s_object_marker *markers, short *indices);
short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);
struct s_actor_cover_pose;
struct s_actor_cover_marker;
bool actor_set_cover_pose_goal(s_actor_cover_pose const *entries, long actor_index, s_reference reference, s_actor_cover_marker const *source,
    bool alternate, s_path_node_position *point, vector3f *facing,
    signed char *type, bool *available);

// Picks a position that overlooks the place where the target is believed to be, or a corner to peek from, and
// moves there. If there is none, the behavior finishes and is barred for the rest of this decision.
// @retail 0x1b85a0
bool __stdcall actor_behavior_inspect_move(long actor_index, s_slot *slot)
{
    bool result = true;
    s_actor_view *actor = actor_get(actor_index);
    s_slot_23_data *state = (s_slot_23_data *)slot->local_variables;
    if (actor->prop_index == NONE)
        result = false;
    else if (*((bool *)actor + 0x40))
    {
        byte *character;
        bool has_markers;
        s_object_marker markers[32];
        short marker_indices[32];
        s_firing_position_request request;
        real distance;
        {
            s_prop_node_view *node = prop_node_get(actor->prop_index);
            s_prop_view_fields *view = prop_node_view(node);
            character = (byte *)actor_get_character_crouch_settings(actor_index);
            state->has_cover_goal = false;
            state->has_requested_pose = false;
            state->cover_pose_type = 0;
            has_markers = false;
            if (!*((bool *)actor + 0x3c) && actor->has_reached_firing_position)
            {
                s_prop_state_view *node_state = prop_node_state(node);
                has_markers = actor_collect_object_cover_positions(actor_index, &node_state->position,
                    markers, marker_indices);
            }

            memset(&request, 0, sizeof(request));
            request.type = 3;
            if (view && view->search_mode == 1)
            {
                path_point_get_world_position(&view->investigation_destination, (point3f *)((byte *)&request + 0x24));
                short sector = *(short *)((byte *)view + 0x84) == NONE ?
                    *(short *)((byte *)view + 0x72) :
                    structure_find_cluster_above_point(g_loaded_level_section, (point3f *)((byte *)&request + 0x24));
                *((bool *)&request + 0x20) = true;
                *(s_path_node_position *)((byte *)&request + 0x30) = view->investigation_destination;
                *(long *)((byte *)&request + 0x40) = *(long *)((byte *)view + 0x74);
                *(short *)((byte *)&request + 0x44) = sector;
                distance = path_point_world_distance(&view->investigation_destination, &actor->position);
            }
            else
            {
                *((bool *)&request + 0x52) = false;
                distance = node->distance;
            }
    }
        s_character_db0_flags const *movement = (s_character_db0_flags const *)actor_get_character_tracking_settings(actor_index);
        long minimum;
        if (movement)
        {
            minimum = (long)(movement->minimum_inspection_distance > distance ? distance : movement->minimum_inspection_distance);
            *(long *)((byte *)&request + 0x684) = minimum;
            *(long *)((byte *)&request + 0x688) = (long)movement->full_score_distance;
    }
        else
        {
            minimum = 0;
            *(long *)((byte *)&request + 0x684) = 0;
            *(long *)((byte *)&request + 0x688) = 100;
    }
        *(real *)((byte *)&request + 0x48) = 2.0f;
        *((bool *)&request + 0x46) = true;
        *(real *)((byte *)&request + 0x4c) = (real)minimum;
        *((bool *)&request + 0x50) = true;
        *((bool *)&request + 0x59) = character && (*character & 1);
        s_object_marker *request_markers = has_markers ? markers : NULL;
        *(s_object_marker **)((byte *)&request + 0x64) = request_markers;
        if (state->maximum_distance != 0.0f)
            *(real *)((byte *)&request + 0x1c) = state->maximum_distance;
        if (actor->has_valid_path && actor_get(actor_index)->route_status != 2)
        {
            s_reference actor_reference = actor->claimed_firing_position;
            if (!REFERENCE_EQUAL(actor_reference, g_firing_position_none))
            {
                *((bool *)&request + 0x692) = true;
                *(s_reference *)((byte *)&request + 0x694) = actor_reference;
            }
    }

        byte *scratch = ai_scratch_buffer_get();
        s_firing_position_candidate_view entry;
        {
            long other_actor;
            bool unknown;
            s_reference reference = firing_position_search_with_fallback((s_prop_search *)&request, actor_index,
                &entry, &other_actor, scratch, &unknown);
            if (REFERENCE_EQUAL(reference, g_firing_position_none) || *(short *)((byte *)&entry + 8) > 1)
            {
                state->is_finished = true;
                g_actor_behavior_handler_table[0x23]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
            }
            else
            {
                s_firing_position_definition_view *location = firing_position_resolve_reference(reference);
                bool available = false;
                bool success = false;
                if (*(short *)((byte *)&entry + 0x5c) != 0 &&
                    *(long *)((byte *)location + 0x14) != NONE &&
                    *(long *)((byte *)location + 0x14) != 0xffff)
                {
                    success = actor_set_cover_pose_goal((s_actor_cover_pose const *)&entry, actor_index, reference,
                        (s_actor_cover_marker const *)request_markers, true, &state->point, &state->facing,
                        (signed char *)&state->cover_pose_type, &available);
                    if (success)
                    {
                        state->has_cover_goal = true;
                        state->has_requested_pose = false;
                    }
                    else if (available)
                        reference = g_firing_position_none;
                }
                if (!available && !success)
                    reference = actor_adopt_firing_position(actor_index, reference, other_actor, scratch, unknown, true);
                if (!REFERENCE_EQUAL(reference, g_firing_position_none))
                {
                    state->has_move_goal = true;
                    actor->can_pass_through = true;
                }
                else
                {
                    state->is_finished = true;
                    g_actor_behavior_handler_table[0x23]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
                }
            }
    }
        ai_scratch_buffer_release(scratch);
    }
    return result;
}
