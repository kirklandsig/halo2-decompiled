// @flags /O2 /arch:SSE /Gr
/* How a driver attacks with its vehicle. The charge (behavior 0x52) closes on the target while the driver
   keeps aiming at it; the ram (0x53) then runs along a fixed heading with boost and ends with a short
   recovery. In a handler's mask, bits 0 to 9 stand for the alert states and bits 10 to 12 for an actor on
   foot, driving or riding along. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_actor.h"
#include "vector_products.h"
#include "path_sector_traces.h"
#include "real_math_types.h"

#include "actor_driver_pursuit_and_ramming.h"
#include "vocalization_selection.h"
#include "game_time_conversion.h"
#include "actor_movement_goals.h"
#include "render_light_setup.h"
#include "actor_unit_management.h"
#include "actor_props.h"
#include "random_fraction.h"
#include "actor_state_and_controls.h"
#include "character_tag_accessors.h"
#include "multiplayer_score_tracking.h"
#include "x87_round.h"
#include "actor_path_movement.h"
#include "ai_path_locations.h"

/* The state of a ram: the ticks left to drive, the heading, and in timer the ticks of recovery left, or NONE
   while it still drives. */
struct s_slot_53
{
	s_slot_header header;
	short ticks;
	byte unknown0e[2];
	vector3f direction;
	byte unknown1c[4];
	short timer;
	byte unknown22[0x40 - 0x22];
};

struct s_prop_datum_53
{
	byte unknown00[0x24];
	short perception_state;
	byte unknown26;
	char unknown27;
	real unknown28;
	byte unknown2c[0x3c - 0x2c];
};

struct s_prop_state_53
{
	byte unknown00[4];
	point3f position;
	byte unknown10[0x1c - 0x10];
	vector3f velocity;
	byte unknown28[0x3c - 0x28];
	long object_index;
	byte unknown40[0x64 - 0x40];
	bool is_flying;
};

struct s_definition_244
{
	byte unknown000[0x244];
	short vehicle_class;
};

struct s_weapon_entry
{
	byte requires_stationary_fire : 1;
	byte unknown01[0x7a - 0x1];
	short special_type;
};

struct s_tag_element_53
{
	byte unknown00[0x8c];
	real ram_time;
	real ram_recovery_time;
};

bool __stdcall actor_behavior_vehicle_ram_move(long actor_index, s_slot *slot);

/* The character's settings for its vehicle (actor_get_character_vehicle_entry) as the charge reads them. */
struct s_tag_element_52
{
	byte unknown00[0x14];
	real radius;
	byte unknown18[0x74 - 0x18];
	real alignment_range;
	real alignment_range_override;
	real charge_cooldown_time;
	real closing_speed_scale;
	real charge_start_range;
	real charge_continuation_range;
};

/* An element of g_props. */
struct s_vehicle_charge_prop
{
	byte unknown00[0x25];
	bool is_player;
	byte unknown26[0xc4 - 0x26];
};

#define object_definition_244(object_index) \
	((s_definition_244 *)g_tag_instances[ai_object_get(object_index)->definition_index & 0xffff].bytes)

/* ---- the ram, behavior 0x53 ---- */

// Rates a ram at 3 when the target has perception state 1 or 2 and is on foot or in a vehicle of a class no
// higher than the actor's own, else at 0. A flying actor never rams.
// @retail 0x1ab3d0
short __stdcall actor_behavior_vehicle_ram_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (!actor->is_flying && actor->prop_ref_index != NONE)
	{
		s_prop_datum_53 *prop = (s_prop_datum_53 *)prop_node_get(actor->prop_ref_index);
		if (prop->perception_state >= 1 && prop->perception_state <= 2)
		{
			s_prop_state_53 *state = (s_prop_state_53 *)prop_state_get_from_ref((s_prop_datum *)prop);
			if (state->object_index == NONE ||
				object_definition_244(actor->vehicle_index)->vehicle_class >= object_definition_244(state->object_index)->vehicle_class)
			{
				result = 3;
			}
		}
	}
	return result;
}

// Gives the vector from the actor to where the target will be after lead_seconds.
PRIVATE __forceinline vector3f *actor_target_lead_vector(vector3f const *target_velocity, real lead_seconds,
    point3f const *target_position, point3f const *actor_position, vector3f *direction_out)
{
    point3f lead_position;
    lead_position.x = target_velocity->i * lead_seconds + target_position->x;
    lead_position.y = target_velocity->j * lead_seconds + target_position->y;
    lead_position.z = target_velocity->k * lead_seconds + target_position->z;
    scaled_difference3f(actor_position->n, lead_position.n, 1.0f, direction_out->n);
    return direction_out;
}

// Sets the heading of the ram, kept level: toward where the target will be in half a second, or toward the
// target itself when that point lies behind the actor. The run lasts ram_time, or 2.5 seconds when the
// settings give none. Fails when the heading is too short to use.
// @retail 0x1ab4b0
bool __stdcall actor_behavior_vehicle_ram_start(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = false;

	if (!actor->is_flying && actor->prop_ref_index != NONE)
	{
		s_prop_datum_53 *prop = (s_prop_datum_53 *)prop_node_get(actor->prop_ref_index);
		if (prop->perception_state >= 1 && prop->perception_state <= 2)
		{
			s_prop_state_53 *state = (s_prop_state_53 *)prop_state_get_from_ref((s_prop_datum *)prop);
			s_slot_53 *slot_state = (s_slot_53 *)slot;

			vector3f *direction = actor_target_lead_vector(&state->velocity, 0.5f, &state->position, &actor->position, &slot_state->direction);
			vector3f const &facing = actor->forward;
			if (0.0f > facing.k * direction->k + facing.j * direction->j + direction->i * facing.i)
			{
				vector3d_from_points3d(&actor->position, &state->position, direction);
			}
			slot_state->direction.k = 0.0f;
			if (vector3f_normalize_get_length(direction) > g_math_real_zero)
			{
				s_tag_element_53 *element = (s_tag_element_53 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);
				short ticks;
				if (!element || (ticks = (short)game_time_seconds_to_ticks(element->ram_time)) <= 0)
				{
					real seconds = (real)g_game_time_globals->ticks_per_second * 2.5f;
					long rounded = real_to_long(seconds);
					ticks = (short)rounded;
				}
				slot_state->ticks = ticks;
				slot_state->timer = NONE;
				result = true;
			}
		}
	}
	return result;
}

// Ends the run when its ticks are used up or the target is lost, then waits for ram_recovery_time (2 seconds
// without vehicle settings) before the behavior finishes.
// @retail 0x1ab690
short __stdcall actor_behavior_vehicle_ram_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_53 *state = (s_slot_53 *)slot;
	short result = g_actor_behavior_result_continue;

	if (state->timer == NONE)
	{
		if (actor->prop_ref_index != NONE && state->ticks > 0)
			return result;

		s_tag_element_53 *element = (s_tag_element_53 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);
		if (element)
		{
			state->timer = (short)real_to_long((real)g_game_time_globals->ticks_per_second * element->ram_recovery_time);
		}
		else
		{
			state->timer = g_game_time_globals->ticks_per_second * 2;
		}
		if (state->timer != 0)
			return result;
		return g_actor_behavior_result_none;
	}
	if (--state->timer <= 0)
		return g_actor_behavior_result_none;
	return result;
}

// Drives along the heading with boost while the run lasts, then stops and looks straight ahead.
// @retail 0x1ab880
void __stdcall actor_behavior_vehicle_ram_control(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_53 *state = (s_slot_53 *)slot;

	if (state->timer == NONE)
	{
		actor->has_direct_movement = true;
		actor->direct_movement_vector.i = state->direction.i * 20.0f;
		actor->direct_movement_vector.j = state->direction.j * 20.0f;
		actor->direct_movement_vector.k = state->direction.k * 20.0f;
		state->ticks--;
		actor_set_boost(actor_index, true);
		actor->aiming_mode = 4;
		actor->aiming_direction_type = 0;
	}
	else
	{
		actor_hold_position(actor_index);
		actor->aiming_mode = 4;
		actor->aiming_direction_type = 4;
		actor->aiming_target.vector = actor->forward;
	}
}

/* ---- the charge, behavior 0x52 ---- */

// The charge starts only with a target. A type 3 special attack blocks another for three charge starts.
// Each start with a type 3 weapon counts one off, even if the driver lacks a target.
// @retail 0x1abcf0
bool __stdcall actor_behavior_vehicle_charge_start(long actor_index, s_slot *slot)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);

	if (weapon_index != NONE)
	{
		s_weapon_entry *entry = (s_weapon_entry *)actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
		if (entry && entry->special_type == 3 && actor->remaining_charge_count > 0)
			actor->remaining_charge_count--;
	}
	if (actor->prop_ref_index != NONE)
		result = true;
	return result;
}

// Records when the charge ended; the next one has to wait for charge_cooldown_time from then.
// @retail 0x1abd70
void __stdcall actor_behavior_vehicle_charge_stop(long actor_index, s_slot *slot)
{
	actor_get(actor_index)->last_vehicle_charge_time = g_game_time_globals->game_time;
}

// Returns false without a target. If path updates are allowed and setting the target goal fails,
// the driver holds position, disables further path updates and returns false.
// @retail 0x1abfa0
bool __stdcall actor_behavior_vehicle_charge_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;

	if (actor->prop_ref_index == NONE)
	{
		result = false;
	}
	else if (actor->can_update_path && !actor_set_prop_goal(actor_index, actor->prop_ref_index, 0.0f, 1))
	{
		actor_hold_position(actor_index);
		actor_get(actor_index)->can_update_path = false;
		result = false;
	}
	return result;
}

// Requests precise facing toward the target. The driver requests fire unless the weapon requires a stop.
// @retail 0x1ac010
void __stdcall actor_behavior_vehicle_charge_update_controls(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	actor->aiming_mode = 4;
	actor->aiming_direction_type = 2;
	actor->requests_precise_facing = true;
	actor->wants_to_fire = true;
	long weapon_index = actor_find_active_weapon(actor_index);
	if (weapon_index != NONE)
	{
		s_weapon_entry *entry = (s_weapon_entry *)actor_get_character_weapon_settings(actor_index, ai_object_get(weapon_index)->definition_index);
		if (entry)
			actor->wants_to_fire = !TEST_FIELD_BIT(entry->requires_stationary_fire);
	}
}

// Subtracts the closing distance before testing range. The relaxed test scales the alignment
// range and the required cosine by 0.8. A missing tracking view always fails.
// @retail 0x1ab950
bool actor_vehicle_has_charge_angle(long actor_index, long prop_ref_index, s_tag_element_52 *element, real closing_distance, bool is_relaxed)
{
	bool result = false;
	s_actor_view *actor = actor_get(actor_index);
	s_prop_node_view *prop = prop_node_get(prop_ref_index);
	s_prop_view_fields *view = prop_node_view(prop);

	if (view)
	{
		real distance = prop->distance - closing_distance;
		real range_scale = is_relaxed ? 0.8f : 1.0f;
		real facing_scale = is_relaxed ? 0.8f : 1.0f;
		real range = 15.0f;

		if (element->alignment_range > 0.0f)
			range = element->alignment_range;
		if (element->alignment_range_override > 0.0f)
			range = element->alignment_range_override;
		real cosine = dot3f(&actor->forward, &view->direction_to_prop);
		result = true;
		if (range * range_scale > distance && facing_scale * 0.5f > cosine)
			result = false;
	}
	return result;
}

// Tells whether a gap is left between the vehicle and the target after both radii and the distance gained
// at the closing speed are taken off. That distance is the closing speed times closing_speed_scale (1 when
// the settings give none); closing_distance_out receives it and may be NULL.
// @retail 0x1aba50
bool actor_vehicle_has_closing_room(long actor_index, long prop_ref_index, real *closing_distance_out)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_object_view *unit = object_get(actor->vehicle_index);
	bool result = false;
	s_tag_element_52 *element = (s_tag_element_52 *)actor_get_character_vehicle_entry(actor_index, unit->tag_index);
	s_prop_node_view *prop = prop_node_get(prop_ref_index);
	s_prop_state_53 *state = (s_prop_state_53 *)prop_node_state(prop);
	s_prop_view_fields *view = prop_node_view(prop);

	if (view)
	{
		real scale = 1.0f;
		real combined_radius = unit->bounds_radius;
		real closing_distance;

		if (state->object_index != NONE)
			combined_radius = object_get(state->object_index)->bounds_radius + combined_radius;
		real prop_speed = dot3f(&state->velocity, &view->direction_to_prop);
		real unit_speed = dot3f(&unit->velocity, &view->direction_to_prop);

		if (element->closing_speed_scale > 0.0f)
			scale = element->closing_speed_scale;
		closing_distance = unit_speed - prop_speed;
		closing_distance *= scale;
		result = prop->distance - combined_radius - closing_distance > 0.0f;
		if (closing_distance_out)
			*closing_distance_out = closing_distance;
	}
	return result;
}

// Rates a charge at 4 if visibility is at least 2 and range, closing speed, angle and cooldown allow it.
// Unreachable targets and flying targets of ground drivers score 0, as does any failed check.
// @retail 0x1abbc0
short __stdcall actor_behavior_vehicle_charge_priority(long actor_index)
{
	long result = 0;
	real closing_distance;
	s_actor_view *actor = actor_get(actor_index);
	s_tag_element_52 *element = (s_tag_element_52 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);

	if (element)
	{
		long prop_ref_index = actor->prop_ref_index;

		if (prop_ref_index != NONE && !prop_is_marked_unreachable(prop_ref_index))
		{
			s_prop_node_view *prop = prop_node_get(prop_ref_index);

			if ((actor->is_flying || !((s_prop_state_53 *)prop_node_state(prop))->is_flying) &&
				(element->charge_start_range == g_math_real_zero || element->charge_start_range > prop->distance) &&
				prop->visibility >= 2 &&
				actor_vehicle_has_closing_room(actor_index, actor->prop_ref_index, &closing_distance) &&
				actor_vehicle_has_charge_angle(actor_index, actor->prop_ref_index, element, closing_distance, false))
			{
				long time = actor->last_vehicle_charge_time;

				if (time == NONE || (real)(g_game_time_globals->game_time - time) * g_game_time_globals->seconds_per_tick > element->charge_cooldown_time)
					result = 4;
			}
		}
	}
	return result;
}

// Keeps closing on the target. Once it is too close to go on, the next behavior is the ram (0x53), if that is
// enabled and has a priority, or else moving the vehicle to a new position (0x54). Against a player who is on
// foot the ram is a matter of chance, given by row 0x1f of the difficulty table.
// @retail 0x1abda0
short __stdcall actor_behavior_vehicle_charge_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_none;
	s_actor_view *actor = actor_get(actor_index);
	s_tag_element_52 *element = (s_tag_element_52 *)actor_get_character_vehicle_entry(actor_index, ai_object_get(actor->vehicle_index)->definition_index);

	if (element && actor->prop_ref_index != NONE)
	{
		s_prop_node_view *prop = prop_node_get(actor->prop_ref_index);
		s_prop_view_fields *view = prop_node_view(prop);

		if (view && actor->vehicle_index != NONE &&
			(element->charge_continuation_range == g_math_real_zero || element->charge_continuation_range > prop->distance) &&
			view->threat_level >= 5)
		{
			real closing_distance;
			real random;
			bool has_closing_room = actor_vehicle_has_closing_room(actor_index, actor->prop_ref_index, &closing_distance);

			if (element->radius * 2.0f > prop->distance)
				has_closing_room = false;
			if (actor_vehicle_has_charge_angle(actor_index, actor->prop_ref_index, element, closing_distance, true))
			{
				if (has_closing_room)
				{
					result = g_actor_behavior_result_continue;
				}
				else if (g_actor_behavior_handler_table[0x53]->disabled_decision_stamp != g_actor_behavior_decision_stamp &&
					(g_actor_behavior_handler_table[0x53]->mask & g_actor_behavior_state_mask) == g_actor_behavior_state_mask &&
					TEST_FIELD_BIT(SLOT_TYPE_BITS->can_ram) &&
					actor_behavior_vehicle_ram_priority(actor_index) > 0 &&
					(((s_prop_state_view *)prop_node_state(prop))->vehicle_index != NONE ||
					!((s_vehicle_charge_prop *)g_props->data)[prop->prop_index & 0xffff].is_player ||
					(random = random_draw_fraction(&g_random_seeds->deterministic_seed), game_get_campaign_modifier(0x1f) > random)))
				{
					result = 0x53;
				}
				else
				{
					result = 0x54;
				}
			}
		}
	}
	return result;
}

struct s_pathfinding_structure_53
{
	byte unknown00[0xc4];
	long count;
	s_pathfinding_data *data;
};

// Looks 3.5 units ahead along the facing and ends the run when an edge with flag 0x400 blocks the way, or one
// with flag 0x200 that is nearer than the arrival radius.
// @retail 0x1ab770
bool __stdcall actor_behavior_vehicle_ram_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (!actor->is_flying)
	{
		actor_update_path_location(actor_index);
		if (actor->path_location.sector_index != NONE)
		{
			real radius = actor_get_arrival_radius(actor_index);
			s_pathfinding_structure_53 *structure = (s_pathfinding_structure_53 *)g_loaded_level_section;
			s_pathfinding_data *pathfinding = NULL;
			vector3f direction;
			s_path_trace_result trace;

			if (structure->count > 0)
				pathfinding = structure->data;
			path_node_vector_from_world(actor->path_location.point.output_index, &actor->forward, &direction);
			path_trace_sectors(pathfinding, &actor->path_location.point.point, actor->path_location.sector_index,
				NONE, &direction, 3.5f, NULL, &trace);
			s_sector_trace_result *result = (s_sector_trace_result *)&trace;
			if (result->blocked && result->edge_index != 0xffff)
			{
				s_pathfinding_edge *edge = &pathfinding->edges[result->edge_index];
				if ((*(word *)&edge->flags_and_surface_index & 0x400) || ((*(word *)&edge->flags_and_surface_index & 0x200) && radius > result->distance))
					((s_slot_53 *)slot)->ticks = 0;
			}
		}
	}
	return true;
}

/* ---- the handlers ---- */

/* The ram is open to drivers in alert states 1 to 9. The mask is copied into the handler at start-up. */
long g_actor_behavior_vehicle_ram_mask = 0xbfe;

s_slot_handler_2 g_actor_behavior_vehicle_ram =
{
	{
		0x53, 2, 0, -2, 0,
		actor_behavior_vehicle_ram_priority, actor_behavior_vehicle_ram_evaluate, actor_behavior_vehicle_ram_start, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_ram_move, 0, actor_behavior_vehicle_ram_control
};
static c_slot_mask_initializer actor_vehicle_ram_initialize_mask(g_actor_behavior_vehicle_ram.head.mask, g_actor_behavior_vehicle_ram_mask);

/* The charge is open to drivers in alert states 6 to 9. */
long g_actor_behavior_vehicle_charge_mask = 0xbc0;

s_slot_handler_2 g_actor_behavior_vehicle_charging =
{
	{
		0x52, 2, 0, -2, 0,
		actor_behavior_vehicle_charge_priority, actor_behavior_vehicle_charge_evaluate, actor_behavior_vehicle_charge_start, actor_behavior_vehicle_charge_stop, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_vehicle_charge_move, 0, actor_behavior_vehicle_charge_update_controls
};
static c_slot_mask_initializer actor_vehicle_charge_initialize_mask(g_actor_behavior_vehicle_charging.head.mask, g_actor_behavior_vehicle_charge_mask);
