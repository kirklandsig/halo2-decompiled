// @flags /O2 /arch:SSE /Gr
/* Behaviors that lead to a rally (the group of type 0x46): two triggers (0x48 and 0x49), the joint rally of a
   clump (0x47) and the retreat wait (0x3b). Also the triggers for moving to a squad area (0x16),
   crouching (0x31) and throwing grenades at targets on foot (0x13) and in vehicles (0x14). */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "ai_actor.h"
#include "actor_path_settings.h"
#include "hud_messages.h"
#include <string.h>

/* The state of the joint rally with its slot header. joined is set for the actor that started the joint. */
struct s_slot_47
{
	s_slot_header header;
	bool joined;
	byte unknown0d[3];
	long joint_index;
	byte unknown14[0x40 - 0x14];
};

/* The state of the retreat wait with its slot header; s_actor_retreat_wait_state is the same without it. */
struct s_slot_3b
{
	s_slot_header header;
	short ticks;
	short timer;
	short dialogue_delay_ticks;
	bool has_watch_point;
	byte unknown13[0x40 - 0x13];
};

/* An element of g_joint_states as the joint rally reads it. */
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

/* The parts of the character's retreat settings and crouch settings read here. Times are in seconds. */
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

/* A random number from 0 to 1 from the game's deterministic seed; a macro to match the original's code. */
#define AI_RANDOM_REAL() \
	(g_random_seeds->deterministic_seed = 1664525 * g_random_seeds->deterministic_seed + 1013904223, \
	(real)(g_random_seeds->deterministic_seed >> 16) * (1.f / 65535.f))

void *actor_get_character_retreat_settings(long actor_index);
void *actor_get_character_crouch_settings(long actor_index);
long character_movement_settings_get(long index);
short __stdcall actor_behavior_squad_area_priority(long actor_index);
short __stdcall actor_behavior_retreat_wait_choose(long actor_index, short level, t_slot_choice_argument active);

/* ---- type 0x48, rally by range ---- */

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

/* ---- type 0x49, rally by attention ---- */

// Returns the view of the prop's tracking data, or NULL if the prop is not tracked.
PRIVATE __forceinline s_prop_view_54 *prop_node_find_perception(s_prop_node_view *prop)
{
    s_prop_view_54 *view = NULL;
    s_prop_node_view *node = prop;
    if (node->view_index != NONE)
    {
        byte *tracking = g_prop_trackings->data + (node->view_index & 0xffff) * 0x124;
        if (tracking)
            view = (s_prop_view_54 *)(tracking + 0x70);
    }
    return view;
}

// Triggers a rally when a perceived target pays the actor less attention than the character's threshold.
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

/* ---- type 0x47, joint rally ---- */

// Returns a fixed priority of three for several behaviors.
// @retail 0x1adcd0
short __stdcall actor_behavior_priority_high(long actor_index)
{
	return 3;
}

// In joint state 1 the initiator signals a rally if at least two actors have joined, or gives up.
// Other participants wait for the rally or abort signal.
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

/* Goes through the actors of a clump. */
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

/* ---- type 0x3b, retreat wait ---- */

// Ends the wait if the threat disappears. When the timer expires it requests a rally and bars the wait for
// the rest of this decision.
// @retail 0x1ade70
short __stdcall actor_behavior_retreat_wait_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_3b *state = (s_slot_3b *)slot;
	short result;

	if (ACTOR_VIEW_344(actor_get(actor_index))->threat_prop_index == NONE)
	{
		result = g_actor_behavior_result_none;
		goto done;
	}
	if (state->timer <= 0)
	{
		g_actor_behavior_handler_table[0x3b]->disabled_decision_stamp = g_actor_behavior_decision_stamp;
		result = 0x46;
		goto done;
	}
	result = g_actor_behavior_result_continue;
done:
	return result;
}

// Draws a random duration between the two bounds.
PRIVATE __forceinline real actor_random_wait_duration(real minimum, real maximum)
{
    return (real)(minimum + (maximum - minimum) * AI_RANDOM_REAL());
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

// Forgets the watched point when the actor's locations in the level are cleared.
// @retail 0x1ae350
void __stdcall actor_behavior_forget_watch_point(long actor_index, s_slot *slot)
{
	s_slot_3b *state = (s_slot_3b *)slot;

	state->has_watch_point = false;
}

/* ---- type 0x16, squad area trigger ---- */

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

/* ---- type 0x31, crouch trigger ---- */

// Tells whether to crouch: from a threat above crouch_threshold until it falls below stand_threshold.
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

// Sets the crouch controls for standing and moving. A crouching actor also stops moving unless bit 0 of the
// character's movement settings is set.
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

// The mask stays zero until g_actor_behavior_rally_range_trigger_mask is copied in at start-up.
s_slot_handler_0 g_actor_behavior_rally_range =
{
	0x48, 0, 0, -2, 0, actor_behavior_rally_range_trigger
};
static c_slot_mask_initializer actor_rally_range_initialize_mask(g_actor_behavior_rally_range.mask, g_actor_behavior_rally_range_trigger_mask);

long g_actor_behavior_rally_threat_trigger_mask = 0xff0;

// The mask stays zero until g_actor_behavior_rally_threat_trigger_mask is copied in at start-up.
s_slot_handler_0 g_actor_behavior_rally_threat =
{
	0x49, 0, 0, -2, 0, actor_behavior_rally_threat_trigger
};
static c_slot_mask_initializer actor_rally_threat_initialize_mask(g_actor_behavior_rally_threat.mask, g_actor_behavior_rally_threat_trigger_mask);

long g_actor_behavior_joint_rally_mask = 0xfff;

// The mask stays zero until g_actor_behavior_joint_rally_mask is copied in at start-up.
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

// The mask stays zero until g_actor_behavior_retreat_wait_mask is copied in at start-up.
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

// The mask stays zero until g_actor_behavior_crouch_trigger_mask is copied in at start-up.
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

real random_draw_fraction(dword *seed);
real ai_probability_per_tick(real fraction);
void __stdcall prop_update_path_location(long prop_index);
bool actor_plan_grenade_throw(long actor_index, s_path_node_position const *point, long target_index, bool unknown);

// Plans a throw at a perceived target on foot, after the cooldown and by chance, both scaled by difficulty.
// In campaign, g_campaign_modifiers_active[9] removes the cooldown and sets the chance to one half.
// The last argument of the plan has the throw aimed at the target again when it is released.
// @retail 0x1ae680
short __stdcall actor_behavior_infantry_grenade_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->prop_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		if (node->state >= 1 && node->state <= 2 &&
			prop_node_state(node)->vehicle_index == NONE)
		{
			long unit_index = actor->unit_index;
			if (!unit_animation_blocks_new_action(unit_index))
			{
				s_character_grenade_throw_settings *settings = (s_character_grenade_throw_settings *)actor_get_current_grenade_settings(actor_index);
				if (g_ai_shared_state->grenades_enabled && settings && settings->field_6 != NONE)
				{
					long current_time = g_game_time_globals->game_time;
					real cooldown_seconds = game_get_campaign_modifier(0x18) * settings->throw_cooldown_time;
					long previous_throw_time = ((s_actor_grenade_history *)actor)->last_throw_time;
					if (previous_throw_time == NONE || function_2ac270_get(9) ||
						(real)(current_time - previous_throw_time) * g_game_time_globals->rate >= cooldown_seconds)
					{
						real throw_chance = ai_probability_per_tick(game_get_campaign_modifier(0x17) * settings->infantry_throw_chance);
						if (function_2ac270_get(9))
							throw_chance = 0.5f;
						if (throw_chance > random_draw_fraction(&g_random_seeds->deterministic_seed) && actor->clump_object_index != NONE)
						{
							prop_update_path_location(actor->prop_index);
							actor_plan_grenade_throw(actor_index, &prop_node_state(node)->location, actor->prop_index, true);
						}
					}
				}
			}
		}
	}
	return g_actor_behavior_result_none;
}

long g_actor_behavior_infantry_grenade_trigger_mask = 0x7fe;

// The mask stays zero until g_actor_behavior_infantry_grenade_trigger_mask is copied in at start-up.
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

// Plans a throw at the place a target in a vehicle reaches in a second and a half, and calls out if it can.
// Difficulty scales the chance after conversion to a per-tick probability. In campaign,
// g_campaign_modifiers_active[9] removes the cooldown and sets the chance to one.
// @retail 0x1ae440
short __stdcall actor_behavior_vehicle_grenade_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->prop_index != NONE)
	{
		long unit_index = actor->unit_index;
		if (!unit_animation_blocks_new_action(unit_index) && g_ai_shared_state->grenades_enabled)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);
			s_prop_state_view *target_state = prop_node_state(node);
			if (node->state >= 1 && node->state <= 2 && target_state->vehicle_index != NONE)
			{
				s_character_grenade_throw_settings *settings = (s_character_grenade_throw_settings *)actor_get_current_grenade_settings(actor_index);
				if (settings && settings->field_6 != NONE)
				{
					real cooldown_seconds = game_get_campaign_modifier(0x18) * settings->throw_cooldown_time;
					long previous_throw_time = ((s_actor_grenade_history *)actor)->last_throw_time;
					if (previous_throw_time == NONE || function_2ac270_get(9) || (real)(g_game_time_globals->game_time - previous_throw_time) * g_game_time_globals->rate >= cooldown_seconds)
					{
						real throw_chance = ai_probability_per_tick(((s_character_vehicle_grenade_chance *)settings)->vehicle_throw_chance) * game_get_campaign_modifier(0x17);
						if (function_2ac270_get(9))
							throw_chance = 1.0f;
						if (throw_chance > random_draw_fraction(&g_random_seeds->deterministic_seed) && actor->clump_object_index != NONE)
						{
							prop_update_path_location(actor->prop_index);
							s_grenade_target_motion *target_motion = (s_grenade_target_motion *)target_state;
							vector3f path_velocity;
							path_node_vector_from_world(target_motion->path_position.output_index, &target_motion->velocity, &path_velocity);
							s_path_node_position predicted_location = target_motion->path_position;
							predicted_location.point.x += path_velocity.i * 1.5f;
							predicted_location.point.y += path_velocity.j * 1.5f;
							predicted_location.point.z += path_velocity.k * 1.5f;
							if (actor_plan_grenade_throw(actor_index, &predicted_location, actor->prop_index, false))
								ai_dialogue_request_actor_line(0x1c, actor_index, NULL, node->object_index, NONE);
						}
					}
				}
			}
		}
	}
	return g_actor_behavior_result_none;
}

long g_actor_behavior_vehicle_grenade_trigger_mask = 0x7f0;

// The mask stays zero until g_actor_behavior_vehicle_grenade_trigger_mask is copied in at start-up.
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

short __stdcall actor_behavior_retreat_priority(long actor_index);
bool path_find_approach_point(s_path_search_state *state, s_path_node_position const *point,
	long node_index, bool *is_path_start, s_path_node_position *out);
bool path_search_run(byte *buffer);
bool unit_dialogue_request_entry(short entry_index, short fallback_index, long unit_index, long priority, void const *extra);

// Crouches at rest and aims along the threat's approach if a watch point is available. A visible,
// trackable threat can trigger another retreat (0x3a) even during the initial delay. After the delay
// other children can run. Idle time (type 2) counts toward a callout every two to three quiet seconds.
// @retail 0x1adff0
short __stdcall actor_behavior_retreat_wait_choose(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_actor_retreat_wait_state *wait_state = (s_actor_retreat_wait_state *)((byte *)actor + 0x9c + level * 0x40);
	short result = g_actor_behavior_result_none;
	actor->should_crouch_at_rest = true;
	if (wait_state->initial_delay_ticks > 0)
		wait_state->initial_delay_ticks--;
	if (wait_state->rally_timeout_ticks > 0)
		wait_state->rally_timeout_ticks--;
	if (actor->can_update_path && actor->threat_prop_index != NONE)
	{
		s_retreat_path_radius *movement_settings = (s_retreat_path_radius *)character_movement_settings_get(actor->character_index);
		s_prop_node_view *threat_prop = prop_node_get(actor->threat_prop_index);
		s_prop_state_view *threat_state = prop_node_state(threat_prop);
		wait_state->has_watch_point = false;
		if (threat_prop->state >= 1)
			prop_update_path_location(actor->threat_prop_index);
		s_path_settings settings;
		actor_build_path_settings(actor_index, &settings);
		long threat_object_index = threat_state->vehicle_index == NONE ? threat_prop->object_index : threat_state->vehicle_index;
		s_path_source source;
		memset(&source, 0, sizeof(source));
		source.radius = movement_settings->radius;
		source.can_cross_broken_surfaces = false;
		source.object_index = threat_object_index;
		source.link_penalty = 0.0f;
		source.has_point = true;
		*(s_path_node_position *)&source.point = threat_state->location;
		source.start_node_index = *(long *)((byte *)threat_state + 0x44);
		source.ignored_object_index = actor->unit_index;
		byte *scratch = ai_scratch_buffer_get();
		path_search_initialize((s_path_search_state *)scratch, NULL, &settings, &source, 0);
		actor_update_path_location(actor_index);
		s_retreat_path_destination *search_destination = (s_retreat_path_destination *)scratch;
		long actor_sector_index = actor->location.sector_index;
		search_destination->has_destination = true;
		search_destination->destination = actor->location.point;
		search_destination->destination_node_index = actor_sector_index;
		search_destination->destination_radius = 0.0f;
		if (path_search_run(scratch))
		{
			bool is_path_start;
			wait_state->has_watch_point = path_find_approach_point((s_path_search_state *)scratch,
				&actor->location.point, actor->location.sector_index,
				&is_path_start, &wait_state->watch_point);
		}
		ai_scratch_buffer_release(scratch);
	}
	if (wait_state->has_watch_point)
	{
		point3f watch_position;
		path_point_get_world_position(&wait_state->watch_point, &watch_position);
		actor->aiming_mode = 3;
		actor->aiming_direction_type = 3;
		actor->aiming_target.point = watch_position;
	}
	if (actor_behavior_retreat_priority(actor_index) >= 3 && slot_type_enabled(0x3a))
		result = 0x3a;
	else if (wait_state->initial_delay_ticks == 0)
		result = actor_behavior_choose_prioritized(actor_index, level, active);
	if (result == g_actor_behavior_result_none)
	{
		long speaker_index = actor->unit_index;
		byte *unit = (byte *)ai_object_get(speaker_index);
		short dialogue_state_offset = *(short *)(unit + 0x342);
		if (*(short *)(unit + dialogue_state_offset + 0xc) > 0)
			result = 2;
		else if (wait_state->dialogue_delay_ticks > 0)
		{
			wait_state->dialogue_delay_ticks--;
			result = 2;
		}
		else
		{
			unit_dialogue_request_entry(NONE, 0xd, speaker_index, 0xd, NULL);
			wait_state->dialogue_delay_ticks = (short)real_to_long((AI_RANDOM_REAL() + 2.0f) * g_game_time_globals->ticks_per_second);
			result = 2;
		}
	}
	return result;
}
