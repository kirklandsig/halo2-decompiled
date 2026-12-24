// @flags /O2 /arch:SSE /Gr
/* ACTOR_BEHAVIOR_RALLY.CPP: the slot handlers of types 0x48, 0x49, 0x47, 0x3b,
   0x16 and 0x31 (0x47dcd4..0x47dde4) */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "ai_actor.h"
#include "actor_path_settings.h"
#include "hud_messages.h"
#include <string.h>

/* the state of a slot of type 0x47 (a joint behavior) */
struct s_slot_47
{
	s_slot_header header;
	bool joined;
	byte unknown0d[3];
	long joint_index;
	byte unknown14[0x40 - 0x14];
};

/* the state of a slot of type 0x3b */
struct s_slot_3b
{
	s_slot_header header;
	short ticks;
	short timer;
	short dialogue_delay_ticks;
	bool has_watch_point;
	byte unknown13[0x40 - 0x13];
};

/* a joint (g_joint_states, 0xbc bytes) */
struct s_joint_view
{
	byte unknown00[2];
	short state;
	byte unknown04[0x7c - 0x4];
	short participant_count;
	byte unknown7e[2];
	bool is_ready_to_rally;
	bool should_abort;
	byte unknown82[0xbc - 0x82];
};

/* the actor's tag entries actor_get_character_retreat_settings and actor_get_character_crouch_settings return */
struct s_character_rally_settings
{
	byte unknown00[0x14];
	real minimum_delay_time;
	real maximum_delay_time;
	real minimum_wait_time;
	real maximum_wait_time;
	real rally_distance;
	real attention_threshold;
};

struct s_character_crouch_thresholds
{
	byte unknown00[4];
	real crouch_threshold;
	real stand_threshold;
};

struct s_prop_datum_48
{
	byte unknown00[0x14];
	long view_index;
	byte unknown18[0x27 - 0x18];
	char visibility;
	real distance;
	byte unknown2c[0x3c - 0x2c];
};

struct s_prop_view_54
{
	byte unknown00[0x54];
	real enemy_attention;
};

struct s_ai_actor_view_344
{
	byte unknown000[0x344];
	long threat_prop_index;
	byte unknown348[0x3d8 - 0x348];
	real smoothed_threat;
	byte unknown3dc[0x449 - 0x3dc];
	bool should_crouch_at_rest;
	bool should_crouch_while_moving;
	byte unknown44b[0x480 - 0x44b];
	bool should_stop_moving;
	byte unknown481[0x5d4 - 0x481];
	bool is_crouching;
};

#define ACTOR_VIEW_344(actor) ((s_ai_actor_view_344 *)(actor))

/* the game's deterministic random, as Bungie's macro */
#define AI_RANDOM_REAL() \
	(g_random_seeds->deterministic_seed = 1664525 * g_random_seeds->deterministic_seed + 1013904223, \
	(real)(g_random_seeds->deterministic_seed >> 16) * (1.f / 65535.f))

void *actor_get_character_retreat_settings(long actor_index);
void *actor_get_character_crouch_settings(long actor_index);
long character_movement_settings_get(long index);
short __stdcall actor_behavior_squad_area_priority(long actor_index);
short __stdcall actor_behavior_retreat_wait_choose(long actor_index, short level, t_slot_choice_argument active);

/* ---- slot type 0x48 ---- */

// Triggers a rally when a clearly perceived target comes within the distance set by the character.
// @retail 0x1adba0
short __stdcall actor_behavior_rally_range_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE)
	{
		s_prop_datum_48 *prop = (s_prop_datum_48 *)prop_node_get(actor->prop_index);
		if (prop->visibility >= 2)
		{
			s_character_rally_settings *entry = (s_character_rally_settings *)actor_get_character_retreat_settings(actor_index);
			if (entry && entry->rally_distance >= prop->distance)
				result = 0x46;
		}
	}
	return result;
}

/* ---- slot type 0x49 ---- */

PRIVATE __forceinline s_prop_view_54 *prop_node_find_perception(s_prop_node_view *arg_0)
{
    s_prop_view_54 *local_0 = NULL;
    s_prop_node_view *local_1 = arg_0;
    if (local_1->view_index != NONE)
    {
        byte *local_2 = g_prop_trackings->data + (local_1->view_index & 0xffff) * 0x124;
        if (local_2)
            local_0 = (s_prop_view_54 *)(local_2 + 0x70);
    }
    return local_0;
}

// Triggers a rally when the perceived threat from a target falls below the character threshold.
// @retail 0x1adc20
short __stdcall actor_behavior_rally_threat_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE)
	{
		s_character_rally_settings *entry = (s_character_rally_settings *)actor_get_character_retreat_settings(actor_index);
		if (entry)
		{
			s_prop_datum_48 *prop = (s_prop_datum_48 *)prop_node_get(actor->prop_index);
			s_prop_view_54 *view = prop_node_find_perception((s_prop_node_view *)prop);
			if (view && prop->visibility > 0 && entry->attention_threshold > view->enemy_attention)
				result = 0x46;
		}
	}
	return result;
}

/* ---- slot type 0x47 ---- */

// Returns a fixed priority of three for several behaviors.
// @retail 0x1adcd0
short __stdcall actor_behavior_priority_high(long actor_index)
{
	return 3;
}

// Signals the group to rally once at least two actors have joined or ends the attempt if too few joined.
// @retail 0x1adce0
short __stdcall actor_behavior_joint_rally_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_47 *state = (s_slot_47 *)slot;
	short result = g_actor_behavior_result_continue;
	s_joint_view *joint = (s_joint_view *)element_502424_get(state->joint_index);

	if (state->joined)
	{
		if (joint->state == 1)
		{
			if (joint->participant_count < 2)
			{
				result = g_actor_behavior_result_none;
			}
			else
			{
				joint->is_ready_to_rally = true;
				result = 0x46;
			}
		}
	}
	else if (joint->is_ready_to_rally)
	{
		result = 0x46;
	}
	else if (joint->should_abort)
	{
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Accepts a rally invitation if possible or starts a joint and saves its index.
// @retail 0x1add50
long __stdcall actor_behavior_joint_rally_join(long actor_index, s_slot *slot)
{
	s_slot_47 *state = (s_slot_47 *)slot;
	s_slot_entry_iterator iterator;
	s_slot_memory_entry *entry;
	long joint_index;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = 0x47;
	iterator.reference.entry_index = NONE;
	for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
	{
		if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
		{
			joint_index = entry->joint_index;
			if (joint_index != NONE)
				return joint_index;
			break;
		}
	}
	joint_index = joint_create(actor_index);
	if (joint_index != NONE)
	{
		state->joined = true;
		state->joint_index = joint_index;
	}
	return joint_index;
}

/* walks the actors of the group at g_clumps (the walk actor_behavior_group_pause_start makes);
   retail tests the next index at the loop head */
struct s_rally_member_iterator
{
	long next_index;
	long index;
};

static inline s_actor_view *actor_rally_next_member(s_rally_member_iterator *iterator)
{
	s_actor_view *member = 0;

	if (iterator->next_index != NONE)
	{
		member = actor_get(iterator->next_index);
		iterator->index = iterator->next_index;
		iterator->next_index = member->next_index;
	}
	return member;
}

// Invites the other actors in the clump to rally and returns the number invited.
// @retail 0x1addd0
short __stdcall actor_behavior_joint_rally_invite(long actor_index, long joint_index, s_slot *slot, long unknown)
{
	short count = 0;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->clump_object_index != NONE)
	{
		s_rally_member_iterator iterator;
		s_actor_view *other;
		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		iterator.index = NONE;
		while ((other = actor_rally_next_member(&iterator)) != 0)
		{
			if (actor != other && joint_add_candidate(joint_index, iterator.index, 3, 1.0f))
				count++;
		}
	}
	return count;
}

/* ---- slot type 0x3b ---- */

// Ends the wait if the threat disappears and requests a rally when the timer expires.
// @retail 0x1ade70
short __stdcall actor_behavior_retreat_wait_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_3b *state = (s_slot_3b *)slot;
	short result;

	if (ACTOR_VIEW_344(actor_get(actor_index))->threat_prop_index == NONE)
	{
		result = g_actor_behavior_result_none;
		goto local_0;
	}
	if (state->timer <= 0)
	{
		g_actor_behavior_handler_table[0x3b]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		result = 0x46;
		goto local_0;
	}
	result = g_actor_behavior_result_continue;
local_0:
	return result;
}

PRIVATE __forceinline real actor_random_wait_duration(real arg_0, real arg_1)
{
    return (real)(arg_0 + (arg_1 - arg_0) * AI_RANDOM_REAL());
}

// Draws the initial delay and maximum wait from character settings and resets the counters.
// @retail 0x1aded0
bool __stdcall actor_behavior_retreat_wait_start(long actor_index, s_slot *slot)
{
	s_slot_3b *state = (s_slot_3b *)slot;
	bool result = true;
	s_character_rally_settings *entry = (s_character_rally_settings *)actor_get_character_retreat_settings(actor_index);

	if (entry)
	{
		real delay = actor_random_wait_duration(entry->minimum_delay_time, entry->maximum_delay_time);
		real duration = actor_random_wait_duration(entry->minimum_wait_time, entry->maximum_wait_time);
		state->ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * delay);
		{
			long rounded = real_to_long(g_game_time_globals->ticks_per_second * duration);
			state->dialogue_delay_ticks = 0;
			state->has_watch_point = false;
			state->timer = (short)rounded;
		}
	}
	else
		result = false;
	return result;
}

// Invalidates the point the actor watches along the path from the threat.
// @retail 0x1ae350
void __stdcall actor_behavior_forget_watch_point(long actor_index, s_slot *slot)
{
	s_slot_3b *state = (s_slot_3b *)slot;

	state->has_watch_point = false;
}

/* ---- slot type 0x16 ---- */

// Selects the squad area behavior for an aggressive actor whose squad has an area to reach.
// @retail 0x1ae360
short __stdcall actor_behavior_squad_area_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->is_pursuing_aggressively && actor_behavior_squad_area_priority(actor_index) > 0)
		result = 0x6b;
	return result;
}

/* ---- slot type 0x31 ---- */

PRIVATE __forceinline bool actor_crouch_is_requested(s_ai_actor_view_344 *view, s_character_crouch_thresholds *entry)
{
	bool flag = view->is_crouching;
	real value = view->smoothed_threat;
	if (!flag && value > entry->crouch_threshold)
		return true;
	if (view->is_crouching && entry->stand_threshold > value)
		return false;
	return flag;
}

// Sets the crouch controls for standing and moving and stops movement if the character requires it.
// @retail 0x1ae3b0
short __stdcall actor_behavior_crouch_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_ai_actor_view_344 *view = ACTOR_VIEW_344(actor);
	s_character_crouch_thresholds *entry = (s_character_crouch_thresholds *)actor_get_character_crouch_settings(actor_index);

	if (entry)
	{
		bool flag = actor_crouch_is_requested(view, entry);
		view->should_crouch_at_rest = flag;
		view->should_crouch_while_moving = flag;
		if (flag && !(*(byte *)character_movement_settings_get(actor->character_index) & 1))
			view->should_stop_moving = true;
	}
	return g_actor_behavior_result_none;
}

/* ---- the handlers ---- */

long g_actor_behavior_rally_range_trigger_mask = 0xff0;

// retail sets mask at start-up from the constant at g_actor_behavior_rally_range_trigger_mask
s_slot_handler_0 g_actor_behavior_rally_range =
{
	0x48, 0, 0, -2, 0, actor_behavior_rally_range_trigger
};
static c_slot_mask_initializer actor_rally_range_initialize_mask(g_actor_behavior_rally_range.mask, g_actor_behavior_rally_range_trigger_mask);

long g_actor_behavior_rally_threat_trigger_mask = 0xff0;

// retail sets mask at start-up from the constant at g_actor_behavior_rally_threat_trigger_mask
s_slot_handler_0 g_actor_behavior_rally_threat =
{
	0x49, 0, 0, -2, 0, actor_behavior_rally_threat_trigger
};
static c_slot_mask_initializer actor_rally_threat_initialize_mask(g_actor_behavior_rally_threat.mask, g_actor_behavior_rally_threat_trigger_mask);

long g_actor_behavior_joint_rally_mask = 0xfff;

// retail sets mask at start-up from the constant at g_actor_behavior_joint_rally_mask
s_slot_handler_2x g_actor_behavior_joint_rally =
{
	{
		{
			0x47, 2, 0, -2, 0,
			actor_behavior_priority_high, actor_behavior_joint_rally_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, 0, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_joint_rally_join, 0, 0, 0, 0, (t_slot_proc4)actor_behavior_joint_rally_invite,
	2, 10, 1.0f, 0
};
static c_slot_mask_initializer actor_joint_rally_initialize_mask(g_actor_behavior_joint_rally.base.head.mask, g_actor_behavior_joint_rally_mask);

s_slot_child g_actor_behavior_retreat_wait_child_table[4] =
{
	{0x49, 1, NONE, {0}, 0.0f, 0, 0},
	{0x48, 1, NONE, {0}, 0.0f, 0, 0},
	{0x3a, 1, NONE, {0}, 0.0f, 0, 0},
	{0x47, 1, 11, {0}, 2.0f, 0, 0},
};

long g_actor_behavior_retreat_wait_mask = 0x1ffc;

// retail sets mask at start-up from the constant at g_actor_behavior_retreat_wait_mask
s_slot_handler_1 g_actor_behavior_retreat_wait =
{
	{
		0x3b, 1, 0, -2, 0,
		actor_behavior_priority_high, actor_behavior_retreat_wait_evaluate, actor_behavior_retreat_wait_start, 0, NONE, {0},
		0, 0, 0, actor_behavior_forget_watch_point, 0, 0, 0
	},
	actor_behavior_retreat_wait_choose, 4, g_actor_behavior_retreat_wait_child_table
};
static c_slot_mask_initializer actor_retreat_wait_initialize_mask(g_actor_behavior_retreat_wait.head.mask, g_actor_behavior_retreat_wait_mask);

s_slot_handler_0 g_actor_behavior_squad_area_trigger =
{
	0x16, 0, -1, -2, 0, actor_behavior_squad_area_trigger
};

long g_actor_behavior_crouch_trigger_mask = 0x7fe;

// retail sets mask at start-up from the constant at g_actor_behavior_crouch_trigger_mask
s_slot_handler_0 g_actor_behavior_crouch_trigger =
{
	0x31, 0, 0, -2, 0, actor_behavior_crouch_trigger
};
static c_slot_mask_initializer actor_crouch_trigger_initialize_mask(g_actor_behavior_crouch_trigger.mask, g_actor_behavior_crouch_trigger_mask);

struct s_actor_grenade_history
{
	byte field_0[0x7c8];
	long last_throw_time;
};

struct s_character_grenade_throw_settings
{
	byte field_0[6];
	short field_6;
	byte field_8[0x24 - 8];
	real infantry_throw_chance;
	real throw_cooldown_time;
};

real random_draw_fraction(dword *arg_0);
real ai_probability_per_tick(real arg_0);
void __stdcall prop_update_path_location(long arg_0);
bool actor_plan_grenade_throw(long arg_0, s_path_node_position const *arg_1, long arg_2, bool arg_3);

// Checks delay and chance before planning a throw at the current position of a target on foot.
// @retail 0x1ae680
short __stdcall actor_behavior_infantry_grenade_trigger(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	if (local_0->prop_index != NONE && !local_0->is_pursuing_aggressively)
	{
		s_prop_node_view *local_1 = prop_node_get(local_0->prop_index);
		if (local_1->state >= 1 && local_1->state <= 2 &&
			prop_node_state(local_1)->vehicle_index == NONE)
		{
			long unit_index = local_0->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				s_character_grenade_throw_settings *local_2 = (s_character_grenade_throw_settings *)actor_get_current_grenade_settings(arg_0);
				if (g_ai_shared_state->grenades_enabled && local_2 && local_2->field_6 != NONE)
				{
					long local_3 = g_game_time_globals->game_time;
					real local_4 = game_get_campaign_modifier(0x18) * local_2->throw_cooldown_time;
					long local_5 = ((s_actor_grenade_history *)local_0)->last_throw_time;
					if (local_5 == NONE || function_2ac270_get(9) ||
						(real)(local_3 - local_5) * g_game_time_globals->rate >= local_4)
					{
						real local_6 = ai_probability_per_tick(game_get_campaign_modifier(0x17) * local_2->infantry_throw_chance);
						if (function_2ac270_get(9))
							local_6 = 0.5f;
						if (local_6 > random_draw_fraction(&g_random_seeds->deterministic_seed) && local_0->clump_object_index != NONE)
						{
							prop_update_path_location(local_0->prop_index);
							actor_plan_grenade_throw(arg_0, &prop_node_state(local_1)->location, local_0->prop_index, true);
						}
					}
				}
			}
		}
	}
	return g_actor_behavior_result_none;
}

long g_actor_behavior_infantry_grenade_trigger_mask = 0x7fe;

// retail sets mask at start-up from the constant at g_actor_behavior_infantry_grenade_trigger_mask
s_slot_handler_0 g_actor_behavior_infantry_grenade =
{
	0x13, 0, 0, -2, 0, actor_behavior_infantry_grenade_trigger
};
static c_slot_mask_initializer actor_infantry_grenade_initialize_mask(g_actor_behavior_infantry_grenade.mask, g_actor_behavior_infantry_grenade_trigger_mask);


struct s_grenade_target_motion
{
	byte field_0[0x1c];
	vector3f velocity;
	byte field_28[0x48 - 0x28];
	s_path_node_position path_position;
};

struct s_character_vehicle_grenade_chance
{
	byte field_0[0x30];
	real vehicle_throw_chance;
};

// Leads a vehicle target by a second and a half and calls out if a grenade throw can be planned.
// @retail 0x1ae440
short __stdcall actor_behavior_vehicle_grenade_trigger(long arg_0, s_slot *arg_1)
{
	s_actor_view *local_0 = actor_get(arg_0);
	if (local_0->prop_index != NONE)
	{
		long unit_index = local_0->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && g_ai_shared_state->grenades_enabled)
		{
			s_prop_node_view *local_1 = prop_node_get(local_0->prop_index);
			s_prop_state_view *local_2 = prop_node_state(local_1);
			if (local_1->state >= 1 && local_1->state <= 2 && local_2->vehicle_index != NONE)
			{
				s_character_grenade_throw_settings *local_3 = (s_character_grenade_throw_settings *)actor_get_current_grenade_settings(arg_0);
				if (local_3 && local_3->field_6 != NONE)
				{
					real local_4 = game_get_campaign_modifier(0x18) * local_3->throw_cooldown_time;
					long local_5 = ((s_actor_grenade_history *)local_0)->last_throw_time;
					if (local_5 == NONE || function_2ac270_get(9) || (real)(g_game_time_globals->game_time - local_5) * g_game_time_globals->rate >= local_4)
					{
						real local_6 = ai_probability_per_tick(((s_character_vehicle_grenade_chance *)local_3)->vehicle_throw_chance) * game_get_campaign_modifier(0x17);
						if (function_2ac270_get(9))
							local_6 = 1.0f;
						if (local_6 > random_draw_fraction(&g_random_seeds->deterministic_seed) && local_0->clump_object_index != NONE)
						{
							prop_update_path_location(local_0->prop_index);
							s_grenade_target_motion *local_7 = (s_grenade_target_motion *)local_2;
							vector3f local_8;
							path_node_vector_from_world(local_7->path_position.output_index, &local_7->velocity, &local_8);
							s_path_node_position local_9 = local_7->path_position;
							local_9.point.x += local_8.i * 1.5f;
							local_9.point.y += local_8.j * 1.5f;
							local_9.point.z += local_8.k * 1.5f;
							if (actor_plan_grenade_throw(arg_0, &local_9, local_0->prop_index, false))
								ai_dialogue_request_actor_line(0x1c, arg_0, NULL, local_1->object_index, NONE);
						}
					}
				}
			}
		}
	}
	return g_actor_behavior_result_none;
}

long g_actor_behavior_vehicle_grenade_trigger_mask = 0x7f0;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_grenade_trigger_mask
s_slot_handler_0 g_actor_behavior_vehicle_grenade =
{
	0x14, 0, 0, -2, 0, actor_behavior_vehicle_grenade_trigger
};
static c_slot_mask_initializer actor_vehicle_grenade_initialize_mask(g_actor_behavior_vehicle_grenade.mask, g_actor_behavior_vehicle_grenade_trigger_mask);



struct s_actor_retreat_wait_state
{
	short initial_delay_ticks;
	short rally_timeout_ticks;
	short dialogue_delay_ticks;
	bool has_watch_point;
	byte field_7;
	s_path_node_position watch_point;
};

struct s_retreat_path_radius
{
	byte field_0[4];
	real radius;
};

struct s_retreat_path_destination
{
	byte field_0[0x54];
	bool has_destination;
	byte field_55[3];
	s_path_node_position destination;
	long destination_node_index;
	real destination_radius;
};

short __stdcall actor_behavior_retreat_priority(long arg_0);
bool path_find_approach_point(s_path_search_state *arg_0, s_path_node_position const *arg_1,
	long arg_2, bool *arg_3, s_path_node_position *arg_4);
bool path_search_run(byte *arg_0);
bool unit_dialogue_request_entry(short arg_0, short arg_1, long arg_2, long arg_3, void const *arg_4);

// Watches a point on the route from the threat and chooses whether to move again, wait or rally.
// @retail 0x1adff0
short __stdcall actor_behavior_retreat_wait_choose(long arg_0, short arg_1, t_slot_choice_argument arg_2)
{
	s_actor_view *local_0 = actor_get(arg_0);
	s_actor_retreat_wait_state *local_2 = (s_actor_retreat_wait_state *)((byte *)local_0 + 0x9c + arg_1 * 0x40);
	short local_1 = g_actor_behavior_result_none;
	local_0->should_crouch_at_rest = true;
	if (local_2->initial_delay_ticks > 0)
		local_2->initial_delay_ticks--;
	if (local_2->rally_timeout_ticks > 0)
		local_2->rally_timeout_ticks--;
	if (local_0->can_update_path && local_0->threat_prop_index != NONE)
	{
		s_retreat_path_radius *local_3 = (s_retreat_path_radius *)character_movement_settings_get(local_0->character_index);
		s_prop_node_view *local_4 = prop_node_get(local_0->threat_prop_index);
		s_prop_state_view *local_5 = prop_node_state(local_4);
		local_2->has_watch_point = false;
		if (local_4->state >= 1)
			prop_update_path_location(local_0->threat_prop_index);
		s_path_settings local_6;
		actor_build_path_settings(arg_0, &local_6);
		long local_7 = local_5->vehicle_index == NONE ? local_4->object_index : local_5->vehicle_index;
		s_path_source local_8;
		memset(&local_8, 0, sizeof(local_8));
		local_8.radius = local_3->radius;
		local_8.can_cross_broken_surfaces = false;
		local_8.object_index = local_7;
		local_8.link_penalty = 0.0f;
		local_8.has_point = true;
		*(s_path_node_position *)&local_8.point = local_5->location;
		local_8.start_node_index = *(long *)((byte *)local_5 + 0x44);
		local_8.ignored_object_index = local_0->unit_index;
		byte *local_9 = ai_scratch_buffer_get();
		path_search_initialize((s_path_search_state *)local_9, NULL, &local_6, &local_8, 0);
		actor_update_path_location(arg_0);
		s_retreat_path_destination *local_10 = (s_retreat_path_destination *)local_9;
		long local_18 = local_0->location.sector_index;
		local_10->has_destination = true;
		local_10->destination = local_0->location.point;
		local_10->destination_node_index = local_18;
		local_10->destination_radius = 0.0f;
		if (path_search_run(local_9))
		{
			bool local_11;
			local_2->has_watch_point = path_find_approach_point((s_path_search_state *)local_9,
				&local_0->location.point, local_0->location.sector_index,
				&local_11, &local_2->watch_point);
		}
		ai_scratch_buffer_release(local_9);
	}
	if (local_2->has_watch_point)
	{
		point3f local_12;
		path_point_get_world_position(&local_2->watch_point, &local_12);
		local_0->aiming_mode = 3;
		local_0->aiming_direction_type = 3;
		local_0->aiming_target.point = local_12;
	}
	if (actor_behavior_retreat_priority(arg_0) >= 3 && slot_type_enabled(0x3a))
		local_1 = 0x3a;
	else if (local_2->initial_delay_ticks == 0)
		local_1 = actor_behavior_choose_prioritized(arg_0, arg_1, arg_2);
	if (local_1 == g_actor_behavior_result_none)
	{
		long local_13 = local_0->unit_index;
		byte *local_14 = (byte *)ai_object_get(local_13);
		short local_15 = *(short *)(local_14 + 0x342);
		if (*(short *)(local_14 + local_15 + 0xc) > 0)
			local_1 = 2;
		else if (local_2->dialogue_delay_ticks > 0)
		{
			local_2->dialogue_delay_ticks--;
			local_1 = 2;
		}
		else
		{
			unit_dialogue_request_entry(NONE, 0xd, local_13, 0xd, NULL);
			local_2->dialogue_delay_ticks = (short)real_to_long((AI_RANDOM_REAL() + 2.0f) * g_game_time_globals->ticks_per_second);
			local_1 = 2;
		}
	}
	return local_1;
}
