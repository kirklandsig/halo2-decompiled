// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "data_array.h"
#include "ai_dialogue_requests.h"
#include "actor_movement_goals.h"
#include "actor_path_settings.h"
#include "actor_shared_records.h"

/* slot types 0x64, 0x65 and 0x66, the slot groups 0x62 and 0x63, and the
   slot tests 0x1c and 0x1f */

struct s_slot_64
{
	s_slot_header header;
	long prop_index;
	short unknown10;
	short unknown12;
	byte unknown14[2];
	bool unknown16;
	bool unknown17;
	bool unknown18;
	bool unknown19;
	byte unknown1a[2];
	s_path_node_position unknown1c;
	long unknown2c;
	byte unknown30[0x40 - 0x30];
};

/* the same slot's block after its header (s_slot's unknownc), offsets 0xc
   lower */
struct s_slot_64_data
{
	long prop_index;
	short unknown04;
	short unknown06;
	byte unknown08[2];
	bool unknown0a;
	bool unknown0b;
	bool unknown0c;
	bool unknown0d;
	byte unknown0e[2];
	s_path_node_position unknown10;
	long unknown20;
	byte unknown24[0x34 - 0x24];
};

struct s_slot_66
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d[3];
	long unknown10;
	byte unknown14[0x40 - 0x14];
};

short __stdcall actor_behavior_enemy_body_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_enemy_body_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_release_prop(long actor_index, s_slot *slot, long index);
void __stdcall actor_behavior_release_object(long actor_index, s_slot *slot, long index);
bool __stdcall actor_behavior_body_visit_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_enemy_body_control(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_ally_body_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_64_update48(long actor_index, s_slot *slot);
short __stdcall actor_behavior_regroup_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_regroup_move(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_postcombat_start(long actor_index, s_slot *slot);
short __stdcall actor_behavior_postcombat_choose_initial(long actor_index, short level, t_slot_choice_argument active);
short __stdcall actor_behavior_postcombat_choose(long actor_index, short level, t_slot_choice_argument active);
short __stdcall actor_behavior_inspect_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_grenade_probe_trigger(long actor_index, s_slot *slot);

inline void actor_request_unit_vocalization(long actor_index, short type)
{
	long unit_index = actor_get(actor_index)->unknown018;

	if (unit_index != NONE)
		vocalization_request(type, unit_index, NONE, NONE, NONE, NULL);
}

void actor_change_combat_focus(long prop_index, long actor_index);
void *actor_get_character_search_settings(long actor_index);

// Ends a visit if the body disappears, the approach takes too long or the wait on arrival expires.
// @retail 0x1b3590
short __stdcall actor_behavior_body_visit_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_64 *state = (s_slot_64 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->prop_index == NONE)
	{
		result = g_actor_behavior_result_none;
	}
	else if (state->unknown17 && actor_get(actor_index)->unknown504 == 2 || state->unknown18)
	{
		if (--state->unknown10 <= 0)
			result = g_actor_behavior_result_none;
	}
	else if (--state->unknown12 <= 0)
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Sends the actor to the recorded location of the body once its path sector is known.
// @retail 0x1b3600
bool __stdcall actor_behavior_body_visit_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_64 *state = (s_slot_64 *)slot_state_get(slot);
	bool result = true;

	if (actor->unknown040 && !state->unknown17)
	{
		if (state->unknown2c != NONE)
			result = actor_set_point_goal(actor_index, &state->unknown1c, state->unknown2c, NONE, false);
		else
			result = false;
		if (result)
		{
			actor->unknown4cc = 1.0f;
			state->unknown17 = true;
		}
	}
	return result;
}

// Returns priority three when the current target is an unclaimed enemy body.
// @retail 0x1b3670
short __stdcall actor_behavior_enemy_body_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);

		if (node->type == 6 && !(object_get(node->object_index)->unknownb2 & 1))
			result = 3;
	}
	return result;
}

struct s_actor_body_visit_state
{
    long field_0;
    short field_4;
    short field_6;
    short field_8;
    bool field_a;
    bool field_b;
    long field_c;
    s_path_node_position field_10;
    long field_20;
    real field_24;
};

void __stdcall prop_update_path_location(long arg_0);
extern "C" void * __cdecl memset(void *, int, unsigned int);

// Marks the enemy body as claimed and allows fifteen seconds to reach it and four to stay.
// @retail 0x1b36e0
bool __stdcall actor_behavior_enemy_body_start(long actor_index, s_slot *slot)
{
    s_actor_view *local_0 = actor_get(actor_index);
    s_actor_body_visit_state *local_3 = (s_actor_body_visit_state *)((byte *)slot + 0xc);
    s_prop_node_view *local_1 = prop_node_get(local_0->prop_index);
    s_prop_state_view *local_2 = prop_node_state(local_1);
    byte *local_4 = &object_get(local_1->object_index)->unknownb2;
    *local_4 |= 1;
    memset(local_3, 0, sizeof(*local_3));
    local_3->field_6 = (short)real_to_long(g_game_time_globals->field_2_3 * 15.0f);
    local_3->field_4 = (short)real_to_long(g_game_time_globals->field_2_3 * 4.0f);
    local_3->field_0 = local_0->prop_index;
    local_3->field_24 = 1.5f;
    prop_update_path_location(local_0->prop_index);
    local_3->field_8 = 2;
    local_3->field_10 = local_2->unknown48;
    long local_7 = *(long *)((byte *)local_2 + 0x44);
    local_3->field_20 = local_7;
    local_3->field_a = false;
    local_3->field_b = false;
    return true;
}

// Checks the visit timers and restores the enemy body as the current target while the visit continues.
// @retail 0x1b3820
short __stdcall actor_behavior_enemy_body_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = actor_behavior_body_visit_evaluate(actor_index, slot, active);

	if (result == g_actor_behavior_result_continue)
	{
		s_slot_64 *state = (s_slot_64 *)slot;

		if (actor_get(actor_index)->prop_index != state->prop_index && state->prop_index != NONE)
			actor_change_combat_focus(state->prop_index, actor_index);
	}
	return result;
}

/* (retail reads slot from its argument twice, once for the target and once
   after the distance test: the parameter is volatile for that) */
// @retail 0x1b3880
void __stdcall actor_behavior_enemy_body_control(long actor_index, s_slot *volatile slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)datum_get_inlined(g_prop_references, actor->prop_index);
		s_path_node_position *target = &((s_slot_64 *)slot)->unknown1c;
		real distance_squared;

		if (target->output_index == NONE)
		{
			vector3f v;

			vector3d_from_points3d(&target->point, &actor->position, &v);
			distance_squared = (v.k * v.k + v.i * v.i) + v.j * v.j;
		}
		else
		{
			point3f point;
			vector3f v;

			path_point_get_world_position(target, &point);
			vector3d_from_points3d(&point, &actor->position, &v);
			distance_squared = (v.j * v.j + v.k * v.k) + v.i * v.i;
		}
		actor->unknown41c = 3;
		actor->unknown420 = 2;
		actor->unknown430 = 2;
		actor->unknown434 = 2;
		actor->unknown444 = NONE;
		if (distance_squared < 2.25f)
		{
			s_slot_64 *state;

			actor->unknown488 = true;
			actor->unknown4a2 = true;
			state = (s_slot_64 *)slot;
			if (!state->unknown16 && node)
			{
				ai_dialogue_request_actor_line(0x60, actor_index, NULL, node->object_index, NONE);
				state->unknown16 = true;
			}
		}
	}
}

// Returns priority three for an unclaimed fallen ally within 3.5 units whose position is known.
// @retail 0x1b39e0
short __stdcall actor_behavior_ally_body_priority(long actor_index)
{
	long result = 0;
	s_record_pool *object_pool = g_object_headers;
	s_record_pool *node_pool = g_prop_references;

	long prop_index = actor_get(actor_index)->first_prop_index;

	while (prop_index != NONE)
	{
		s_prop_node_view *node = (s_prop_node_view *)(node_pool->data + (prop_index & 0xffff) * sizeof(s_prop_node_view));

		prop_index = node->next_index;
		if (node->type != 7) continue;
		if (!(node->unknown28 < 3.5f)) continue;
		if (prop_node_state(node)->unknown00 == NONE) continue;
		if (((s_slot_object_view *)((s_object_header_view *)object_pool->data)[node->object_index & 0xffff].object)->unknownb2 & 1) continue;
		result = 3;
		break;
	}
	return (short)result;
}

// Claims the first nearby fallen ally, saves its position, sets the visit timers and requests a callout.
// @retail 0x1b3a80
bool __stdcall actor_behavior_ally_body_start(long actor_index, s_slot *slot)
{
    bool result = false;
    s_actor_body_visit_state *local_0 = (s_actor_body_visit_state *)((byte *)slot + 0xc);
    long local_1 = actor_get(actor_index)->first_prop_index;
    long local_2 = NONE;

    while (local_1 != NONE)
    {
        s_prop_node_view *local_3 = prop_node_get(local_1);
        long local_10 = local_1;

        local_1 = local_3->next_index;
        if (local_3->type != 7) continue;
        if (!(local_3->unknown28 < 3.5f)) continue;
        if (prop_node_state(local_3)->unknown00 == NONE) continue;
        if (object_get(local_3->object_index)->unknownb2 & 1) continue;
        local_2 = local_10;
        break;
    }
    if (local_2 != NONE)
    {
        s_prop_node_view *local_3 = prop_node_get(local_2);
        s_prop_state_view *local_4 = prop_node_state(local_3);
        byte *local_5 = &object_get(local_3->object_index)->unknownb2;
        *local_5 |= 1;
        memset(local_0, 0, sizeof(*local_0));
        local_0->field_6 = (short)real_to_long(g_game_time_globals->field_2_3 * 15.0f);
        local_0->field_4 = (short)real_to_long(g_game_time_globals->field_2_3 * 4.0f);
        local_0->field_0 = local_2;
        local_0->field_24 = 1.0f;
        prop_update_path_location(local_2);
        local_0->field_8 = 2;
        local_0->field_10 = local_4->unknown48;
        local_0->field_20 = *(long *)((byte *)local_4 + 0x44);
        local_0->field_a = false;
        local_0->field_b = false;
        long local_8 = actor_get(actor_index)->unknown018;
        if (local_8 != NONE)
            vocalization_request(0x62, local_8, local_3->object_index, NONE, NONE, NULL);
        result = true;
    }
    return result;
}


// Chooses a child behavior and ends idle activity when the clump leaves its postcombat state.
// @retail 0x1b3e20
short __stdcall actor_behavior_postcombat_choose(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, active);

	if (actor->unknown07c != NONE && element_502420_get(actor->unknown07c)->unknown26 != 1 &&
		(actor->slots[level].unknown4 == NONE || actor->slots[level + 1].type == 5))
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Gives priority three to a clump member that has neither sought nor been chosen by a partner.
// @retail 0x1b3ea0
short __stdcall actor_behavior_regroup_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->unknown07c != NONE && !actor->unknown314.bit0 && !actor->unknown314.bit1)
		result = 3;
	return result;
}

// Clears the chosen partner, resets movement and marks the actor as looking for a clump member.
// @retail 0x1b3ee0
bool __stdcall actor_behavior_regroup_start(long actor_index, s_slot *slot)
{
	s_slot_66 *state = (s_slot_66 *)slot;
	s_actor_view *actor = actor_get(actor_index);

	state->unknown0c = false;
	state->unknown10 = NONE;
	actor_reset_state(actor_index);
	actor->unknown314.bit0 = true;
	return true;
}

// Ends when the partner disappears or the actor arrives, calling out to the partner on arrival.
// @retail 0x1b3f60
short __stdcall actor_behavior_regroup_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_66 *state = (s_slot_66 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->unknown0c && state->unknown10 == NONE)
		return g_actor_behavior_result_none;
	if (actor_get(actor_index)->unknown504 == 2)
	{
		if (state->unknown10 != NONE)
			ai_dialogue_request_actor_line(0x63, actor_index, NULL, actor_get(state->unknown10)->unknown018, NONE);
		return g_actor_behavior_result_none;
	}
	return result;
}

// Requests a callout, clears pairing flags and starts a postcombat interval of ten to fifteen seconds.
// @retail 0x1b4240
bool __stdcall actor_behavior_postcombat_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_64_data *state = (s_slot_64_data *)slot->unknownc;
	real seconds = random_real_between(&g_random_seeds->unknown0, NULL, 0, 10.0f, 15.0f);

	actor_request_unit_vocalization(actor_index, 0x61);
	state->unknown04 = 0;
	state->unknown0a = false;
	state->prop_index = actor->prop_index;
	state->unknown0d = false;
	state->unknown06 = (short)real_to_long(g_game_time_globals->field_2_3 * seconds);
	memset(&actor->unknown314, 0, sizeof(actor->unknown314));
	return true;
}

// Switches to visiting allies and regrouping once the first postcombat phase is complete.
// @retail 0x1b4310
short __stdcall actor_behavior_postcombat_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_64 *state = (s_slot_64 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->unknown19)
		result = 0x63;
	return result;
}

// Returns priority three for an eligible actor when its clump has just left combat.
// @retail 0x1b4330
short __stdcall actor_behavior_postcombat_priority(long actor_index)
{
	short result = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown07c != NONE && actor->unknown227 && element_502420_get(actor->unknown07c)->unknown26 == 1)
		result = 3;
	return result;
}

// Invalidates the stored destination sector when the postcombat behavior resets.
// @retail 0x1b4480
void __stdcall actor_behavior_postcombat_reset(long actor_index, s_slot *slot)
{
	s_slot_64 *state = (s_slot_64 *)slot;

	state->unknown2c = NONE;
}

long clump_classify_side_losses(long clump_index);

// Chooses an initial action, requests a callout after eight seconds and schedules regrouping when idle.
// @retail 0x1b4390
short __stdcall actor_behavior_postcombat_choose_initial(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_64 *state = (s_slot_64 *)&actor->slots[level];
	state->unknown10++;
	state->unknown12--;
	short result = actor_behavior_postcombat_choose(actor_index, level, active);
	if (state->unknown12 <= 0)
	{
		*(volatile short *)&state->unknown12 = 0;
		if (((volatile s_slot_64 *)state)->header.unknown4 != NONE && actor->slots[level + 1].type == 5)
			state->unknown19 = true;
	}
	if (state->unknown10 >= g_game_time_globals->field_2_3 * 8 && !state->unknown16 && actor->unknown07c != NONE)
	{
		short type;
		switch ((short)clump_classify_side_losses(actor->unknown07c))
		{
		case 0: type = 0x5f; break;
		case 1: type = 0x5d; break;
		case 2: type = 0x5e; break;
		}
		ai_dialogue_request_actor_line(type, actor_index, NULL, NONE, NONE);
		state->unknown16 = true;
	}
	return result;
}

// Saves the current target and resets the timer and flags for visiting fallen allies or regrouping.
// @retail 0x1b4490
bool __stdcall actor_behavior_postcombat_allies_start(long actor_index, s_slot *slot)
{
	s_slot_64 *state = (s_slot_64 *)slot;
	s_actor_view *actor = actor_get(actor_index);

	state->unknown10 = 0;
	state->unknown16 = false;
	state->prop_index = actor->prop_index;
	state->unknown19 = false;
	return true;
}

// Selects inspection when the actor has the required character settings and a tracked target.
// @retail 0x1b44d0
short __stdcall actor_behavior_inspect_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor_get_character_search_settings(actor_index) && actor->prop_index != NONE && prop_node_view(prop_node_get(actor->prop_index)))
		result = 0x23;
	return result;
}

long g_actor_behavior_enemy_body_mask = 0x7fe;

// retail sets mask at start-up (0x377b40) from the constant at 0x46f6dc
s_slot_handler_2 g_actor_behavior_enemy_body =
{
	{
		0x65, 2, 0, -2, 0,
		actor_behavior_enemy_body_priority, actor_behavior_enemy_body_evaluate, actor_behavior_enemy_body_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_body_visit_move, 0, actor_behavior_enemy_body_control
};
static c_slot_mask_initializer initialize_mask_47e210(g_actor_behavior_enemy_body.head.mask, g_actor_behavior_enemy_body_mask);

long g_actor_behavior_ally_body_mask = 0x7fe;

// retail sets mask at start-up (0x377b50) from the constant at 0x46f6e0
s_slot_handler_2 g_actor_behavior_ally_body =
{
	{
		0x64, 2, 0, -2, 0,
		actor_behavior_ally_body_priority, actor_behavior_body_visit_evaluate, actor_behavior_ally_body_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_body_visit_move, 0, actor_behavior_64_update48
};
static c_slot_mask_initializer initialize_mask_47e260(g_actor_behavior_ally_body.head.mask, g_actor_behavior_ally_body_mask);

s_slot_handler_2 g_actor_behavior_regroup =
{
	{
		0x66, 2, 0x7ff, -2, 0,
		actor_behavior_regroup_priority, actor_behavior_regroup_evaluate, actor_behavior_regroup_start, 0, NONE, {0},
		actor_behavior_release_object, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_regroup_move, 0, slot_proc_nothing
};

/* the children of slot group 0x62 */
s_slot_child g_actor_behavior_postcombat_child_table[2] =
{
	{0x65, 0, -2, {0}, -1.0f, 0, 0},
	{5, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_postcombat_mask = 0x1c0f;

// retail sets mask at start-up (0x377b60) from the constant at 0x46f70c
s_slot_handler_1 g_actor_behavior_postcombat =
{
	{
		0x62, 1, 0, -2, 0,
		actor_behavior_postcombat_priority, actor_behavior_postcombat_evaluate, actor_behavior_postcombat_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, actor_behavior_postcombat_reset, 0, 0, 0
	},
	actor_behavior_postcombat_choose_initial, 2, g_actor_behavior_postcombat_child_table
};
static c_slot_mask_initializer initialize_mask_47e300(g_actor_behavior_postcombat.head.mask, g_actor_behavior_postcombat_mask);

/* the children of slot group 0x63 */
s_slot_child g_actor_behavior_postcombat_allies_child_table[3] =
{
	{0x64, 0, NONE, {0}, 0.0f, 0, 0},
	{0x66, 0, NONE, {0}, 0.0f, 0, 0},
	{5, 0, NONE, {0}, 0.0f, 0, 0},
};

// retail sets mask at start-up (0x377b70) from the constant at 0x46f70c
s_slot_handler_1 g_actor_behavior_postcombat_allies =
{
	{
		0x63, 1, 0, -2, 0,
		0, 0, actor_behavior_postcombat_allies_start, 0, NONE, {0},
		0, actor_behavior_release_prop, 0, actor_behavior_postcombat_reset, 0, 0, 0
	},
	actor_behavior_postcombat_choose, 3, g_actor_behavior_postcombat_allies_child_table
};
static c_slot_mask_initializer initialize_mask_47e350(g_actor_behavior_postcombat_allies.head.mask, g_actor_behavior_postcombat_mask);

long g_actor_behavior_inspect_trigger_mask = 0x7fc;

// retail sets mask at start-up (0x377b80) from the constant at 0x46f74c
s_slot_handler_0 g_actor_behavior_inspect_trigger =
{
	0x1c, 0, 0, -2, 0, actor_behavior_inspect_trigger
};
static c_slot_mask_initializer initialize_mask_47e39c(g_actor_behavior_inspect_trigger.mask, g_actor_behavior_inspect_trigger_mask);

long g_actor_behavior_grenade_probe_trigger_mask = 0x7f0;

// retail sets mask at start-up (0x377b90) from the constant at 0x46f750
s_slot_handler_0 g_actor_behavior_grenade_probe =
{
	0x1f, 0, 0, -2, 0, actor_behavior_grenade_probe_trigger
};
static c_slot_mask_initializer initialize_mask_47e3b0(g_actor_behavior_grenade_probe.mask, g_actor_behavior_grenade_probe_trigger_mask);

long character_movement_settings_get(long index);
void actor_update_path_location(long actor_index);
short actor_behavior_find_level(long owner_index, short type);

// Walks to the closest reachable clump member that is not also looking for a partner.
// @retail 0x1b3fd0
bool __stdcall actor_behavior_regroup_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	if (actor->unknown07c == NONE)
		result = false;
	else if (actor->unknown040 && !((s_slot_66 *)slot)->unknown0c)
	{
		byte *movement = (byte *)character_movement_settings_get(actor->unknown054);
		actor_update_path_location(actor_index);
		s_path_source source;
		memset(&source, 0, sizeof(source));
		source.radius = *(real *)(movement + 4);
		source.unknown04 = false;
		source.object_index = NONE;
		source.unknown0c = NONE;
		source.unknown4c = 0.0f;
		source.has_point = true;
		source.point = *(s_path_point *)&actor->unknown27c.point;
		source.unknown24 = actor->unknown27c.unknown10;
		source.unknown45 = true;
		source.unknown48 = 10.0f;
		s_path_settings settings;
		actor_build_path_settings(actor_index, &settings);
		byte *scratch = ai_scratch_buffer_get();
		path_search_initialize((s_path_search_state *)scratch, NULL, &settings, &source, 0);
		if (path_search_run(scratch))
		{
			s_clump_member_iterator iterator;
			s_actor_view *member;
			iterator.next_index = element_502420_get(actor->unknown07c)->first_actor_index;
			iterator.index = NONE;
			long best_index = NONE;
			real best_distance = 50.0f;
			while ((member = element_502420_member_next(&iterator)) != 0)
			{
				if (member != actor && actor_behavior_find_level(iterator.index, 0x66) == NONE)
				{
					actor_update_path_location(iterator.index);
					real distance;
					if (path_estimate_distance(scratch, member->unknown27c.unknown10,
							(s_actor_point_target const *)&member->unknown27c.point, &distance, 0, 0) && best_distance > distance)
					{
						best_index = iterator.index;
						best_distance = distance;
					}
				}
			}
			if (best_index != NONE)
			{
				s_actor_view *selected = actor_get(best_index);
				if (actor_set_point_goal(actor_index, &selected->unknown27c.point, selected->unknown27c.unknown10, selected->unknown018, false))
				{
					actor->unknown4cc = 1.5f;
					((s_slot_66 *)slot)->unknown10 = best_index;
					selected->unknown314.bit1 = true;
				}
				else
					result = false;
			}
			else
				result = false;
		}
		else
			result = false;
		ai_scratch_buffer_release(scratch);
	}
	return result;
}


bool actor_plan_grenade_throw(long actor_index, s_path_node_position const *point, long target_index, bool unknown);
void *actor_get_current_grenade_settings(long actor_index);

// Tries a grenade at the last sighting after cooldown and chance checks and announces a successful plan.
// @retail 0x1b4560
short __stdcall actor_behavior_grenade_probe_trigger(long actor_index, s_slot *slot)
{
    s_actor_view *actor = actor_get(actor_index);
    long object_index;
    if (actor->prop_index != NONE &&
        (object_index = actor->unknown018, !unit_animation_blocks_new_action(object_index)) && g_ai_shared_state->unknown340)
    {
        s_prop_node_view *node = prop_node_get(actor->prop_index);
#pragma inline_depth(0)
        s_prop_view_fields *view = (s_prop_view_fields *)prop_view_get_from_node((s_prop_node *)node);
#pragma inline_depth()
        if (view && view->unknown06 == 3 && view->unknown10 >= 0)
        {
            byte *entry = (byte *)actor_get_current_grenade_settings(actor_index);
            if (entry && *(short *)(entry + 6) != NONE &&
                (*(long *)((byte *)actor + 0x7c8) == NONE ||
                 (g_game_time_globals->game_time - *(long *)((byte *)actor + 0x7c8)) * g_game_time_globals->rate >= *(real *)(entry + 0x28)) &&
                random_draw_fraction(&g_random_seeds->unknown0) < *(real *)(entry + 0x2c) && actor->unknown07c != NONE &&
                actor_plan_grenade_throw(actor_index, &view->unknown18, NONE, false))
            {
                ai_dialogue_request_actor_line(0x21, actor_index, 0, node->object_index, NONE);
            }
        }
    }
    return g_actor_behavior_result_none;
}
