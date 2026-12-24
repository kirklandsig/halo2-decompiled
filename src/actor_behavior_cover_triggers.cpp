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
	bool unknown0d;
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
	real unknown0c;
	real unknown10;
	real unknown14;
	byte unknown18[4];
	real unknown1c;
	real unknown20;
	real unknown24;
	real unknown28;
	real unknown2c;
	real unknown30;
	real unknown34;
	real unknown38;
	real unknown3c;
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
	real unknown18;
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

		prop_search_record_area(node->unknown08);
		if (view && view->unknown70 == 0 && clump_can_announce_search(node->unknown08, actor_index, actor->unknown07c))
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
            if (view->unknown70 == 1)
            {
                s_path_node_position *point = &view->unknown78;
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
        if (!REFERENCE_EQUAL(reference, g_firing_position_none) && !(reference.unknown2 & 0x8000))
        {
            s_firing_position_source_record const *definition = entry.definition;
            view->unknown70 = 1;
            view->unknown78 = *(s_path_node_position const *)definition;
            *(short *)((byte *)view + 0x72) = definition->unknown12;
            *(long *)((byte *)view + 0x74) = definition->unknown14;
            short type = NONE;
            s_firing_position_definition_view *target = firing_position_resolve_reference(reference);

            if (target)
                type = target->unknown10;
            prop_search_set_new_area(node->unknown08, reference.unknown2, type);
            result = true;
        }
        else
        {
            prop_search_finish(prop_index, 2, actor_index);
            view->unknown4c = true;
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

		if (node->unknown24 >= 3 && prop_node_view(node))
		{
			if (!actor->unknown040)
				result = g_actor_behavior_result_continue;
			else
			{
				actor_search_choose_next_point(actor_index, actor->prop_index);
				actor_get(actor_index)->unknown040 = false;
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

		if (((s_slot_2a *)&actor->slots[level])->unknown0d)
		{
			result = (short)actor_cover_finished_ticks();
			goto local_1;
		}
		level = actor_behavior_find_level(actor_index, 0x2b);
		if (level == NONE)
			level = actor_behavior_find_level(actor_index, 0x2c);
		if (level != NONE)
		{
			struct s_actor_cover_timer { bool field_0; byte field_1; short field_2; };
			s_actor_cover_timer const *local_0 = (s_actor_cover_timer const *)((byte *)&actor->slots[level] + 0xc);

			if (local_0->field_0)
				result = local_0->field_2;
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

	if (actor->prop_index != NONE && !actor->unknown225)
	{
		s_prop_view_fields *view = prop_view_fields_get(actor->prop_index);

		if (view && view->unknown54 >= 0.8f)
		{
			s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

			if (character && character->unknown3c > g_math_real_zero && view->unknown60 >= character->unknown3c)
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

		if (character && prop_is_marked_unreachable(actor->prop_index) && actor->unknown3d8 >= character->unknown38)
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

	if (actor->prop_index != NONE && !actor->unknown223 && !actor->unknown225)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (node->unknown24 >= 1 && node->unknown24 <= 2 && character->unknown2c > node->unknown28)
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
	s_slot_object_view *object = object_get(actor->unknown26c);
	short result = g_actor_behavior_result_none;
	s_tag_element *element = (s_tag_element *)actor_get_character_vehicle_entry(actor_index, object->tag_index);

	if (element && element->unknown94 > 0.0f && object->unknown100 > element->unknown94)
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

	if (actor->prop_index != NONE && !actor->unknown225)
	{
		s_character_cover_thresholds *character = (s_character_cover_thresholds *)actor_get_character_cover_settings(actor_index);
		s_game_time_globals *local_1 = g_game_time_globals;

		if ((actor->times[9] == NONE || (real)(local_1->game_time - actor->times[9]) * local_1->rate > character->unknown14) &&
			actor->unknown3d8 >= character->unknown1c &&
			character->unknown0c >= actor->unknown2d0 &&
			character->unknown10 >= actor->unknown2d4)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (!(character->unknown30 > node->unknown28) || node->unknown27 < 1)
			{
				s_slot_handler *local_0 = g_actor_behavior_handler_table[0x2a];
				if (local_0->unknown8 != g_actor_behavior_decision_stamp && (local_0->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask && actor_cover_is_enabled(0x2a) != 0)
				{
					real t;

					if (actor->unknown3d8 > character->unknown20)
					{
						t = 1.0f;
					}
					else
					{
						real range = character->unknown20 - character->unknown1c;

						t = 0.0f;
						if (!(0.0f >= range))
							t = (actor->unknown3d8 - character->unknown1c) / range;
					}
					if (ai_probability_per_tick(character->unknown24 + (character->unknown28 - character->unknown24) * t) > random_draw_fraction(&g_random_seeds->unknown0))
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

	if (actor->prop_index != NONE && !actor_cover_unit_is_busy(actor->unknown018))
	{
		s_prop_node_view *node = prop_node_get(actor->prop_index);
		s_prop_view_fields *view = prop_node_view(node);

		if (view && node->unknown28 < 20.0f && view->unknown00 >= 9 &&
			actor_cover_direction_dot_product(&view->unknown2c, &actor->unknown290) < -0.1f)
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

	if (actor->prop_index != NONE && !actor->unknown225)
	{
		s_slot_2a *state = (s_slot_2a *)slot;

		if (state->unknown0d)
		{
			s_slot_handler *handler = g_actor_behavior_handler_table[0x36];

			if (handler->unknown8 != g_actor_behavior_decision_stamp && (handler->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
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

	if (!actor->unknown225)
	{
		s_slot_2a *state = (s_slot_2a *)slot;

		actor->unknown220 = false;
		actor->unknown084 = 4;
		state->unknown0c = true;

		s_actor_view *actor_again = actor_get(actor_index);
		short i;

		actor_again->unknown3fe = 3;
		for (i = 0; i < 4; i++)
			actor_again->unknown400[i].reference = g_firing_position_none;
		result = true;
	}
	return result;
}

// Chooses a child action and marks the group ready to regroup when no child can run.
// @retail 0x1b76d0
short __stdcall actor_behavior_cover_group_choose(long actor_index, short level, t_slot_choice_argument active)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->unknown225)
		return g_actor_behavior_result_none;

	short result = actor_behavior_choose_prioritized(actor_index, level, active);

	if (result == g_actor_behavior_result_none)
	{
		((s_slot_2a *)&actor->slots[level])->unknown0d = true;
		result = 2;
	}
	return result;
}

long g_actor_behavior_search_area_mask = 0xffc;

// retail sets mask at start-up (0x377c50) from the constant at 0x46fac0
s_slot_handler_2 g_actor_behavior_search_area =
{
	{
		0x26, 2, 0, -2, 0,
		actor_behavior_target_priority, actor_behavior_search_area_evaluate, actor_behavior_search_area_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	0, 0, actor_behavior_search_area_control
};
static c_slot_mask_initializer initialize_mask_47e6b8(g_actor_behavior_search_area.head.mask, g_actor_behavior_search_area_mask);

s_slot_handler_0 g_actor_behavior_cover_outmatched =
{
	0x35, 0, 0x7ff, -2, 0, actor_behavior_cover_outmatched_trigger
};

s_slot_handler_0 g_actor_behavior_cover_unreachable =
{
	0x34, 0, NONE, -2, 0, actor_behavior_cover_unreachable_trigger
};

long g_actor_behavior_cover_melee_trigger_mask = 0x780;

// retail sets mask at start-up (0x377c60) from the constant at 0x46fac4
s_slot_handler_0 g_actor_behavior_cover_melee =
{
	0x32, 0, 0, -2, 0, actor_behavior_cover_melee_trigger
};
static c_slot_mask_initializer initialize_mask_47e72c(g_actor_behavior_cover_melee.mask, g_actor_behavior_cover_melee_trigger_mask);

s_slot_handler_0 g_actor_behavior_cover_proximity =
{
	0x33, 0, 0x7ff, -2, 0, actor_behavior_cover_proximity_trigger
};

long g_actor_behavior_cover_vehicle_trigger_mask = 0xbe0;

// retail sets mask at start-up (0x377c70) from the constant at 0x46fac8
s_slot_handler_0 g_actor_behavior_cover_vehicle =
{
	0x55, 0, 0, -2, 0, actor_behavior_cover_vehicle_trigger
};
static c_slot_mask_initializer initialize_mask_47e754(g_actor_behavior_cover_vehicle.mask, g_actor_behavior_cover_vehicle_trigger_mask);

long g_actor_behavior_cover_pressure_trigger_mask = 0x7e0;

// retail sets mask at start-up (0x377c80) from the constant at 0x46facc
s_slot_handler_0 g_actor_behavior_cover_pressure =
{
	0x30, 0, 0, -2, 0, actor_behavior_cover_pressure_trigger
};
static c_slot_mask_initializer initialize_mask_47e768(g_actor_behavior_cover_pressure.mask, g_actor_behavior_cover_pressure_trigger_mask);

s_slot_handler_0 g_actor_behavior_cover_passenger =
{
	0x57, 0, 0xbff, -2, 0, actor_behavior_cover_passenger_trigger
};

long g_actor_behavior_cover_rear_trigger_mask = 0xbe0;

// retail sets mask at start-up (0x377c90) from the constant at 0x46fad0
s_slot_handler_0 g_actor_behavior_cover_rear =
{
	0x56, 0, 0, -2, 0, actor_behavior_cover_rear_trigger
};
static c_slot_mask_initializer initialize_mask_47e790(g_actor_behavior_cover_rear.mask, g_actor_behavior_cover_rear_trigger_mask);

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

// retail sets mask at start-up (0x377ca0) from the constant at 0x46fb78
s_slot_handler_1 g_actor_behavior_cover_group =
{
	{
		0x2a, 1, 0, -2, 0,
		actor_behavior_priority_zero, actor_behavior_cover_group_evaluate, actor_behavior_cover_group_start, 0, 1, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	actor_behavior_cover_group_choose, 8, g_actor_behavior_cover_group_child_table
};
static c_slot_mask_initializer initialize_mask_47e7a8(g_actor_behavior_cover_group.head.mask, g_actor_behavior_cover_group_mask);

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
			delay = game_lookup_difficulty_modifier(g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1, 0x15) * timing->unknown18;
		}

		if (character)
		{
			s_prop_node_view *node = prop_node_get(actor->prop_index);

			if (node->unknown27 >= 2 && character->unknown34 > node->unknown28 &&
				prop_node_state(node)->unknown3c == NONE)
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

	if (!team_is_enemy(actor->unknown024, 1))
	{
		s_object_child_iterator iterator;

		unit_rider_iterator_begin(&iterator, actor->unknown26c);
		while (unit_rider_iterator_next(&iterator))
		{
			s_slot_object_view *object = object_get(iterator.child_index);

			if (object->player_index != NONE && object->unknownf0 < 0.25f)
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
			if (view->unknown70 == 0)
			{
				actor->unknown41c = 3;
				actor->unknown420 = 2;
			}
			else
			{
				point3f point;

				path_point_get_world_position(&view->unknown78, &point);
				actor->unknown41c = 3;
				actor->unknown420 = 3;
				actor->unknown424.point = point;
			}
		}
	}
	else
	{
		actor->unknown41c = 2;
		actor->unknown420 = 4;
		actor->unknown424.vector = actor->unknown290;
	}
}
