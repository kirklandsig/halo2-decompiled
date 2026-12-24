// @flags /O2 /Ob1 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_COMBAT.CPP: the slot handlers of types 0xe and 0xf
   (0x47de20..0x47dec0) */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include "structure_cluster_visibility.h"
#include "props.h"

/* the state of a slot of type 0xe */
struct s_slot_0e
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d[0x40 - 0xd];
};

/* the state of a slot of type 0xf */
struct s_slot_0f
{
	s_slot_header header;
	bool unknown0c;
	bool unknown0d;
	short ticks;
	short timer;
	bool unknown12;
	bool unknown13;
	bool unknown14;
	bool unknown15;
	bool unknown16;
	bool unknown17;
	s_path_node_position point;
	vector3f facing;
	char unknown34;
	byte unknown35[0x40 - 0x35];
};

struct s_prop_datum_0f
{
	byte unknown00[0x24];
	short unknown24;
	byte unknown26;
	char unknown27;
	byte unknown28[0x3c - 0x28];
};

bool actor_is_following_path(long index);
void actor_reset_movement_goal(long index);
bool actor_request_cover_pose(long actor_index, short unknown, s_path_node_position const *point, bool face_prop, vector3f const *facing);
short __stdcall actor_behavior_combat_choose(long actor_index, short level, t_slot_choice_argument active);
bool __stdcall actor_behavior_ranged_attack_move(long actor_index, s_slot *slot);
void __stdcall actor_behavior_ranged_attack_tick(long actor_index, s_slot *slot);
void __stdcall actor_behavior_ranged_attack_control(long actor_index, s_slot *slot);

/* ---- slot type 0xe ---- */

// Gives combat priority three when the current target is an enemy prop.
// @retail 0x1aeb60
short __stdcall actor_behavior_combat_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->prop_index != NONE && prop_node_get(actor->prop_index)->type == 1)
		result = 3;
	return result;
}

// Keeps the combat group running while the current target still qualifies.
// @retail 0x1aebb0
short __stdcall actor_behavior_combat_evaluate(long actor_index, s_slot *slot, bool active)
{
	return actor_behavior_combat_priority(actor_index) > 0 ? g_actor_behavior_result_continue : g_actor_behavior_result_none;
}

// Sets the combat stance and clears the four remembered positions and the group crouch flag.
// @retail 0x1aebd0
bool __stdcall actor_behavior_combat_start(long actor_index, s_slot *slot)
{
	s_slot_0e *state = (s_slot_0e *)slot;
	long i = 0;

	actor_get(actor_index)->unknown084 = 4;
	s_actor_view *actor = actor_get(actor_index);
	actor->unknown3fe = 3;
	do
	{
		actor->unknown400[i].reference = g_firing_position_none;
		i++;
	}
	while (i < 4);
	state->unknown0c = false;
	return true;
}

short __stdcall actor_behavior_choose_prioritized(long actor_index, short level, t_slot_choice_argument active);
short actor_behavior_find_level(long owner_index, short type);
real vector3f_normalize_get_length(vector3f *vector);
struct s_clump_object_view;
s_clump_object_view *clump_advance_member_walk(s_iterator *iterator);

// Picks a combat action by priority and decides when to crouch based on the weapon and nearby allies.
// @retail 0x1aec30
short __stdcall actor_behavior_combat_choose(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = actor_behavior_choose_prioritized(actor_index, level, active);
	long prop_index = actor->prop_index;
	if (prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(prop_index);
		if (result != g_actor_behavior_result_none && node->unknown24 >= 1 && node->unknown24 <= 2)
			*(short *)((byte *)actor + 0x306) = 0;
	}
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		byte *entry = (byte *)actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
		if (entry && (*entry & 2))
			actor->unknown449 = true;
	}
	bool *state = &((s_slot_0e *)((byte *)actor + 0x90 + level * sizeof(s_slot)))->unknown0c;
	if (!actor->unknown5d0 && actor->unknown07c != NONE && !actor->unknown229 && actor->unknown26c == NONE && prop_index != NONE)
	{
		if (actor->unknown040)
		{
			s_prop_state_view *prop = prop_node_state(prop_node_get(prop_index));
			real minimum = *state ? 2.0f : 2.5f;
			vector3f direction;
			vector3d_from_points3d(&actor->position, &prop->position, &direction);
			if (vector3f_normalize_get_length(&direction) > minimum)
			{
				real furthest = -50.0f;
				bool found = false;
				s_iterator iterator;
				clump_actor_iterator_begin(actor->unknown07c, &iterator);
				s_actor_view *other = (s_actor_view *)clump_advance_member_walk(&iterator);
				while (other)
				{
					if (other != actor && other->unknown26c == NONE && actor_behavior_find_level(iterator.index, 0xe) != NONE)
					{
						vector3f offset;
						vector3d_from_points3d(&actor->position, &other->position, &offset);
						if (9.0f > length_sq3f(&offset))
						{
							vector3f facing;
							vector3d_from_points3d(&actor->position, &other->position, &facing);
							real distance = dot3f(&direction, &facing);
							found = true;
							if (distance > furthest)
								furthest = distance;
						}
					}
					other = (s_actor_view *)clump_advance_member_walk(&iterator);
				}
				if (found)
				{
					if (*state)
					{
						if (furthest >= 2.0f)
							*state = true;
					}
					else if (-0.25f >= furthest)
						*state = true;
				}
			}
			else
				*state = false;
		}
	}
	else
		*state = false;
	actor->unknown449 = actor->unknown449 | (*(bool *)actor->unknown3dc | *state);
	return result;
}

/* ---- slot type 0xf ---- */

// Gives ranged attack priority three when the actor has a usable weapon and can see its target.
// @retail 0x1aef40
short __stdcall actor_behavior_ranged_attack_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor_can_fire(actor_index) && actor->prop_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_index);
		if (prop->unknown24 >= 1 && prop->unknown24 <= 2 && prop->unknown27 >= 1)
			result = 3;
	}
	return result;
}

PRIVATE __forceinline void actor_round_timer_ticks(real arg_0, short *arg_1)
{
    long local_0;
    __asm
    {
        fld arg_0
        fistp local_0
    }
    *arg_1 = (short)local_0;
}

// Sets a short movement delay, schedules a call in three to ten seconds and resets the firing pose.
// @retail 0x1aefc0
bool __stdcall actor_behavior_ranged_attack_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0f *state = (s_slot_0f *)slot;
	dword *seed = &g_random_seeds->unknown0;

	*seed = 1664525 * *seed + 1013904223;
	real local_0 = (real)(*seed >> 16) * (1.f / 65535.f);
	real seconds = 3.0f + 7.0f * local_0;
	real timer = (real)g_game_time_globals->field_2_3 * 0.2f;
	actor_round_timer_ticks(timer, &state->timer);
	real ticks = g_game_time_globals->field_2_3 * seconds;
	actor_round_timer_ticks(ticks, &state->ticks);
	state->unknown12 = false;
	state->unknown13 = false;
	state->unknown34 = false;
	state->unknown16 = false;
	state->unknown17 = false;
	state->unknown14 = false;
	state->unknown15 = !actor->unknown5d4;
	return true;
}

// Switches to holding position if the search fails and checks whether to continue when visibility drops.
// @retail 0x1af0a0
short __stdcall actor_behavior_ranged_attack_evaluate(long actor_index, s_slot *slot, s_slot *arg_2)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0f *state = (s_slot_0f *)slot;
	s_slot_0f *local_0 = (s_slot_0f *)arg_2;
	short finished = g_actor_behavior_result_none;
	short result;

	if (actor->prop_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_index);
		result = g_actor_behavior_result_continue;
		if (state->unknown12)
		{
			local_0->timer = 3;
			local_0->ticks = 2;
			local_0->unknown0d = true;
			local_0->unknown12 = true;
			local_0->unknown0c = true;
			result = 5;
		}
		else if (prop->unknown27 < 2 &&
			(REFERENCE_EQUAL(actor->unknown418, g_firing_position_none) || !actor_is_following_path(actor_index) || state->unknown13))
		{
			result = finished;
		}
	}
	else
		result = finished;
	return result;
}

/* the actor's weapon entry (actor_get_current_weapon_settings) as 0x1af530 reads it */
struct s_weapon_entry_0f
{
	byte unknown00[0x14];
	long unknown14;
	long unknown18;
	byte unknown1c[0x24 - 0x1c];
	long unknown24;
	long unknown28;
	long unknown2c;
	long unknown30;
};

/* the squad's variant (actor_get_character_variant) */
struct s_squad_variant_0f
{
	byte unknown00[0x24];
	short unknown24;
	byte unknown26[0x31 - 0x26];
	char unknown31;
};

real actor_get_remaining_path_length(long actor_index);
void *actor_get_character_variant(long actor_index);

// Returns the near and far ranges for the current weapon using the squad variant if present.
// @retail 0x1af530
bool actor_lookup_engagement_limits(long actor_index, long *b, long *a)
{
	s_weapon_entry_0f *entry = (s_weapon_entry_0f *)actor_get_current_weapon_settings(actor_index);
	bool result = false;

	if (entry)
	{
		s_squad_variant_0f *variant = (s_squad_variant_0f *)actor_get_character_variant(actor_index);

		*a = entry->unknown18;
		*b = entry->unknown14;
		if (variant)
		{
			short index = variant->unknown31 <= 0 ? variant->unknown24 : variant->unknown31 - 1;

			switch (index)
			{
			case 1:
				*a = entry->unknown28;
				*b = entry->unknown24;
				break;
			case 2:
				*a = entry->unknown30;
				*b = entry->unknown2c;
				break;
			}
		}
		result = true;
	}
	return result;
}

static __forceinline long real_to_long(real value);
/* a unit action state, returned by value through the caller's temporary */
struct s_unit_action_state
{
	short value;
	s_unit_action_state(short state) : value(state) {}
};
s_unit_action_state unit_action_get_pose_mode(long unit_index);

// Updates movement and call timers and requests the chosen firing pose when the actor arrives.
// @retail 0x1afb30
void __stdcall actor_behavior_ranged_attack_tick(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0f *state = (s_slot_0f *)slot;

	if (state->timer > 0)
	{
		state->timer--;
		if (!state->timer && actor->unknown227 && !actor->unknown229)
			actor_reset_movement_goal(actor_index);
	}
	state->ticks--;
	if (state->ticks <= 0)
	{
		if (actor->prop_index != NONE)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);
			s_ai_prop *prop = prop_get(node->unknown08);
			long now = g_game_time_globals->game_time;
			if ((real)(now - prop->unknown38) * g_game_time_globals->rate > 10.0f)
			{
				ai_dialogue_request_actor_line(0x96, actor_index, NULL, node->object_index, NONE);
				prop->unknown38 = now;
			}
		}
		state->ticks = (short)real_to_long(g_game_time_globals->field_2_3 * random_real_between(&g_random_seeds->unknown0, NULL, 0, 3.0f, 10.0f));
	}
	if (state->unknown16 && !state->unknown17 && state->unknown34 && actor_get(actor_index)->unknown504 == 2)
	{
		if (unit_action_get_pose_mode(actor->unknown018).value != 7)
		{
			actor_request_cover_pose(actor_index, state->unknown34, &state->point, true, &state->facing);
			state->unknown17 = true;
		}
	}
}

// Aims at the target and sets firing and crouch controls according to visibility and movement.
// @retail 0x1afcf0
void __stdcall actor_behavior_ranged_attack_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_0f *state = (s_slot_0f *)slot;

	if (actor->prop_index != NONE)
	{
		s_prop_datum_0f *prop = (s_prop_datum_0f *)prop_node_get(actor->prop_index);

		actor->unknown41c = 2;
		actor->unknown420 = 2;
		actor->unknown4a2 = true;
		if (prop->unknown27 >= 1)
		{
			actor->unknown488 = true;
			actor->unknown41c = 4;
			actor->unknown420 = 2;
		}
		else
		{
			if (!actor_is_following_path(actor_index) || 2.0f > actor_get_remaining_path_length(actor_index))
			{
				actor->unknown41c = 4;
				actor->unknown420 = 2;
			}
			if (actor->unknown229)
				actor->unknown482 = true;
		}
		if (actor->unknown5d0)
			state->unknown15 = false;
		if (state->unknown15)
			actor->unknown449 = false;
	}
}

/* ---- the handlers ---- */

s_slot_child g_actor_behavior_combat_child_table[27] =
{
	{0x2e, 1, NONE, {0}, 0.0f, 0, 0},
	{0x30, 1, NONE, {0}, 0.0f, 0, 0},
	{0x55, 1, NONE, {0}, 0.0f, 0, 0},
	{0x56, 1, NONE, {0}, 0.0f, 0, 0},
	{0x57, 1, NONE, {0}, 0.0f, 0, 0},
	{0x35, 1, NONE, {0}, 0.0f, 0, 0},
	{0x34, 1, NONE, {0}, 0.0f, 0, 0},
	{0x15, 1, NONE, {0}, 0.0f, 0, 0},
	{0x50, 1, 13, {0}, 1.0f, 0, 0},
	{0x33, 1, NONE, {0}, 0.0f, 0, 0},
	{0x13, 1, NONE, {0}, 0.0f, 0, 0},
	{0x14, 1, NONE, {0}, 0.0f, 0, 0},
	{0x12, 1, NONE, {0}, 0.0f, 0, 0},
	{0x4f, 1, NONE, {0}, 0.0f, 0, 0},
	{0x11, 1, NONE, {0}, 0.0f, 0, 0},
	{0x10, 1, NONE, {0}, 0.0f, 0, 0},
	{0x31, 1, NONE, {0}, 0.0f, 0, 0},
	{0xf, 1, NONE, {0}, 0.0f, 0, 0},
	{0x58, 1, NONE, {0}, 0.0f, 0, 0},
	{0x52, 1, NONE, {0}, 0.0f, 0, 0},
	{0x51, 1, NONE, {0}, 0.0f, 0, 0},
	{0x1b, 1, NONE, {0}, 0.0f, 0, 0},
	{0x22, 1, NONE, {0}, 0.0f, 0, 0},
	{0x16, 1, NONE, {0}, 0.0f, 0, 0},
	{0x5f, 0, NONE, {0}, 0.0f, 0, 0},
	{0x60, 1, NONE, {0}, 0.0f, 0, 0},
	{0x5, 1, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_combat_mask = 0x1ffc;

// retail sets mask at start-up (0x377ad0) from the constant at 0x46f65c
s_slot_handler_1 g_actor_behavior_combat =
{
	{
		0xe, 1, 0, -2, 0,
		actor_behavior_combat_priority, actor_behavior_combat_evaluate, actor_behavior_combat_start, 0, 1, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_combat_choose, 27, g_actor_behavior_combat_child_table
};
static c_slot_mask_initializer initialize_mask_47de20(g_actor_behavior_combat.head.mask, g_actor_behavior_combat_mask);

long g_actor_behavior_ranged_attack_mask = 0x17f8;

// retail sets mask at start-up (0x377ae0) from the constant at 0x46f660
s_slot_handler_2 g_actor_behavior_ranged_attack =
{
	{
		0xf, 2, 0, -2, 0,
		actor_behavior_ranged_attack_priority, (t_slot_evaluate)actor_behavior_ranged_attack_evaluate, actor_behavior_ranged_attack_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_ranged_attack_move, actor_behavior_ranged_attack_tick, actor_behavior_ranged_attack_control
};
static c_slot_mask_initializer initialize_mask_47de70(g_actor_behavior_ranged_attack.head.mask, g_actor_behavior_ranged_attack_mask);

struct s_bsp3d;
extern s_bsp3d *g_structure_bsp3d;
long bsp3d_find_leaf(s_bsp3d *arg_0, long arg_2, point3f *arg_1);
long object_get_controlling_parent(long arg_0);
struct s_object_motion_view;
void prop_sample_object_motion(long arg_0, s_object_motion_view *arg_1);
void actor_predict_aim_origin(long arg_0, long arg_1, point3f const *arg_2, void const *arg_3, void const *arg_4, point3f *arg_5);
struct s_collision_test_result;
bool __stdcall collision_trace_line(long arg_0, point3f const *arg_1, vector3f const *arg_2, long arg_3, long arg_4, s_collision_test_result *arg_5);

struct s_firing_target_motion
{
	byte field_0[4];
	real field_4;
	byte field_8[0x24 - 8];
	short field_24;
	byte field_26[0x5c - 0x26];
};

struct s_firing_target_location
{
	byte field_0[0x2c];
	short field_2c;
	byte field_2e[2];
	point3f field_30;
};

struct s_firing_target_header
{
	byte field_0[3];
	byte field_3;
	byte field_4[4];
	s_ai_object *field_8;
};

struct s_firing_target_parent
{
	byte field_0[0x14];
	long field_14;
};

struct s_firing_structure_leaves
{
	byte field_0[0x30];
	byte *field_30;
};

short __stdcall ai_rate_line_of_sight(short arg_2, point3f const *arg_1, point3f const *arg_4, short arg_3,
 long arg_0, long arg_5, bool arg_6, bool arg_7, bool arg_8, long *arg_9);


// Rates how much the line from a proposed firing point to the target is obstructed.
// @retail 0x1af5c0
short actor_rate_line_of_fire(long arg_0, long arg_1, point3f const *arg_2, long arg_3)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_prop_node_view *local_1 = prop_node_get(arg_1);
	s_firing_target_location *local_2 = (s_firing_target_location *)prop_state_get_from_ref((s_prop_datum *)local_1);
	long local_19 = local_1->object_index;
	s_firing_target_header *local_3 = &((s_firing_target_header *)g_object_headers->data)[local_19 & 0xffff];
	s_ai_object *local_4 = local_3->field_8;
	s_firing_target_motion local_7;
	long local_8;
	point3f position;
	long cluster_index = NONE;
	{
	point3f local_5 = *arg_2;

	prop_sample_object_motion(local_19, (s_object_motion_view *)&local_7);
	local_19 = local_1->object_index;
	local_3 = &((s_firing_target_header *)g_object_headers->data)[local_19 & 0xffff];
	if (local_3->field_3 == 0 && ((s_firing_target_parent *)local_4)->field_14 != NONE)
		local_8 = object_get_controlling_parent(((s_firing_target_parent *)local_4)->field_14);
	else
		local_8 = object_get_controlling_parent(local_19);
	if ((short)arg_3 == 0)
	{
		position = local_5;
		position.z += 0.05f;
	}
	else
		actor_predict_aim_origin(local_0->unknown018, arg_3, &local_5, NULL, NULL, &position);
	}
	long leaf_index = bsp3d_find_leaf(g_structure_bsp3d, 0, &position);
	if (leaf_index != NONE)
		cluster_index = *(short *)(((s_firing_structure_leaves *)g_loaded_level_section)->field_30 + leaf_index * 8);
	return ai_rate_line_of_sight((short)cluster_index, &position, &local_2->field_30, local_2->field_2c, local_8, 0, false,
		local_0->unknown26c != NONE, true, NULL);
}
