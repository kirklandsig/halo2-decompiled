// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "actor_shared_records.h"

/* slot type 0x23 */

struct s_slot_23
{
	s_slot_header header;
	bool unknown0c;
	bool unknown0d;
	short unknown0e;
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
    bool unknown00;
    bool unknown01;
    short unknown02;
    real unknown04;
    byte unknown08[0x0f - 0x08];
    bool unknown0f;
    bool unknown10;
    char unknown11;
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

// Returns the priority for checking the place where a lost target is believed to be.
// @retail 0x1b84a0
short __stdcall actor_behavior_inspect_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_index != NONE && !actor->unknown223)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->unknown24 >= 3 && (view->unknown70 == 1 || !prop_is_last_position_checked(node)))
			result = 3;
	}
	return result;
}

// Clears the behavior's state; refuses when the actor has no target or still perceives it well.
// @retail 0x1b8540
bool __stdcall actor_behavior_inspect_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && prop_node_get(actor->prop_index)->unknown27 < 2)
	{
		s_slot_23 *state = (s_slot_23 *)slot;

		state->unknown0c = false;
		state->unknown0d = false;
		state->unknown0e = 0;
		result = true;
	}
	return result;
}

real actor_get_remaining_path_length(long actor_index);
void *actor_get_character_tracking_settings(long actor_index);

/* the block of the actor's character tag actor_get_character_tracking_settings returns */
struct s_character_db0_flags
{
	byte flags;
	byte unknown01[0xc - 1];
	real unknown0c;
	real unknown10;
};

bool actor_has_arrived(long index);
bool actor_request_cover_pose(long actor_index, short unknown, s_path_node_position const *point, bool face_prop, vector3f const *facing);
void actor_remember_firing_position(long actor_index, s_reference reference, bool unknown);

/* slot type 0x23, update: once the actor stands at its prop's position, it
   turns to face it; then it lets the prop go */
// @retail 0x1b89d0
void __stdcall actor_behavior_inspect_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_23_data *state = (s_slot_23_data *)slot->unknownc;

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (!view)
		{
			state->unknown00 = true;
			return;
		}
		if (state->unknown00)
			return;

		state->unknown00 = state->unknown01 && actor_has_arrived(actor_index);
		if (state->unknown00)
		{
			if (!state->unknown0f || !state->unknown11 || state->unknown10)
				return;

			actor_request_cover_pose(actor_index, state->unknown11, &state->point, true, &state->facing);
			state->unknown10 = true;
			state->unknown00 = false;
		}

		if (view->unknown70 != 0 || !prop_is_last_position_checked(node))
			return;

		actor_remember_firing_position(actor_index, actor->unknown418, false);
		state->unknown00 = true;
	}
	else
		state->unknown00 = true;
}

// Looks at the target's believed place, or along the path while the actor still has far to go.
// @retail 0x1b8ae0
void __stdcall actor_behavior_inspect_check_position_look(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));
		s_slot_23_data *state = (s_slot_23_data *)slot->unknownc;

		actor->unknown4a2 = true;
		if (view->unknown06 != 2)
			state->unknown02 = g_game_time_globals->field_2_3;
		else if (state->unknown02 > 0)
			state->unknown02--;

		s_actor_view *current = actor_get(actor_index);
		if (current->unknown50c && current->unknown504 == 1 &&
			!(actor_get_remaining_path_length(actor_index) < 2.0f) && state->unknown02 <= 0)
		{
			actor->unknown41c = 3;
			actor->unknown420 = 0;
		}
		else if (view->unknown70 == 0)
		{
			actor->unknown420 = 2;
			actor->unknown41c = 4;
		}
		else if (view->unknown70 == 1)
		{
			point3f point;

			path_point_get_world_position(&view->unknown78, &point);
			actor->unknown420 = 3;
			actor->unknown424.point = point;
			actor->unknown41c = 4;
		}

		if (actor->unknown229)
			actor->unknown482 = true;

		s_character_db0_flags *character = (s_character_db0_flags *)actor_get_character_tracking_settings(actor_index);

		if (character && (character->flags & 2) && actor->unknown086 <= 3)
			actor->unknown483 = true;
	}
}

// Ends the behavior once its finished flag is set.
// @retail 0x1b8c60
short __stdcall actor_behavior_inspect_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_23 *state = (s_slot_23 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->unknown0c)
		result = g_actor_behavior_result_none;
	return result;
}

long g_actor_behavior_inspect_mask = 0xffc;

// retail sets mask at start-up (0x377ce0) from the constant at 0x46fb88
s_slot_handler_2 g_actor_behavior_inspect =
{
	{
		0x23, 2, 0, -2, 0,
		actor_behavior_inspect_priority, actor_behavior_inspect_evaluate, actor_behavior_inspect_start, slot_proc_nothing, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_inspect_move, actor_behavior_inspect_tick, actor_behavior_inspect_check_position_look
};
static c_slot_mask_initializer initialize_mask_47e908(g_actor_behavior_inspect.head.mask, g_actor_behavior_inspect_mask);

void *actor_get_character_crouch_settings(long actor_index);
bool __stdcall actor_collect_object_cover_positions(long actor_index, point3f const *point,
    s_object_marker *markers, short *indices);
short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);
struct s_actor_cover_pose;
struct s_actor_cover_marker;
bool actor_set_cover_pose_goal(s_actor_cover_pose const *entries, long actor_index, s_reference reference, s_actor_cover_marker const *source,
    bool alternate, s_path_node_position *point, vector3f *facing,
    signed char *type, bool *available);

// Picks a position that overlooks the target's believed place, or a corner to peek from, and moves there.
// @retail 0x1b85a0
bool __stdcall actor_behavior_inspect_move(long actor_index, s_slot *slot)
{
    bool result = true;
    s_actor_view *actor = actor_get(actor_index);
    s_slot_23_data *state = (s_slot_23_data *)slot->unknownc;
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
            state->unknown0f = false;
            state->unknown10 = false;
            state->unknown11 = 0;
            has_markers = false;
            if (!*((bool *)actor + 0x3c) && actor->unknown227)
            {
                s_prop_state_view *node_state = prop_node_state(node);
                has_markers = actor_collect_object_cover_positions(actor_index, &node_state->position,
                    markers, marker_indices);
            }

            memset(&request, 0, sizeof(request));
            request.type = 3;
            if (view && view->unknown70 == 1)
            {
                path_point_get_world_position(&view->unknown78, (point3f *)((byte *)&request + 0x24));
                short sector = *(short *)((byte *)view + 0x84) == NONE ?
                    *(short *)((byte *)view + 0x72) :
                    structure_find_cluster_above_point(g_loaded_level_section, (point3f *)((byte *)&request + 0x24));
                *((bool *)&request + 0x20) = true;
                *(s_path_node_position *)((byte *)&request + 0x30) = view->unknown78;
                *(long *)((byte *)&request + 0x40) = *(long *)((byte *)view + 0x74);
                *(short *)((byte *)&request + 0x44) = sector;
                distance = path_point_world_distance(&view->unknown78, &actor->position);
            }
            else
            {
                *((bool *)&request + 0x52) = false;
                distance = node->unknown28;
            }
    }
        s_character_db0_flags const *movement = (s_character_db0_flags const *)actor_get_character_tracking_settings(actor_index);
        long minimum;
        if (movement)
        {
            minimum = (long)(movement->unknown0c > distance ? distance : movement->unknown0c);
            *(long *)((byte *)&request + 0x684) = minimum;
            *(long *)((byte *)&request + 0x688) = (long)movement->unknown10;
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
        if (state->unknown04 != 0.0f)
            *(real *)((byte *)&request + 0x1c) = state->unknown04;
        if (actor->unknown50c && actor_get(actor_index)->unknown504 != 2)
        {
            s_reference actor_reference = actor->unknown418;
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
                state->unknown00 = true;
                g_actor_behavior_handler_table[0x23]->unknown8 = g_actor_behavior_decision_stamp;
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
                        (signed char *)&state->unknown11, &available);
                    if (success)
                    {
                        state->unknown0f = true;
                        state->unknown10 = false;
                    }
                    else if (available)
                        reference = g_firing_position_none;
                }
                if (!available && !success)
                    reference = actor_adopt_firing_position(actor_index, reference, other_actor, scratch, unknown, true);
                if (!REFERENCE_EQUAL(reference, g_firing_position_none))
                {
                    state->unknown01 = true;
                    actor->unknown4ae = true;
                }
                else
                {
                    state->unknown00 = true;
                    g_actor_behavior_handler_table[0x23]->unknown8 = g_actor_behavior_decision_stamp;
                }
            }
    }
        ai_scratch_buffer_release(scratch);
    }
    return result;
}
