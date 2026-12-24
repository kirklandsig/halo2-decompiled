// @flags /O2 /arch:SSE /Gr
/* One tick of an actor's shooting: its target, the state of its burst, its aim, and the triggers that
   actor_apply_unit_controls hands to the unit. The states are 0 idle, 1 the wait before the first burst, 2
   a burst, 3 the wait between bursts, and 4, in which the actor fires without a target until its timer
   ends. */

#include "base_definitions.h"
#include "globals.h"
#include "hud_messages.h"
#include "data_array.h"
#include "real_math_types.h"
#include "actor_shared_records.h"
#include "slot_handler.h"
#include "props.h"
#include "path_point_positions.h"
#include "ai_dialogue_requests.h"
#include "unit_weapon_views.h"
#include "actor_path_movement.h"
#include <math.h>
#include "vector_products.h"
#include "normalize3d.h"
#include "bit_vector.h"
#include "units.h"
#include "object_tag_definitions.h"

/* The actor as this update reads it. In target_type 0 is no target, 1 a prop and 2 a point. */
struct s_actor_combat_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x24 - 0x1c];
	short team;
	byte unknown026[0x7c - 0x26];
	long clump_object_index;
	byte unknown080[0x86 - 0x80];
	short alert_state;
	byte unknown088[0x223 - 0x88];
	bool is_close_approach_enabled;
	byte unknown224[0x229 - 0x224];
	bool is_flying;
	byte unknown22a[0x22c - 0x22a];
	point3f look_position;
	byte unknown238[0x264 - 0x238];
	bool is_airborne;
	bool is_submerged;
	byte unknown266;
	bool is_passenger;
	byte unknown268[0x26c - 0x268];
	long vehicle_index;
	byte unknown270[0x338 - 0x270];
	long prop_index;
	byte unknown33c[0x488 - 0x33c];
	bool wants_to_fire;
	bool allows_scatter_fire;
	byte unknown48a;
	bool is_fire_forced;
	bool has_point_target;
	byte unknown48d[0x490 - 0x48d];
	s_path_node_position requested_target_point;
	bool ignores_visibility;
	bool wants_weapon_lowered;
	bool wants_weapon_raised;
	byte unknown4a3[0x5d0 - 0x4a3];
	bool is_moving;
	byte unknown5d1[3];
	bool is_crouching;
	byte unknown5d5[0x620 - 0x5d5];
	short fire_inhibit_ticks;
	byte unknown622[0x6d0 - 0x622];
	bool is_weapon_lowered;
	byte unknown6d1[0x6f8 - 0x6d1];
	bool aiming;
	byte unknown6f9[0x6fc - 0x6f9];
	word weapon_status_flags;
	short state;
	short timer;
	short fire_delay_ticks;
	short shot_delay;
	short blocked_ticks;
	short special_cooldown;
	short remaining_charge_count;
	bool special_pending;
	bool second_barrel;
	bool special_second_barrel;
	byte unknown70f;
	real blend;
	bool has_moved_during_burst;
	byte unknown715[3];
	long burst_start_time;
	byte unknown71c[4];
	word short_impact_count;
	short target_type;
	union
	{
		long prop_reference;
		s_path_node_position point;
	} target;
	long target_ticks;
	bool is_target_visible;
	bool is_target_submerged;
	bool uses_high_arc;
	bool uses_scatter_fire;
	bool is_target_cluster_inactive;
	byte unknown73d;
	short visibility;
	bool has_valid_fire_target;
	byte unknown741[3];
	s_path_node_position aim_position;
	real target_distance;
	vector3f aim_direction;
	real aim_distance;
	s_path_node_position aim_base;
	point3f aim_point_base;
	vector3f aim_offset;
	vector3f aim_offset_step;
	point3f aim_point;
	bool uses_ballistic_arc;
	byte unknown7a9[3];
	real projectile_speed;
	vector3f launch_direction;
	byte unknown7bc[0x7c4 - 0x7bc];
	short grenade_attempt_ticks;
	byte unknown7c6[0x810 - 0x7c6];
	dword unit_commands;
	byte unknown814[0x820 - 0x814];
	real first_scale;
	real second_scale;
	byte unknown828[0x888 - 0x828];
};
typedef char assert_actor_combat_view_size[(sizeof(s_actor_combat_view) == 0x888) ? 1 : -1];

static inline s_actor_combat_view *actor_combat_get(long actor_index)
{
	return (s_actor_combat_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_combat_view));
}

/* The unit as this update reads it. */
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

struct s_combat_weapon_object_view
{
	long tag_index;
	byte unknown004[0x16c - 0x4];
	word flags;
};

static inline s_combat_unit_view *combat_unit_get(long object_index)
{
	return (s_combat_unit_view *)((s_moving_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* How the blend between two firing patterns rises during an attack. */
struct s_combat_ramp
{
	real start;
	real end;
	real seconds;
};

/* The character's settings for the weapon it holds (actor_get_character_weapon_settings). special_mode 1
   holds the trigger until the next burst and 2 fires the second barrel; type is the special attack type.
   The ramps are for the difficulties up to 1, 2 and 3. */
struct s_combat_weapon_entry
{
	dword flags;
	byte unknown04[0xc - 0x4];
	real range;
	real minimum_range;
	byte unknown14[0x1c - 0x14];
	real scatter_distance;
	byte unknown20[0x78 - 0x20];
	short special_mode;
	short type;
	real special_chance;
	real special_delay;
	byte unknown84[0x98 - 0x84];
	s_combat_ramp difficulty[3];
};

/* The character's settings for its unit's grenade type (actor_get_current_grenade_settings). */
struct s_combat_grenade_entry
{
	byte unknown00[4];
	short grenade_type;
};

/* a barrel of the weapon definition */
struct s_combat_barrel
{
	byte unknown00[0x90];
	long projectile_definition_index;
};

/* the weapon definition's barrels */
struct s_combat_weapon_data
{
	byte unknown000[0x2d0];
	long barrel_count;
	s_combat_barrel *barrels;
};

/* The projectile definition as this update reads it. */
struct s_combat_projectile_definition
{
	byte unknown00[0xd0];
	real hazard_radius;
};

/* A firing pattern; actor_firing_patterns.cpp names the other fields. */
struct s_combat_blend_values
{
	real firing_rate;
	real tracking_fraction;
	real lead_fraction;
	real field_c;
	real field_10;
	real field_14;
	real field_18;
	real field_1c;
	real field_20;
	real field_24;
	real field_28;
	real field_2c;
	real field_30;
	real field_34;
	real field_38;
	real field_3c;
};

struct s_equipped_weapon_tag;
struct s_combat_delay;
struct s_combat_wait_range;

long actor_unit_offhand_weapon(long actor_index);
void *actor_get_current_grenade_settings(long actor_index);
s_equipped_weapon_tag *actor_lookup_equipped_weapon_tag(long actor_index);
void actor_set_weapon_lowered(long actor_index, bool enabled);
bool actor_can_fire(long actor_index);
void actor_get_aim_origin(long actor_index, point3f *position);
bool actor_refresh_grenade_throw(long actor_index);
short unit_grenades_left_of_type(long unit_index, short grenade_type);
short unit_give_grenades(long unit_index, short grenade_type, short delta);
bool actor_request_grenade_throw(long actor_index);
void clump_record_grenade_throw(long clump_index);
long unit_animation_is_weapon_raised(long unit_index);
bool biped_is_stunned(long biped_object_index);
real game_get_allegiance_modifier(short kind, short team);
bool actor_can_attempt_special_fire(long actor_index, short type);
bool actor_can_commit_special_fire(long actor_index, short type);
bool actor_get_prop_aim_point(long actor_index, long prop_index, point3f *world_point_out, s_path_node_position *path_point_out);
bool __stdcall collision_trace_line(long flags, point3f const *point, vector3f const *vector,
	long ignore_object_index, long ignore_unit_index, s_collision_test_result *collision);
bool actor_aim_weapon_barrel(long actor_index, long weapon_index, short barrel_index,
	point3f const *origin, point3f const *target, bool flag, vector3f *direction,
	void *unknown0, void *unknown1, void *unknown2, void *unknown3);
bool actor_has_uninterruptible_animation(long actor_index);
bool actor_is_aiming_at_target(long actor_index);
bool actor_is_looking_at_target(long actor_index);
void actor_resolve_aim_direction(long actor_index, vector3f *direction);
bool actor_has_friend_near_point(long actor_index, point3f const *point, real enemy_radius, real friend_radius, short *enemy_count);
bool actor_blend_firing_patterns(long actor_index, real blend, s_combat_blend_values *out);
void actor_set_recovery_time(long actor_index, s_combat_wait_range const *range);
bool actor_start_initial_fire_delay(long actor_index, s_combat_delay const *delay);
void actor_prepare_burst_aim(long actor_index, byte const *pattern_data, byte const *entry_bytes);
real game_get_campaign_modifier(short row);
real weapon_barrel_estimate_time_to_target(long weapon_index, short barrel_index, real distance);
real vector3f_normalize_get_length(vector3f *v);
bool ai_firing_line_is_clear(long actor_index, long excluded_object, point3f const *origin,
	vector3f const *direction, long *blocking_index);
short __stdcall ai_rate_line_of_sight(short origin_cluster_index, point3f const *origin, point3f const *target, short target_cluster_index,
	long ignore_object_index, long extra_trace_mode, bool ignores_breakable_surfaces, bool is_in_vehicle, bool accepts_any_hit, long *blocking_object_index);

#define MIN(a, b) ((a) > (b) ? (b) : (a))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= (1 << (bit))) : ((flags) &= ~(1 << (bit))))

// Runs one tick of the actor's shooting: counts its timers down, picks and rates its target, decides
// whether it may fire, moves the state of the burst, blends the firing pattern, aims, and sets the
// triggers. The target does not change during a burst.
// @retail 0x1fc7e0
void __stdcall actor_update_weapon_fire(long actor_index)
{
	s_actor_combat_view *actor = actor_combat_get(actor_index);
	long weapon_index = actor_find_active_weapon(actor_index);
	long secondary_weapon_index = actor_unit_offhand_weapon(actor_index);
	s_combat_weapon_entry *settings = NULL;
	s_combat_weapon_data *weapon_values = NULL;
	s_combat_grenade_entry *grenade_settings = (s_combat_grenade_entry *)actor_get_current_grenade_settings(actor_index);
	s_combat_unit_view *unit = NULL;
	short next_state = NONE;
	bool fire = false;
	bool aim_blocked = false;
	bool target_changed = false;
	bool tracked = false;
	point3f origin;
	point3f aim_position;
	s_combat_blend_values values;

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
		s_combat_weapon_object_view *weapon = (s_combat_weapon_object_view *)combat_unit_get(weapon_index);

		weapon_values = (s_combat_weapon_data *)actor_lookup_equipped_weapon_tag(actor_index);
		settings = (s_combat_weapon_entry *)actor_get_character_weapon_settings(actor_index, weapon->tag_index);
		if (field_bit_test(weapon->flags, 1))
			SET_FLAG(actor->weapon_status_flags, 0, true);
	}

	if (actor->wants_to_fire)
		actor_set_weapon_lowered(actor_index, false);
	else if (actor->wants_weapon_lowered)
		actor_set_weapon_lowered(actor_index, true);
	else if (actor->wants_weapon_raised)
		actor_set_weapon_lowered(actor_index, false);
	else
		actor_set_weapon_lowered(actor_index, actor->alert_state < 6);

	bool can_fire = actor_can_fire(actor_index);

	if (actor->timer > 0)
		actor->timer--;
	if (actor->fire_delay_ticks > 0)
		actor->fire_delay_ticks--;
	if (actor->shot_delay > 0)
		actor->shot_delay--;
	if (actor->special_cooldown > 0)
		actor->special_cooldown--;
	if (actor->target_type > 0)
		actor->target_ticks++;
	if (actor->fire_inhibit_ticks > 0)
		actor->fire_inhibit_ticks--;

	if (unit && unit->parent_index != NONE && unit->parent_seat_index != NONE &&
		field_bit_test(*(dword const *)&((s_unit_seat_definition *)((s_unit_definition *)g_tag_instances[combat_unit_get(unit->parent_index)->tag_index & 0xffff].bytes)->unit.seats.address)
			[unit->parent_seat_index].flags, 12) &&
		field_bit_test(combat_unit_get(actor->unit_index)->flags, 25))
	{
		actor->target_type = 0;
		ai_dialogue_request_actor_line(0x38, actor_index, NULL, NONE, NONE);
	}
	else if (actor->state != 2)
	{
		short target_type = 0;

		if (actor->wants_to_fire)
		{
			if (actor->has_point_target)
				target_type = 2;
			else if (actor->prop_index != NONE)
				target_type = 1;
		}
		if (target_type != actor->target_type)
			target_changed = true;
		else if (target_type == 1)
			target_changed = actor->prop_index != actor->target.prop_reference;
		else if (target_type == 2)
			target_changed = path_point_distance_squared(&actor->target.point, &actor->requested_target_point) > 0.25f;
		if (target_changed)
			actor->target_ticks = 0;
		actor->target_type = target_type;
		if (target_type == 1)
			actor->target.prop_reference = actor->prop_index;
		else if (target_type == 2)
			actor->target.point = actor->requested_target_point;
	}

	actor->has_valid_fire_target = false;
	actor_get_aim_origin(actor_index, &origin);

	if (actor->grenade_attempt_ticks > 0)
	{
		if (actor_refresh_grenade_throw(actor_index))
		{
			if (grenade_settings && unit_grenades_left_of_type(actor->unit_index, grenade_settings->grenade_type) == 0)
				unit_give_grenades(actor->unit_index, grenade_settings->grenade_type, 1);
			if (actor_request_grenade_throw(actor_index))
			{
				ai_dialogue_request_actor_line(0x1c, actor_index, NULL, NONE, NONE);
				clump_record_grenade_throw(actor->clump_object_index);
				actor->grenade_attempt_ticks = 0;
				fire = false;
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
		(!unit || unit->type != 0 || !biped_is_stunned(actor->unit_index)))
	{
		if (actor->state == 4)
		{
			fire = true;
		}
		else if (!actor->is_close_approach_enabled && settings &&
			(!unit || actor->is_passenger || !(settings->flags & 2) || !(1.0f > unit->crouch)))
		{
			if (settings->special_mode > 0 && actor->state != 2 && actor->special_cooldown <= 0 && actor->remaining_charge_count <= 0)
			{
				bool allowed = true;

				game_get_allegiance_modifier(0x12, actor->team);
				switch (settings->special_mode)
				{
				case 1:
					game_get_allegiance_modifier(0x11, actor->team);
					if (weapon_values->barrel_count <= 0)
						allowed = false;
					break;
				case 2:
					allowed = weapon_values->barrel_count > 1;
					break;
				}
				if (allowed && actor_can_attempt_special_fire(actor_index, settings->type))
				{
					real delay = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, 0.0f, 1.5f) + settings->special_delay;
					real roll = random_draw_fraction(&g_random_seeds->deterministic_seed);

					actor->special_cooldown = (short)game_time_seconds_to_ticks(delay);
					if (settings->special_chance > roll && actor_can_commit_special_fire(actor_index, settings->type))
					{
						if (settings->type == 3)
							actor->remaining_charge_count = 3;
						switch (settings->special_mode)
						{
						case 1:
							actor->special_pending = true;
							break;
						case 2:
							actor->special_second_barrel = true;
							break;
						}
					}
				}
			}

			if (actor->target_type > 0)
			{
				/* without a tracking view the line of sight is rated three times a second */
				long interval = real_to_long((real)g_game_time_globals->ticks_per_second * 0.33f);

				if (actor->target_type == 1)
				{
					long prop_index = actor->target.prop_reference;
					s_prop_datum *prop = prop_ref_get(prop_index);
					s_actor_object_observation *target_state = prop_state_get_from_ref(prop);
					s_prop_tracking_view *target_view = prop_view_get_from_node((s_prop_node *)prop);

					actor->target_distance = prop->distance;
					actor_get_prop_aim_point(actor_index, prop_index, &aim_position, &actor->aim_position);
					tracked = true;
					if (target_view)
						actor->visibility = target_view->visibility;
					else if (actor->target_ticks % interval == 0)
						actor->visibility = ai_rate_line_of_sight(NONE, &actor->look_position, &aim_position, NONE, NONE, 0, false,
							actor->vehicle_index != NONE, true, NULL);
					actor->is_target_submerged = target_state->is_submerged;
					actor->is_target_cluster_inactive = true;
					if (target_state->location.cluster_index != NONE)
						actor->is_target_cluster_inactive = !TEST_FIELD_BIT(g_current_game_options->active_clusters[target_state->location.cluster_index >> 5] & (1 << (target_state->location.cluster_index & 31)));
				}
				else
				{
					actor->aim_position = actor->target.point;
					actor->target_distance = path_point_world_distance(&actor->target.point, &actor->look_position);
					actor->is_target_submerged = false;
					actor->is_target_cluster_inactive = false;
					path_point_get_world_position(&actor->aim_position, &aim_position);
					tracked = true;
					if (actor->target_ticks % interval == 0)
						actor->visibility = ai_rate_line_of_sight(NONE, &actor->look_position, &aim_position, NONE, NONE, 0, false,
							actor->vehicle_index != NONE, true, NULL);
				}
				actor->uses_high_arc = false;
				actor->uses_scatter_fire = actor->allows_scatter_fire && settings->scatter_distance > 0.0f;
				if (!actor_aim_weapon_barrel(actor_index, weapon_index, 0, &origin, &aim_position, false, &actor->aim_direction, NULL,
					&actor->aim_distance, NULL, NULL))
				{
					actor->target_type = 0;
				}
			}
			if (actor->target_type != 0 && !actor->is_target_cluster_inactive && (actor->is_fire_forced || actor->fire_delay_ticks <= 0) &&
				!actor_has_uninterruptible_animation(actor_index) && (actor->is_fire_forced || !actor->is_airborne || actor->is_flying) &&
				!actor->is_target_submerged && !actor->is_submerged && actor->aiming &&
				(actor->has_point_target || (actor_is_aiming_at_target(actor_index) && actor_is_looking_at_target(actor_index))))
			{
				if (actor->state == 2)
				{
					fire = true;
				}
				else
				{
					short visibility = actor->visibility;

					actor->is_target_visible = visibility == 0 || visibility == 1;
					if ((actor->ignores_visibility || actor->is_target_visible || actor->uses_scatter_fire) &&
						(actor->is_fire_forced || !can_fire || !(actor->target_distance >= settings->range)) &&
						(actor->is_fire_forced || !can_fire || !(settings->minimum_range >= actor->target_distance)))
					{
						real tolerance;
						vector3f forward;

						fire = true;
						actor->has_valid_fire_target = true;
						/* the weapon must point within 14 degrees of the target, or up to 45 at close range
						   */
						if (1.5f > actor->target_distance)
							tolerance = actor->target_distance * 0.17526217f + 0.70710677f;
						else
							tolerance = 0.97f;
						actor_resolve_aim_direction(actor_index, &forward);
						if (tolerance > dot3f(&forward, &actor->aim_direction))
							aim_blocked = true;
					}
					else
					{
						fire = false;
					}
				}
			}
			else
			{
				fire = false;
			}
		}
		else
		{
			fire = false;
		}
		if (fire && actor->target_type > 0 && tracked && weapon_values->barrel_count > 0)
		{
			s_combat_barrel *barrel = weapon_values->barrels;

			if (barrel->projectile_definition_index != NONE)
			{
				/* no shot when the projectile would endanger a friend at the target */
				real radius = ((s_combat_projectile_definition *)g_tag_instances[barrel->projectile_definition_index & 0xffff].bytes)->hazard_radius;

				if (radius > 0.0f && actor_has_friend_near_point(actor_index, &aim_position, 0.0f, radius + 1.0f, NULL))
					fire = false;
			}
		}
	}
	else
	{
		fire = false;
	}
	if (!fire)
		actor->state = 0;

	switch (actor->state)
	{
	case 0:
		if (fire)
			next_state = 1;
		break;
	case 1:
	case 3:
		if (!aim_blocked && actor->timer == 0)
			next_state = 2;
		break;
	case 2:
		if (actor->timer == 0)
			next_state = 3;
		break;
	case 4:
		if (actor->timer == 0)
			next_state = 0;
		break;
	}

	if (settings)
	{
		short difficulty = g_current_game_options->state == 1 ? g_current_game_options->difficulty : 1;
		s_combat_ramp *ramp;

		switch (difficulty)
		{
		case 2:
			ramp = &settings->difficulty[1];
			break;
		case 3:
			ramp = &settings->difficulty[2];
			break;
		default:
			ramp = &settings->difficulty[0];
			break;
		}
		if (!target_changed && actor->state != 1 && actor->state != 4 && actor->state != 0)
			actor->blend += (ramp->end - ramp->start) / ((real)g_game_time_globals->ticks_per_second * ramp->seconds);
		else
			actor->blend = ramp->start;
		actor->blend = PIN(actor->blend, 0.0f, ramp->end);
		if (!actor_blend_firing_patterns(actor_index, actor->blend, &values))
		{
			if (actor->state != 0)
				next_state = 0;
			else
				next_state = NONE;
		}
	}

	if (next_state != NONE)
	{
		switch (next_state)
		{
		case 1:
			if (!actor_start_initial_fire_delay(actor_index, (s_combat_delay const *)settings) && !aim_blocked)
			{
				next_state = 2;
				actor_prepare_burst_aim(actor_index, (byte const *)&values, (byte const *)settings);
			}
			break;
		case 2:
			actor_prepare_burst_aim(actor_index, (byte const *)&values, (byte const *)settings);
			break;
		case 3:
			actor_set_recovery_time(actor_index, (s_combat_wait_range const *)&values);
			break;
		}
		actor->state = next_state;
	}

	if (settings)
	{
		bool fire_primary = false;
		bool fire_secondary = false;

		actor->uses_ballistic_arc = false;
		if (actor->state == 4)
		{
			fire_primary = true;
			actor->burst_start_time = NONE;
		}
		else if (actor->state == 2)
		{
			long excluded_object = NONE;
			long blocking_index;
			vector3f to_aim;
			vector3f direction;
			real distance_squared;
			real distance;

			path_point_get_world_position(&actor->aim_base, &actor->aim_point_base);
			if (actor->target_type == 1)
			{
				s_actor_object_observation *target_state = prop_state_get_from_ref(prop_ref_get(actor->target.prop_reference));

				excluded_object = target_state->excluded_object_index;
				real tracking = game_get_campaign_modifier(0xf) + values.tracking_fraction;

				if (MIN(1.0f, tracking) > 0.0f && !actor->uses_scatter_fire)
				{
					point3f base;
					point3f position;
					vector3f change;

					path_point_get_world_position(&actor->aim_base, &base);
					actor_get_prop_aim_point(actor_index, actor->target.prop_reference, &position, NULL);
					vector3d_from_points3d(&base, &position, &change);
					point_offset_along_vector(&actor->aim_point_base, &change, values.tracking_fraction, &actor->aim_point_base);
				}
				if (MIN(1.0f, values.lead_fraction) > 0.0f)
				{
					vector3f lead;

					vector3f_scale(&target_state->velocity,
						weapon_barrel_estimate_time_to_target(weapon_index, actor->second_barrel ? 1 : 0, actor->aim_distance), &lead);
					point_offset_along_vector(&actor->aim_point_base, &lead, values.lead_fraction, &actor->aim_point_base);
				}
			}
			vector3f_add(&actor->aim_offset_step, &actor->aim_offset, &actor->aim_offset);
			vector3f_add((vector3f *)&actor->aim_point_base, &actor->aim_offset, (vector3f *)&actor->aim_point);
			if (actor->second_barrel)
				actor_get_aim_origin(actor_index, &origin);
			vector3d_from_points3d(&origin, &actor->aim_point, &to_aim);
			distance_squared = to_aim.i * to_aim.i + to_aim.j * to_aim.j + to_aim.k * to_aim.k;
			if (settings->minimum_range * settings->minimum_range > distance_squared)
			{
				/* an aim point nearer than the minimum range is moved out to it */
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
			actor_aim_weapon_barrel(actor_index, weapon_index, actor->second_barrel ? 1 : 0, &origin, &actor->aim_point, actor->uses_high_arc,
				&actor->launch_direction, NULL, NULL, &distance, &aim_blocked);
			actor->uses_ballistic_arc = !aim_blocked;
			if (actor->uses_ballistic_arc)
				actor->projectile_speed = distance;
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
				if (actor->blocked_ticks < g_game_time_globals->ticks_per_second * 60)
					actor->blocked_ticks++;
				actor->timer++;
			}
		}

		bool triggered = false;
		bool secondary = false;
		real primary = 0.0f;

		if (fire_primary)
		{
			real rate = values.firing_rate;

			/* a campaign modifier doubles the firing rate of the enemies of team 1 */
			if (g_current_game_options->state == 1 && g_campaign_modifiers_active[13] && team_is_enemy(1, actor->team))
				rate = values.firing_rate * 2.0f;
			if (actor->special_pending)
			{
				actor->special_pending = false;
			}
			else if (0.0001f > rate)
			{
				triggered = true;
				primary = 1.0f;
			}
			else if (actor->shot_delay == 0)
			{
				short ticks;

				triggered = true;
				primary = 1.0f;
				ticks = (short)game_time_seconds_to_ticks(1.0f / rate);
				actor->shot_delay = MAX(2, ticks);
			}
		}
		else if (fire_secondary)
		{
			if (actor->special_pending)
				actor->special_pending = false;
			else
				secondary = true;
		}
		else if (actor->special_pending)
		{
			triggered = true;
			primary = 1.0f;
		}
		/* bits 16 and 17 are the two triggers of the weapon, 21 and 22 those of the off-hand weapon */
		SET_FLAG(actor->unit_commands, 16, triggered);
		actor->first_scale = primary;
		SET_FLAG(actor->unit_commands, 17, secondary);
		if (secondary_weapon_index != NONE)
		{
			SET_FLAG(actor->unit_commands, 21, triggered);
			actor->second_scale = primary;
			SET_FLAG(actor->unit_commands, 22, secondary);
		}
	}
}
