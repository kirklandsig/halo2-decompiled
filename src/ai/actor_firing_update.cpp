// @flags /O2 /arch:SSE /Gr
// actor_update_weapon_fire decides what the actor fires each tick. A pending grenade attempt
// takes priority over gunfire even if the throw fails. Follow allow_fire through the weapon
// and target checks. Losing permission resets firing_state to idle. Otherwise the state and
// timer govern the burst. The final trigger commands also account for blocked shots,
// held triggers and the weapon's firing rate.

#include "actor_datum.h"
#include "ai_team_sides.h"
#include "game_loop.h"
#include "projectile_datum.h"
#include "weapon_definition.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "tag_links.h"
#include "globals.h"
#include "hud_messages.h"
#include "real_math_types.h"
#include "slot_handler.h"
#include "props.h"
#include "path_point_positions.h"
#include "ai_dialogue_requests.h"
#include "actor_path_movement.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"
#include "bit_vector.h"
#include "units.h"
#include "object_tag_definitions.h"
#include "layout_checks.h"

#include "actor_firing_update.h"
#include "path_node_bindings.h"
#include "actor_unit_management.h"
#include "random_fraction.h"
#include "game_time_conversion.h"
#include "character_tag_accessors.h"
#include "actor_firing_patterns.h"
#include "actor_state_and_controls.h"
#include "actor_grenade_preparation.h"
#include "unit_object_type.h"
#include "ai_clumps.h"
#include "unit_animation_control.h"
#include "bipeds.h"
#include "game_difficulty_table.h"
#include "actor_target_point.h"
#include "actor_targeting.h"
#include "actor_props.h"
#include "actor_unit_availability.h"
#include "actor_aim_and_gaze.h"
#include "actor_burst_aim.h"
#include "weapons.h"
#include "vector_magnitudes.h"
#include "ai.h"
#include "ai_visibility_probes.h"
#include "value_limits.h"

enum
{
	_weapon_overheated_bit = 1,
	_seat_interrupt_fire_on_acceleration_bit = 12,
	_unit_ride_blocks_actions_bit = 25, // of s_unit_record::state_flags, as in unit_record.h
	k_raise_weapon_alertness = 6,
	_dialogue_seat_acceleration = 0x38,
	_dialogue_throw_grenade = 0x1c,
	k_gunner_charge_count = 3,
	k_special_fire_row = 0x12,
	k_hold_primary_row = 0x11,
	k_tracking_row = 0xf,
	k_first_weapon_barrel = 0,
	k_second_weapon_barrel = 1,
	k_blocked_fire_limit_seconds = 60,
	k_minimum_shot_delay_ticks = 2
};

#define k_target_change_distance_squared 0.25f
#define k_special_delay_variation_seconds 1.5f
#define k_fire_sight_check_seconds 0.33f
#define k_close_aim_distance 1.5f
#define k_close_aim_cosine_slope 0.17526217f
#define k_close_aim_cosine 0.70710677f
#define k_burst_aim_cosine 0.97f
#define k_projectile_safety_margin 1.0f
#define k_enemy_fire_rate_scale 2.0f
#define k_continuous_fire_rate_threshold 0.0001f

// Returns the actor fields used to aim, time bursts and operate the triggers.
static inline s_actor_combat_view *actor_combat_get(long actor_index)
{
	return (s_actor_combat_view *)(g_actors->data + (actor_index & k_record_pool_index_mask) * sizeof(s_actor_combat_view));
}

struct s_combat_unit_view
{
	long tag_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	byte unknown018[0xaa - 0x18];
	byte type;
	byte unknown0ab[0x134 - 0xab];
	dword flags;
	byte unknown138[0x1fc - 0x138];
	short parent_seat_index;
	byte unknown1fe[0x2c4 - 0x1fe];
	real crouch;
};

CHECK_OFFSET(s_combat_unit_view, flags, 0x134);
CHECK_OFFSET(s_combat_unit_view, parent_seat_index, 0x1fc);
CHECK_OFFSET(s_combat_unit_view, crouch, 0x2c4);

// Looks up a unit, vehicle or weapon by object index. The seat and crouch fields apply to units.
static inline s_combat_unit_view *combat_unit_get(long object_index)
{
	return (s_combat_unit_view *)((s_object_header_view *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
}

#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

// Updates the actor's aim, firing state and trigger commands for this tick.
// A pending grenade attempt takes priority over gunfire. During a burst the actor skips target
// selection. A jolt can still clear the target if the seat interrupts fire on acceleration
// and the unit exceeds its acceleration limit. Failure of the first barrel's aim check
// also clears the target.
// A blocked firing line extends the burst by one tick.
// @retail 0x1fc7e0
void __stdcall actor_update_weapon_fire(long actor_index)
{
	s_actor_combat_view *actor = actor_combat_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);
	long offhand_weapon_index = actor_unit_offhand_weapon(actor_index);
	s_character_weapon_settings *settings = NULL;
	s_weapon_definition *weapon_tag_record = NULL;
	s_character_grenade_settings *grenade_settings = (s_character_grenade_settings *)actor_get_current_grenade_settings(actor_index);
	s_combat_unit_view *unit = NULL;
	short next_state = NONE; /* NONE keeps the current state. _actor_firing_idle ends the sequence. */
	bool allow_fire = false;
	bool aim_off_target_or_linear = false;
	bool target_changed = false;
	bool has_aim_position = false;
	point3f origin;
	point3f aim_position;
	s_firing_pattern pattern;

	// Refresh the weapon status. Movement resets the count of shots that hit short of the target.
	if (actor->unit_index != NONE)
		unit = combat_unit_get(actor->unit_index);
	actor->weapon_status_flags = 0;
	if (actor->is_moving)
	{
		actor->has_moved_during_burst = true;
		actor->short_impact_count = 0;
	}
	if (weapon_index != NONE)
	{
		s_weapon_firing_view *weapon = (s_weapon_firing_view *)combat_unit_get(weapon_index);

		weapon_tag_record = actor_lookup_equipped_weapon_tag(actor_index);
		settings = (s_character_weapon_settings *)actor_get_character_weapon_settings(actor_index, weapon->definition_index);
		if (field_bit_test(weapon->status_flags, _weapon_overheated_bit))
			SET_FLAG(actor->weapon_status_flags, (long)_actor_weapon_overheated_bit, true);
	}

	// A request to shoot takes precedence over lowering the weapon.
	if (actor->wants_to_fire)
		actor_set_weapon_lowered(actor_index, false);
	else if (actor->wants_weapon_lowered)
		actor_set_weapon_lowered(actor_index, true);
	else if (actor->wants_weapon_raised)
		actor_set_weapon_lowered(actor_index, false);
	else
		actor_set_weapon_lowered(actor_index, actor->alert_state < k_raise_weapon_alertness);

	// Check now whether the weapon and the unit permit firing. If they do not, the range tests below
	// pass at any distance. After the timers advance,
	// the actor checks again for gunfire if no grenade attempt or firing ban intervenes.
	bool could_fire_before_timer_update = actor_can_fire(actor_index);

	if (actor->firing_state_ticks > 0)
		actor->firing_state_ticks--;
	if (actor->firing_delay_ticks > 0)
		actor->firing_delay_ticks--;
	if (actor->shot_delay > 0)
		actor->shot_delay--;
	if (actor->special_cooldown_ticks > 0)
		actor->special_cooldown_ticks--;
	if (actor->target_type > _actor_target_none)
		actor->target_ticks++;
	if (actor->fire_inhibit_ticks > 0)
		actor->fire_inhibit_ticks--;

	// A jolt in a sensitive seat can interrupt even a burst already in progress.
	if (unit && unit->parent_index != NONE && unit->parent_seat_index != NONE &&
		field_bit_test(((s_unit_seat_definition *)
			((s_unit_definition *)g_tag_instances[combat_unit_get(unit->parent_index)->tag_index & k_tag_index_mask].bytes)->unit.seats.address)
			[unit->parent_seat_index].flag_bits, _seat_interrupt_fire_on_acceleration_bit) &&
		field_bit_test(combat_unit_get(actor->unit_index)->flags, _unit_ride_blocks_actions_bit))
	{
		actor->target_type = _actor_target_none;
		ai_dialogue_request_actor_line(_dialogue_seat_acceleration, actor_index, NULL, NONE, NONE);
	}
	else if (actor->firing_state != _actor_firing_burst)
	{
		// A prop is a known object or swarm. Restart the clock for a new target type, a different
		// prop or a point that moved more than 0.5 units.
		short target_type = _actor_target_none;

		if (actor->wants_to_fire)
		{
			if (actor->has_point_target)
				target_type = k_actor_target_point;
			else if (actor->current_target_prop_ref_index != NONE)
				target_type = k_actor_target_prop;
		}
		if (target_type != actor->target_type)
			target_changed = true;
		else if (target_type == k_actor_target_prop)
			target_changed = actor->current_target_prop_ref_index != actor->target.target_prop_ref_index;
		else if (target_type == k_actor_target_point)
			target_changed = path_point_distance_squared(&actor->target.point, &actor->requested_target_point) > k_target_change_distance_squared;
		if (target_changed)
			actor->target_ticks = 0;
		actor->target_type = target_type;
		if (target_type == k_actor_target_prop)
			actor->target.target_prop_ref_index = actor->current_target_prop_ref_index;
		else if (target_type == k_actor_target_point)
			actor->target.point = actor->requested_target_point;
	}

	actor->has_valid_fire_target = false;
	actor_get_aim_origin(actor_index, &origin);

	// Replanning a throw renews its one-second timer and supplies a grenade if needed.
	// A failed attempt costs one tick.
	if (actor->grenade_attempt_ticks > 0)
	{
		if (actor_refresh_grenade_throw(actor_index))
		{
			if (grenade_settings && unit_grenades_left_of_type(actor->unit_index, grenade_settings->grenade_type) == 0)
				unit_give_grenades(actor->unit_index, grenade_settings->grenade_type, 1);
			if (actor_request_grenade_throw(actor_index))
			{
				ai_dialogue_request_actor_line(_dialogue_throw_grenade, actor_index, NULL, NONE, NONE);
				clump_record_grenade_throw(actor->clump_index);
				actor->grenade_attempt_ticks = 0;
				allow_fire = false;
			}
			else
			{
				actor->grenade_attempt_ticks--;
			}
		}
		else
		{
			actor->grenade_attempt_ticks--;
		}
	}
	else if (actor->fire_inhibit_ticks <= 0 && actor_can_fire(actor_index) && !actor->is_weapon_lowered &&
		(byte)unit_animation_is_weapon_raised(actor->unit_index) && (actor->vehicle_index == NONE || !actor->is_crouching) &&
		(!unit || unit->type != _object_kind_biped || !biped_is_stunned(actor->unit_index)))
	{
		if (actor->firing_state == _actor_firing_primary_only)
		{
			allow_fire = true;
		}
		else if (!actor->is_close_approach_enabled && settings &&
			(!unit || actor->is_passenger || !(settings->flags & k_weapon_crouch_at_rest_flag) || !(1.0f > unit->crouch)))
		{
			// Check for a special attack between bursts. The cooldown starts even if the roll fails.
			if (settings->special_mode > _special_trigger_none && actor->firing_state != _actor_firing_burst &&
				actor->special_cooldown_ticks <= 0 && actor->remaining_vehicle_charge_attempts <= 0)
			{
				bool has_required_barrel = true;

				// Special fire looks up unused difficulty modifiers to match the original's code.
				game_get_allegiance_modifier(k_special_fire_row, actor->team);
				switch (settings->special_mode)
				{
				case _special_trigger_hold_primary:
					game_get_allegiance_modifier(k_hold_primary_row, actor->team);
					if (weapon_tag_record->barrel_count <= 0)
						has_required_barrel = false;
					break;
				case _special_trigger_second_barrel:
					has_required_barrel = weapon_tag_record->barrel_count > 1;
					break;
				}
				if (has_required_barrel && actor_can_attempt_special_fire(actor_index, settings->special_type))
				{
					real delay = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__,
						0.0f, k_special_delay_variation_seconds) + settings->special_delay;
					real roll = random_draw_fraction(&g_random_seeds->deterministic_seed);

					actor->special_cooldown_ticks = (short)game_time_seconds_to_ticks(delay);
					if (settings->special_chance > roll && actor_can_commit_special_fire(actor_index, settings->special_type))
					{
						// Selecting a gunner special attack blocks another special attack until the actor
						// attempts three vehicle charges with such a weapon. Each attempt counts down one charge.
						if (settings->special_type == _special_fire_gunner)
							actor->remaining_vehicle_charge_attempts = k_gunner_charge_count;
						switch (settings->special_mode)
						{
						case _special_trigger_hold_primary:
							actor->special_pending = true;
							break;
						case _special_trigger_second_barrel:
							actor->special_second_barrel = true;
							break;
						}
					}
				}
			}

			if (actor->target_type > _actor_target_none)
			{
				/* Use the visibility rating in the actor's tracking record for the prop.
				   Without that record, or for a point target, check sight about three times a second. */
				long sight_check_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * k_fire_sight_check_seconds);

				if (actor->target_type == k_actor_target_prop)
				{
					long prop_ref_index = actor->target.target_prop_ref_index;
					s_prop_ref *prop_ref = prop_ref_get(prop_ref_index);
					s_actor_object_observation *target_state = prop_observation_get_from_ref(prop_ref);
					s_prop_tracking_view *target_view = prop_view_get_from_ref(prop_ref);

					actor->target_distance = prop_ref->distance;
					actor_get_prop_aim_point(actor_index, prop_ref_index, &aim_position, &actor->aim_position);
					has_aim_position = true;
					if (target_view)
						actor->visibility = target_view->visibility;
					else if (actor->target_ticks % sight_check_ticks == 0)
						actor->visibility = ai_rate_line_of_sight(NONE, &actor->head_position, &aim_position,
							NONE, NONE, _sight_probe_center, false,
							actor->vehicle_index != NONE, true, NULL);
					actor->is_target_submerged = target_state->is_submerged;
					actor->is_target_cluster_inactive = true;
					if (target_state->location.cluster_index != NONE)
						actor->is_target_cluster_inactive = !TEST_FIELD_BIT(
							g_current_game->active_clusters[target_state->location.cluster_index >> k_cluster_word_shift] &
							(1 << (target_state->location.cluster_index & k_cluster_bit_mask)));
				}
				else
				{
					actor->aim_position = actor->target.point;
					actor->target_distance = path_point_world_distance(&actor->target.point, &actor->head_position);
					actor->is_target_submerged = false;
					actor->is_target_cluster_inactive = false;
					path_point_get_world_position(&actor->aim_position, &aim_position);
					has_aim_position = true;
					if (actor->target_ticks % sight_check_ticks == 0)
						actor->visibility = ai_rate_line_of_sight(NONE, &actor->head_position, &aim_position,
							NONE, NONE, _sight_probe_center, false,
							actor->vehicle_index != NONE, true, NULL);
				}

				// Check aim with the first barrel. The burst will aim again with its selected barrel.
				actor->uses_high_arc = false;
				actor->uses_scatter_fire = actor->allows_scatter_fire && settings->scatter_distance > 0.0f;
				if (!actor_aim_weapon_barrel(actor_index, weapon_index, k_first_weapon_barrel,
					&origin, &aim_position, false, &actor->combat_direction, NULL, &actor->aim_distance, NULL, NULL))
				{
					actor->target_type = _actor_target_none;
				}
			}

			// An ongoing burst skips the visibility, range and aim tolerance tests.
			if (actor->target_type != _actor_target_none && !actor->is_target_cluster_inactive &&
				(actor->is_fire_forced || actor->firing_delay_ticks <= 0) &&
				!actor_has_uninterruptible_animation(actor_index) && (actor->is_fire_forced || !actor->is_airborne || actor->is_flying) &&
				!actor->is_target_submerged && !actor->is_submerged && actor->aiming &&
				(actor->has_point_target || (actor_is_aiming_at_target(actor_index) && actor_is_looking_at_target(actor_index))))
			{
				if (actor->firing_state == _actor_firing_burst)
				{
					allow_fire = true;
				}
				else
				{
					short visibility = actor->visibility;

					actor->was_visible_at_fire_check = visibility == _sight_clear || visibility == _sight_partial;
					if ((actor->ignores_visibility || actor->was_visible_at_fire_check || actor->uses_scatter_fire) &&
						(actor->is_fire_forced || !could_fire_before_timer_update ||
							!(actor->target_distance >= settings->maximum_firing_range)) &&
						(actor->is_fire_forced || !could_fire_before_timer_update ||
							!(settings->minimum_range >= actor->target_distance)))
					{
						real tolerance;
						vector3f forward;

						allow_fire = true;
						actor->has_valid_fire_target = true;
						/* To start a burst, the actor must aim within about 14 degrees of the
						   firing direction calculated for the first barrel. The limit widens
						   to 45 degrees as the distance falls from 1.5 to zero. */
						if (k_close_aim_distance > actor->target_distance)
							tolerance = actor->target_distance * k_close_aim_cosine_slope + k_close_aim_cosine;
						else
							tolerance = k_burst_aim_cosine;
						actor_resolve_aim_direction(actor_index, &forward);
						if (tolerance > dot3f(&forward, &actor->combat_direction))
							aim_off_target_or_linear = true;
					}
					else
					{
						allow_fire = false;
					}
				}
			}
			else
			{
				allow_fire = false;
			}
		}
		else
		{
			allow_fire = false;
		}

		// Do not risk a blast near a friend.
		if (allow_fire && actor->target_type > _actor_target_none && has_aim_position && weapon_tag_record->barrel_count > 0)
		{
			// Check the first barrel even for a secondary shot.
			s_weapon_barrel_definition *barrel = weapon_tag_record->barrels;

			if (barrel->projectile_definition_index != NONE)
			{
				real radius = ((s_projectile_definition *)g_tag_instances[barrel->projectile_definition_index & k_tag_index_mask].bytes)->hazard_radius;

				if (radius > 0.0f && actor_has_friend_near_point(actor_index, &aim_position,
					0.0f, radius + k_projectile_safety_margin, NULL))
					allow_fire = false;
			}
		}
	}
	else
	{
		allow_fire = false;
	}

	// Losing permission to fire cancels the sequence. Otherwise advance when the timer expires.
	if (!allow_fire)
		actor->firing_state = _actor_firing_idle;

	switch (actor->firing_state)
	{
	case _actor_firing_idle:
		if (allow_fire)
			next_state = _actor_firing_initial_delay;
		break;
	case _actor_firing_initial_delay:
	case _actor_firing_burst_delay:
		if (!aim_off_target_or_linear && actor->firing_state_ticks == 0)
			next_state = _actor_firing_burst;
		break;
	case _actor_firing_burst:
		if (actor->firing_state_ticks == 0)
			next_state = _actor_firing_burst_delay;
		break;
	case _actor_firing_primary_only:
		if (actor->firing_state_ticks == 0)
			next_state = _actor_firing_idle;
		break;
	}

	if (settings)
	{
		// The blend mixes the weapon's first two firing patterns, from the first at 0 to the second at 1.
		// It changes across bursts and recovery periods against the same target. Otherwise it starts again
		// at the initial value for the difficulty.
		short difficulty = g_current_game->game_mode == _game_mode_campaign_level ? g_current_game->difficulty : _game_difficulty_normal;
		s_combat_ramp *ramp;

		switch (difficulty)
		{
		case _game_difficulty_heroic:
			ramp = &settings->difficulty[_firing_ramp_heroic];
			break;
		case _game_difficulty_legendary:
			ramp = &settings->difficulty[_firing_ramp_legendary];
			break;
		default:
			ramp = &settings->difficulty[_firing_ramp_easy_or_normal];
			break;
		}
		if (!target_changed && actor->firing_state != _actor_firing_initial_delay &&
			actor->firing_state != _actor_firing_primary_only && actor->firing_state != _actor_firing_idle)
			actor->firing_pattern_blend_fraction += (ramp->final_blend - ramp->initial_blend) / ((real)g_game_time_globals->ticks_per_second * ramp->seconds);
		else
			actor->firing_pattern_blend_fraction = ramp->initial_blend;
		actor->firing_pattern_blend_fraction = PIN(actor->firing_pattern_blend_fraction, 0.0f, ramp->final_blend);
		if (!actor_blend_firing_patterns(actor_index, actor->firing_pattern_blend_fraction, &pattern))
		{
			if (actor->firing_state != _actor_firing_idle)
				next_state = _actor_firing_idle;
			else
				next_state = NONE;
		}
	}

	// A skipped initial delay can start the burst on the same tick.
	if (next_state != NONE)
	{
		switch (next_state)
		{
		case _actor_firing_initial_delay:
			if (!actor_start_initial_fire_delay(actor_index, settings) && !aim_off_target_or_linear)
			{
				next_state = _actor_firing_burst;
				actor_prepare_burst_aim(actor_index, &pattern, settings);
			}
			break;
		case _actor_firing_burst:
			actor_prepare_burst_aim(actor_index, &pattern, settings);
			break;
		case _actor_firing_burst_delay:
			actor_set_recovery_time(actor_index, &pattern);
			break;
		}
		actor->firing_state = next_state;
	}

	if (settings)
	{
		// Timed primary fire needs no target. A burst still needs a clear line of fire.
		bool fire_primary = false;
		bool fire_secondary = false;

		actor->uses_ballistic_arc = false;
		if (actor->firing_state == _actor_firing_primary_only)
		{
			fire_primary = true;
			actor->burst_start_time = NONE;
		}
		else if (actor->firing_state == _actor_firing_burst)
		{
			long excluded_object = NONE;
			long blocking_index;
			vector3f to_aim;
			vector3f direction;
			real distance_squared;
			real projectile_speed;

			// Start from the aim position saved before scatter, even on the first tick of the burst.
			// Track movement from that position, then lead by the projected flight time.
			path_point_get_world_position(&actor->aim_base, &actor->aim_point_base);
			if (actor->target_type == k_actor_target_prop)
			{
				s_actor_object_observation *target_state = prop_observation_get_from_ref(prop_ref_get(actor->target.target_prop_ref_index));

				excluded_object = target_state->excluded_object_index;
				real tracking = game_get_campaign_modifier(k_tracking_row) + pattern.tracking_fraction;

				if (MIN(1.0f, tracking) > 0.0f && !actor->uses_scatter_fire)
				{
					point3f base;
					point3f position;
					vector3f change;

					// The modifier gates tracking. Only the pattern fraction scales movement.
					path_point_get_world_position(&actor->aim_base, &base);
					actor_get_prop_aim_point(actor_index, actor->target.target_prop_ref_index, &position, NULL);
					vector3d_from_points3d(&base, &position, &change);
					point_offset_along_vector(&actor->aim_point_base, &change, pattern.tracking_fraction, &actor->aim_point_base);
				}
				if (MIN(1.0f, pattern.lead_fraction) > 0.0f)
				{
					vector3f lead;

					vector3f_scale(&target_state->velocity,
						weapon_barrel_estimate_time_to_target(weapon_index,
							actor->second_barrel ? k_second_weapon_barrel : k_first_weapon_barrel, actor->aim_distance), &lead);
					point_offset_along_vector(&actor->aim_point_base, &lead, pattern.lead_fraction, &actor->aim_point_base);
				}
			}

			// A burst sweeps its aim with an offset that changes a little each tick. Add the offset to the
			// aim point before checking minimum range. The vector sum treats both points
			// as offsets from the world origin.
			vector3f_add(&actor->aim_offset_step, &actor->aim_offset, &actor->aim_offset);
			vector3f_add((vector3f *)&actor->aim_point_base, &actor->aim_offset, (vector3f *)&actor->aim_point);
			if (actor->second_barrel)
				actor_get_aim_origin(actor_index, &origin);
			vector3d_from_points3d(&origin, &actor->aim_point, &to_aim);
			distance_squared = to_aim.i * to_aim.i + to_aim.j * to_aim.j + to_aim.k * to_aim.k;
			if (settings->minimum_range * settings->minimum_range > distance_squared)
			{
				/* A closer aim point moves out to minimum range unless it is too close to normalize. */
				vector3f push;

				vector3d_from_points3d(&origin, &actor->aim_point, &push);
				if (vector3f_normalize_get_length(&push) > 0.0f)
				{
					point3f *aim_point = &actor->aim_point;
					real amount = settings->minimum_range - sqrt(distance_squared);

					aim_point->x += push.i * amount;
					aim_point->y += push.j * amount;
					aim_point->z += push.k * amount;
				}
			}

			// Solve for the selected barrel and test the segment to the adjusted point.
			actor_aim_weapon_barrel(actor_index, weapon_index, actor->second_barrel ? k_second_weapon_barrel : k_first_weapon_barrel,
				&origin, &actor->aim_point, actor->uses_high_arc,
				&actor->launch_direction, NULL, NULL, &projectile_speed, &aim_off_target_or_linear);
			// The barrel query reuses the aim tolerance flag for linear flight.
			actor->uses_ballistic_arc = !aim_off_target_or_linear;
			if (actor->uses_ballistic_arc)
				actor->projectile_speed = projectile_speed;
			vector3d_from_points3d(&origin, &actor->aim_point, &direction);
			if (ai_firing_line_is_clear(actor_index, excluded_object, &origin, &direction, &blocking_index))
			{
				actor->blocked_ticks = 0;
				if (actor->second_barrel)
					fire_secondary = true;
				else
					fire_primary = true;
			}
			else
			{
				// Give the burst back the tick lost to a friendly blocker.
				if (actor->blocked_ticks < g_game_time_globals->ticks_per_second * k_blocked_fire_limit_seconds)
					actor->blocked_ticks++;
				actor->firing_state_ticks++;
			}
		}

		// Release a held trigger on the firing tick. Otherwise space primary shots by rate.
		bool primary_pressed = false;
		bool secondary_pressed = false;
		real trigger_pressure = 0.0f;

		if (fire_primary)
		{
			real rate = pattern.firing_rate;

			// The campaign bonus applies only to enemies of the player team.
			if (g_current_game->game_mode == _game_mode_campaign_level &&
				g_campaign_modifiers_active[_campaign_modifier_double_enemy_fire_rate] &&
				team_is_enemy(k_ai_player_team, actor->team))
				rate = pattern.firing_rate * k_enemy_fire_rate_scale;
			if (actor->special_pending)
			{
				actor->special_pending = false;
			}
			else if (k_continuous_fire_rate_threshold > rate)
			{
				primary_pressed = true;
				trigger_pressure = 1.0f;
			}
			else if (actor->shot_delay == 0)
			{
				short ticks;

				primary_pressed = true;
				trigger_pressure = 1.0f;
				ticks = (short)game_time_seconds_to_ticks(1.0f / rate);
				actor->shot_delay = MAX((long)k_minimum_shot_delay_ticks, ticks);
			}
		}
		else if (fire_secondary)
		{
			if (actor->special_pending)
				actor->special_pending = false;
			else
				secondary_pressed = true;
		}
		else if (actor->special_pending)
		{
			primary_pressed = true;
			trigger_pressure = 1.0f;
		}

		// Mirror the main hand on the offhand weapon when present.
		SET_FLAG(actor->unit_action_requests, _unit_input_main_primary_bit, primary_pressed);
		actor->primary_weapon_trigger = trigger_pressure;
		SET_FLAG(actor->unit_action_requests, _unit_input_main_secondary_bit, secondary_pressed);
		if (offhand_weapon_index != NONE)
		{
			SET_FLAG(actor->unit_action_requests, _unit_input_offhand_primary_bit, primary_pressed);
			actor->offhand_weapon_trigger = trigger_pressure;
			SET_FLAG(actor->unit_action_requests, _unit_input_offhand_secondary_bit, secondary_pressed);
		}
	}
}
