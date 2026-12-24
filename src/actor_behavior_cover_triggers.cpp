// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_dialogue_requests.h"
#include "ai_clumps.h"
#include "object_surface_lighting.h"
#include "actor_firing_position_request.h"
#include "firing_position_scoring.h"
#include "firing_position_ownership.h"

/* slot type 0x26, the slot tests 0x35, 0x34, 0x32, 0x33, 0x55, 0x30, 0x57
   and 0x56, and slot group 0x2a */

struct s_slot_2a
{
	s_slot_header header;
	bool unknown0c;
	bool is_ready_to_regroup;
	byte unknown0e[0x40 - 0xe];
};

short __stdcall actor_behavior_target_priority(long actor_index);
short __stdcall actor_behavior_search_area_evaluate(long actor_index, s_slot *slot, bool active);
bool __stdcall actor_behavior_search_area_start(long actor_index, s_slot *slot);
void __stdcall actor_behavior_search_area_control(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_outmatched_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_unreachable_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_melee_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_proximity_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_pressure_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_passenger_trigger(long actor_index, s_slot *slot);
short __stdcall actor_behavior_cover_rear_trigger(long actor_index, s_slot *slot);
short actor_behavior_find_level(long owner_index, short type);

/* the block of the actor's character tag actor_get_character_cover_settings returns */
struct s_character_cover_thresholds
{
	byte unknown00[0xc];
	real health_limit;
	real shield_limit;
	real cooldown_time;
	byte unknown18[4];
	real minimum_pressure;
	real upper_pressure_limit;
	real low_pressure_chance;
	real high_pressure_chance;
	real proximity_distance;
	real minimum_visible_distance;
	real melee_range;
	real unreachable_pressure_limit;
	real enemy_strength_advantage;
};

void *actor_get_character_cover_settings(long actor_index);
void *actor_get_character_melee_settings(long actor_index);
real game_lookup_difficulty_modifier(short column, short row);
real ai_probability_per_tick(real fraction);
real random_draw_fraction(dword *seed);

/* the block of the actor's character tag actor_get_character_melee_settings returns */
struct s_character_melee_timing
{
	byte unknown00[0x18];
	real cooldown_time;
};
bool prop_is_marked_unreachable(long prop_index);
bool prop_search_record_area(long index);

/* the state of slot types 0x2b and 0x2c */
struct s_slot_2b
{
	s_slot_header header;
	bool unknown0c;
	byte unknown0d;
	short ticks;
	byte unknown10[0x40 - 0x10];
};

/* the ticks left on the actor's slot of type 0x2b or 0x2c, unless a slot of
   type 0x2a is flagged */
// @retail 0x1b6930
bool __stdcall actor_behavior_search_area_start(long actor_index, s_slot *slot)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		prop_search_record_area(node->prop_index);
		if (view && view->search_mode == 0 && clump_can_announce_search(node->prop_index, actor_index, actor->clump_object_index))
			ai_dialogue_request_actor_line(0x4c, actor_index, NULL, node->object_index, NONE);
	}
	else
		result = false;
	return result;
}

bool prop_search_set_new_area(long index, short type, short level);
void prop_search_finish(long prop_index, short type, long actor_index);
short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);

// Uses the last sighting and direction to select another search point or ends the search if none is found.
// @retail 0x1b69e0
bool __stdcall actor_search_choose_next_point(long actor_index, long prop_index)
{
    s_firing_position_request request;
    bool result = false;
    s_actor_view *actor = actor_get(actor_index);
    s_prop_node_view *node = prop_node_get(prop_index);
    s_prop_view_fields *view = prop_node_view(node);
    if (view)
    {
        memset(&request, 0, sizeof(request));
        request.type = 5;
        *(long *)((byte *)&request + 8) = actor->prop_index;
        *((bool *)&request + 4) = true;
        *(long *)((byte *)&request + 0xc) = *(long *)((byte *)view + 0xc);
        *((bool *)&request + 0x10) = false;
        vector3f *direction = (vector3f *)((byte *)view + 0x94);
        if (direction->i * direction->i + direction->j * direction->j + direction->k * direction->k > 0.0f)
        {
            *((bool *)&request + 0x668) = true;
            *(vector3f *)((byte *)&request + 0x66c) = *direction;
            *((bool *)&request + 0x54) = true;
            *((bool *)&request + 0x55) = true;
            if (view->search_mode == 1)
            {
                s_path_node_position *point = &view->investigation_destination;
                path_point_get_world_position(point, (point3f *)((byte *)&request + 0x24));
                short cluster = *(short *)((byte *)view + 0x84) == NONE ?
                    *(short *)((byte *)view + 0x72) : structure_find_cluster_above_point(g_loaded_level_section, (point3f *)((byte *)&request + 0x24));
                *((bool *)&request + 0x20) = true;
                *(s_path_node_position *)((byte *)&request + 0x30) = *point;
                *(long *)((byte *)&request + 0x40) = *(long *)((byte *)view + 0x74);
                *(short *)((byte *)&request + 0x44) = cluster;
            }
        }
        s_firing_position_candidate entry;
        *(real *)((byte *)&request + 0x1c) = 20.0f;
        bool unknown;
        byte *scratch = ai_scratch_buffer_get();
        /* the other index the callee writes lands in the reference's own slot,
           which its result then overwrites, as in retail */
        s_reference reference = actor_find_firing_position(actor_index, &request, (s_firing_position_candidate_view *)&entry, (long *)&reference, scratch, &unknown);
        if (!REFERENCE_EQUAL(reference, g_firing_position_none) && !(reference.block_or_type & 0x8000))
        {
            s_firing_position_source_record const *definition = entry.definition;
            view->search_mode = 1;
            view->investigation_destination = *(s_path_node_position const *)definition;
            *(short *)((byte *)view + 0x72) = definition->cluster_index;
            *(long *)((byte *)view + 0x74) = definition->sector_index;
            short type = NONE;
            s_firing_position_definition_view *target = firing_position_resolve_reference(reference);

            if (target)
                type = target->area_index;
            prop_search_set_new_area(node->prop_index, reference.block_or_type, type);
            result = true;
        }
        else
        {
            prop_search_finish(prop_index, 2, actor_index);
            view->has_search_failed = true;
            result = false;
        }
        ai_scratch_buffer_release(scratch);
    }
    return result;
}

// Waits for the next movement update to pick a new search point and finishes after one attempt.
// @retail 0x1b6c90
short __stdcall actor_behavior_search_area_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE)
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);

		if (node->state >= 3 && prop_node_view(node))
		{
			if (!actor->can_update_path)
				result = g_actor_behavior_result_continue;
			else
			{
				actor_search_choose_next_point(actor_index, actor->prop_index);
				actor_get(actor_index)->can_update_path = false;
			}
		}
	}
	return result;
}

PRIVATE __forceinline long actor_cover_finished_ticks(void)
{
	long local_0 = 0;
	return local_0;
}

// Returns ticks left in cover or a peek, zero when ready to regroup or 32767 without an active timer.
// @retail 0x1b6e50
short actor_cover_get_remaining_ticks(long actor_index)
{
	short result = 0x7fff;
	short level = actor_behavior_find_level(actor_index, 0x2a);

	if (level != NONE)
	{
		s_actor_view *actor = actor_get(actor_index);

		if (((s_slot_2a *)&actor->slots[level])->is_ready_to_regroup)
		{
			result = (short)actor_cover_finished_ticks();
			goto local_1;
		}
		level = actor_behavior_find_level(actor_index, 0x2b);
		if (level == NONE)
			level = actor_behavior_find_level(actor_index, 0x2c);
		if (level != NONE)
		{
			struct s_actor_cover_timer { bool is_initialized; byte field_1; short remaining_ticks; };
			s_actor_cover_timer const *local_0 = (s_actor_cover_timer const *)((byte *)&actor->slots[level] + 0xc);

			if (local_0->is_initialized)
				result = local_0->remaining_ticks;
		}
	}
local_1:
	return result;
}

// Selects cover when a target that outmatches the actor appears to be looking its way.
// @retail 0x1b6ef0
short __stdcall actor_behavior_cover_outmatched_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_prop_view_fields *view = prop_view_fields_get(actor->prop_index);

		if (view && view->enemy_attention >= 0.8f)
		{
			s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

			if (character && character->enemy_strength_advantage > g_math_real_zero && view->strength_advantage >= character->enemy_strength_advantage)
				result = 0x2a;
		}
	}
	return result;
}

// Selects cover when pressure is high and a recent attempt to reach the target failed.
// @retail 0x1b6f80
short __stdcall actor_behavior_cover_unreachable_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

		if (character && prop_is_marked_unreachable(actor->prop_index) && actor->smoothed_threat >= character->unreachable_pressure_limit)
			result = 0x2a;
	}
	return result;
}

// Selects cover when a visible target is closer than the distance set for the character.
// @retail 0x1b70f0
short __stdcall actor_behavior_cover_proximity_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE && !actor->is_close_approach_enabled && !actor->is_pursuing_aggressively)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (node->state >= 1 && node->state <= 2 && character->proximity_distance > node->distance)
				result = 0x2a;
		}
	}
	return result;
}

// Selects cover when recent damage to the vehicle exceeds its configured threshold.
// @retail 0x1b7190
short __stdcall actor_behavior_cover_vehicle_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *object = object_get(actor->vehicle_index);
	short result = g_actor_behavior_result_none;
	s_tag_element *element = (s_tag_element *)actor_get_character_vehicle_entry(actor_index, object->tag_index);

	if (element && element->cover_damage_threshold > 0.0f && object->recent_body_damage > element->cover_damage_threshold)
		result = 0x2a;
	return result;
}

PRIVATE __forceinline byte actor_cover_is_enabled(long arg_0)
{
	return (g_actor_behavior_allowed_types[arg_0 >> 5] >> (arg_0 & 31)) & 1;
}

// Rolls for cover based on threat level after checking health, shields, target range and cooldown.
// @retail 0x1b7210
short __stdcall actor_behavior_cover_pressure_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
		s_game_time_globals *local_1 = g_game_time_globals;

		if ((actor->times[9] == NONE || (real)(local_1->game_time - actor->times[9]) * local_1->rate > character->cooldown_time) &&
			actor->smoothed_threat >= character->minimum_pressure &&
			character->health_limit >= actor->body_vitality &&
			character->shield_limit >= actor->shield_vitality)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (!(character->minimum_visible_distance > node->distance) || node->visibility < 1)
			{
				s_slot_handler *local_0 = g_actor_behavior_handler_table[0x2a];
				if (local_0->disabled_decision_stamp != g_actor_behavior_decision_stamp && (local_0->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask && actor_cover_is_enabled(0x2a) != 0)
				{
					real t;

					if (actor->smoothed_threat > character->upper_pressure_limit)
					{
						t = 1.0f;
					}
					else
					{
						real range = character->upper_pressure_limit - character->minimum_pressure;

						t = 0.0f;
						if (!(0.0f >= range))
							t = (actor->smoothed_threat - character->minimum_pressure) / range;
					}
					if (ai_probability_per_tick(character->low_pressure_chance + (character->high_pressure_chance - character->low_pressure_chance) * t) > random_draw_fraction(&g_random_seeds->deterministic_seed))
					{
						actor->times[9] = local_1->game_time;
						result = 0x2a;
					}
				}
			}
		}
	}
	return result;
}

PRIVATE __forceinline real actor_cover_direction_dot_product(vector3f const *arg_0, vector3f const *arg_1)
{
	return *(real const volatile *)&arg_0->i * arg_1->i + arg_0->j * arg_1->j + arg_0->k * arg_1->k;
}

PRIVATE __forceinline bool actor_cover_unit_is_busy(long arg_0)
{
	bool local_0 = false;
	local_0 = unit_animation_blocks_new_action(arg_0);
	return local_0;
}

// Selects cover when a serious threat is behind the actor within twenty units and the unit is free to act.
// @retail 0x1b74c0
short __stdcall actor_behavior_cover_rear_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (actor->prop_index != NONE && !actor_cover_unit_is_busy(actor->unit_index))
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->distance < 20.0f && view->threat_level >= 9 &&
			actor_cover_direction_dot_product(&view->direction_to_prop, &actor->forward) < -0.1f)
		{
			result = 0x2a;
		}
	}
	return result;
}

// Returns zero priority for behaviors that need a separate trigger to start.
// @retail 0x1b75a0
short __stdcall actor_behavior_priority_zero(long actor_index)
{
	return 0;
}

PRIVATE __forceinline byte actor_cover_regroup_is_enabled(long arg_0)
{
	return (g_actor_behavior_allowed_types[arg_0 >> 5] >> (arg_0 & 31)) & 1;
}

// Continues while the target is an enemy and switches to regrouping when finished if enabled.
// @retail 0x1b75b0
short __stdcall actor_behavior_cover_group_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE && !actor->is_pursuing_aggressively)
	{
		s_slot_2a *state = (s_slot_2a *)slot;

		if (state->is_ready_to_regroup)
		{
			s_slot_handler *handler = g_actor_behavior_handler_table[0x36];

			if (handler->disabled_decision_stamp != g_actor_behavior_decision_stamp && (handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
				actor_cover_regroup_is_enabled(0x36) != 0)
			{
				result = 0x36;
			}
		}
		else if (prop_node_get(actor->prop_index)->type == 1)
		{
			result = g_actor_behavior_result_continue;
		}
	}
	return result;
}

// Enters the cover group, leaves search mode and clears the four remembered positions.
// @retail 0x1b7650
bool __stdcall actor_behavior_cover_group_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_pursuing_aggressively)
	{
		s_slot_2a *state = (s_slot_2a *)slot;

		actor->is_searching = false;
		actor->activity_mode = 4;
		state->unknown0c = true;

		s_actor_view *actor_again = actor_get(actor_index);
		short i;

		actor_again->position_history_index = 3;
		for (i = 0; i < 4; i++)
			actor_again->firing_position_history[i].reference = g_firing_position_none;
		result = true;
	}
	return result;
}

// Chooses a child action and marks the group ready to regroup when no child can run.
// @retail 0x1b76d0
short __stdcall actor_behavior_cover_group_choose(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->is_pursuing_aggressively)
		return g_actor_behavior_result_none;

	short result = actor_behavior_choose_prioritized(actor_index, level, active);

	if (result == g_actor_behavior_result_none)
	{
		((s_slot_2a *)&actor->slots[level])->is_ready_to_regroup = true;
		result = 2;
	}
	return result;
}

long g_actor_behavior_search_area_mask = 0xffc;

// retail sets mask at start-up from the constant at g_actor_behavior_search_area_mask
s_slot_handler_2 g_actor_behavior_search_area =
{
	{
		0x26, 2, 0, -2, 0,
		actor_behavior_target_priority, actor_behavior_search_area_evaluate, actor_behavior_search_area_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_search_area_control
};
static c_slot_mask_initializer actor_search_area_initialize_mask(g_actor_behavior_search_area.head.mask, g_actor_behavior_search_area_mask);

s_slot_handler_0 g_actor_behavior_cover_outmatched =
{
	0x35, 0, 0x7ff, -2, 0, actor_behavior_cover_outmatched_trigger
};

s_slot_handler_0 g_actor_behavior_cover_unreachable =
{
	0x34, 0, NONE, -2, 0, actor_behavior_cover_unreachable_trigger
};

long g_actor_behavior_cover_melee_trigger_mask = 0x780;

// retail sets mask at start-up from the constant at g_actor_behavior_cover_melee_trigger_mask
s_slot_handler_0 g_actor_behavior_cover_melee =
{
	0x32, 0, 0, -2, 0, actor_behavior_cover_melee_trigger
};
static c_slot_mask_initializer actor_cover_melee_initialize_mask(g_actor_behavior_cover_melee.mask, g_actor_behavior_cover_melee_trigger_mask);

s_slot_handler_0 g_actor_behavior_cover_proximity =
{
	0x33, 0, 0x7ff, -2, 0, actor_behavior_cover_proximity_trigger
};

long g_actor_behavior_cover_vehicle_trigger_mask = 0xbe0;

// retail sets mask at start-up from the constant at g_actor_behavior_cover_vehicle_trigger_mask
s_slot_handler_0 g_actor_behavior_cover_vehicle =
{
	0x55, 0, 0, -2, 0, actor_behavior_cover_vehicle_trigger
};
static c_slot_mask_initializer actor_cover_vehicle_initialize_mask(g_actor_behavior_cover_vehicle.mask, g_actor_behavior_cover_vehicle_trigger_mask);

long g_actor_behavior_cover_pressure_trigger_mask = 0x7e0;

// retail sets mask at start-up from the constant at g_actor_behavior_cover_pressure_trigger_mask
s_slot_handler_0 g_actor_behavior_cover_pressure =
{
	0x30, 0, 0, -2, 0, actor_behavior_cover_pressure_trigger
};
static c_slot_mask_initializer actor_cover_pressure_initialize_mask(g_actor_behavior_cover_pressure.mask, g_actor_behavior_cover_pressure_trigger_mask);

s_slot_handler_0 g_actor_behavior_cover_passenger =
{
	0x57, 0, 0xbff, -2, 0, actor_behavior_cover_passenger_trigger
};

long g_actor_behavior_cover_rear_trigger_mask = 0xbe0;

// retail sets mask at start-up from the constant at g_actor_behavior_cover_rear_trigger_mask
s_slot_handler_0 g_actor_behavior_cover_rear =
{
	0x56, 0, 0, -2, 0, actor_behavior_cover_rear_trigger
};
static c_slot_mask_initializer actor_cover_rear_initialize_mask(g_actor_behavior_cover_rear.mask, g_actor_behavior_cover_rear_trigger_mask);

/* the children of slot group 0x2a */
s_slot_child g_actor_behavior_cover_group_child_table[8] =
{
	{0x50, 1, 13, {0}, 1.0f, 0, 0},
	{0x32, 1, NONE, {0}, 0.0f, 0, 0},
	{0x14, 1, NONE, {0}, 0.0f, 0, 0},
	{0x31, 1, NONE, {0}, 0.0f, 0, 0},
	{0x58, 1, NONE, {0}, 0.0f, 0, 0},
	{0x2e, 1, NONE, {0}, 0.0f, 0, 0},
	{0x54, 1, NONE, {0}, 0.0f, 0, 0},
	{0x2b, 0, NONE, {0}, 0.0f, 0, 0},
};

long g_actor_behavior_cover_group_mask = 0x1ffc;

// retail sets mask at start-up from the constant at g_actor_behavior_cover_group_mask
s_slot_handler_1 g_actor_behavior_cover_group =
{
	{
		0x2a, 1, 0, -2, 0,
		actor_behavior_priority_zero, actor_behavior_cover_group_evaluate, actor_behavior_cover_group_start, 0, 1, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_cover_group_choose, 8, g_actor_behavior_cover_group_child_table
};
static c_slot_mask_initializer actor_cover_group_initialize_mask(g_actor_behavior_cover_group.head.mask, g_actor_behavior_cover_group_mask);

// Selects melee against a close target on foot after a delay scaled by difficulty.
// @retail 0x1b7000
short __stdcall actor_behavior_cover_melee_trigger(long actor_index, s_slot *slot)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
		s_character_melee_timing *timing = (s_character_melee_timing *)actor_get_character_melee_settings(actor_index);
		real delay = 0.0f;

		if (timing)
		{
			delay = game_lookup_difficulty_modifier(g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1, 0x15) * timing->cooldown_time;
		}

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (node->visibility >= 2 && character->melee_range > node->distance &&
				prop_node_state(node)->vehicle_index == NONE)
			{
				long time = actor->times[3];

				if (time == NONE || (g_game_time_globals->game_time - time) * g_game_time_globals->rate > delay)
				{
					result = 0x10;
				}
			}
		}
	}
	return result;
}

// Selects cover for a friendly driver when a player aboard has less than a quarter shield left.
// @retail 0x1b73b0
short __stdcall actor_behavior_cover_passenger_trigger(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = g_actor_behavior_result_none;

	if (!team_is_enemy(actor->team, 1))
	{
		s_object_child_iterator iterator;

		unit_rider_iterator_begin(&iterator, actor->vehicle_index);
		while (unit_rider_iterator_next(&iterator))
		{
			s_slot_object_view *object = object_get(iterator.child_index);

			if (object->player_index != NONE && object->shield_vitality < 0.25f)
			{
				result = 0x2a;
				break;
			}
		}
	}

	return result;
}

// Faces the search point or the path and keeps the current heading if the target is gone.
// @retail 0x1b6d40
void __stdcall actor_behavior_search_area_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->prop_index != NONE)
	{
		s_prop_view_fields *view = prop_node_view(prop_node_get(actor->prop_index));

		if (view)
		{
			if (view->search_mode == 0)
			{
				actor->aiming_mode = 3;
				actor->aiming_direction_type = 2;
			}
			else
			{
				point3f point;

				path_point_get_world_position(&view->investigation_destination, &point);
				actor->aiming_mode = 3;
				actor->aiming_direction_type = 3;
				actor->aiming_target.point = point;
			}
		}
	}
	else
	{
		actor->aiming_mode = 2;
		actor->aiming_direction_type = 4;
		actor->aiming_target.vector = actor->forward;
	}
}
