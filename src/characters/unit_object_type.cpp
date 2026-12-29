// @flags /O2 /arch:SSE /Gr
/* Bipeds and vehicles share the unit object type. Its definition, g_object_type_unit at the end, connects the
   callbacks for creation, updates and removal. Start at unit_on_update for the work of each tick.
   A tag stores the settings for a type of unit or weapon. An actor is the AI that controls a character. A marker
   is a named point on a model, such as a hand or the head. A distributed client is a machine in a network game that
   leaves decisions such as damage and death to the host. The root of an object is its outermost parent. Boarding lets
   a rider attack the vehicle or take another rider's seat. The campaign modifiers are the skulls.
   To find a subject, search for one of these functions:
     controls and boost         unit_update_control_input
     triggers, zoom, selection  unit_update_weapon_control, unit_can_zoom, unit_find_next_weapon_slot
     aim and look               unit_update_aim_and_look, unit_turn_direction_within_limits, unit_get_aim_origin
     wandering                  unit_begin_wandering, unit_get_wander_direction
     seats, driver and gunner   unit_find_best_seat, vehicle_seat_can_take_unit, vehicle_update_driver_and_gunner
     units attached to a unit   attached_unit_iterator_begin, attached_unit_iterator_next
     acceleration of riders     unit_update_ride_acceleration, unit_get_acceleration_frame
     weapons and grenades       unit_give_weapon, unit_get_weapon_pickup_options, unit_drop_weapon, unit_toss_object
     damage and death           unit_on_damaged, unit_play_damage_reaction, unit_remember_attacker, unit_on_death
     melee                      unit_strike_melee, unit_cause_area_damage
     camouflage and flashlight  unit_update_light_toggle, unit_camouflage_switch, unit_camouflage_update
     placement in a level       unit_apply_placement, unit_apply_starting_profile
     what the host decided      unit_follow_network_controller, unit_follow_network_seat, unit_replace_slot_weapon
     values for effects         unit_get_function_value
   Two functions work on objects of any kind. object_move_to_clear_spot searches for room for an object's body.
   object_root_is_outside_world tests whether the outermost parent's main body has its center of mass in solid space.
   Related actions and animations are in unit_actions.cpp and unit_animation_control.cpp. */

#include "collision_flags.h"
#include "collision_result.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "unit_dialogue_state.h"
#include "physlib_component_main_body.h"
#include "unit_control_input.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "weapon_definition.h"
#include "damage_report.h"
#include "player_datum.h"
#include "unit_record.h"
#include "globals.h"
#include "game_engine_interface.h"
#include "game_engine_shared_rules.h"
#include "data_array.h"
#include "real_math_types.h"
#include "bit_vector.h"
#include "bitstream_vectors.h"
#include "units.h"
#include "unit_requests.h"
#include "unit_request_ticks.h"
#include "object_placement_data.h"
#include "x87_round.h"
#include "impacts.h"
#include "object_markers.h"
#include "animation_playback_sampling.h"
#include "unit_accessors.h"
#include "sound_sources.h"
#include "object_iterator.h"
#include "physlib_components.h"
#include "object_queries.h"
#include "slot_handler.h"
#include "vector_magnitudes.h"
#include "unit_weapon_views.h"
#include "vector_products.h"
#include "vector2f_normalize.h"
#include "unit_equipment.h"
#include "axis_rotation.h"
#include "object_tag_definitions.h"
#include "unit_motion.h"
#include <math.h>
#include <stddef.h>
#include <string.h>
#include "layout_checks.h"

#include "unit_object_type.h"
#include "unit_animation_control.h"
#include "unit_seat_entry_animation.h"
#include "object_transforms.h"
#include "object_base_type.h"
#include "object_dispatch.h"
#include "damage.h"
#include "biped_physics_reset.h"
#include "object_deletion.h"
#include "biped_airborne.h"
#include "simulation_entity_create.h"
#include "unit_actions.h"
#include "simulation_objects.h"
#include "weapons.h"
#include "object_creation.h"
#include "items.h"
#include "unit_animation_layers.h"
#include "character_tag_accessors.h"
#include "player_interaction.h"
#include "actor_lifecycle.h"
#include "ai_unit_damage.h"
#include "unit_script_queries.h"
#include "unit_action_status.h"
#include "unit_animation_access.h"
#include "weapon_magazine_busy.h"
#include "object_memory_and_update.h"
#include "player_hints.h"
#include "simulation_event_senders.h"
#include "player_lifecycle.h"
#include "equipment.h"
#include "hud_messages.h"
#include "object_baked_lighting.h"
#include "player_hint_state.h"
#include "unit_request_dispatch.h"
#include "collision_queries.h"
#include "matrix_products.h"
#include "camera_effects.h"
#include "device_position_snap.h"
#include "breakable_surface_destruction.h"
#include "unit_eye_position.h"
#include "vector_angle_and_perpendicular.h"
#include "object_attachment.h"
#include "location_queries.h"
#include "object_velocity_change.h"
#include "bipeds.h"
#include "vehicles.h"
#include "matrix4x3.h"
#include "vector_basis_and_quaternion.h"
#include "random_numbers.h"
#include "random_fraction.h"
#include "hs_game_evaluators.h"
#include "ai_vehicle_events.h"
#include "physlib_component_insertion.h"
#include "animation_state.h"
#include "ai.h"
#include "ai_team_sides.h"
#include "unit_player_and_surface_entities.h"
#include "game_allegiances.h"
#include "game_loop.h"
#include "unit_weapon_queries.h"
#include "material_impact_response.h"
#include "unit_spoken_lines.h"
#include "view_projection_and_weather.h"
#include "unit_active_camouflage.h"
#include "juggernaut.h"
#include "motion_smoothing.h"
#include "unit_weapon_zoom.h"
#include "unit_view_scaling.h"
#include "ai_unit_death.h"
#include "sound_play_requests.h"
#include "quaternion_and_segment_math.h"
#include "biped_lunge_and_ragdoll.h"
#include "clamped_arccosine.h"
#include "direction_quantization.h"
#include "game_engine_defaults.h"
#include "unit_hit.h"
#include "object_lifecycle.h"
#include "physics_model_body_assembly.h"
#include "value_limits.h"
#include "whole_byte.h"
#include "port_differences.h"
#include "unrounded_products.h"
#include "float_rounding.h"
#include "unit_aim_directions.h"

// Bits of s_unit_record::input_buttons, after those of the two ordinary triggers in unit_object_type.h.
// The hands have separate weapon input bits except for the third trigger.
// The switch bits toggle the weapon's own switch (switch_target in weapons.cpp). They do not change weapons. The masks
// at the end are the buttons that a vehicle takes from its driver and from its gunner, and the button for the
// flashlight or camouflage.
enum
{
	_unit_input_main_replicated_primary_bit = 18,
	_unit_input_main_replicated_secondary_bit = 19,
	_unit_input_main_switch_bit = 20,
	_unit_input_offhand_replicated_primary_bit = 23,
	_unit_input_offhand_replicated_secondary_bit = 24,
	_unit_input_offhand_switch_bit = 25,
	_unit_input_third_trigger_bit = 29,
	_unit_input_main_dry_fire_bit = 30,
	_unit_input_offhand_dry_fire_bit = 31,
	k_driver_buttons = 0xffff,
	k_gunner_melee_button = 0x20, // melee_requested in s_player_action_buttons
	k_unit_light_button = 4
};
#define k_weapon_buttons 0xffff0000

// Bits of s_unit_struct_definition::flags in the unit's tag. More of them are in unit_animation_control.h.
enum
{
	_unit_limit_flinch_bit = 7,
	_unit_fixed_hit_facing_bit = 9,
	_unit_gun_for_parent_bit = 25,
	_unit_share_weapons_bit = 27,
	_unit_has_boost_bit = 28
};

// Bits of s_weapon_definition::flags in a weapon's tag, with _weapon_cannot_be_stowed_bit in unit_object_type.h.
enum
{
	_weapon_override_melee_damage_bit = 15,
	_weapon_can_dual_wield_bit = 22,
	_weapon_is_offhand_only_bit = 23,
	_weapon_exclude_players_bit = 29
};

// A bit of biped.flags in a biped's tag. Damage with the shield drain side effect stuns the biped.
enum { _biped_stun_on_shield_drain_bit = 10 };

// Bits of s_unit_seat_definition::flag_bits, after those in unit_object_type.h.
enum
{
	_seat_third_person_camera_bit = 4,
	_seat_transition_camera_bit = 6,
	_seat_requires_driver_bit = 9,
	_seat_requires_enemy_bit = 14,
	_seat_open_and_close_bit = 15,
	_seat_exclude_players_bit = 16,
	_seat_exclude_nonplayers_bit = 17,
	_seat_player_gunner_bit = 18
};

// Indices in s_unit_record::seat_power.
enum
{
	_driver_power = 0,
	_gunner_power = 1
};

// Flags of s_damage_effect_definition: two bits and a mask.
enum
{
	_hit_override_soft_limit_bit = 2,
	_hit_suppress_reaction_bit = 4,
	k_hit_force_reaction = 0x4000
};

// A bit of the first word of s_unit_animation_control. The death reaction is for a hit from behind.
enum { _unit_hit_from_behind_bit = 3 };

// The campaign's player model that has timed camouflage (representation_byte in the player's settings).
enum { _camouflage_representation = 1 };

// Masks of s_object_common_datum::object_flags, after those in object_datum.h.
enum
{
	k_unit_creation_object_flag = 0x1000, // set when the unit is created, for an unknown purpose
	k_object_exempt_from_cleanup = 0x8000
};

// was_carried_by_platform in s_object_common_datum::rigid_body_flags. A unit that a moving platform carried last tick
// tosses without a speed limit.
enum { _unit_uncapped_toss_bit = 1 };

// A mask of s_object_common_datum::vitality_flags. The unit has no health left.
enum { k_unit_body_depleted = 4 };

// A mask of s_object_common_datum::ai_combat_flags. The unit has to drop the weapons in both hands.
enum { k_unit_drop_both_weapons = 8 };

// A mask of s_melee_machine::flags_low. The machine opens when a melee hit strikes it. machine_object_type.cpp sets it.
enum { k_machine_open_on_melee = 0x20 };

enum
{
	_melee_weapon_material_effect = 0xf, /* the event of a weapon's material effects that a melee hit plays */
	_melee_weapon_material_variant = 0, /* which of its own sounds and effects the material that was hit may add */
	k_melee_grid_radius = 2 /* rays on each side of the middle one, so five by five in all */
};

// Times, rates and distances. Angles are in radians.
#define k_placed_dead_end_offset_seconds 0.1f
#define k_extended_camouflage_fade_rate 0.33333334f
#define k_wander_turn_rate_step 0.62831855f // 36 degrees per second
#define k_enemy_kill_gap_seconds 4.0f
#define k_weapon_raise_lower_seconds 0.5f

// Masks of s_unit_record::state_flags. The bits are in unit_record.h.
enum
{
	k_unit_placed_dead = 1 << _unit_placed_dead_bit,
	k_unit_camouflage_toggle = 1 << _unit_camouflage_toggle_bit,
	k_unit_hit_lethal_region = 1 << _unit_hit_lethal_region_bit
};

// Indices in s_unit_player_settings::toggle_sounds.
enum
{
	_sound_camouflage_on,
	_sound_camouflage_off,
	_sound_camouflage_refused,
	_sound_camouflage_ready,
	_sound_flashlight_off,
	_sound_flashlight_on
};

// String handles for unit functions and toss markers.
enum
{
	_unit_function_living = 0x90005a1,
	_unit_function_open = 0x90006aa,
	_unit_function_closed = 0xb0006ab,
	_unit_function_aim_speed = 0xd00059d,
	_unit_function_overlay_weight = 0xe00059f,
	_unit_function_vertical_throttle = 0xf0006bf,
	// _unit_function_camouflage is in unit_object_type.h, since the code that draws a unit asks for it too.
	_unit_function_driver_power = 0x1100059b,
	_unit_function_gunner_power = 0x1100059c,
	_unit_function_driver_or_control = 0x140005a2,
	_unit_function_gunner = 0x140005a3,
	_unit_function_flashlight = 0x160005a0,
	_unit_function_horizontal_aim_speed = 0x1800059e,
	_unit_function_weapon_output = 0x130005a8,
	_marker_toss_default = 0x4000023,
	_marker_toss_fallback = 0xa000798,
	_marker_toss_dual_primary = 0xa0005ad,
	_marker_toss_offhand = 0x9000536
};

#define k_heroic_camouflage_duration_scale 0.75f
#define k_legendary_camouflage_duration_scale 0.5f
#define k_default_camouflage_recovery_rate 0.25f
#define k_minimum_active_camouflage 0.05f
#define k_minimum_toss_speed 0.8f
#define k_maximum_toss_speed 1.2f
#define k_toss_speed_limit 4.0f
#define k_toss_speed_limit_squared 16.0f
#define k_wander_angle_scale 4.2441316f // 1 over 13.5 degrees
#define k_wander_turn_rate_scale 0.53051645f // 1 over 108 degrees per second
#define k_unit_turn_tolerance 0.001f
#define k_unit_aim_change_threshold 0.0001f
#define k_unit_aim_speed_scale 255.0f
#define k_actor_boost_cooldown_seconds 0.0001f
#define k_landing_origin_lift 0.1f
#define k_earliest_drop_fraction 0.25f
#define k_latest_drop_fraction 0.75f
#define k_unit_push_off_speed 0.6f
#define k_entry_distance_unbounded 3.4028235e38f
#define k_non_driver_distance_scale 1.5f
#define k_ride_previous_weight 0.7f
#define k_ride_sample_weight 0.3f
#define k_ride_smoothed_previous_weight 0.95f
#define k_ride_smoothed_sample_weight 0.05f
#define k_death_camouflage_fade_rate 1.0f
#define k_light_grace_seconds 4.0f
#define k_strong_death_impulse 10.0f
#define k_damage_blend_seconds 0.1335f
#define k_unit_toss_cone 0.3926991f // 22.5 degrees
#define k_unit_hit_side_limit 2.159845f // 123.75 degrees
#define k_unit_movement_wander_range 0.43633232f // 25 degrees
#define k_unit_facing_wander_range 1.7453293f // 100 degrees
#define k_camouflage_duration_seconds 8.0f
#define k_camouflage_recovery_seconds 10.0f
#define k_camouflage_fade_in_per_tick 0.05f
#define k_camouflage_fade_out_per_tick 0.1f
#define k_light_fade_in_seconds 0.2f
#define k_light_fade_out_seconds 0.8f
#define k_damage_report_delay_seconds 1.5f
#define k_forced_fire_period_seconds 0.25f
#define k_secondary_melee_delay_seconds 0.5f

// Forgets the aim assistance's target.
inline void unit_aim_target_clear(s_unit_aim_target *aim_target)
{
	aim_target->primary_aim_strength = 0.0f;
	aim_target->secondary_aim_strength = 0.0f;
	aim_target->target_object_index = NONE;
	aim_target->target_marker_index = NONE;
	aim_target->aimed_player_index = NONE;
	aim_target->aim_flags = 0;
}

// The passes in which vehicle_update_driver_and_gunner looks through the riders.
enum
{
	_regular_seat_pass = 0,
	_boarding_seat_pass = 1,
	k_seat_pass_count = _boarding_seat_pass + 1
};

// Limits and special values used below.
enum
{
	k_unit_entry_marker_count = 4,
	k_unit_death_cleanup_seconds = 10,
	k_forced_primary_fire = 1 << _unit_input_main_primary_bit, // of input_buttons
	k_unit_weapon_version_mask = 0xf,
	k_empty_weapon_slot_byte = 0xff,
	k_unit_clearance_attempts = 3,
	k_player_enemy_kill_limit = 5,
	k_nonplayer_enemy_kill_limit = 3,
	k_unit_facing_flags_byte = 2, // the byte of the unit definition's flags with the next flag
	k_unit_blocks_facing_test = 1,
	k_lethal_hit_grenade_type = 1, // the grenade that goes off with _campaign_modifier_grenade_on_lethal_hit
	k_minimum_weapon_drop_ticks = 1,
	k_grenade_prefer_requested_type = 0, // direction of unit_find_next_grenade_type that tries the given type first
	k_first_driver_credit_kind = _damage_flying_vehicle, // the lowest damage kind in unit_on_damaged's switch
	k_multiplayer_side_override_variant = 2, // fixed side request for multiplayer deaths over the threshold
	k_unit_callback_count = (offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, initialize)) / sizeof(void *)
};

// The byte of a machine's record that holds k_machine_open_on_melee. A melee hit tests only this byte of the flags.
// machine_object_type.cpp has the full record, s_machine.
struct s_melee_machine
{
	byte unknown00[0x1cc];
	byte flags_low;
};
CHECK_OFFSET(s_melee_machine, flags_low, 0x1cc);

// The unit definition says for the driver's and the gunner's seat how long its power takes to rise or fall.
// Seat power is a fraction from 0 to 1. Driver power rises with a driver or direct control.
// Gunner power rises with a gunner other than the driver. Otherwise power falls. Both fall when the unit dies.
// Animations and effects can read it through unit_get_function_value.
struct s_powered_seat
{
	real transition_seconds;
	byte unknown04[4];
};
CHECK_SIZE(s_powered_seat, 8);

CHECK_OFFSET(c_physlib_rigid_body_view, m_motion, 0x3c);
CHECK_OFFSET(c_physlib_rigid_body_view, m_fixed, 0x40);

// Unit fields used by the object callbacks.
CHECK_OFFSET(s_unit_record, bounds_center, 0x30);
CHECK_OFFSET(s_unit_record, position, 0x64);
CHECK_OFFSET(s_unit_record, linear_velocity, 0x88);
CHECK_OFFSET(s_unit_record, signed_object_type, 0xaa);
CHECK_OFFSET(s_unit_record, seat_power, 0x25c);
CHECK_OFFSET(s_unit_record, default_overlay_weight, 0x208);
CHECK_OFFSET(s_unit_record, aim_speed_fraction, 0x243);
CHECK_OFFSET(s_unit_record, crouch, 0x2c4);
CHECK_OFFSET(s_unit_record, flashlight_grace_time, 0x268);
CHECK_OFFSET(s_unit_record, zoom_transition, 0x26c);
CHECK_OFFSET(s_unit_record, aim_angular_velocity, 0x174);
CHECK_OFFSET(s_unit_record, credited_player_index, 0xc4);
CHECK_OFFSET(s_unit_record, lingering_body_damage, 0x100);
CHECK_OFFSET(s_unit_record, look_angular_velocity, 0x198);
CHECK_OFFSET(s_unit_record, primary_fire_blend_ticks, 0x1fa);
CHECK_OFFSET(s_unit_record, horizontal_aim_speed_fraction, 0x1f8);
CHECK_OFFSET(s_unit_record, physlib_component_index, 0xb4);
CHECK_OFFSET(s_unit_record, recent_body_damage, 0xf8);
CHECK_OFFSET(s_unit_record, replication_entity_index, 0xd4);
CHECK_OFFSET(s_unit_record, vitality_flags, 0x10a);
CHECK_OFFSET(s_unit_record, actor_index, 0x12c);
CHECK_OFFSET(s_unit_record, controlling_player, 0x13c);
CHECK_OFFSET(s_unit_record, look_goal, 0x180);
CHECK_OFFSET(s_unit_record, aim_target, 0x1c8);
CHECK_OFFSET(s_unit_record, forced_button_ticks, 0x1ec);
CHECK_OFFSET(s_unit_record, parent_seat_index, 0x1fc);
CHECK_OFFSET(s_unit_record, weapon_object_indices, 0x218);
CHECK_OFFSET(s_unit_record, equipment_index, 0x238);
CHECK_OFFSET(s_unit_record, grenade_counts, 0x23e);
CHECK_OFFSET(s_unit_record, replicated_parent_index, 0x2a0);
CHECK_OFFSET(s_unit_record, camouflage_state, 0x2bc);
CHECK_OFFSET(s_unit_record, wander_angle, 0x2d8);
CHECK_OFFSET(s_unit_record, wander_turn_rate, 0x2dc);
CHECK_OFFSET(s_unit_record, local_ride_acceleration, 0x294);
CHECK_OFFSET(s_unit_record, last_enemy_kill_time, 0x2ec);
CHECK_OFFSET(s_unit_record, damage_codes, 0x330);
CHECK_OFFSET(s_unit_record, previous_player_index, 0x140);
CHECK_OFFSET(s_unit_record, first_eye_node_index, 0x1f6);
CHECK_OFFSET(s_unit_record, last_squad_index, 0x25a);
CHECK_OFFSET(s_unit_record, death_time, 0x2e0);
CHECK_OFFSET(s_unit_record, dialogue_offset, 0x342);
CHECK_OFFSET(s_unit_record, stun_ticks, 0x2e8);
CHECK_OFFSET(s_unit_record, actions_offset, 0x346);

// UNIT_GET looks up an object by its index and gives its record as that of a unit. UNIT_DEFINITION_GET gives its tag.
// The animation state, animation control, dialogue and actions of a unit lie behind its record in the same memory. The
// record holds the offset of each, so the code below adds that offset to the address of the unit.
// The typed header lookup lets the compiler reuse the pointer across inventory reads.
// For a weapon or grenade, the unit pointer gives access to the fields all objects share
// in s_object_common_datum. Weapon fields use s_weapon_firing_view.
#define UNIT_GET(index) (((s_unit_header *)g_object_headers->data)[(index) & k_object_pool_index_mask].unit)
#define UNIT_DEFINITION_GET(unit) (g_tag_instances[(unit)->definition_index & k_tag_index_mask].bytes)
// Seat addresses use byte sums to match the original's code. This preserves the load order in callers.
#define UNIT_SEAT_COUNT(definition) (*(long *)((definition) + offsetof(s_unit_definition, unit.seats.count)))
#define UNIT_SEATS(definition) (*(s_unit_seat_definition **)((definition) + offsetof(s_unit_definition, unit.seats.address)))

// Looks up a unit. The masked index stays in a local for reuse across lookups.
static inline s_unit_record *unit_at_masked_index(long unit_index)
{
	long index = unit_index & k_object_pool_index_mask;
	s_unit_header *headers = (s_unit_header *)g_object_headers->data;

	return headers[index].unit;
}

void unit_create_starting_weapons(long unit_index);
bool unit_seat_uses_transition_camera(long unit_index);
bool __stdcall unit_update_control_input(long unit_index);
bool __stdcall unit_update_weapon_control(long unit_index);
bool __stdcall unit_update_aim_and_look(long unit_index);
bool unit_update_seats(long unit_index);
bool unit_update_damage_timers(long unit_index);
void unit_update_team(long unit_index);
void unit_camouflage_update(long unit_index);
void unit_update_light_toggle(long unit_index);
void unit_empty_weapon_slots(long unit_index);
void unit_find_best_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index, short *priority,
	real *distance, bool *driver_seat);
bool unit_get_acceleration_frame(long unit_index, transform4x3f *matrix, s_unit_seat_acceleration *acceleration_settings);
void unit_toss_object(long unit_index, long marker_name, long object_index, real scale);
bool vehicle_seat_accepts_approach(long vehicle_index, long unit_index, short seat_index, point3f const *position,
	vector3f const *forward);
void unit_camouflage_switch(long unit_index, bool start);

// A hit or blast to pass to the damage system. This file describes s_damage_event itself instead of including
// damage_event.h: the plain short material index stays uninitialized on construction to match the original's code.
#define s_unit_damage_event_view s_damage_event
struct s_unit_damage_event_view
{
	long definition_index;
	union
	{
		byte flag_bytes[sizeof(dword)];
		dword flags;
	};
	s_damage_owner owner;
	long owner_object_index;
	long ignored_object_index;
	union
	{
		s_location location;
		struct
		{
			long leaf_index;
			long cluster_and_bsp;
		};
	};
	point3f position;
	point3f origin;
	vector3f direction;
	vector3f node_direction;
	real scale;
	real feedback_scale;
	real damage_multiplier;
	real distance;
	real distance_scale;
	bool in_shield_bypass_radius;
	byte unused_after_shield_bypass[3];
	vector3f cone_direction;
	real remaining_vitality;
	short material_index;
	short shot_identifier;
	void const *material_response;
	t_whole_byte damage_kind; /* Low six bits give the damage kind, top two the modifier. */
	byte unused_after_damage_kind[3];
};
CHECK_OFFSET(s_unit_damage_event_view, location, 0x1c);
CHECK_OFFSET(s_unit_damage_event_view, cluster_and_bsp, 0x20);
#undef s_unit_damage_event_view

void __stdcall unit_on_death(long unit_index, long hit_node_index, point3f const *hit_direction, bool placed_dead, bool drop_immediately);
bool __stdcall unit_play_damage_reaction(long unit_index, long reaction_type, short variant, point2f const *direction);

bool physlib_component_rigid_body_keyframed(long rigid_body_index, s_physlib_component *component);
void unit_update_ride_acceleration(long unit_index);

long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b,
	point3f const *tint_color, vector3f const *direction);

/* Gives a new unit its starting weapons, requests the selected primary weapon and finds
   its driver and gunner. */
// @retail 0xc4820
void __stdcall unit_on_creation_finished(long unit_index)
{
	s_unit_request request;

	unit_create_starting_weapons(unit_index);
	memset(&request, 0, sizeof(request));
	request.type = _unit_request_weapon_switch;
	unit_request_dispatch(unit_index, &request);
	vehicle_update_driver_and_gunner(unit_index);
}

/* Returns true if aim that snaps to its goal should be checked against the animation's limits.
   Players without a parent or in seats with a transition camera skip the check.
   Both snapped and gradual turns obey limits only when the animation enables them. */
// @retail 0xc4970
bool unit_aim_limits_apply(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool result = true;

	if (unit->controlling_player != NONE && (unit->parent_index == NONE || unit_seat_uses_transition_camera(unit_index)))
	{
		result = false;
	}
	return result;
}

// Plays a flashlight or camouflage sound if the globals tag has one. This includes camouflage refusal and recovery.
// It comes from the head marker or, without one, from the first node.
// @retail 0xc5890
void unit_play_toggle_sound(long unit_index, short sound_index)
{
	long tag_index = g_globals_tag->player_settings->toggle_sounds[sound_index].tag_index;

	if (tag_index != NONE)
	{
		s_sound_label_play play;

		play.label = NONE;
		play.tag_index = tag_index;
		play.scale = 1.0f;
		play.variant = 0;
		sound_play_at_marker_position(unit_index, &play, _marker_head);
	}
}

/* Updates the unit for one tick and returns true to request that it stay awake.
   Only controls, weapons, aim and look, seat power and damage timers contribute to that decision. */
// @retail 0xc6b30
bool __stdcall unit_on_update(long unit_index)
{
	bool keep_awake = unit_update_control_input(unit_index);

	keep_awake |= unit_update_weapon_control(unit_index);
	keep_awake |= unit_update_aim_and_look(unit_index);
	keep_awake |= unit_update_seats(unit_index);
	keep_awake |= unit_update_damage_timers(unit_index);
	unit_dialogue_spoken_line_advance(unit_index);
	unit_update_team(unit_index);
	unit_camouflage_update(unit_index);
	unit_update_light_toggle(unit_index);
	return keep_awake;
}

// Sets the buttons to hold for the given number of control ticks.
// Main-hand primary fire pulses at each quarter second remaining. Shorter requests get no pulse.
// The gunner can still add primary fire between pulses.
// @retail 0xc6f80
void __stdcall unit_force_buttons_for_ticks(long unit_index, long ticks, long buttons)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	unit->forced_button_ticks = ticks;
	unit->forced_buttons = buttons;
}

/* Returns true for a seat entry, exit, boarding or ejection animation.
   Poses that use the same entry or exit animations also count. */
// @retail 0xc70b0
bool unit_animation_is_changing_seat(long unit_index)
{
	bool result = unit_animation_is_seat_entry(unit_index);

	if (!result)
	{
		long name = UNIT_ANIMATION_STATE(UNIT_GET(unit_index))->current_set;

		if (name == _animation_eject || name == _animation_exit || name == _animation_board)
		{
			result = true;
		}
	}
	return result;
}

/* Returns the last gunner in the chain, or NONE if the unit has no gunner.
   Reads each nonempty link twice to match the original's code. */
// @retail 0xc7100
long unit_get_last_gunner(long unit_index)
{
	long result = NONE;
	s_unit_record *unit = UNIT_GET(unit_index);
	long *next = &unit->gunner_index;
	long gunner_index = *next;

	while (gunner_index != NONE)
	{
		result = *next;
		unit = UNIT_GET(result);
		gunner_index = unit->gunner_index;
		next = &unit->gunner_index;
	}
	return result;
}

// Gets the zoom level the unit uses now, counted from 0, or NONE when it does not zoom.
// @retail 0xc8860
short unit_current_magnification_step(long unit_index)
{
	return UNIT_GET(unit_index)->current_zoom_level;
}

// Tests whether the unit is a sprinting biped.
// @retail 0xc8a10
bool unit_is_sprinting(long unit_index)
{
	bool result = false;
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->object_type == _object_kind_biped)
	{
		result = (((s_biped_record *)unit)->biped_flags_low >> _biped_sprinting_bit) & 1;
	}
	return result;
}

/* Lists up to maximum_count seats on living units and returns the number written.
   Includes living variant children of dead parents. */
// @retail 0xc8b80
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count)
{
	short count = 0;

	unit_collect_seats(object_index, seats, &count, maximum_count);
	return count;
}

/* Clears the death flag and restores normal biped physics. Except on distributed clients, the unit also
   clears its damage flags and restores regions marked for repair. Vitality stays unchanged. */
// @retail 0xcaf00
void unit_revive(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	unit->vitality_flags &= ~k_unit_body_depleted;
	object_refresh_cluster_record(unit_index);
	object_garbage_update(unit_index, false, NONE);
	object_restore_damage_state(unit_index);
	// The bit setter clears holds_death_pose through the first word of s_unit_animation_control.
	// The setter takes a word pointer, and the bit field has no address of its own.
	word_flags_set((word *)((byte *)unit + unit->animation_control_offset), _unit_death_pose_bit, false);
	if ((1 << unit->object_type) & k_object_biped_flag)
	{
		biped_on_reanimation(unit_index);
	}
}

// Writes the world position of the unit's or parent's head marker.
// Falls back to the unit's first model node.
// @retail 0xcaf60
void unit_locate_head(long unit_index, point3f *position)
{
	s_object_marker marker;

	object_find_markers(unit_index, _marker_head, &marker, 1, false);
	*position = marker.matrix.position;
}

// Writes the world position of the body marker used to aim at the unit.
// A parent can supply it. Falls back to the unit's first model node.
// @retail 0xcaf90
void unit_get_body_marker_position(long unit_index, point3f *position)
{
	s_object_marker marker;

	object_find_markers(unit_index, _marker_unit_body, &marker, 1, false);
	*position = marker.matrix.position;
}

// Gives the direction in which the unit aims now.
// @retail 0xcb7e0
void unit_get_aim_direction(long unit_index, vector3f *aim)
{
	*aim = UNIT_GET(unit_index)->aim_direction;
}

/* Returns the object index of the first weapon the unit carries in neither hand, or NONE. */
// @retail 0xcbe60
long unit_find_unused_weapon(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	long result = NONE;

	for (long i = 0; i < k_unit_weapon_slot_count; i++)
	{
		if (i != unit->primary_weapon_slot && i != unit->secondary_weapon_slot && unit->weapon_object_indices[i] != NONE)
		{
			result = unit->weapon_object_indices[i];
			break;
		}
	}
	return result;
}

/* Returns true if an actor controls the driver. Without a driver, tests the unit itself. */
// @retail 0xcc380
bool unit_is_controlled_by_actor(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->driver_index != NONE)
	{
		unit = UNIT_GET(unit->driver_index);
	}
	return unit->actor_index != NONE;
}

// Returns the base animation set's string handle, or NONE if either graph or the base clip is missing.
inline long unit_animation_name(long unit_index)
{
	long result = NONE;
	s_unit_record *unit = UNIT_GET(unit_index);
	s_animation_state *animation = UNIT_ANIMATION_STATE(unit);

	if (animation->graph_tag_index != NONE && animation->channels[_animation_channel_base].graph_tag_index != NONE && animation->channels[_animation_channel_base].animation_id.index != NONE)
	{
		result = animation->current_set;
	}
	return result;
}

// Tells whether the base animation is a hard flinch.
// @retail 0xcc3c0
bool unit_is_playing_hard_flinch(long unit_index)
{
	bool result = false;

	if (unit_animation_name(unit_index) == _animation_hard_flinch)
	{
		result = true;
	}
	return result;
}

// Tells whether the base animation is a death, in the air or on the ground.
// @retail 0xcc410
bool unit_is_playing_death_animation(long unit_index)
{
	long name = unit_animation_name(unit_index);

	return name == _animation_death_airborne || name == _animation_death_grounded;
}

/* Returns true if the seat lets its rider steer the unit. Returns false if the seat does not exist. */
// @retail 0xcc750
bool unit_seat_steers(long unit_index, short seat_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < UNIT_SEAT_COUNT(definition))
	{
		result = UNIT_SEATS(definition)[seat_index].flags.can_steer;
	}
	return result;
}

/* Returns true if the seat lets its rider control the unit's weapon. Returns false if the seat does not exist. */
// @retail 0xcc7b0
bool unit_seat_controls_weapon(long unit_index, short seat_index)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	bool result = false;

	if (seat_index >= 0 && seat_index < UNIT_SEAT_COUNT(definition))
	{
		result = UNIT_SEATS(definition)[seat_index].flags.controls_weapon;
	}
	return result;
}

// Gets the object index of the equipment that the unit carries, or NONE.
// @retail 0xccb80
long unit_carried_item_index(long unit_index)
{
	return UNIT_GET(unit_index)->equipment_index;
}

/* Adds grenades of a type to the unit, selects that type and returns the new count. */
// @retail 0xcccd0
short unit_give_grenades(long unit_index, short grenade_type, short delta)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	unit->grenade_counts[grenade_type] += delta;
	// Reload the unit after the inventory write before selecting the grenade.
	s_unit_record *updated = UNIT_GET(unit_index);
	updated->next_grenade_index = (char)grenade_type;
	updated->current_grenade_index = (char)grenade_type;
	return unit->grenade_counts[grenade_type];
}

// Returns the unit's first empty weapon slot, or NONE if all slots are in use.
// @retail 0xcd620
short unit_find_empty_weapon_slot(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	short result = NONE;

	for (long i = 0; i < k_unit_weapon_slot_count; i++)
	{
		if (unit->weapon_object_indices[i] == NONE)
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

/* Returns the number of grenades of the given type that the unit carries. Returns zero for NONE. */
// @retail 0xcdff0
short unit_grenades_left_of_type(long unit_index, short grenade_type)
{
	if (grenade_type != NONE)
	{
		return UNIT_GET(unit_index)->grenade_counts[grenade_type];
	}
	return 0;
}

// Returns the selected grenade type, or NONE before a selection.
// When the animation allows, selection searches forward from the requested type.
// If no grenades remain, the selection stays unchanged.
// @retail 0xce020
short unit_get_selected_grenade_type(long unit_index)
{
	return UNIT_GET(unit_index)->current_grenade_index;
}

/* Drops the weapons in neither hand or marks them for deletion. */
// @retail 0xcece0
void unit_drop_holstered_weapons(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	for (long i = 0; i < k_unit_weapon_slot_count; i++)
	{
		if (i != unit->primary_weapon_slot && i != unit->secondary_weapon_slot)
		{
			unit_remove_weapon_from_slot(unit_index, i, _drop_default, false);
		}
	}
}

// Forgets the player that the host assigned to the unit when that player leaves.
// @retail 0xceea0
void __stdcall unit_on_player_removed(long unit_index, long player_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->replicated_player_index == player_index)
	{
		unit->replicated_player_index = NONE;
	}
}

// Tests whether the unit is an airborne biped.
// @retail 0xd03b0
bool unit_is_airborne(long unit_index)
{
	bool result = false;

	if (UNIT_GET(unit_index)->object_type == _object_kind_biped)
	{
		result = biped_is_airborne(unit_index);
	}
	return result;
}

// Starts a walk over the units attached to an object, at its first direct child.
// @retail 0xd0590
void attached_unit_iterator_begin(long object_index, s_unit_child_iterator *iterator)
{
	s_object_common_datum *object = UNIT_GET(object_index);

	iterator->object_index = object_index;
	iterator->unit_index = NONE;
	iterator->seat_index = NONE;
	iterator->next_index = object->first_child_index;
}

/* Returns the next unit attached directly to the object, or NULL at the end.
   Records the unit's index and seat in the iterator. */
// @retail 0xd05c0
s_damage_object *attached_unit_iterator_next(s_unit_child_iterator *iterator)
{
	s_damage_object *result = NULL;

	while (iterator->next_index != NONE)
	{
		long unit_index = iterator->next_index;
		s_unit_record *unit = UNIT_GET(unit_index);

		iterator->next_index = unit->next_sibling_index;
		if ((1 << unit->object_type) & k_object_unit_mask)
		{
			iterator->unit_index = unit_index;
			iterator->seat_index = unit->parent_seat_index;
			result = (s_damage_object *)unit;
			break;
		}
	}
	return result;
}

// On removal, clears both hands' current and requested selections, then empties the inventory
// and marks the weapons and equipment for deletion.
// @retail 0xc4880
void __stdcall unit_on_removal(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	unit->desired_primary_slot = NONE;
	unit->desired_secondary_slot = NONE;
	unit->primary_weapon_slot = NONE;
	unit->secondary_weapon_slot = NONE;
	unit_empty_weapon_slots(unit_index);
	carried_equipment_delete(unit_index);
}

// Advances the four-bit inventory version, so that choices made for the previous inventory are rejected.
// Distributed clients receive the new version from the host.
// @retail 0xcea00
void unit_weapon_set_advance(long unit_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_unit_record *unit = unit_at_masked_index(unit_index);
		word counter = ((byte)unit->weapon_set_version + 1) & k_unit_weapon_version_mask;

		// The four-bit counter cannot reach NONE. The original tests for it all the same.
		if (counter == (word)NONE)
		{
			counter = 0;
		}
		unit->weapon_set_version = counter;
		unit->weapon_selection_version = counter;
		unit = unit_at_masked_index(unit_index);
		if (unit->replication_entity_index != NONE)
		{
			simulation_entity_mark_changed(unit->replication_entity_index, k_unit_update_weapon_set);
		}
	}
}

// Finds the best seat to offer the unit and returns its rank, or _seat_rank_none if none qualifies.
// A seat occupied by a friendly actor can qualify even when the unit cannot enter it yet.
// Supplies the seat index and the object that owns the seat, which can be a child of the vehicle.
// Both indices are NONE if no seat qualifies.
// @retail 0xc8ef0
short __stdcall unit_get_enterable_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index)
{
	short rank = _seat_rank_none;
	long found_object_index = NONE;
	short found_seat_index = NONE;
	real distance = k_entry_distance_unbounded;
	bool driver_seat = false;

	unit_find_best_seat(unit_index, vehicle_index, &found_object_index, &found_seat_index, &rank, &distance, &driver_seat);
	*object_index = found_object_index;
	*seat_index = found_seat_index;
	return rank;
}

// Returns the duration of player camouflage in ticks. The two highest campaign difficulties shorten it.
// @retail 0xc5340
short unit_camouflage_get_duration_ticks()
{
	real scale = 1.0f;
	long difficulty;

	if (g_current_game->game_mode == _game_mode_campaign_level)
	{
		difficulty = g_current_game->difficulty;
	}
	else
	{
		difficulty = _game_difficulty_normal;
	}
	switch ((short)difficulty)
	{
	case _game_difficulty_heroic:
		scale = k_heroic_camouflage_duration_scale;
		break;
	case _game_difficulty_legendary:
		scale = k_legendary_camouflage_duration_scale;
		break;
	}
	return (short)real_to_long(g_game_time_globals->ticks_per_second * (scale * k_camouflage_duration_seconds));
}

// Returns the first occupied slot whose weapon cannot be put away, or NONE.
// @retail 0xcfe40
short unit_find_unstowable_weapon_slot(long unit_index)
{
	short result = NONE;
	s_unit_record *unit = UNIT_GET(unit_index);

	for (long i = 0; i < k_unit_weapon_slot_count; i++)
	{
		long weapon_index = unit->weapon_object_indices[i];

		if (weapon_index != NONE && TEST_FIELD_BIT((((s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index)))->flags >> _weapon_cannot_be_stowed_bit) & 1))
		{
			result = (short)i;
			break;
		}
	}
	return result;
}

/* Returns the next grenade type the unit has, or NONE if it has no grenades.
   The search starts at type 0 for NONE and runs backward for negative directions, forward otherwise.
   Keep the starting type as a fallback unless direction is zero, which gives it first choice. */
// @retail 0xcbec0
short unit_find_next_grenade_type(long unit_index, short grenade_type, short direction)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	short result = NONE;

	if (grenade_type == NONE)
	{
		grenade_type = 0;
	}
	short type = grenade_type;
	do
	{
		if (unit->grenade_counts[type] > 0)
		{
			result = type;
			if (type != grenade_type || direction == k_grenade_prefer_requested_type)
			{
				break;
			}
		}
		if (direction < 0)
		{
			type = type == 0 ? k_unit_grenade_type_count - 1 : type - 1;
		}
		else
		{
			type = type == k_unit_grenade_type_count - 1 ? 0 : type + 1;
		}
	} while (type != grenade_type);
	return result;
}

// Returns true if the unit's seat asks for the following camera while the player gets in and out. This camera shows
// the unit from outside. NONE or no parent gives false. A unit whose parent is a unit needs a valid seat index.
// @retail 0xc48f0
bool unit_seat_uses_transition_camera(long unit_index)
{
	bool result = false;

	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_GET(unit_index);

		if (unit->parent_index != NONE)
		{
			s_unit_record *parent = UNIT_GET(unit->parent_index);

			if ((1 << parent->object_type) & k_object_unit_mask)
			{
				result = (UNIT_SEATS(UNIT_DEFINITION_GET(parent))[unit->parent_seat_index].flag_bits >> _seat_transition_camera_bit) & 1;
			}
		}
	}
	return result;
}

/* Restarts the measurement of ride acceleration at rest, using the parent's position when seated.
   A missing named seat marker leaves the previous position unchanged. */
// @retail 0xd1000
void unit_reset_ride_acceleration(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_seat_acceleration acceleration_settings;
	transform4x3f matrix;

	if (unit_get_acceleration_frame(unit_index, &matrix, &acceleration_settings))
	{
		real_point3d_set(&unit->previous_ride_position, matrix.position.x, matrix.position.y, matrix.position.z);
	}
	unit->previous_ride_velocity.i = 0.0f;
	unit->previous_ride_velocity.j = 0.0f;
	unit->previous_ride_velocity.k = 0.0f;
}

// Returns how far the vehicle is open, from 0 (closed) to 1 (open).
// A missing clip counts as zero progress. Outside the opening and closing sets, even NONE counts as open.
// @retail 0xd1410
real vehicle_get_open_fraction(long vehicle_index)
{
	real result = 1.0f;

	if (vehicle_index != NONE)
	{
		s_animation_state *animation = UNIT_ANIMATION_STATE(UNIT_GET(vehicle_index));

		if (animation->current_set == _animation_open)
		{
			result = 0.0f;
			if (animation->channels[_animation_channel_base].graph_tag_index != NONE && animation->channels[_animation_channel_base].animation_id.index != NONE)
			{
				result = animation->channels[_animation_channel_base].get_frame_ratio();
			}
		}
		else if (animation->current_set == _animation_close)
		{
			real ratio = 0.0f;

			if (animation->channels[_animation_channel_base].graph_tag_index != NONE && animation->channels[_animation_channel_base].animation_id.index != NONE)
			{
				ratio = animation->channels[_animation_channel_base].get_frame_ratio();
			}
			result = 1.0f - ratio;
		}
	}
	return result;
}

/* Returns a pointer to the definition of the seat the unit occupies, or null if it has no seat on a parent unit. */
// @retail 0xc8fc0
s_unit_seat_definition *unit_get_seat_definition(long unit_index)
{
	s_unit_seat_definition *result = 0;
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->parent_index != NONE)
	{
		short seat_index = unit->parent_seat_index;

		if (seat_index != NONE)
		{
			s_unit_record *parent = UNIT_GET(unit->parent_index);

			if ((1 << parent->object_type) & k_object_unit_mask)
			{
				result = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];
			}
		}
	}
	return result;
}

// Prepares the unit's hands for entering or leaving a seat.
// Interrupts weapon changes, first-magazine reloads and the player's melee attack.
// Requests an offhand drop and stops both action overlays. The primary weapon can stay in hand.
// @retail 0xce040
void unit_free_hands_for_seat(long unit_index)
{
	s_unit_request request;

	unit_action_interrupt(unit_index, _unit_request_weapon_switch);
	unit_action_interrupt(unit_index, _unit_request_offhand_weapon_switch);
	unit_action_interrupt(unit_index, _unit_request_reload_0);
	unit_action_interrupt(unit_index, _unit_request_offhand_reload_0);
	unit_action_interrupt(unit_index, _unit_request_melee_attack);
	memset(&request, 0, sizeof(request));
	request.type = _unit_request_offhand_drop_weapon;
	unit_request_dispatch(unit_index, &request);
	unit_animation_stop_overlays(unit_index);
}

// Fills a control state with neutral values: no buttons, no weapon choice and default directions.
// @retail 0xc6ef0
void unit_control_state_set_defaults(s_unit_control_input *state)
{
	memset(state, 0, sizeof(*state));
	state->aiming_mode = _unit_aim_default;
	state->stance_name = _animation_mode_default;
	state->weapon_set_identifier = NONE;
	state->main_hand_slot = NONE;
	state->offhand_slot = NONE;
	state->grenade_index = NONE;
	state->magnification_step = NONE;
	state->desired_heading = *g_real_math_forward3d;
	state->target_direction = *g_real_math_forward3d;
	state->head_direction = *g_real_math_forward3d;
	unit_aim_target_clear(&state->aim_target);
}

// Returns the fraction of the unit's camouflage used up. It rises while camouflage is on and falls during recovery.
// @retail 0xc53c0
real unit_camouflage_get_spent_fraction(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	switch (unit->camouflage_state)
	{
	case _camouflage_on:
		return 1.0f - (real)unit->camouflage_ticks / (real)unit_camouflage_get_duration_ticks();
	case _camouflage_recovering:
		return (real)unit->camouflage_ticks / (real)real_to_long(g_game_time_globals->ticks_per_second * k_camouflage_recovery_seconds);
	}
	return 0.0f;
}

/* On a distributed client, tries to assign the host's player or, without one, its actor slot.
   Removes a mismatched assignment even if replacement fails. */
// @retail 0xd0d20
void unit_follow_network_controller(long unit_index)
{
	if (g_current_game->simulation_mode == _simulation_distributed_client)
	{
		s_unit_record *unit = UNIT_GET(unit_index);

		if (unit->controlling_player != unit->replicated_player_index)
		{
			if (unit->controlling_player != NONE)
			{
				simulation_unit_remove_player(unit_index);
			}
			long player_index = unit->replicated_player_index;
			if (player_index != NONE && record_pool_lookup(g_player_records, player_index))
			{
				simulation_unit_set_player(unit_index, player_index);
			}
		}
		if (unit->actor_slot_index != unit->replicated_actor_slot_index)
		{
			if (unit->actor_slot_index != NONE)
			{
				simulation_unit_release_actor_slot(unit_index);
			}
			if (unit->replicated_actor_slot_index != NONE)
			{
				simulation_unit_assign_actor_slot(unit_index, unit->replicated_actor_slot_index);
			}
		}
	}
}

/* Requests an offhand drop if the two weapons cannot be held together. This can request deletion.
   Each weapon lookup reads the unit again. Both hands use the same object pool. */
// @retail 0xd1540
void __stdcall unit_drop_unpaired_second_weapon(long unit_index)
{
	if (UNIT_GET(unit_index)->primary_weapon_slot != NONE && UNIT_GET(unit_index)->secondary_weapon_slot != NONE)
	{
		s_record_pool *main_hand_pool = g_object_headers;
		s_record_pool *offhand_pool = g_object_headers;

		short main_hand_slot =
			((s_unit_header *)main_hand_pool->data)[unit_index & k_object_pool_index_mask].unit->primary_weapon_slot;
		long weapon_index = NONE;

		if (main_hand_slot != NONE)
		{
			weapon_index = ((s_unit_header *)main_hand_pool->data)[unit_index & k_object_pool_index_mask]
				.unit->weapon_object_indices[main_hand_slot];
		}
		short offhand_slot =
			((s_unit_header *)offhand_pool->data)[unit_index & k_object_pool_index_mask].unit->secondary_weapon_slot;
		long offhand_weapon_index = NONE;

		if (offhand_slot != NONE)
		{
			offhand_weapon_index = ((s_unit_header *)offhand_pool->data)[unit_index & k_object_pool_index_mask]
				.unit->weapon_object_indices[offhand_slot];
		}

		if (!weapon_can_dual_wield(weapon_index) || !weapon_can_dual_wield(offhand_weapon_index))
		{
			unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);
		}
	}
}

/* Creates a starting weapon and returns its index, or NONE for a missing tag or failed creation.
   Sets the first magazine's rounds if present. The cleanup bit lets campaign cleanup remove
   a player's dropped weapon even with ammunition left. */
// @retail 0xccd60
long unit_create_profile_weapon(s_unit_starting_weapon const *weapon, long unit_index, bool campaign_cleanup)
{
	long object_index = NONE;

	if (weapon->tag_index != NONE)
	{
		byte placement[sizeof(s_object_placement_data)];

		object_placement_set_defaults(placement, weapon->tag_index, unit_index, NULL);
		object_index = object_new_from_placement(placement);
		if (object_index != NONE)
		{
			s_object_common_datum *object = UNIT_GET(object_index);

			if (((s_weapon_definition const *)UNIT_DEFINITION_GET(object))->magazine_count > 0)
			{
				weapon_magazine_set_rounds(object_index, weapon->rounds_loaded, 0, weapon->rounds_total);
			}
			if (campaign_cleanup)
			{
				// Cleanup is in the high byte.
				// Both flag bytes are written as one word to match the original's code.
				*(word *)((byte *)object + offsetof(s_weapon_firing_view, item_flags)) |= k_item_campaign_cleanup_flag;
			}
		}
	}
	return object_index;
}

// Tests whether the first trigger of a weapon in either hand is charging or charged.
// @retail 0xcc0c0
bool unit_has_charging_or_charged_weapon(long unit_index)
{
	s_record_pool *objects = g_object_headers;
	bool result = false;

	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		s_unit_record *holder = UNIT_GET(unit_index);
		short slot_index = holder->current_slots[hand];
		long weapon_index = slot_index != NONE ? holder->weapon_object_indices[slot_index] : NONE;

		if (weapon_index != NONE)
		{
			s_weapon_firing_view *weapon;

			result = result ||
				(weapon = (s_weapon_firing_view *)((s_object_header_datum *)objects->data)
					[weapon_index & k_object_pool_index_mask].object)->primary_trigger_code == _trigger_charging ||
				weapon->primary_trigger_code == _trigger_charged;
		}
	}
	return result;
}

// Removes an item from inventory, clears its owner and tosses it or requests deletion.
// The caller clears the slot. Items without models and drops marked for deletion are never tossed.
// A dual-wield drop uses the toss marker for the hand that held the weapon.
// @retail 0xce470
void unit_discard_object(long unit_index, long object_index, long mode)
{
	s_object_definition *definition = (s_object_definition *)UNIT_DEFINITION_GET(UNIT_GET(object_index));

	if (TEST_FIELD_BIT((UNIT_GET(unit_index)->state_flags >> _unit_delete_drops_bit) & 1))
	{
		mode = _drop_delete;
	}
	if (definition->model_tag_index == NONE)
	{
		mode = _drop_delete;
	}
	item_take_out_of_inventory(object_index);
	item_set_owner_unit(object_index, NONE);
	if (mode == _drop_delete)
	{
		object_request_deletion(object_index);
	}
	else
	{
		long marker_name = _string_id_none;

		switch (mode)
		{
		case _drop_dual_primary:
			marker_name = _marker_toss_dual_primary;
			break;
		case _drop_offhand:
			marker_name = _marker_toss_offhand;
			break;
		}
		unit_toss_object(unit_index, marker_name, object_index, 1.0f);
	}
}

/* Returns the next zoom level or NONE after the last. The primary weapon's zoom takes precedence
   and stays unchanged while any of its magazines is busy. Without weapon zoom, the unit uses
   global levels unless the primary weapon blocks them. */
// @retail 0xc8960
short unit_cycle_magnification(long unit_index, short level)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool blocks_unit_zoom = false;
	long weapon_index = unit_inventory_weapon_index(unit_index, unit->primary_weapon_slot);
	short result = NONE;

	if (weapon_index != NONE)
	{
		s_weapon_definition *definition = (s_weapon_definition *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index));

		blocks_unit_zoom = definition->flag_bytes[k_weapon_blocks_unit_zoom_byte] &
			k_weapon_blocks_unit_zoom_byte_mask;
		if (weapon_has_zoom(weapon_index))
		{
			result = weapon_get_next_zoom_level(weapon_index, level);
			goto done;
		}
	}
	if (!blocks_unit_zoom)
	{
		long count = g_globals_tag->zoom_settings->zoom_level_count;

		if (count > 0 && level + 1 < count)
		{
			result = level + 1;
		}
	}
done:
	return result;
}

// Requests that the vehicle open if the seat calls for opening and closing.
// @retail 0xd12b0
void vehicle_seat_request_opening(long vehicle_index, long seat_index, bool finish_immediately, bool should_hold_animation)
{
	if (vehicle_index != NONE && seat_index != NONE &&
		TEST_FIELD_BIT((UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index].flag_bits >> _seat_open_and_close_bit) & 1))
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_open;
		request.playback_options.finish_immediately = finish_immediately;
		request.playback_options.should_hold_animation = should_hold_animation;
		unit_request_dispatch(vehicle_index, &request);
	}
}

// Requests that the vehicle close if the seat calls for opening and closing.
// @retail 0xd1360
void __stdcall vehicle_seat_request_closing(long vehicle_index, long seat_index, bool finish_immediately, bool should_hold_animation)
{
	if (vehicle_index != NONE && seat_index != NONE &&
		TEST_FIELD_BIT((UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index].flag_bits >> _seat_open_and_close_bit) & 1))
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_close;
		request.playback_options.finish_immediately = finish_immediately;
		request.playback_options.should_hold_animation = should_hold_animation;
		unit_request_dispatch(vehicle_index, &request);
	}
}

// Returns the dot product of the horizontal parts of two vectors.
static inline real unit_dot_product2d(vector3f const *left, vector3f const *right)
{
	return left->i * right->i + left->j * right->j;
}

// Tests whether a biped faces the given direction. The unit definition can rule this out.
// Otherwise the biped must look into the requested half plane unless its animation mode bypasses the test.
// @retail 0xcc010
bool __stdcall unit_is_facing_along_direction(long object_index, vector3f const *direction)
{
	s_unit_record *unit = (s_unit_record *)object_try_get(object_index, k_object_unit_mask);
	bool result = false;

	if (unit && unit->object_type == _object_kind_biped)
	{
		long set_name;
		long mode_name = NONE;

		unit_animation_get_current_names(object_index, &mode_name, &set_name);
		// The facing test reads only the byte containing its flag.
		if (!(*(UNIT_DEFINITION_GET(unit) + offsetof(s_unit_definition, unit.flags) + k_unit_facing_flags_byte) & k_unit_blocks_facing_test))
		{
			if (mode_name == _unit_mode_ignores_facing)
			{
				result = true;
			}
			else
			{
				result = unit_dot_product2d(&unit->look_vector, direction) > 0.0f;
			}
		}
	}
	return result;
}

// The invulnerability bit of a unit's vitality_flags. The console compiler reaches it through a view of the whole word.
// The record itself names body_depleted, another bit of that word.
struct s_unit_vitality_bits
{
	word : 7;
	word is_invulnerable : 1;
};

// Kills a unit whose death timer has run out by applying the delayed death damage, if defined. Clients leave this
// to the host in distributed games. First clears wandering, aggression and invulnerability.
// If the unit survives, requests death and wakes it and its parents.
// @retail 0xcffc0
void unit_die_when_timer_expires(long unit_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		s_unit_record *unit = UNIT_GET(unit_index);
		s_falling_damage_settings *globals = (s_falling_damage_settings *)g_globals_tag->falling_damage;

		bit_vector_set(&unit->state_flags, _unit_wander_bit, false);
		bit_vector_set(&unit->state_flags, _unit_aggressive_bit, false);
		((s_unit_vitality_bits *)&unit->vitality_flags)->is_invulnerable = false;
		if (globals && globals->delayed_death_damage_index != NONE)
		{
			s_damage_event damage;

			damage.material_index = NONE;
			damage_event_initialize(&damage, globals->delayed_death_damage_index);
			damage_apply_to_object(&damage, unit_index, NONE, NONE, NONE, NULL);
		}
		if (!TEST_FIELD_BIT(unit->body_depleted))
		{
			unit->vitality_flags |= k_vitality_request_death;
			object_wake_with_parents(unit_index);
		}
	}
}

/* Returns true if the rider is well placed to enter the seat: one of its entry markers, at most four, passes the
   distance, aim, approach angle and relative speed tests. A zero name allows the vehicle's first node as a
   fallback. Seat access and occupancy are separate tests. */
// @retail 0xc6fb0
bool __stdcall vehicle_seat_is_in_reach(long vehicle_index, long rider_index, short seat_index)
{
	long marker_name = UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index].entry_marker_name;
	bool found = false;
	s_object_marker markers[k_unit_entry_marker_count];
	long count = object_find_markers(vehicle_index, marker_name, markers, k_unit_entry_marker_count, false);

	for (long i = 0; !found && i < count; i++)
	{
		if (vehicle_seat_accepts_approach(vehicle_index, rider_index, seat_index, &markers[i].matrix.position, &markers[i].matrix.forward))
			found = true;
	}
	return found;
}

// Tells whether somebody is in a boarding seat that leads to this seat.
// @retail 0xc9200
bool __stdcall vehicle_seat_is_being_boarded(long vehicle_index, short target_seat)
{
	byte *definition = UNIT_DEFINITION_GET(UNIT_GET(vehicle_index));
	bool result = false;
	s_object_child_iterator iterator;

	unit_rider_iterator_begin(&iterator, vehicle_index);
	while (unit_rider_iterator_next(&iterator) && !result)
	{
		if (iterator.parent_index == vehicle_index && iterator.parent_seat_index != NONE)
		{
			s_unit_seat_definition *seat = &UNIT_SEATS(definition)[iterator.parent_seat_index];

			if (TEST_FIELD_BIT((seat->flag_bits >> _seat_boarding_bit) & 1) &&
				seat->boarding_target_seat == target_seat)
			{
				result = true;
			}
		}
	}
	return result;
}

// Rates the flinch from shield and body damage. Character thresholds take precedence.
// The unit's own thresholds allow a hard flinch only for body damage.
// @retail 0xc96b0
void unit_get_flinch_severity(long unit_index, long *result, real shield_damage, real body_damage)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	*result = _unit_reaction_none;
	if (unit->actor_index != NONE)
	{
		s_character_vitality_settings *limits = (s_character_vitality_settings *)character_vitality_settings_get(((s_actor_view *)g_actors->data)[unit->actor_index & k_record_pool_index_mask].character_index);

		if (limits)
		{
			if (shield_damage > limits->hard_shield_flinch_threshold || body_damage > limits->hard_body_flinch_threshold)
			{
				*result = _unit_reaction_hard;
			}
			else if (shield_damage > limits->soft_shield_flinch_threshold || body_damage > limits->soft_body_flinch_threshold)
			{
				*result = _unit_reaction_soft;
			}
			return;
		}
	}
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	if (body_damage > definition->unit.hard_ping_threshold)
	{
		*result = _unit_reaction_hard;
	}
	else if (body_damage > definition->unit.soft_ping_threshold || shield_damage > definition->unit.soft_ping_threshold)
	{
		*result = _unit_reaction_soft;
	}
}

// Puts a weapon into one of the unit's slots and resets the slot's ready time, or empties the slot for NONE.
// Clearing an occupied slot drops or discards the weapon unless _drop_keep_object leaves it with its owner.
// @retail 0xcea70
void __stdcall unit_set_slot_weapon(short slot_index, long weapon_index, long mode, long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (weapon_index != NONE)
	{
		item_set_owner_unit(weapon_index, unit_index);
		item_put_in_inventory(weapon_index);
		unit->weapon_object_indices[slot_index] = weapon_index;
		unit->last_weapon_ready_time[slot_index] = 0;
	}
	else
	{
		long old_weapon_index = unit->weapon_object_indices[slot_index];

		unit->weapon_object_indices[slot_index] = NONE;
		if (mode != _drop_keep_object)
		{
			unit_discard_object(unit_index, old_weapon_index, mode);
		}
	}
	unit = UNIT_GET(unit_index);

	// A slot change affects both the weapon type and its replicated state.
	if (unit->replication_entity_index != NONE)
	{
		simulation_entity_mark_changed(unit->replication_entity_index, (1 << (slot_index + k_unit_first_weapon_state_field)) | (1 << (slot_index + k_unit_first_weapon_type_field)));
	}
	unit_weapon_set_advance(unit_index);
}

/* Attaches the weapon to the right hand or, if secondary, the left. The unit definition specifies both
   hand markers and a preferred marker on the weapon. If absent, use the weapon's hand marker. */
// @retail 0xd0870
void __stdcall unit_attach_weapon_to_hand(long weapon_index, long unit_index, long secondary)
{
	s_unit_definition *unit_tag_record = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
	long parent_marker_name;

	if (!secondary)
	{
		parent_marker_name = unit_tag_record->unit.right_hand_marker_name;
	}
	else
	{
		parent_marker_name = unit_tag_record->unit.left_hand_marker_name;
	}
	s_object_marker marker;
	long marker_name = unit_tag_record->unit.preferred_gun_marker_name;
	if (marker_name == NONE || marker_name == _string_id_none ||
		!object_find_markers(weapon_index, marker_name, &marker, 1, true))
	{
		marker_name = weapon_tag_record->hand_marker_name;
	}
	item_attach_to_unit_marker(weapon_index, unit_index, parent_marker_name, marker_name);
}

/* Clears the weapon slots and requests deletion of all weapons without changing either hand's selection. */
// @retail 0xccf20
void unit_empty_weapon_slots(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	for (long i = 0; i < k_unit_weapon_slot_count; i++)
	{
		if (unit->weapon_object_indices[i] != NONE)
		{
			unit_set_slot_weapon((short)i, NONE, _drop_delete, unit_index);
		}
	}
}

/* Advances the unit's damage timers and returns true if any timer counts down.
   The timers govern stun, the delay before the AI receives the peak damage report
   (ai_on_unit_damaged) and the delay before death. */
// @retail 0xc6740
bool unit_update_damage_timers(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool result = false;

	if (unit->stun_ticks > 0)
	{
		if (--unit->stun_ticks == 0)
		{
			unit->stun_strength = 0.0f;
		}
		result = true;
	}
	if (unit->damage_report_delay_ticks > 0)
	{
		if (--unit->damage_report_delay_ticks == 0)
		{
			ai_on_unit_damaged(unit_index, unit->pending_attacker_index, unit->pending_damage_category, unit->peak_recent_damage, 0, true);
			unit->pending_damage_category = 0;
			unit->pending_attacker_index = NONE;
			unit->peak_recent_damage = 0.0f;
		}
		result = true;
	}
	if (unit->death_delay_ticks > 0)
	{
		if (--unit->death_delay_ticks == 0)
		{
			unit_die_when_timer_expires(unit_index);
		}
		return true;
	}
	return result;
}

/* Creates the unit's starting weapons and tries to give them to it.
   Requests deletion of weapons it cannot take and, in multiplayer, duplicates. */
// @retail 0xccab0
void unit_create_starting_weapons(long unit_index)
{
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit_index));

	for (long i = 0; i < definition->unit.weapons.count; i++)
	{
		s_tag_reference *entry = &((s_tag_reference *)definition->unit.weapons.address)[i];

		if (entry->tag_index != NONE)
		{
			byte placement[sizeof(s_object_placement_data)];

			object_placement_set_defaults(placement, entry->tag_index, unit_index, NULL);
			long weapon_index = object_new_from_placement(placement);
			if (weapon_index != NONE)
			{
				if ((g_current_game->game_mode == _game_mode_multiplayer &&
					unit_has_weapon_definition(unit_index, UNIT_GET(weapon_index)->definition_index)) ||
					!unit_give_weapon(unit_index, weapon_index, _give_weapon_best_immediate))
				{
					object_request_deletion(weapon_index);
				}
			}
		}
	}
}

/* Clears both desired slots and requests an immediate switch to empty for each selected hand.
   Empties the weapon slots and requests deletion even if a switch fails. */
// @retail 0xccff0
void __stdcall unit_strip_weapons(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_request request;

	unit->desired_primary_slot = NONE;
	if (unit->primary_weapon_slot != NONE)
	{
		memset(&request, 0, sizeof(request));
		request.type = _unit_request_weapon_switch;
		request.weapon_switch.immediate = true;
		unit_request_dispatch(unit_index, &request);
	}
	unit->desired_secondary_slot = NONE;
	if (unit->secondary_weapon_slot != NONE)
	{
		memset(&request, 0, sizeof(request));
		request.type = _unit_request_offhand_weapon_switch;
		request.weapon_switch.immediate = true;
		unit_request_dispatch(unit_index, &request);
	}
	unit_empty_weapon_slots(unit_index);
}

/* Weakens the unit's camouflage, as a hit or a shot does. While a player's timed camouflage is on or recovering,
   only requests that it switch off. Otherwise reduces the strength by amount, keeping active strength at or above
   0.05, and caps fading in either direction at fade_rate_limit per second (0 means 0.25). */
// @retail 0xd0e60
void unit_camouflage_weaken(long unit_index, real amount, real fade_rate_limit)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->camouflage_state != _camouflage_ready)
	{
		unit_camouflage_switch(unit_index, false);
		return;
	}
	if (fade_rate_limit == 0.0f)
	{
		fade_rate_limit = k_default_camouflage_recovery_rate;
	}
	if (fade_rate_limit > unit->camouflage_fade_rate)
	{
		fade_rate_limit = unit->camouflage_fade_rate;
	}
	unit->camouflage_fade_rate = fade_rate_limit;
	unit->camouflage_strength -= amount;
	if (TEST_FIELD_BIT((unit->state_flags >> _unit_camouflage_active_bit) & 1) && k_minimum_active_camouflage > unit->camouflage_strength)
	{
		unit->camouflage_strength = k_minimum_active_camouflage;
	}
	s_unit_record *current = UNIT_GET(unit_index);

	if (current->replication_entity_index != NONE)
	{
		simulation_entity_mark_changed(current->replication_entity_index, k_unit_update_camouflage);
	}
}

// Records whether the unit holds a primary weapon alone or a weapon in each hand.
// Without a primary weapon, both flags stay false. The seat's weapon restriction is recorded separately.
// @retail 0xcb430
void unit_describe_held_weapons(long unit_index, s_unit_weapon_hands *hands)
{
	s_record_pool *objects = g_object_headers;
	s_unit_record *unit = UNIT_GET(unit_index);

	memset(hands, 0, sizeof(*hands));
	if (unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->primary_weapon_slot) != NONE)
	{
		// The offhand lookup reads the same unit again through the saved header table.
		s_unit_record *holder = ((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit;
		short offhand_slot = holder->secondary_weapon_slot;

		if (offhand_slot != NONE && holder->weapon_object_indices[offhand_slot] != NONE)
		{
			hands->both_hands = true;
		}
		else
		{
			hands->primary_only = true;
		}
	}
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_record *parent = ((s_unit_header *)objects->data)[unit->parent_index & k_object_pool_index_mask].unit;

		hands->seat_disallows_weapons = !((UNIT_SEATS(UNIT_DEFINITION_GET(parent))[unit->parent_seat_index].flag_bits >> _seat_allows_weapons_bit) & 1);
	}
}

/* Requests ejection if another unit occupies the boarding target seat. Always returns false.
   Immediate ejection ignores the new request_death value and keeps the stored death request. */
// @retail 0xd0f30
bool __stdcall unit_eject_boarded_occupant(long unit_index, bool request_death, bool eject_immediately)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	long parent_index = unit->parent_index;
	if (parent_index == NONE)
		return false;
	s_unit_record *parent = UNIT_GET(parent_index);
	if (!((1 << parent->object_type) & k_object_unit_mask))
		return false;
	short seat_index = unit->parent_seat_index;
	if (seat_index == NONE)
		return false;
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];
	long occupant_index = NONE;
	if (seat->boarding_target_seat != NONE)
		occupant_index = unit_seat_find_seated_child(parent_index, seat->boarding_target_seat);
	if (occupant_index != NONE && occupant_index != unit_index)
	{
		s_unit_request request;
		request.type = _unit_request_vehicle_ejection;
		request.vehicle_ejection.request_death = request_death;
		request.vehicle_ejection.eject_immediately = eject_immediately;
		if (unit_request_dispatch(occupant_index, &request))
			vehicle_update_driver_and_gunner(parent_index);
	}
	return false;
}

/* Requests that the unit put away its primary (0) or offhand (1) weapon. Returns true on acceptance.
   The hand needs both a current and a desired slot. The request clears the desired slot
   even if rejected, in which case the current weapon stays selected. */
// @retail 0xcd4e0
bool __stdcall unit_put_away_hand_weapon(long unit_index, short hand, bool finish_immediately)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool result = false;

	if (unit->current_slots[hand] != NONE && unit->desired_slots[hand] != NONE)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		unit->desired_slots[hand] = NONE;
		request.type = hand != _unit_hand_primary ? _unit_request_offhand_weapon_switch : _unit_request_weapon_switch;
		request.weapon_switch.immediate = finish_immediately;
		if (unit_request_dispatch(unit_index, &request))
		{
			if (hand != _unit_hand_primary)
			{
				unit_weapon_set_advance(unit_index);
			}
			if (unit->controlling_player != NONE)
			{
				player_reset_weapon_selection(unit->controlling_player);
			}
			result = true;
		}
	}
	return result;
}

// Returns the object index of the first primary weapon found, or NONE if there is none.
// Searches this unit first, then its weapon-sharing children depth first.
// On success, holder_index can receive the index of the unit that holds the weapon.
// @retail 0xcbd80
long __stdcall unit_find_usable_weapon(long unit_index, long *holder_index)
{
	s_record_pool *objects = g_object_headers;
	long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->primary_weapon_slot);

	if (weapon_index != NONE)
	{
		if (holder_index)
		{
			*holder_index = unit_index;
		}
	}
	else
	{
		for (long child_index = ((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->first_child_index; child_index != NONE;)
		{
			s_object_common_datum *child = UNIT_GET(child_index);

			if ((1 << child->object_type) & k_object_unit_mask && TEST_FIELD_BIT((((s_unit_definition *)UNIT_DEFINITION_GET(child))->unit.flags >> _unit_share_weapons_bit) & 1))
			{
				weapon_index = unit_find_usable_weapon(child_index, holder_index);
				if (weapon_index != NONE)
				{
					break;
				}
			}
			child_index = child->next_sibling_index;
		}
	}
	return weapon_index;
}

/* Removes a weapon using the requested drop mode. Distributed clients and depleted batteries require deletion.
   Multiplayer also discards weapons that cannot be dual wielded if the first magazine has capacity but no
   loaded or reserve rounds. Clears affected desired slots or seeks replacements with select_next. Current selections stay unchanged. */
// @retail 0xce920
void unit_remove_weapon_from_slot(long unit_index, long slot_index, long mode, bool select_next)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	long weapon_index = unit->weapon_object_indices[(short)slot_index];

	if (weapon_index != NONE)
	{
		if (g_current_game->simulation_mode == _simulation_distributed_client || ((s_weapon_firing_view *)UNIT_GET(weapon_index))->battery_used_fraction >= 1.0f ||
			(g_current_game->game_mode == _game_mode_multiplayer && !weapon_has_ammunition(weapon_index) && !weapon_can_dual_wield(weapon_index)))
		{
			mode = _drop_delete;
		}
		unit_set_slot_weapon((short)slot_index, NONE, mode, unit_index);
		for (long hand = 0; hand < k_unit_hand_count; hand++)
		{
			if ((short)slot_index == unit->desired_slots[hand])
			{
				if (select_next)
				{
					unit->desired_slots[hand] = (char)unit_find_next_weapon_slot(
						unit_index, NONE, unit->current_slots[hand], _select_most_recent_weapon);
				}
				else
				{
					unit->desired_slots[hand] = NONE;
				}
			}
		}
	}
}

/* Starts the unit wandering if it is not already wandering. With an actor movement direction, stores
   an offset of up to 25 degrees from that direction. Otherwise stores a heading within 100 degrees
   of the unit's heading. unit_get_wander_direction applies the angle each tick. */
// @retail 0xcfec0
void unit_begin_wandering(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (!TEST_FIELD_BIT((unit->state_flags >> _unit_wander_bit) & 1))
	{
		// actor_get_movement_direction can overrun the original two-element array even when it returns false.
		real actor_vector[PORT_OR_CONSOLE(3, 2)];
		real range;

		bit_vector_set(&unit->state_flags, _unit_wander_bit, true);
		if (unit->actor_index != NONE && actor_get_movement_direction(unit->actor_index, actor_vector))
		{
			unit->wander_angle = 0.0f;
			range = k_unit_movement_wander_range;
		}
		else
		{
			// The heading takes the place of the first element. It is rounded to a float before it is wrapped.
			double angle = atan2(unit->forward.j, unit->forward.i);
			actor_vector[0] = (real)angle;

			if (actor_vector[0] > k_unit_half_turn)
			{
				actor_vector[0] -= k_unit_full_turn;
			}
			unit->wander_angle = actor_vector[0];
			range = k_unit_facing_wander_range;
		}
		unit->wander_angle += random_real_between(&g_random_seeds->deterministic_seed, 0, 0, -range, range);
	}
}

// Returns the index of the object that aims for the unit. Seats that hide the rider or grant weapon control use the
// parent.
// The parent's first weapon-sharing variant child takes precedence even if the rider would aim independently.
// @retail 0xcb6d0
long unit_get_aiming_object(long unit_index)
{
	if (unit_index != NONE)
	{
		s_unit_record *unit = UNIT_GET(unit_index);
		long parent_index = unit->parent_index;

		if (parent_index != NONE)
		{
			short seat_index = unit->parent_seat_index;

			if (seat_index != NONE)
			{
				s_unit_record *parent = UNIT_GET(parent_index);
				s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(parent))[seat_index];

				if (seat->flags_low & k_seat_hide_rider || TEST_FIELD_BIT((seat->flag_bits >> _seat_controls_weapon_bit) & 1))
				{
					unit_index = parent_index;
				}
				for (long child_index = parent->first_child_index; child_index != NONE;
					child_index = UNIT_GET(child_index)->next_sibling_index)
				{
					s_unit_record *child = (s_unit_record *)object_try_get(child_index, k_object_unit_mask);

					if (child && TEST_FIELD_BIT((((s_unit_definition *)UNIT_DEFINITION_GET(child))->unit.flags >> _unit_share_weapons_bit) & 1) &&
						TEST_FIELD_BIT((child->object_flags >> _object_variant_child_bit) & 1))
					{
						unit_index = child_index;
						break;
					}
				}
			}
		}
	}
	return unit_index;
}

/* Applies one tick of input from an s_unit_control_input. Weapon slots require a matching inventory version.
   A grenade type of NONE leaves the request unchanged. */
// @retail 0xc6de0
void unit_apply_control_state(long unit_index, void *control)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_control_input *state = (s_unit_control_input *)control;

	unit->throttle = state->throttle;
	unit->main_fire_pull = state->main_fire_pull;
	unit->offhand_fire_pull = state->offhand_fire_pull;
	unit->aiming_mode = (char)state->aiming_mode;
	if (state->weapon_set_identifier == unit->weapon_selection_version)
	{
		// One dword holds the version and both hand choices.
		unit->desired_weapon_set = state->weapons.bits;
	}
	if (state->grenade_index != NONE)
	{
		unit->next_grenade_index = (char)state->grenade_index;
	}
	unit->desired_zoom_level = (char)state->magnification_step;
	unit->input_buttons = state->buttons;
	unit->look_goal = state->head_direction;
	unit->aim_goal = state->target_direction;
	unit->facing_goal = state->desired_heading;
	unit->stance_name = state->stance_name;
	unit->eye_target_point = state->eye_target_point;
	unit->aim_target = state->aim_target;
}

// On a distributed client, moves the unit to the seat assigned by the host.
// Requests exit from the wrong seat unless exit or ejection is underway.
// Boarding skips the entry animation and stops if the host removes the parent assignment.
// @retail 0xd0c10
void unit_follow_network_seat(long unit_index)
{
	if (g_current_game->simulation_mode == _simulation_distributed_client)
	{
		s_unit_record *unit = UNIT_GET(unit_index);

		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			long replicated_parent_index = unit->replicated_parent_index;

			if (unit->parent_index != replicated_parent_index || unit->parent_seat_index != unit->replicated_seat_index)
			{
				if (unit_action_active(unit_index, _unit_request_vehicle_board) && replicated_parent_index == NONE)
				{
					unit_action_interrupt(unit_index, _unit_request_vehicle_board);
				}
				if (!unit_action_active(unit_index, _unit_request_vehicle_exit) && !unit_action_active(unit_index, _unit_request_vehicle_exit_immediate) &&
					!unit_action_active(unit_index, _unit_request_vehicle_ejection))
				{
					unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
				}
			}
		}
		if (unit->parent_index == NONE && unit->replicated_parent_index != NONE)
		{
			s_unit_request request;

			request.type = _unit_request_vehicle_entry;
			request.vehicle_entry.object_index = unit->replicated_parent_index;
			request.vehicle_entry.seat_index = unit->replicated_seat_index;
			request.vehicle_entry.skips_entry_animation = unit_action_active(unit_index, _unit_request_vehicle_board) != false;
			request.vehicle_entry.forces_seat_entry = true;
			unit_request_dispatch(unit_index, &request);
		}
	}
}

// Checks whether the unit's seat and animations allow it to ready the weapon. mode_name is the animation mode, a
// stance or seat. NONE stands for that of the unit's seat or, on foot, the current one.
// Vehicles skip both checks. The weapon can still exclude player units.
// @retail 0xcd6a0
bool __stdcall unit_can_ready_weapon(long unit_index, long mode_name, long weapon_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
	long seat_mode_name;
	bool seat_blocks;
	bool result;

	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat =
			&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];

		seat_mode_name = seat->label;
		seat_blocks = !(TEST_FIELD_BIT((seat->flag_bits >> _seat_allows_weapons_bit) & 1));
	}
	else
	{
		seat_mode_name = _string_id_current;
		seat_blocks = false;
	}
	if (mode_name == NONE || mode_name == _string_id_current)
	{
		mode_name = seat_mode_name;
	}
	if ((1 << unit->object_type) & k_object_vehicle_flag)
	{
		result = true;
	}
	else if (seat_blocks)
	{
		result = false;
	}
	else
	{
		byte available = unit_animation_supports_weapon(unit_index, mode_name, weapon_tag_record->animation_weapon_class,
			weapon_tag_record->animation_weapon_type);

		// The animation lookup returns its Boolean as a byte.
		result = *(bool *)&available;
	}
	if (unit->controlling_player != NONE && TEST_FIELD_BIT((weapon_tag_record->flags >> _weapon_exclude_players_bit) & 1))
	{
		result = false;
	}
	return result;
}

/* Applies a scenario's starting weapons, shield and body damage and grenades.
   reset first strips weapons and grenades and restores full health and shields.
   campaign_cleanup allows cleanup of a player's dropped weapons even with ammunition left. */
// @retail 0xcce00
void unit_apply_starting_profile(long unit_index, short starting_profile_index, bool reset, bool campaign_cleanup)
{
	// The unit index stays on the stack to match the original's code.
	long const *unit_index_reference = &unit_index;

	if (*unit_index_reference != NONE && starting_profile_index != NONE)
	{
		s_unit_starting_profile const *profile = (s_unit_starting_profile const *)g_scenario->starting_profiles + starting_profile_index;
		s_unit_record *unit = UNIT_GET(unit_index);

		if (reset)
		{
			unit_strip_weapons(unit_index);
			unit->shield_vitality = 1.0f;
			unit->body_vitality = 1.0f;
			unit->both_grenade_counts = 0;
		}
		s_unit_starting_weapon const *weapon = profile->weapons;
		for (long i = k_unit_starting_weapon_count; i != 0; i--, weapon++)
		{
			if (weapon->tag_index != NONE)
			{
				long weapon_index = unit_create_profile_weapon(weapon, unit_index, campaign_cleanup);

				if (weapon_index != NONE && !unit_give_weapon(unit_index, weapon_index, _give_weapon_best_immediate))
				{
					object_request_deletion(weapon_index);
				}
			}
		}
		unit->shield_vitality -= profile->shield_damage;
		unit->body_vitality -= profile->body_damage;
		for (long j = 0; j < k_unit_grenade_type_count; j++)
		{
			unit->grenade_counts[j] += profile->grenade_counts[j];
		}
	}
}

/* Tells whether the unit may zoom. Attachment, melee, grenade throws, weapon switches and
   reloads block zoom, as do pauses between reload stages and pending or ongoing chambering.
   The unit is looked up separately for each hand to match the original's code. */
// @retail 0xc85c0
bool unit_can_zoom(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool result = true;
	s_record_pool *objects = g_object_headers;

	if (unit->parent_index != NONE || unit_action_active(unit_index, _unit_request_melee) || unit_action_active(unit_index, _unit_request_melee_attack) ||
		unit_action_active(unit_index, _unit_request_throw_grenade) || unit_action_active(unit_index, _unit_request_weapon_switch) ||
		unit_action_active(unit_index, _unit_request_offhand_weapon_switch) || unit_action_active(unit_index, _unit_request_reload_0) ||
		unit_action_active(unit_index, _unit_request_reload_1) || unit_action_active(unit_index, _unit_request_offhand_reload_0) ||
		unit_action_active(unit_index, _unit_request_offhand_reload_1))
	{
		result = false;
	}
	if (result)
	{
		for (long hand = 0; hand < k_unit_hand_count; hand++)
		{
			short index = ((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->current_slots[hand];
			long weapon_index = NONE;

			if (index != NONE)
			{
				weapon_index = ((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->weapon_object_indices[index];
			}
			if (weapon_index != NONE && weapon_magazine_is_busy(weapon_index, NONE))
			{
				result = false;
				break;
			}
		}
	}
	return result;
}

/* Applies the scenario's placement to the unit. A unit placed dead loses its weapons, equipment and
   grenades. If it plays the ground death animation, playback jumps to 0.1 seconds before the end. */
// @retail 0xc42e0
void __stdcall unit_apply_placement(long unit_index, void const *placement)
{
	s_unit_placement const *scenario_unit = (s_unit_placement const *)placement;
	s_unit_record *unit = UNIT_GET(unit_index);

	if (scenario_unit->initial_body_vitality > 0.0f)
	{
		unit->body_vitality = scenario_unit->initial_body_vitality;
	}
	if (scenario_unit->flags & k_unit_placement_block_entry)
	{
		unit->state_flags |= 1 << _unit_block_player_entry_bit;
	}
	unit->object_flags |= k_object_exempt_from_cleanup;
	if (scenario_unit->flags & k_unit_placement_dead)
	{
		unit->state_flags |= k_unit_placed_dead;
		unit_play_damage_reaction(unit_index, _unit_death_grounded, NONE, NULL);
		s_animation_state *animation = UNIT_ANIMATION_STATE(UNIT_GET(unit_index));
		if (animation->graph_tag_index != NONE && animation->channels[_animation_channel_base].graph_tag_index != NONE && animation->channels[_animation_channel_base].animation_id.index != NONE &&
			animation->current_set == _animation_death_grounded)
		{
			unit_animation_seek(unit_index, k_placed_dead_end_offset_seconds, true);
		}
		unit->body_vitality = 0.0f;
		unit->shield_vitality = 0.0f;
		object_mark_body_depleted(unit_index, g_damage_owner_none, false, false);
		object_mark_shield_depleted(unit_index);
		unit_strip_weapons(unit_index);
		carried_equipment_delete(unit_index);
		unit->both_grenade_counts = 0;
		unit_on_death(unit_index, NONE, NULL, true, false);
		object_refresh_nodes_and_bounds(unit_index);
	}
}

/* Adds a grenade that lies in the world to the unit's own and returns true. Requests deletion of the pickup.
   The unit needs room for one more grenade of that type.
   A distributed client only records the local player's pickup hint and returns false. */
// @retail 0xccba0
bool __stdcall unit_pick_up_grenade(long unit_index, long grenade_object_index)
{
	s_object_common_datum *grenade = UNIT_GET(grenade_object_index);
	byte *definition = UNIT_DEFINITION_GET(grenade);
	s_unit_record *unit = UNIT_GET(unit_index);
	bool result = false;

	if (g_globals_tag->grenade_types_present)
	{
		s_unit_action_grenade *grenade_type = g_globals_tag->action_grenades + ((s_pickup_equipment_tag *)definition)->grenade_type;

		if (grenade_type && unit->grenade_counts[((s_pickup_equipment_tag *)definition)->grenade_type] < grenade_type->maximum_count)
		{
			if (unit->controlling_player != NONE)
			{
				player_hint_on_grenade_pickup(unit->controlling_player);
			}
			if (g_current_game->simulation_mode != _simulation_distributed_client)
			{
				unit->grenade_counts[((s_pickup_equipment_tag *)definition)->grenade_type]++;
				simulation_object_mark_changed(unit_index, k_unit_update_grenades);
				simulation_event_send_pickup_grenade(unit_index, grenade->definition_index);
				long user_index = unit_get_player_index(unit_index) == NONE ? NONE :
					PLAYER_DATUM_AT(unit_get_player_index(unit_index))->user_index;
				if (user_index != NONE)
				{
					equipment_play_object_pickup_sound(grenade_object_index);
				}
				object_request_deletion(grenade_object_index);
				result = true;
			}
		}
	}
	return result;
}

// A walk over the level's units: the unit it stands at and the cursor that holds the unit's index.
// The pointer lies in front of the cursor to match the original's code.
struct s_unit_list_iterator
{
	s_unit_record *datum;
	s_object_table_cursor iterator;
};

/* Returns true if an active unit throws a grenade, attacks in melee or still plays its death animation.
   Death animations on the ground and in the air both count. Checkpoints and respawns can wait for these actions.
   On success, writes the first matching unit's index to unit_index_out. On failure, leaves it unchanged. */
// @retail 0xcc170
bool __stdcall units_find_attacking_or_dying(long *unit_index_out)
{
	s_unit_list_iterator iterator;

	object_iterator_new(&iterator.iterator, k_object_unit_mask, k_object_header_active);
	while ((iterator.datum = (s_unit_record *)object_advance_walk(&iterator.iterator)) != 0)
	{
		long unit_index = iterator.iterator.object_index;
		long name = unit_animation_name(unit_index);
		s_unit_record *object = iterator.datum;

		if (unit_action_active(unit_index, _unit_request_throw_grenade) || unit_action_active(unit_index, _unit_request_melee) ||
			unit_action_active(unit_index, _unit_request_melee_attack))
		{
			*unit_index_out = unit_index;
			return true;
		}
		if ((name == _animation_death_grounded || name == _animation_death_airborne) &&
			!TEST_FIELD_BIT(((s_unit_animation_control const *)((byte *)object + object->animation_control_offset))->holds_death_pose) &&
			!(UNIT_ANIMATION_STATE(object)->flags & k_animation_state_is_frozen_flag))
		{
			*unit_index_out = unit_index;
			return true;
		}
	}
	return false;
}

/* Returns the next weapon slot the unit can draw from, or NONE. Skips the offhand slot and prefers
   the first weapon that cannot be put away. Directions 1 and -1 cycle forward and backward.
   Direction 0 includes the starting slot and favors the most recently held weapon. NONE starts at slot 0. */
// @retail 0xcdeb0
short __stdcall unit_find_next_weapon_slot(long unit_index, long mode_name, short slot, short direction)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	short result = NONE;
	bool best_unstowable = false;
	long best_ready_time = 0;
	slot = slot != NONE ? (slot + direction + k_unit_weapon_slot_count) % k_unit_weapon_slot_count : 0;
	short i = slot;

	do
	{
		if (unit->weapon_object_indices[i] != NONE &&
			unit_can_ready_weapon(unit_index, mode_name, unit->weapon_object_indices[i]) && i != unit->secondary_weapon_slot)
		{
			long weapon_index = unit->weapon_object_indices[i];
			long time = unit->last_weapon_ready_time[i];
			bool unstowable = (((s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index)))->flags >> _weapon_cannot_be_stowed_bit) & 1;
			bool better;

			if (result == NONE)
			{
				better = true;
			}
			else if (best_unstowable)
			{
				better = false;
			}
			else if (unstowable)
			{
				better = true;
			}
			else if (direction == _select_most_recent_weapon)
			{
				better = time > best_ready_time;
			}
			else
			{
				better = false;
			}
			if (better)
			{
				result = i;
				best_ready_time = time;
				best_unstowable = unstowable;
			}
		}
		i = direction < 0 ? (i + k_unit_weapon_slot_count - 1) % k_unit_weapon_slot_count : (i + 1) % k_unit_weapon_slot_count;
	} while (i != slot);
	return result;
}

// Switches timed camouflage on or off for a player whose model has it (_camouflage_representation).
// Does nothing for other units. Players must be out of a seat and fully recovered to start it.
// A campaign modifier makes it available to every player character.
// @retail 0xc5740
void unit_camouflage_switch(long unit_index, bool start)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->controlling_player != NONE)
	{
		byte representation = PLAYER_DATUM_AT(unit->controlling_player)->settings.representation_byte;

		if (representation == _camouflage_representation || (g_current_game->game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_camouflage_for_players]))
		{
			if (start)
			{
				if (unit->parent_seat_index == NONE && unit->camouflage_state == _camouflage_ready)
				{
					unit->camouflage_state = _camouflage_on;
					unit->camouflage_ticks = unit_camouflage_get_duration_ticks();
					unit->state_flags |= 1 << _unit_camouflage_active_bit;
					unit->camouflage_fade_rate = g_game_time_globals->ticks_per_second * k_camouflage_fade_in_per_tick;
					unit_play_toggle_sound(unit_index, _sound_camouflage_on);
				}
				else
				{
					unit_play_toggle_sound(unit_index, _sound_camouflage_refused);
				}
			}
			else if (unit->camouflage_state == _camouflage_on)
			{
				unit->camouflage_state = _camouflage_recovering;
				unit->camouflage_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_camouflage_recovery_seconds);
				unit->state_flags &= ~(1 << _unit_camouflage_active_bit);
				unit->camouflage_fade_rate = g_game_time_globals->ticks_per_second * k_camouflage_fade_out_per_tick;
				unit_play_toggle_sound(unit_index, _sound_camouflage_off);
			}
		}
	}
}

/* Plays melee hit sounds and effects. A primary melee weapon uses its material response
   or plays nothing if the tag is missing. Other strikes use the material's melee sound
   and the damage tag's impact sound when available. */
// @retail 0xceee0
void __stdcall unit_play_melee_impact_sounds(long unit_index, long damage_definition_index, c_surface_material_index material_index, point3f const *point,
	vector3f const *surface_normal)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	short slot_index = unit->primary_weapon_slot;

	if (slot_index != NONE)
	{
		long weapon_index = unit->weapon_object_indices[slot_index];

		if (weapon_index != NONE && weapon_is_melee_weapon(weapon_index))
		{
			s_record_pool *objects = g_object_headers;
			s_object_definition const *weapon_tag =
				(s_object_definition const *)UNIT_DEFINITION_GET(
					((s_object_header_datum *)objects->data)[weapon_index & k_object_pool_index_mask].object);

			if (weapon_tag->footstep_effects.tag_index != NONE)
			{
				// The forward axis of the unit, or of what carries it, gives the direction of the impact. It is passed
				// by its address in a long.
				s_object_common_datum *root =
					((s_object_header_datum *)objects->data)[object_get_root(weapon_index) & k_object_pool_index_mask].object;

				material_effects_play(weapon_tag->footstep_effects.tag_index, unit_index, _melee_weapon_material_effect, _melee_weapon_material_variant, material_index,
					point, surface_normal, (long)&root->forward, &root->location, 1.0f);
			}
			return;
		}
	}
	long tag_index = ((s_global_material *)global_material_get(material_index.m_index))->
		sound_variants[_material_sound_variant_melee].tag_index;
	if (tag_index != NONE)
	{
		sound_play_on_node(unit_index, NONE, g_real_math_origin3d, g_real_math_forward3d, 1.0f, tag_index);
	}
	if (damage_definition_index != NONE)
	{
		s_damage_definition const *damage_tag = (s_damage_definition const *)g_tag_instances[damage_definition_index & k_tag_index_mask].bytes;

		if (damage_tag->impact_sound_index != NONE)
		{
			sound_play_on_node(unit_index, NONE, g_real_math_origin3d, g_real_math_forward3d, 1.0f, damage_tag->impact_sound_index);
		}
	}
}

/* Clears references to the removed object in the crew, inventory, replicated seat and action data.
   If the primary hand is empty, set its desired slot to the next eligible weapon or NONE.
   The weapon switch takes place separately. */
// @retail 0xced30
void __stdcall unit_on_object_removed(long unit_index, long object_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->driver_index == object_index)
	{
		unit->driver_index = NONE;
	}
	if (unit->gunner_index == object_index)
	{
		unit->gunner_index = NONE;
	}
	long *slot;
	long i;

	// Either hand can lose its weapon when a slot empties.
	for (i = 0, slot = unit->weapon_object_indices; i < k_unit_weapon_slot_count; i++, slot++)
	{
		if (*slot == object_index)
		{
			if (i == unit->primary_weapon_slot)
			{
				unit->primary_weapon_slot = NONE;
			}
			if (i == unit->secondary_weapon_slot)
			{
				unit->secondary_weapon_slot = NONE;
			}
			unit_set_slot_weapon((short)i, NONE, _drop_keep_object, unit_index);
		}
	}
	if (unit->primary_weapon_slot == NONE)
	{
		unit->desired_primary_slot = (char)unit_find_next_weapon_slot(unit_index, NONE, NONE, _select_most_recent_weapon);
	}
	if (unit->equipment_index == object_index)
	{
		unit->equipment_index = NONE;
	}
	// Losing the assigned parent clears the host's assignment even if the unit sits elsewhere.
	if (unit->replicated_parent_index == object_index)
	{
		unit->replicated_parent_index = NONE;
		unit->replicated_seat_index = NONE;
	}
	// A pending throw or obstacle smash can still involve this object.
	s_unit_record *updated = UNIT_GET(unit_index);
	s_unit_actions *actions = UNIT_ACTIONS_GET(updated);
	if (actions->grenade_projectile_index == object_index)
	{
		actions->grenade_projectile_index = NONE;
		actions->grenade_type = NONE;
	}
	if (actions->smash_target_index == object_index)
	{
		actions->smash_target_index = NONE;
	}
}

/* Requests matching animations on the unit and its gunner when a held weapon fires,
   chambers a round or finishes charging. */
// @retail 0xc9d00
void __stdcall unit_on_weapon_state_changed(long unit_index, long weapon_index, long weapon_state)
{
	if (weapon_state != _weapon_state_idle)
	{
		s_record_pool *objects = g_object_headers;
		short current_slot = ((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->primary_weapon_slot;
		long current_weapon_index = NONE;

		if (current_slot != NONE)
		{
			current_weapon_index = ((s_unit_header *)objects->data)[unit_index & k_object_pool_index_mask].unit->weapon_object_indices[current_slot];
		}
		bool main_hand = weapon_index == current_weapon_index;
		bool offhand = weapon_index == unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->secondary_weapon_slot);
		long request_type;

		// Each hand has its own requests for the same weapon states.
		if (main_hand)
		{
			switch (weapon_state)
			{
			case _weapon_state_chamber_0:
				request_type = _unit_request_chamber_0;
				break;
			case _weapon_state_chamber_1:
				request_type = _unit_request_chamber_1;
				break;
			case _weapon_state_fire_0:
				request_type = _unit_request_fire_0;
				break;
			case _weapon_state_fire_1:
				request_type = _unit_request_fire_1;
				break;
			case _weapon_state_charged_0:
				request_type = _unit_request_charge_0;
				break;
			case _weapon_state_charged_1:
				request_type = _unit_request_charge_1;
				break;
			default:
				return;
			}
		}
		else if (offhand)
		{
			switch (weapon_state)
			{
			case _weapon_state_chamber_0:
				request_type = _unit_request_offhand_chamber_0;
				break;
			case _weapon_state_chamber_1:
				request_type = _unit_request_offhand_chamber_1;
				break;
			case _weapon_state_fire_0:
				request_type = _unit_request_offhand_fire_0;
				break;
			case _weapon_state_fire_1:
				request_type = _unit_request_offhand_fire_1;
				break;
			case _weapon_state_charged_0:
				request_type = _unit_request_offhand_charge_0;
				break;
			case _weapon_state_charged_1:
				request_type = _unit_request_offhand_charge_1;
				break;
			default:
				return;
			}
		}
		else
		{
			return;
		}
		// The gunner gets the same request even if the unit's request fails.
		unit_request_by_type(unit_index, request_type);
		s_unit_record *unit = UNIT_GET(unit_index);
		if (unit->gunner_index != NONE)
		{
			unit_request_by_type(unit->gunner_index, request_type);
		}
	}
}

/* Tries to slow the quicker turn so that yaw and pitch finish together. Both plans use the same acceleration limit.
   Shortens the quicker turn's acceleration and braking equally and adjusts its coast time.
   If almost no speed remains, marks that turn done. */
// @retail 0xc75d0
void unit_turn_motion_synchronize(s_unit_turn_motion *yaw, s_unit_turn_motion *pitch, real acceleration)
{
	if (!yaw->done && !pitch->done)
	{
		real yaw_time = yaw->braking_duration + yaw->coast_time + yaw->ramp_up_duration;
		real pitch_time = pitch->braking_duration + pitch->coast_time + pitch->ramp_up_duration;
		real difference;
		s_unit_turn_motion *motion;

		// Only the axis that finishes first needs to slow down.
		if (yaw->ramp_up_duration > 0.0f && pitch_time > yaw_time)
		{
			difference = pitch_time - yaw_time;
			motion = yaw;
		}
		else if (pitch->ramp_up_duration > 0.0f && yaw_time > pitch_time)
		{
			motion = pitch;
			difference = yaw_time - pitch_time;
		}
		else
		{
			return;
		}
		if (motion)
		{
			// Acceleration and braking shorten together to lower the peak speed.
			// step is the time to cut from each so that the same distance takes longer by difference. It solves
			// acceleration * step * step + (difference + coast_time) * acceleration * step = speed * difference.
			real coast_and_delay_speed = (difference + motion->coast_time) * acceleration;
			real speed = (real)fabs(motion->ramp_up_duration * motion->acceleration + motion->velocity);
			real step = ((real)sqrt(coast_and_delay_speed * coast_and_delay_speed -
				(0.0f - speed * difference) * acceleration * 4.0f) - coast_and_delay_speed) / (acceleration + acceleration);
			real limit = motion->ramp_up_duration > motion->braking_duration ? motion->braking_duration :
				motion->ramp_up_duration;

			if (step > limit)
			{
				step = motion->ramp_up_duration > motion->braking_duration ? motion->braking_duration :
					motion->ramp_up_duration;
			}
			if (step > 0.0f)
			{
				// The turn ends if too little speed remains to coast.
				real velocity = (motion->ramp_up_duration - step) * motion->acceleration + motion->velocity;

				if (k_real_epsilon > (real)fabs(velocity))
				{
					motion->done = true;
					motion->ramp_up_duration = 0.0f;
					motion->braking_duration = 0.0f;
					motion->coast_time = 0.0f;
					return;
				}
				motion->ramp_up_duration -= step;
				motion->braking_duration -= step;
				motion->coast_time = ((motion->acceleration * step + velocity * 2.0f) * step) / velocity;
			}
		}
	}
}

// Fades normal and extended camouflage independently for one tick.
// A campaign modifier sets enemy actors' normal camouflage flag without changing the fade rate.
// @retail 0xc6810
void unit_camouflage_update(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool clamped = false;

	if (unit->actor_index != NONE && g_current_game->game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_hidden_enemies] && team_is_enemy(k_ai_player_team, unit->team))
	{
		unit->state_flags |= 1 << _unit_camouflage_active_bit;
	}
	if (TEST_FIELD_BIT((unit->state_flags >> _unit_camouflage_active_bit) & 1))
	{
		unit->camouflage_strength += unit->camouflage_fade_rate * g_game_time_globals->seconds_per_tick;
		if (unit->camouflage_strength > 1.0f)
		{
			unit->camouflage_strength = 1.0f;
			clamped = true;
		}
	}
	else
	{
		unit->camouflage_strength -= unit->camouflage_fade_rate * g_game_time_globals->seconds_per_tick;
		if (0.0f > unit->camouflage_strength)
		{
			unit->camouflage_strength = 0.0f;
			clamped = true;
		}
	}
	// Normal camouflage requests a replication update when it overshoots either limit.
	if (clamped)
	{
		s_unit_record *current = UNIT_GET(unit_index);

		if (current->replication_entity_index != NONE)
		{
			simulation_entity_mark_changed(current->replication_entity_index, k_unit_update_camouflage);
		}
	}
	// Extended camouflage takes three seconds to fade fully either way.
	if (TEST_FIELD_BIT((unit->state_flags >> _unit_extended_camouflage_bit) & 1))
	{
		unit->extended_camouflage_fade += g_game_time_globals->seconds_per_tick * k_extended_camouflage_fade_rate;
		if (unit->extended_camouflage_fade > 1.0f)
		{
			unit->extended_camouflage_fade = 1.0f;
		}
	}
	else
	{
		unit->extended_camouflage_fade -= g_game_time_globals->seconds_per_tick * k_extended_camouflage_fade_rate;
		if (0.0f > unit->extended_camouflage_fade)
		{
			unit->extended_camouflage_fade = 0.0f;
		}
	}
}

// Drops a weapon from the unit's inventory. The caller must supply a weapon in one of the unit's slots.
// A held weapon goes through the action system. A stowed weapon leaves its slot directly.
// The offhand ignores select_next. A drop can delete the weapon. The first hand's dispatch is written out
// and the pragma disables inlining to match the original's code.
#pragma inline_depth(0)
// @retail 0xce520
void unit_drop_weapon(long unit_index, long weapon_index, bool select_next)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	long slot = NONE;

	for (long i = 0; i < k_unit_weapon_slot_count; i++)
	{
		if (unit->weapon_object_indices[i] == weapon_index)
		{
			slot = i;
			break;
		}
	}
	if (slot == unit->primary_weapon_slot)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_drop_weapon;
		request.drop_weapon.leave_hand_empty = !select_next;
		s_unit_request_definition *definition = g_unit_request_definition_table[_unit_request_drop_weapon];

		object_wake_with_parents(unit_index);
		bool result = definition->perform(unit_index, &request);
		if (unit_index != NONE)
		{
			s_unit_record *requester = UNIT_GET(unit_index);

			if (requester->controlling_player != NONE)
			{
				s_player_datum *player = PLAYER_DATUM_AT(requester->controlling_player);

				// The local user index is read twice to match the original's code.
				if (player->user_index != NONE)
				{
					player_request_history_record(g_player_hint_globals->players[player->user_index].requests,
						(short)request.type, result);
				}
			}
		}
	}
	else if (slot == unit->secondary_weapon_slot)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_offhand_drop_weapon;
		request.drop_weapon.leave_hand_empty = !select_next;
		unit_request_dispatch(unit_index, &request);
	}
	else
	{
		unit_remove_weapon_from_slot(unit_index, slot, _drop_default, select_next);
	}
}

#pragma inline_depth()

// Gives the frame, scales and limits for measuring the unit's acceleration and returns true if there are any.
// Riders use the seat marker's axes at the parent's position. A missing named marker gives false.
// A zero name allows the parent's first node. Unseated units supply their own position, forward and up.
// @retail 0xd1080
bool unit_get_acceleration_frame(long unit_index, transform4x3f *matrix, s_unit_seat_acceleration *acceleration_settings)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool result = false;

	matrix->scale = 1.0f;
	if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
	{
		s_unit_seat_definition *seat =
			&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];
		s_object_marker marker;
		long marker_name = seat->marker_name;

		if (object_find_markers(unit->parent_index, marker_name, &marker, 1, false))
		{
			*matrix = marker.matrix;
			object_get_world_position(unit->parent_index, &matrix->position);
			*acceleration_settings = seat->acceleration;
			result = true;
		}
	}
	else
	{
		s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
		object_get_world_position(unit_index, &matrix->position);
		matrix->forward = unit->forward;
		matrix->up = unit->up;
		*acceleration_settings = definition->unit.acceleration;
		result = true;
	}
	return result;
}

// Chooses a death reaction for a fatal blow or a flinch severity for a surviving unit.
// Players get at most a soft flinch.
// @retail 0xc9770
long __stdcall unit_choose_damage_reaction(long unit_index, bool fatal, bool strong, bool airborne_death, bool limit_to_soft, bool force_hard, real shield_damage, real body_damage)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	long result = _unit_reaction_none;
	long severity = _unit_reaction_none;

	if (fatal)
	{
		if (strong)
		{
			result = _unit_death_strong;
		}
		else if (airborne_death)
		{
			result = _unit_death_airborne;
		}
		// The caller already included recent body damage once.
		else if (definition->unit.hard_death_threshold > 0.0f && unit->recent_body_damage + body_damage > definition->unit.hard_death_threshold)
		{
			result = _unit_death_over_threshold;
		}
		else
		{
			result = _unit_death_grounded;
		}
	}
	else if (!TEST_FIELD_BIT(unit->body_depleted))
	{
		unit_get_flinch_severity(unit_index, &severity, shield_damage, body_damage);
		if (force_hard)
		{
			result = _unit_reaction_hard;
		}
		else if (limit_to_soft && severity > _unit_reaction_soft)
		{
			result = _unit_reaction_soft;
		}
		else
		{
			result = severity;
		}
		if (TEST_FIELD_BIT((unit->state_flags >> _unit_aggressive_bit) & 1) || (g_current_game->game_mode == _game_mode_campaign_level &&
			g_campaign_modifiers_active[_campaign_modifier_no_hard_reactions]) ||
			unit->controlling_player != NONE)
		{
			if (result > _unit_reaction_soft)
			{
				result = _unit_reaction_soft;
			}
		}
	}
	return result;
}

// Returns true if the outermost parent's main body has its center of mass in solid geometry or outside the level.
// The parent must be active, linked to a level region and under physics control.
// Fixed bodies and keyframed bodies moved by the game are exempt.
// @retail 0xcc460
bool __stdcall object_root_is_outside_world(long object_index)
{
	long root_index = NONE;

	for (long index = object_index; index != NONE; index = UNIT_GET(index)->parent_index)
	{
		root_index = index;
	}
	s_object_header_datum const *header = (s_object_header_datum *)g_object_headers->data + (root_index & k_object_pool_index_mask);
	s_object_common_datum *root = header->object;
	bool result = false;

	if (header->cluster_index != NONE &&
		(header->flags & k_object_header_active) && (header->flags & k_object_header_in_clusters) &&
		TEST_FIELD_BIT((root->rigid_body_flags >> _unit_physics_active_bit) & 1) && root->physlib_component_index != NONE)
	{
		s_physlib_component *component = physlib_component_get(root->physlib_component_index);
		long rigid_body_index = physlib_component_main_body_index(component);

		if (rigid_body_index != NONE)
		{
			result = false;
			if (!physlib_component_rigid_body_get(rigid_body_index, component)->m_fixed &&
				!physlib_component_rigid_body_keyframed(rigid_body_index, component))
			{
				point3f const *position =
					&physlib_component_rigid_body_get(rigid_body_index, component)->m_motion->m_center_of_mass;
				real z = position->z;
				real x = position->x;
				real y = position->y;
				point3f point;

				point.x = x;
				point.y = y;
				point.z = z;
				// The solid test reads only the first field of the ray, its starting point.
				if (collision_point_is_inside_solid(k_collision_geometry_any_hit_mask, (s_vehicle_ray const *)&point, root_index, object_index))
				{
					result = true;
				}
			}
		}
	}
	return result;
}

// Updates a living unit's team from its player or, without a player, its actor.
// A vehicle without either remembers the last team seen for ordinary riders and for boarders separately.
// The search stops once both teams are known. The vehicle takes the ordinary riders' team unless
// the two teams differ. Without an ordinary rider's team, or if the teams differ, it has no team.
// @retail 0xc6990
void unit_update_team(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (TEST_FIELD_BIT(unit->body_depleted))
	{
		return;
	}
	// The player's team takes precedence over the actor's.
	if (unit->controlling_player != NONE)
	{
		unit->team = PLAYER_DATUM_AT(unit->controlling_player)->team;
		return;
	}
	if (unit->actor_index != NONE)
	{
		unit->team = ((s_actor_view *)g_actors->data)[unit->actor_index & k_record_pool_index_mask].team;
		return;
	}
	if (unit->object_type != _object_kind_vehicle)
	{
		return;
	}
	short team = NONE;
	short boarding_team = NONE;
	s_object_child_iterator iterator;

	// The search needs teams for ordinary riders and boarders separately.
	unit_rider_iterator_begin(&iterator, unit_index);
	while (unit_rider_iterator_next(&iterator))
	{
		if (team != NONE && boarding_team != NONE)
		{
			break;
		}
		s_unit_record *rider = UNIT_GET(iterator.child_index);

		if (iterator.parent_seat_index != NONE && iterator.parent_index != NONE)
		{
			s_unit_seat_definition *seat =
				&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(iterator.parent_index)))[iterator.parent_seat_index];

			if (TEST_FIELD_BIT((seat->flag_bits >> _seat_boarding_bit) & 1))
			{
				boarding_team = rider->team;
			}
			else
			{
				team = rider->team;
			}
		}
	}
	// A boarder alone cannot claim the vehicle.
	if (team == NONE)
	{
		unit->team = NONE;
	}
	else if (team == boarding_team || boarding_team == NONE)
	{
		unit->team = team;
	}
	else
	{
		unit->team = NONE;
	}
}

/* Returns the entry animation starting nearest the center of the unit's bounds, or NONE.
   The optional world positions receive the seat marker, if found, and the chosen animation's start.
   The marker can be written even for NONE. */
// @retail 0xc7160
long __stdcall unit_choose_seat_entry_animation(long unit_index, short seat_index, long vehicle_index, long marker_address, long start_address)
{
	point3f *marker_position = (point3f *)marker_address;
	point3f *start_position = (point3f *)start_address;
	long result = NONE;
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index];
	bool blocks_weapons = !((seat->flag_bits >> _seat_allows_weapons_bit) & 1);
	long marker_name = seat->marker_name;
	real best_distance_squared = k_entry_distance_unbounded;
	s_object_marker marker;

	if (object_find_markers(vehicle_index, marker_name, &marker, 1, false))
	{
		if (marker_position)
		{
			*marker_position = marker.matrix.position;
		}

		// Compare the start of each usable animation in world space.
		for (long i = 0; i < k_seat_entry_animation_count; i++)
		{
			transform4x3f offset;

			if (unit_animation_get_start_matrix(unit_index, seat->label, g_unit_seat_entry_animation_table[i],
				k_animation_set_is_unused_flag, &offset, blocks_weapons))
			{
				transform4x3f matrix;
				vector3f delta;

				matrix4x3_concatenate(&marker.matrix, &offset, &matrix);
				delta.i = matrix.position.x - unit->bounds_center.x;
				delta.j = matrix.position.y - unit->bounds_center.y;
				delta.k = matrix.position.z - unit->bounds_center.z;
				real distance_squared = (delta.k * delta.k + delta.i * delta.i) + delta.j * delta.j;

				if (best_distance_squared > distance_squared || result == NONE)
				{
					result = g_unit_seat_entry_animation_table[i];
					best_distance_squared = distance_squared;
					if (start_position)
					{
						*start_position = matrix.position;
					}
				}
			}
		}
	}
	return result;
}

/* Drops the unit's grenades and clears their counts if the grenade table is present.
   Failed drops and distributed clients still consume grenades. Pickups without models
   and drops marked for deletion are discarded. */
// @retail 0xceb30
void __stdcall unit_scatter_grenades(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	for (long type = 0; type < k_unit_grenade_type_count; type++)
	{
		s_tag_header_globals *globals = g_globals_tag;
		s_unit_action_grenade *grenade = globals->grenade_types_present ? globals->action_grenades + type : NULL;

		if (grenade && unit->grenade_counts[type] > 0)
		{
			do
			{
				// Distributed clients lose the grenade from the count even though they skip the drop.
				if (g_current_game->simulation_mode != _simulation_distributed_client)
				{
					byte placement[sizeof(s_object_placement_data)];

					object_placement_set_defaults(placement, grenade->pickup_tag_index, unit_index, NULL);
					long grenade_object_index = object_new_from_placement(placement);
					if (grenade_object_index != NONE)
					{
						item_set_owner_unit(grenade_object_index, unit_index);
						item_put_in_inventory(grenade_object_index);
						long drop_mode = _drop_default;
						byte *grenade_definition = UNIT_DEFINITION_GET(UNIT_GET(grenade_object_index));

						if (TEST_FIELD_BIT((UNIT_GET(unit_index)->state_flags >> _unit_delete_drops_bit) & 1))
						{
							drop_mode = _drop_delete;
						}
						if (((s_object_definition *)grenade_definition)->model_tag_index == NONE)
						{
							drop_mode = _drop_delete;
						}
						item_take_out_of_inventory(grenade_object_index);
						item_set_owner_unit(grenade_object_index, NONE);
						if (drop_mode == _drop_delete)
						{
							object_request_deletion(grenade_object_index);
						}
						else
						{
							long marker_name = _string_id_none;

							// The shared toss logic retains both hand cases. Grenades leave the marker unspecified.
							switch (drop_mode)
							{
							case _drop_dual_primary:
								marker_name = _marker_toss_dual_primary;
								break;
							case _drop_offhand:
								marker_name = _marker_toss_offhand;
								break;
							}
							unit_toss_object(unit_index, marker_name, grenade_object_index, 1.0f);
						}
					}
				}
			} while (--unit->grenade_counts[type] > 0);
		}
	}
}

/* Puts the weapon that the host reports into one of the unit's slots. Does nothing if the slot has that kind of weapon
   with the same objective index already. That index tells objectives of one kind apart, such as two flags, and is
   NONE for other weapons.
   On a change, drops the old weapon and copies the host's selections and version even if replacement fails.
   Requests an immediate silent draw of a new primary selection only if the inventory started empty. */
// @retail 0xd09c0
void __stdcall unit_replace_slot_weapon(long unit_index, long slot_index, long definition_index, short objective_index, dword const *weapon_selection)
{
	long occupied_slots = 0;
	s_unit_record *unit = unit_at_masked_index(unit_index);
	long current_definition_index = NONE;
	short current_objective_index = NONE;
	long weapon_index = unit->weapon_object_indices[slot_index];

	if (weapon_index != NONE)
	{
		s_weapon_firing_view *weapon = (s_weapon_firing_view *)UNIT_GET(weapon_index);

		current_definition_index = weapon->definition_index;
		current_objective_index = weapon->objective_index;
	}
	// The draw depends on whether the inventory starts empty.
	if (unit->weapon_object_indices[0] != NONE)
	{
		occupied_slots = 1;
	}
	if (unit->weapon_object_indices[1] != NONE)
	{
		occupied_slots++;
	}
	if (unit->weapon_object_indices[2] != NONE)
	{
		occupied_slots++;
	}
	if (unit->weapon_object_indices[3] != NONE)
	{
		occupied_slots++;
	}
	// Even identical weapons can represent different objectives.
	if (current_definition_index == definition_index && current_objective_index == objective_index)
	{
		return;
	}
	if (weapon_index != NONE)
	{
		unit_drop_weapon(unit_index, weapon_index, false);
		weapon_index = NONE;
	}
	// An empty slot on the host needs no replacement.
	if (definition_index != NONE)
	{
		byte placement[sizeof(s_object_placement_data)];

		object_placement_set_defaults(placement, definition_index, unit_index, NULL);
		weapon_index = object_new_from_placement(placement);
		if (weapon_index != NONE)
		{
			if (objective_index != NONE)
			{
				game_engine_register_objective(weapon_index, objective_index);
			}
			unit_set_slot_weapon((short)slot_index, weapon_index, NONE, unit_index);
			if (unit->controlling_player != NONE)
			{
				player_reset_weapon_selection(unit->controlling_player);
			}
		}
	}
	// Copy the host's desired slots and version after the inventory callbacks.
	s_unit_record *updated_unit = UNIT_GET(unit_index);
	updated_unit->desired_weapon_set = *weapon_selection;
	updated_unit->weapon_set_version = updated_unit->weapon_selection_version;
	if (occupied_slots == 0 && weapon_index != NONE && unit->desired_primary_slot == slot_index)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_weapon_switch;
		request.weapon_switch.immediate = true;
		request.weapon_switch.silent = true;
		unit_request_dispatch(unit_index, &request);
	}
}

// Applies the damage that a weapon's recoil does to the unit, opposite its aim. The unit can be the gunner of the one
// that carries the weapon.
// A distributed client only requests camera effects, rumble and sound for a local player.
// @retail 0xd03e0
void unit_apply_weapon_recoil_damage(long unit_index, long definition_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (g_current_game->simulation_mode == _simulation_distributed_client)
	{
		if (unit_get_player_index(unit_index) != NONE)
		{
			long player_index = unit_get_player_index(unit_index);
			long user_index = PLAYER_DATUM_AT(player_index)->user_index;

			if (user_index != NONE)
			{
				// An s_damage_owner that names nobody. The last word clears the padding after the team.
				struct
				{
					long player_index;
					long object_index;
					short team;
					short padding;
				} owner = { NONE, NONE, NONE, 0 };
				vector3f direction;

				// The recoil vector's j and k are cleared first to match the original's code.
				memset(&direction.j, 0, 2 * sizeof(real));

				direction.i = 0.0f - unit->aim_direction.i;
				direction.j = 0.0f - unit->aim_direction.j;
				direction.k = 0.0f - unit->aim_direction.k;
				// The flash, rumble and kick have full strength. The 0 before them is an unused argument.
				// The last 0 leaves out the marks on the display that show where a hit comes from.
				camera_effects_on_damage(user_index, definition_index, &owner, &direction, 0, 1.0f, 1.0f, 0);
			}
		}
	}
	else
	{
		s_damage_event damage;

		damage.material_index = NONE;
		damage_event_initialize(&damage, definition_index);
		damage.flags |= k_damage_scale_for_actor;
		damage.direction.i = 0.0f - unit->aim_direction.i;
		damage.direction.j = 0.0f - unit->aim_direction.j;
		damage.direction.k = 0.0f - unit->aim_direction.k;
		damage.origin = unit->bounds_center;
		damage.position = unit->bounds_center;
		damage_apply_to_object(&damage, unit_index, NONE, NONE, NONE, NULL);
	}
}

// Applies melee damage to an object or tries to shatter a breakable surface.
// Wakes machines that open on impact and opens their position groups before damage.
// A hit on an object or breakable surface can end the attacking player's timed camouflage.
// @retail 0xcfc90
void __stdcall unit_apply_melee_damage(long unit_index, long definition_index, s_unit_melee_hit const *hit)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_damage_event damage;
	s_object_marker marker;

	damage.material_index = NONE;
	damage_event_initialize(&damage, definition_index);
	damage.damage_kind = hit->damage_reporting_type;
	damage.ignored_object_index = unit_index;
	damage.flags |= k_damage_blast;
	damage.leaf_index = unit->leaf_index;
	damage.cluster_and_bsp = unit->cluster_and_bsp;
	object_get_damage_owner(unit_index, &damage.owner);
	object_find_markers(unit_index, _marker_head, &marker, 1, false);
	damage.position = marker.matrix.position;
	damage.origin = unit->bounds_center;
	damage.direction = unit->aim_direction;
	damage.node_direction = unit->aim_direction;
	damage.material_index = hit->material_index;
	damage.scale = hit->damage_scale;
	if (hit->object_index != NONE)
	{
		if (UNIT_GET(hit->object_index)->object_type == _object_kind_machine)
		{
			long device_index = hit->object_index;

			if (((s_melee_machine *)UNIT_GET(device_index))->flags_low & k_machine_open_on_melee)
			{
				device_snap_position(device_index, 1.0f);
			}
		}
		damage_apply_to_object(&damage, hit->object_index, NONE, NONE, NONE, NULL);
	}
	else if (hit->shatter_bit_slot != NONE)
	{
		breakable_surface_try_shatter(hit->level_instance_slot, hit->shatter_bit_slot, &damage, hit->bsp_surface_index);
	}
	unit_camouflage_switch(unit_index, false);
}

// Multiplies the vector by scale.
static __forceinline void vector_scale_in_place(vector3f *vector, real scale)
{
	vector->i *= scale;
	vector->j *= scale;
	vector->k *= scale;
}

// Scales the vector to length one and returns its previous length. Leaves vectors shorter than 0.0001 alone and
// returns zero for them.
static inline real vector_normalize_in_place(vector3f *vector)
{
	real length = (real)sqrt(length_sq3f_unrounded(vector));

	if (!(fabs(length) < k_real_epsilon))
	{
		vector_scale_in_place(vector, 1.0f / length);
	}
	else
	{
		length = 0.0f;
	}
	return length;
}

// Returns true if the seat marker is in reach and the roots' relative speed is within bounds.
// Measures distance from the eyes and checks the direction to the marker against the unit's
// aim and the reverse of the marker's forward axis.
// @retail 0xc9040
bool vehicle_seat_accepts_approach(long vehicle_index, long unit_index, short seat_index, point3f const *position,
	vector3f const *forward)
{
	bool result = false;
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_seat_definition const *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(vehicle_index)))[seat_index];
	point3f eye_position;
	vector3f direction;
	real distance;

	unit_get_eye_position(unit_index, &eye_position);
	vector3d_from_points3d(&eye_position, position, &direction);
	distance = vector_normalize_in_place(&direction);
	if (seat->entry_distance > distance &&
		seat->maximum_aim_angle >= unit_vector3f_angle_between(&unit->aim_direction, &direction) &&
		seat->maximum_approach_angle >= k_unit_half_turn - unit_vector3f_angle_between(forward, &direction))
	{
		vector3f unit_root_velocity;
		vector3f vehicle_root_velocity;

		object_root_read_velocities(unit_index, &unit_root_velocity, NULL);
		object_root_read_velocities(vehicle_index, &vehicle_root_velocity, NULL);
		real dx = unit_root_velocity.i - vehicle_root_velocity.i;
		real dy = unit_root_velocity.j - vehicle_root_velocity.j;
		real dz = unit_root_velocity.k - vehicle_root_velocity.k;
		if (seat->maximum_relative_speed >= (real)sqrt(dz * dz + dy * dy + dx * dx))
		{
			result = true;
		}
	}
	return result;
}

/* Gets the unit off its parent. A seated unit requests immediate exit. Otherwise the unit
   detaches and gains 0.6 world units per second away from its parent, or along its own
   forward axis if the positions are less than 0.0001 units apart. */
// @retail 0xcc590
void unit_push_off_parent(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	if (unit->parent_index == NONE)
	{
		return;
	}
	if (unit->parent_seat_index != NONE)
	{
		unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
		return;
	}
	point3f parent_position;
	point3f unit_position;
	vector3f direction;

	object_get_world_position(unit->parent_index, &parent_position);
	object_get_world_position(unit_index, &unit_position);
	direction.i = unit_position.x - parent_position.x;
	direction.j = unit_position.y - parent_position.y;
	direction.k = unit_position.z - parent_position.z;
	if (vector3f_normalize_get_length(&direction) == 0.0f)
	{
		direction = unit->forward;
	}
	direction.i *= k_unit_push_off_speed;
	direction.j *= k_unit_push_off_speed;
	direction.k *= k_unit_push_off_speed;

	// Detach first so the unit inherits its parent's velocity before the push.
	object_detach_from_parent(unit_index);
	{
		point3f position = unit->position;

		point_raise_into_structure(unit_index, &position);
		vector3f velocity;
		velocity.i = unit->linear_velocity.i + direction.i;
		velocity.j = unit->linear_velocity.j + direction.j;
		velocity.k = unit->linear_velocity.k + direction.k;
		object_set_position_and_axes(unit_index, &position, NULL, NULL, NULL, false);
		object_change_velocities_and_wake(unit_index, &velocity, g_real_math_zero_vector3d);
	}

	// Unhide the unit and restore its light links if clustered.
	s_unit_record *detached = UNIT_GET(unit_index);
	if (TEST_FIELD_BIT(detached->object_flags & k_object_hidden_flag))
	{
		detached->object_flags &= ~k_object_hidden_flag;
		if (object_root_is_in_clusters(unit_index))
		{
			object_relink_attached_lights(unit_index, 0, k_add_attached_lights, 0, false);
		}
		object_refresh_cluster_record(unit_index);
	}
}

/* Predicts where a shot would start for the requested e_aim_origin_mode.
   For a living biped on foot, mode 0 uses the current eyes and ignores origin. Modes 1 and 2 use standing
   and crouching eye height at origin. Mode 3 adds the supplied offsets to origin.
   Other units shift their eyes, their head (standing and crouching alike) or their first barrel
   (_aim_origin_weapon_offset, falling back to the head) from the unit's world position to origin.
   A missing head marker gives the first node.
   A biped attached to a vehicle uses the vehicle's ground point as reference when available. */
// @retail 0xcb500
void __stdcall unit_predict_aim_origin(long unit_index, short mode, point3f const *origin, vector3f const *forward,
	real const *offsets, point3f *point)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	long parent_index = unit->parent_index;
	point3f reference;

	if (parent_index == NONE && !(TEST_FIELD_BIT(unit->body_depleted)))
	{
		if (unit->object_type == _object_kind_biped)
		{
			biped_get_aim_origin(point, unit_index, mode, origin, forward, offsets);
			return;
		}
	}
	else if (unit->object_type == _object_kind_biped && parent_index != NONE && UNIT_GET(parent_index)->object_type == _object_kind_vehicle)
	{
		long ground_surface_index;

		vehicle_get_ground_location(parent_index, &ground_surface_index, NULL, &reference, NULL, NULL);
		if (ground_surface_index != NONE)
		{
			goto have_reference;
		}
	}
	object_get_world_position(unit_index, &reference);
have_reference:
	// The current muzzle, head or eye position supplies the offset from the reference point.
	switch (mode)
	{
	case _aim_origin_weapon_offset:
	{
		s_unit_record *holder = UNIT_GET(unit_index);
		short slot_index = holder->primary_weapon_slot;

		if (slot_index != NONE && holder->weapon_object_indices[slot_index] != NONE &&
			weapon_barrel_get_position(holder->weapon_object_indices[slot_index], _weapon_barrel_0, point))
		{
			break;
		}
	}
	// fall through
	case _aim_origin_standing:
	case _aim_origin_crouching:
	{
		s_object_marker marker;

		object_find_markers(unit_index, _marker_head, &marker, 1, false);
		*point = marker.matrix.position;
		break;
	}
	default:
		unit_get_eye_position(unit_index, point);
		break;
	}
	vector3f delta;

	delta.i = origin->x - reference.x;
	delta.j = origin->y - reference.y;
	delta.k = origin->z - reference.z;
	point->x += delta.i;
	point->y += delta.j;
	point->z += delta.k;
}

// Updates the rider and powered seats for one tick. Returns true only if seat power changes.
// Distributed clients follow the host's seat assignment. Excess acceleration can trigger an exit.
// Seat power moves toward 1 or 0. Units that skip control updates skip this work.
// @retail 0xc5eb0
bool unit_update_seats(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool result = false;

	if (!TEST_FIELD_BIT((definition->unit.flags >> _unit_skip_control_update_bit) & 1))
	{
		// Check the current seat before applying the acceleration limit for its rider.
		unit_follow_network_seat(unit_index);
		unit_update_ride_acceleration(unit_index);

		// The host decides whether excess acceleration ejects the rider.
		if (TEST_FIELD_BIT((unit->state_flags >> _unit_ride_unseats_rider_bit) & 1) &&
			g_current_game->simulation_mode != _simulation_distributed_client && unit->parent_index != NONE &&
			unit->parent_seat_index != NONE)
		{
			bit_vector_set(&unit->state_flags, _unit_ride_unseats_rider_bit, false);
			unit_request_by_type(unit_index, _unit_request_vehicle_exit_immediate);
		}

		// Use the same transition time to power a seat up and down.
		for (long i = 0; i < definition->unit.powered_seats.count; i++)
		{
			s_powered_seat const *power = (s_powered_seat const *)definition->unit.powered_seats.address + i;
			bool active = false;

			// The gunner's seat needs someone other than the driver.
			switch (i)
			{
			case _driver_power:
				active = unit->driver_index != NONE || TEST_FIELD_BIT((unit->state_flags >> _unit_controlled_bit) & 1);
				break;
			case _gunner_power:
				active = unit->gunner_index != NONE && unit->gunner_index != unit->driver_index;
				break;
			}
			// A destroyed vehicle loses power even with riders aboard.
			if (!(TEST_FIELD_BIT(unit->body_depleted)) && active)
			{
				if (unit->seat_power[i] != 1.0f)
				{
					if (power->transition_seconds > 0.0f)
					{
						unit->seat_power[i] += 1.0f / (g_game_time_globals->ticks_per_second * power->transition_seconds);
					}
					else
					{
						unit->seat_power[i] = 1.0f;
					}
					if (unit->seat_power[i] > 1.0f)
					{
						unit->seat_power[i] = 1.0f;
					}
					result = true;
				}
			}
			else
			{
				if (unit->seat_power[i] != 0.0f)
				{
					if (power->transition_seconds > 0.0f)
					{
						unit->seat_power[i] -= 1.0f / (g_game_time_globals->ticks_per_second * power->transition_seconds);
					}
					else
					{
						unit->seat_power[i] = 0.0f;
					}
					if (0.0f > unit->seat_power[i])
					{
						unit->seat_power[i] = 0.0f;
					}
					result = true;
				}
			}
		}
	}
	return result;
}

// Turns a seated player's look direction into world space in place and returns true if that was done.
// Without a controlling player or seat, or if the seat has its third-person camera flag set,
// it leaves the vector alone and returns false. The transition camera flag does not affect this test.
// Uses the parent's up axis with a heading derived from the world axes.
// The transform uses a pointer to the forward axis to match the original's code.
// @retail 0xcb810
bool unit_seat_transform_look_vector(long unit_index, vector3f *look)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool result = false;

	if (unit->controlling_player != NONE)
	{
		short seat_index = unit->parent_seat_index;

		if (seat_index != NONE)
		{
			long parent_index = unit->parent_index;

			if (!TEST_FIELD_BIT((UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(parent_index)))[seat_index].flag_bits >> _seat_third_person_camera_bit) & 1))
			{
				vector3f forward;
				vector3f up;
				transform4x3f matrix;
				vector3f *axis = &matrix.forward;

				object_get_facing_in_world(parent_index, &forward, &up);
				matrix.forward.i = g_real_math_right3d->k * up.j - g_real_math_right3d->j * up.k;
				axis->j = g_real_math_right3d->i * up.k - g_real_math_right3d->k * up.i;
				axis->k = g_real_math_right3d->j * up.i - g_real_math_right3d->i * up.j;
				if (vector3f_normalize_get_length(axis) == 0.0f)
				{
					matrix.forward.i = g_real_math_down3d->k * up.j - g_real_math_down3d->j * up.k;
					axis->j = g_real_math_down3d->i * up.k - g_real_math_down3d->k * up.i;
					axis->k = g_real_math_down3d->j * up.i - g_real_math_down3d->i * up.j;
					vector3f_normalize_get_length(axis);
				}
				matrix4x3_from_forward_and_up(&matrix, axis, &up);
				real i = look->i;
				real j = look->j;
				real k = look->k;
				look->i = matrix.up.i * k + matrix.left.i * j + i * matrix.forward.i;
				look->j = matrix.up.j * k + matrix.left.j * j + matrix.forward.j * i;
				look->k = matrix.up.k * k + matrix.left.k * j + matrix.forward.k * i;
				result = true;
			}
		}
	}
	return result;
}

// Chooses the unit's reaction to the hit and records it in the damage report.
// Suppressing reactions sets the report's reaction_type to _unit_reaction_none.
// Shield drain can stun a biped even when the hit cannot trigger a flinch.
// @retail 0xc9e70
void unit_set_reaction_to_damage(long unit_index, dword damage_result_flags, s_damage_event const *event, s_damage_report *report)
{
	// The report is filled in through a second pointer to match the original's code.
	s_damage_report *result = report;
	s_unit_record *unit = UNIT_GET(unit_index);
	// Both header lookups add a byte offset to match the original's code.
	s_object_header_datum const *header =
		(s_object_header_datum const *)((byte *)g_object_headers->data + (unit_index & k_object_pool_index_mask) * sizeof(s_object_header_datum));
	s_unit_definition *unit_tag_record = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool is_biped = (1 << header->type) & k_object_biped_flag;
	// The original keeps a pointer into s_damage_definition at side_effect.
	// This view reads side_effect and impulse under their own names.
	// Its flags and flags_low read hit_rules and hit_rules_low in the full definition.
	s_damage_effect_definition *damage = (s_damage_effect_definition *)
		&((s_damage_definition *)g_tag_instances[result->definition_index & k_tag_index_mask].bytes)->side_effect;
	bool fatal = result->flags_low & k_damage_report_body_depleted;
	bool airborne_death = false;
	bool strong = fatal && damage->impulse >= k_strong_death_impulse;

	// An airborne death needs a matching animation. Shield drain has a separate response.
	if (fatal)
	{
		airborne_death = unit_animation_has_action(unit_index, _string_id_current, _animation_death_airborne) && is_biped && biped_is_airborne(unit_index);
	}
	if (damage->side_effect == _damage_side_effect_drain_shield && is_biped && TEST_FIELD_BIT((((s_biped_definition *)UNIT_DEFINITION_GET(unit))->biped.flags >> _biped_stun_on_shield_drain_bit) & 1))
	{
		biped_start_stun(unit_index);
	}
	bool ignore = false;
	bool limit_to_soft = false;
	bool force_hard = false;
	result->reaction_type = _unit_reaction_none;
	if ((event->flags & k_damage_no_reaction) || TEST_FIELD_BIT((damage->flags_low >> _hit_suppress_reaction_bit) & 1) ||
		TEST_FIELD_BIT((unit->state_flags >> _unit_ignore_reaction_bit) & 1))
	{
		ignore = true;
	}
	// Flying bipeds and vehicles normally take at most a soft flinch.
	// The second lookup fetches the header again after the possible stun.
	header = (s_object_header_datum const *)((byte *)g_object_headers->data + (unit_index & k_object_pool_index_mask) * sizeof(s_object_header_datum));
	dword type_bit = 1 << header->type;
	if (((type_bit & k_object_biped_flag) && ((s_biped_record *)UNIT_GET(unit_index))->physics_mode == _biped_physics_flying) ||
		(type_bit & k_object_vehicle_flag))
	{
		limit_to_soft = true;
	}
	else if ((damage_result_flags & k_damage_result_hard_reaction) || (damage_result_flags & k_damage_result_force_reaction))
	{
		force_hard = true;
	}
	else
	{
		if (unit->controlling_player != NONE)
		{
			limit_to_soft = true;
		}
		if (TEST_FIELD_BIT((unit_tag_record->unit.flags >> _unit_limit_flinch_bit) & 1) && !TEST_FIELD_BIT((damage->flags_low >> _hit_override_soft_limit_bit) & 1))
		{
			limit_to_soft = true;
		}
		if (TEST_FIELD_BIT((unit->state_flags >> _unit_aggressive_bit) & 1))
		{
			limit_to_soft = true;
		}
		if (unit->death_delay_ticks > 0)
		{
			limit_to_soft = true;
		}
	}
	// A hit can override the soft limit. Players, aggressive units and the campaign modifier still cap the flinch.
	if (damage->flags & k_hit_force_reaction)
	{
		force_hard = true;
	}
	if (!ignore)
	{
		result->reaction_type = unit_choose_damage_reaction(unit_index, fatal, strong, airborne_death, limit_to_soft, force_hard,
			unit->recent_shield_damage + result->shield_damage, unit->recent_body_damage + result->body_damage);
	}
}

// Looks up an animation function by name and returns true if it finds the value.
// The separate active output tells whether the function is active. Unit values are fractions and become
// active above zero. The primary weapon supplies its own values and active flags.
// @retail 0xc6b90
bool __stdcall unit_get_function_value(long unit_index, long name, real *function_value, bool *active)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool found = true;
	real result;

	// Read unit and seat values here. Two other names query the current weapon.
	switch (name)
	{
	case _unit_function_living:
		if (TEST_FIELD_BIT(unit->body_depleted) ||
			TEST_FIELD_BIT((unit->state_flags >> _unit_suppress_living_function_bit) & 1))
		{
			result = 0.0f;
		}
		else
		{
			result = 1.0f;
		}
		break;
	case _animation_mode_crouched:
		result = unit->crouch;
		break;
	case _unit_function_boost:
		result = unit_get_boost_fraction(unit_index);
		break;
	case _unit_function_open:
		result = vehicle_get_open_fraction(unit_index);
		break;
	case _unit_function_closed:
		result = 1.0f - vehicle_get_open_fraction(unit_index);
		break;
	case _unit_function_aim_speed:
		result = (byte)unit->aim_speed_fraction * (1.0f / k_unit_aim_speed_scale);
		break;
	case _unit_function_overlay_weight:
		result = unit->default_overlay_weight;
		break;
	case _unit_function_vertical_throttle:
		result = unit->throttle.k;
		break;
	case _unit_function_camouflage:
		result = unit->camouflage_strength;
		break;
	case _unit_function_driver_power:
		result = unit->seat_power[_driver_power];
		break;
	case _unit_function_gunner_power:
		result = unit->seat_power[_gunner_power];
		break;
	case _unit_function_driver_or_control:
		result = unit->driver_index != NONE || TEST_FIELD_BIT((unit->state_flags >> _unit_controlled_bit) & 1) ? 1.0f : 0.0f;
		break;
	case _unit_function_gunner:
		result = unit->gunner_index != NONE ? 1.0f : 0.0f;
		break;
	case _unit_function_flashlight:
		result = unit->flashlight_brightness;
		break;
	case _unit_function_horizontal_aim_speed:
		result = unit->horizontal_aim_speed_fraction * (1.0f / k_unit_aim_speed_scale);
		break;
	default:
		found = false;
		break;
	}
	// Clamp unit outputs here. The weapon computes its own active flag.
	if (found)
	{
		if (0.0f > result)
		{
			result = 0.0f;
		}
		else if (result > 1.0f)
		{
			result = 1.0f;
		}
		*function_value = result;
		*active = result > 0.0f;
	}
	else if (name == _unit_function_barrel_cycle || name == _unit_function_weapon_output)
	{
		long weapon_function_name;
		short slot_index;

		if (name == _unit_function_weapon_output)
		{
			weapon_function_name = _weapon_function_shot_charge_or_heat;
		}
		else
		{
			weapon_function_name = _unit_function_barrel_cycle;
		}
		slot_index = unit->primary_weapon_slot;
		if (slot_index != NONE && unit->weapon_object_indices[slot_index] != NONE)
		{
			found = weapon_get_function_value(unit->weapon_object_indices[slot_index], weapon_function_name, function_value, active);
		}
	}
	return found;
}

/* Tosses an item from the requested marker or a default. Scale multiplies the 22.5 degree maximum angle
   from aim and the speed added to the outermost parent's velocity. _unit_uncapped_toss_bit in the unit's
   rigid_body_flags bypasses the speed cap of 4. Failed wall clearance requests deletion in campaign except for
   client copies. */
// @retail 0xce6b0
void unit_toss_object(long unit_index, long marker_name, long object_index, real scale)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_object_common_datum *object = UNIT_GET(object_index);

	if (marker_name == NONE || marker_name == _string_id_none)
	{
		s_object_marker marker;

		marker_name = object_find_markers(unit_index, _marker_toss_default, &marker, 1, false) ? _marker_toss_default : _marker_toss_fallback;
	}
	object_attach_by_markers(unit_index, marker_name, object_index, _string_id_none);
	object_detach_from_parent(object_index);
	item_stand_upright(object_index);
	dword *seed = &g_random_seeds->deterministic_seed;
	// Round the randomized speed before scaling the throw.
	real speed = (real)(k_minimum_toss_speed + (k_maximum_toss_speed - k_minimum_toss_speed) * ((real)random_next(seed) * (1.0f / k_random_word_maximum_real)));
	object->linear_velocity = *g_real_math_zero_vector3d;
	object->angular_velocity = *g_real_math_zero_vector3d;
	// This starts as a random direction near the aim. The lines below give it speed and add the motion of the
	// unit's outermost parent.
	vector3f toss_velocity;
	random_vector_in_cone(seed, &unit->aim_direction, 0.0f, scale * k_unit_toss_cone, &toss_velocity);
	speed *= scale;
	toss_velocity.i *= speed;
	toss_velocity.j *= speed;
	toss_velocity.k *= speed;
	{
		vector3f root_velocity;

		object_root_read_velocities(unit_index, &root_velocity, NULL);
		toss_velocity.i = root_velocity.i + toss_velocity.i;
		toss_velocity.j = root_velocity.j + toss_velocity.j;
		toss_velocity.k = root_velocity.k + toss_velocity.k;
	}
	if (!TEST_FIELD_BIT((unit->rigid_body_flags >> _unit_uncapped_toss_bit) & 1))
	{
		real length_squared = toss_velocity.j * toss_velocity.j;
		length_squared += toss_velocity.k * toss_velocity.k;
		length_squared += toss_velocity.i * toss_velocity.i;

		if (length_squared > k_toss_speed_limit_squared)
		{
			real factor = k_toss_speed_limit / (real)sqrt(length_squared);

			toss_velocity.i *= factor;
			toss_velocity.j *= factor;
			toss_velocity.k *= factor;
		}
	}
	// The loose item ignores its thrower during its initial motion.
	((s_weapon_firing_view *)object)->ignore_object_index = unit_index;
	item_apply_impulse(&toss_velocity, object_index, false);
	{
		point3f point;

		if (!object_move_out_of_wall(object_index, object_get_center_of_mass(unit_index, &point), unit_index))
		{
			if (!simulation_object_is_client_copy(object_index) && g_current_game->game_mode == _game_mode_campaign_level)
			{
				object_request_deletion(object_index);
			}
		}
	}
}

// Handles the campaign player's light button. For players with timed camouflage, the button requests
// activation when camouflage is off and always flips the toggle bit. The timer ends camouflage and
// counts down recovery. For other players, the button toggles the flashlight, which fades in and out.
// @retail 0xc50a0
void unit_update_light_toggle(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	long player_index = unit->controlling_player;

	if (player_index == NONE || g_current_game->game_mode != _game_mode_campaign_level)
	{
		return;
	}
	// The light button starts camouflage when the player is out of a seat and camouflage is ready.
	if (PLAYER_DATUM_AT(player_index)->settings.representation_byte == _camouflage_representation || g_campaign_modifiers_active[_campaign_modifier_camouflage_for_players])
	{
		if ((byte)unit->input_buttons & k_unit_light_button)
		{
			if (unit->camouflage_state != _camouflage_on)
			{
				unit_camouflage_switch(unit_index, true);
			}
			unit->state_flags ^= k_unit_camouflage_toggle;
		}
		short timer = unit->camouflage_ticks;
		if (timer > 0)
		{
			unit->camouflage_ticks = --timer;
			if (timer == 0)
			{
				switch (unit->camouflage_state)
				{
				case _camouflage_on:
					unit_camouflage_switch(unit_index, false);
					break;
				case _camouflage_recovering:
					unit_play_toggle_sound(unit_index, _sound_camouflage_ready);
					unit->camouflage_state = _camouflage_ready;
					break;
				}
			}
		}
		return;
	}

	// Turning the flashlight on gives it time to light up before the global switch takes effect.
	if ((byte)unit->input_buttons & k_unit_light_button)
	{
		if (TEST_FIELD_BIT((unit->state_flags >> _unit_flashlight_bit) & 1))
		{
			unit_play_toggle_sound(unit_index, _sound_flashlight_off);
			bit_vector_set(&unit->state_flags, _unit_flashlight_bit, false);
		}
		else
		{
			unit_play_toggle_sound(unit_index, _sound_flashlight_on);
			bit_vector_set(&unit->state_flags, _unit_flashlight_bit, true);
			unit->flashlight_grace_time = k_light_grace_seconds;
		}
	}
	if (TEST_FIELD_BIT((unit->state_flags >> _unit_flashlight_bit) & 1))
	{
		if (unit->flashlight_grace_time > 0.0f)
		{
			unit->flashlight_grace_time -= g_game_time_globals->seconds_per_tick;
			if (0.0f >= unit->flashlight_grace_time)
			{
				unit->flashlight_grace_time = 0.0f;
			}
		}
		// Attachment or body depletion turns the light off even during the grace period.
		if (unit->parent_index != NONE || TEST_FIELD_BIT(unit->body_depleted) ||
			(!g_light_globals->is_switched_on && unit->flashlight_grace_time == 0.0f))
		{
			bit_vector_set(&unit->state_flags, _unit_flashlight_bit, false);
		}

		// Finish this tick of fade-in even if the switch just turned off.
		if (unit->flashlight_brightness != 1.0f)
		{
			unit->flashlight_brightness += 1.0f / (real)real_to_long(g_game_time_globals->ticks_per_second * k_light_fade_in_seconds);
			if (unit->flashlight_brightness > 1.0f)
			{
				unit->flashlight_brightness = 1.0f;
			}
		}
	}
	else if (unit->flashlight_brightness != 0.0f)
	{
		unit->flashlight_brightness -= 1.0f / (real)real_to_long(g_game_time_globals->ticks_per_second * k_light_fade_out_seconds);
		if (0.0f > unit->flashlight_brightness)
		{
			unit->flashlight_brightness = 0.0f;
		}
	}
}

// Chooses the driver and gunner for this unit and its children. Boarders can inherit their target seat's
// controls. An unseated child can serve as gunner, as can the parent if the unit allows it and has no AI actor.
// @retail 0xcc810
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index)
{
	s_unit_record *vehicle = UNIT_GET(vehicle_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(vehicle);
	long old_driver_index = vehicle->driver_index;

	vehicle->driver_index = NONE;
	vehicle->gunner_index = NONE;
	if (TEST_FIELD_BIT((definition->unit.flags >> _unit_parent_is_gunner_bit) & 1) && vehicle->parent_index != NONE && vehicle->actor_index == NONE &&
		(1 << ((s_object_header_datum *)g_object_headers->data)[vehicle->parent_index & k_object_pool_index_mask].type) & k_object_unit_mask)
	{
		vehicle->gunner_index = vehicle->parent_index;
	}
	// Consider ordinary riders on the first pass, boarders on the second and unseated children on both.
	for (long pass = _regular_seat_pass; pass < k_seat_pass_count; pass++)
	{
		s_unit_record *child;

		for (long child_index = vehicle->first_child_index; child_index != NONE; child_index = child->next_sibling_index)
		{
			child = UNIT_GET(child_index);
			if (!((1 << child->object_type) & k_object_unit_mask))
			{
				continue;
			}
			short seat_index = child->parent_seat_index;
			if (seat_index != NONE)
			{
				s_unit_seat_definition *seats = UNIT_SEATS((byte *)definition);
				s_unit_seat_definition *seat = &seats[seat_index];
				dword flags = seat->flag_bits;
				// A boarding seat may borrow both roles from its target.
				bool boarding = (flags >> _seat_boarding_bit) & 1;

				if (!boarding || TEST_FIELD_BIT((flags >> _seat_take_target_bit) & 1))
				{
					bool driver = (flags >> _seat_steer_bit) & 1;
					bool gunner = (flags >> _seat_controls_weapon_bit) & 1;
					bool assign;

					if (TEST_FIELD_BIT((flags >> _seat_player_gunner_bit) & 1) && child->controlling_player != NONE)
					{
						gunner = true;
					}
					if (pass == _regular_seat_pass)
					{
						assign = !boarding && !unit_action_active(child_index, _unit_request_vehicle_ejection);
					}
					else
					{
						assign = boarding && unit_action_active(child_index, _unit_request_vehicle_board);
					}
					if (boarding)
					{
						short target_seat_index = seat->boarding_target_seat;

						if (target_seat_index != NONE)
						{
							s_unit_seat_definition *target_seat = &seats[target_seat_index];

							if (TEST_FIELD_BIT(target_seat->flags.can_steer))
							{
								driver = true;
							}
							if (TEST_FIELD_BIT(target_seat->flags.controls_weapon))
							{
								gunner = true;
							}
						}
					}
					// A separate gunner can take over from a driver who also controls the weapon.
					if (assign)
					{
						if (driver && !TEST_FIELD_BIT((vehicle->state_flags >> _unit_controlled_bit) & 1) && vehicle->driver_index == NONE)
						{
							vehicle->driver_index = child_index;
							if (gunner && vehicle->gunner_index == NONE)
							{
								vehicle->gunner_index = child_index;
							}
						}
						else if (gunner && (vehicle->gunner_index == NONE || vehicle->gunner_index == vehicle->driver_index))
						{
							vehicle->gunner_index = child_index;
						}
					}
				}
			}
			else if (TEST_FIELD_BIT((((s_unit_definition *)UNIT_DEFINITION_GET(child))->unit.flags >> _unit_gun_for_parent_bit) & 1) &&
				(vehicle->gunner_index == NONE || vehicle->gunner_index == vehicle->driver_index))
			{
				vehicle->gunner_index = child_index;
			}
			vehicle_update_driver_and_gunner(child_index);
		}
	}
	// Only a change of driver needs to reach the AI.
	if (old_driver_index != vehicle->driver_index)
	{
		ai_vehicle_driver_changed(vehicle_index);
	}
}

/* Plans acceleration, coasting and braking to stop at the target angle. The offset is the current
   angle minus the target in radians. A positive speed_limit limits how long the turn speeds up
   but allows coasting above the limit. Zero means no limit. */
// @retail 0xc7300
void __stdcall unit_turn_motion_plan(real angle_offset, real velocity, real speed_limit, real acceleration, s_unit_turn_motion *motion)
{
	motion->position = angle_offset;
	motion->velocity = velocity;
	motion->done = (real)fabs(angle_offset) < k_unit_turn_tolerance && (real)fabs(velocity) < k_unit_turn_tolerance;
	if (motion->done)
	{
		motion->acceleration = 0.0f;
		motion->ramp_up_duration = 0.0f;
		motion->deceleration = 0.0f;
		motion->braking_duration = 0.0f;
		motion->coast_time = 0.0f;
		return;
	}
	// Choose the direction of the turn using half the braking distance.
	real stop_time = (real)fabs(velocity) / acceleration;
	bool positive_velocity = velocity > 0.0f;
	if (0.0f > (stop_time * 0.5f) * velocity * 0.5f + angle_offset)
	{
		unit_turn_motion_plan(0.0f - angle_offset, 0.0f - velocity, speed_limit, acceleration, motion);
		motion->position *= -1.0f;
		motion->velocity *= -1.0f;
		motion->acceleration *= -1.0f;
		motion->deceleration *= -1.0f;
		return;
	}
	// If normal braking would overshoot, brake just hard enough to stop at the goal.
	real stop_position = (velocity * 0.5f) * stop_time + angle_offset;
	if (0.0f > stop_position)
	{
		real deceleration = velocity * velocity / (angle_offset * 2.0f);

		motion->acceleration = 0.0f;
		motion->ramp_up_duration = 0.0f;
		motion->deceleration = deceleration;
		motion->braking_duration = 0.0f - velocity / deceleration;
		motion->coast_time = 0.0f;
		return;
	}
	// Find the uncapped acceleration time toward the target. Add any reversal time later.
	real uncapped_ramp_time;
	if (positive_velocity)
	{
		uncapped_ramp_time = (real)sqrt(stop_position / acceleration);
	}
	else
	{
		real a = 0.0f - acceleration;
		real b = velocity * 2.0f;
		real discriminant = b * b - a * stop_position * 4.0f;
		real first = (0.0f - b - (real)sqrt(discriminant)) / (a * 2.0f);
		real second = ((real)sqrt(discriminant) - b) / (a * 2.0f);

		if (first >= 0.0f && (0.0f > second || second > first))
		{
			uncapped_ramp_time = first;
		}
		else
		{
			uncapped_ramp_time = 0.0f > second ? 0.0f : second;
		}
	}
	real ramp_time;
	// A speed cap can force a stretch of constant speed between acceleration and braking.
	if (speed_limit > 0.0f)
	{
		real limit_time = positive_velocity ? speed_limit / acceleration : (velocity + speed_limit) / acceleration;

		if (0.0f > limit_time)
		{
			limit_time = 0.0f;
		}
		if (uncapped_ramp_time > limit_time)
		{
			ramp_time = limit_time;
		}
		else
		{
			ramp_time = uncapped_ramp_time;
		}
	}
	else
	{
		ramp_time = uncapped_ramp_time;
	}
	motion->acceleration = 0.0f - acceleration;
	motion->deceleration = acceleration;
	if (positive_velocity)
	{
		motion->ramp_up_duration = ramp_time + stop_time;
		motion->braking_duration = ramp_time;
	}
	else
	{
		motion->ramp_up_duration = ramp_time;
		motion->braking_duration = ramp_time + stop_time;
	}
	// Cover any distance lost to the speed limit by coasting.
	real coast;
	if (uncapped_ramp_time > ramp_time)
	{
		real coast_velocity = motion->acceleration * motion->ramp_up_duration + velocity;

		coast = ((uncapped_ramp_time - ramp_time) * coast_velocity * 2.0f - (uncapped_ramp_time - ramp_time) * (uncapped_ramp_time - ramp_time) * acceleration) / coast_velocity;
	}
	else
	{
		coast = 0.0f;
	}
	motion->coast_time = coast;
}

/* Searches near position or the object's current location for a spot where its body fits and requests a move.
   Tries up to three times, doubling the radius on failure. Returns true on search success even if placement fails.
   allow_downward includes directions below the target. If ignore_index names a root object, the search
   checks a ray for a player from that object's center of mass toward the candidate body origin plus
   the current offset from the object origin to its center of mass.
   With physics off, requests a move to the supplied position, copies it to result if requested and returns false. */
// @retail 0xc5460
bool __stdcall object_move_to_clear_spot(long object_index, long ignore_index, point3f const *position, point3f *result,
	real minimum_radius, real radius, bool allow_downward)
{
	s_object_header_datum const *header = (s_object_header_datum *)g_object_headers->data + (object_index & k_object_pool_index_mask);
	// The clearance test reads controlling_player through the unit layout even for other object kinds.
	s_unit_record *object = (s_unit_record *)header->object;
	bool search_succeeded = false;

	if (g_physlib_components_enabled)
	{
		// An object with no assigned cluster may need a temporary physics component for the test.
		bool had_no_cluster = header->cluster_index == NONE;
		bool had_component = object->physlib_component_index != NONE;
		if (had_no_cluster && !had_component)
		{
			object->physlib_component_index = physlib_component_new(object_index);
			physlib_component_build_for_object(object->physlib_component_index);
		}
		if (object->parent_index == NONE && object->physlib_component_index != NONE)
		{
			s_physlib_component *component = physlib_component_get(object->physlib_component_index);
			long rigid_body_index = physlib_component_main_rigid_body_index_get(component);

			if (rigid_body_index != NONE)
			{
				s_location location;
				point3f object_world_position; // a successful search puts the clear spot here
				point3f target;
				vector3f offset;
				point3f *root_point = 0;
				long root_index = NONE;
				point3f root_center_of_mass;

				// The search adds the object's center of mass offset to the body origin to test for solid matter.
				object_get_world_position(object_index, &object_world_position);
				object_get_center_of_mass(object_index, &target);
				offset.i = target.x - object_world_position.x;
				offset.j = target.y - object_world_position.y;
				offset.k = target.z - object_world_position.z;
				target = position ? *position : object_world_position;
				if (object->controlling_player != NONE && ignore_index != NONE && ignore_index == object_get_root(ignore_index))
				{
					root_index = ignore_index;
					root_point = object_get_center_of_mass(ignore_index, &root_center_of_mass);
				}
				// Widen the search after each failed placement.
				for (short attempt = 0; attempt < k_unit_clearance_attempts; attempt++)
				{
					if (component->physlib_component_find_clear_position(&object_world_position, rigid_body_index,
						header->type != _object_kind_biped ? _collision_layer_vehicle : _collision_layer_biped,
						&target, &offset, &location, minimum_radius, radius, allow_downward, root_point, root_index))
					{
						if (result)
						{
							*result = object_world_position;
						}
						search_succeeded = true;
						break;
					}
					radius *= 2.0f;
				}
				// Discard the temporary component if the object still has no cluster.
				if (had_no_cluster && !had_component)
				{
					if (header->cluster_index == NONE)
					{
						physlib_component_delete(object->physlib_component_index);
						object->physlib_component_index = NONE;
					}
					else if (TEST_FIELD_BIT((object->rigid_body_flags >> _unit_physics_active_bit) & 1))
					{
						physlib_component_add_to_world(physlib_component_get(object->physlib_component_index));
					}
				}
				if (search_succeeded)
				{
					object_set_position_and_axes(object_index, &object_world_position, NULL, NULL, &location, false);
					object_set_physics_at_rest(object_index, false);
				}
			}
		}
	}
	else if (position)
	{
		object_set_position_and_axes(object_index, position, NULL, NULL, NULL, false);
		if (result)
		{
			*result = *position;
		}
	}
	return search_succeeded;
}

static void unit_direction_from_angles(vector3f *direction, unrounded_real yaw, unrounded_real pitch);
static void unit_vector_from_frame(vector3f *out, transform4x3f const *frame, vector3f const *vector);
static void unit_vector_to_frame(vector3f *out, transform4x3f const *frame, vector3f const *vector);

/* Returns the angle of a vector above the horizontal plane in radians. */
static __forceinline real unit_vector_pitch(vector3f const *vector)
{
	return (real)atan2(vector->k, sqrt(vector->j * vector->j + vector->i * vector->i));
}

/* Clamps a direction to the animation's yaw and pitch limits and returns true if it changes the direction.
   Aim is relative to the unit's facing. With looking set, look is relative to the unit's aim. */
// @retail 0xcba50
bool __stdcall unit_clamp_aim_direction(long unit_index, vector3f *direction, bool looking)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_animation_control const *control = (s_unit_animation_control const *)((byte *)unit + unit->animation_control_offset);
	bool clamped = false;
	bool enabled;
	real const *limits;

	// The two bits (look_limits_on and aim_limits_on) are read through a byte to match the original's code.
	if (looking)
	{
		enabled = (*(byte const *)control >> _look_limits_bit) & 1;
		limits = control->look_angle_limits;
	}
	else
	{
		enabled = (*(byte const *)control >> _aim_limits_bit) & 1;
		limits = control->aim_angle_limits;
	}
	// Measure look relative to aim. Aim itself uses the object's facing.
	if (enabled)
	{
		vector3f up;
		vector3f forward;

		object_get_facing_in_world(unit_index, &forward, &up);
		if (looking)
		{
			vector3f left;

			forward = unit->aim_direction;
			cross3f(&up, &forward, &left);
			cross3f(&forward, &left, &up);
			if (vector3f_normalize_get_length(&up) == 0.0f)
			{
				vector3f_normalize_get_length(vector3f_get_any_perpendicular(&forward, &up));
			}
		}
		transform4x3f matrix;
		matrix4x3_from_position_and_axes(&matrix, g_real_math_origin3d, &forward, &up);
		unit_vector_to_frame(&forward, &matrix, direction);
		vector2f angles; /* the yaw in i, the pitch in j */

		angles.i = (real)atan2(forward.j, forward.i);
		angles.j = unit_vector_pitch(&forward);

		// Clamp yaw and pitch independently in that frame.
		if (limits[_aim_limit_right] > angles.i)
		{
			angles.i = limits[_aim_limit_right];
			clamped = true;
		}
		else if (angles.i > limits[_aim_limit_left])
		{
			angles.i = limits[_aim_limit_left];
			clamped = true;
		}
		if (limits[_aim_limit_down] > angles.j)
		{
			angles.j = limits[_aim_limit_down];
			clamped = true;
		}
		else if (angles.j > limits[_aim_limit_up])
		{
			angles.j = limits[_aim_limit_up];
			clamped = true;
		}
		// Only a clipped direction needs to be rebuilt.
		if (clamped)
		{
			// The original's code turns the direction into the world before it rounds it for the first time. The PC version
			// has to be told to do the same.
			PORT_ONLY(unit_direction_from_frame_angles(direction, &matrix, &angles); return true;)
			vector3f clamped_direction;

			unit_direction_from_angles(&clamped_direction, angles.i, angles.j);
			unit_vector_from_frame(direction, &matrix, &clamped_direction);
		}
	}
	return clamped;
}

/* Adjusts the shot's starting point and optionally gives the root object's velocity. use_aim supplies
   the unit's aim, project moves the point onto the aim line through the eyes and offsets move it forward,
   left and up. clip moves the point back toward the eyes if a wall blocks the shot. */
// @retail 0xc8290
void __stdcall unit_get_aim_origin(long unit_index, point3f *point, vector3f *aim, vector3f *velocity, real const *offsets,
	bool project, bool use_aim, bool clip)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	point3f eye_position;

	if (project || clip)
	{
		unit_get_eye_position(unit_index, &eye_position);
	}
	if (use_aim)
	{
		*aim = unit->aim_direction;
	}
	// For a unit aim vector, projection preserves the muzzle's forward distance from the eyes.
	// The vector operations use the three coordinates of a point as vector components.
	if (project)
	{
		vector3f offset;

		vector3d_from_points3d(&eye_position, point, &offset);
		vector3f_add_scaled((vector3f const *)&eye_position, aim, dot3f(aim, &offset), (vector3f *)point);
	}
	// Barrel offsets follow the shot direction. Near vertical, use world left.
	if (offsets)
	{
		vector3f left;
		vector3f up;

		cross3f_staged(g_real_math_up3d, aim, &left);
		if (vector3f_normalize_get_length(&left) == 0.0f)
		{
			left = *g_real_math_left3d;
		}
		cross3f_staged(aim, &left, &up);
		vector3f_normalize_get_length(&up);
		vector3f_add_scaled((vector3f const *)point, aim, offsets[0], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &left, offsets[1], (vector3f *)point);
		vector3f_add_scaled((vector3f const *)point, &up, offsets[2], (vector3f *)point);
	}
	// A wall can move the shot's origin back toward the eyes.
	if (clip)
	{
		point3f clipped;
		long ignore_index = object_get_controlling_parent(unit_index);

		if (collision_move_point_until_blocked(&eye_position, point, ignore_index, NONE, &clipped))
		{
			*point = clipped;
		}
	}
	// The outermost parent supplies the motion a shot can inherit.
	long root_index = NONE;
	for (long index = unit_index; index != NONE; index = UNIT_GET(index)->parent_index)
	{
		root_index = index;
	}
	object_root_read_velocities(root_index, velocity, NULL);
}

/* Computes this tick's movement direction by rotating the actor's heading or world forward by the new
   wander angle. Random changes in turn rate favor turning back near 45 degrees from the actor's heading
   or slowing down near one turn per second. Far beyond either limit, the correction takes a full step. */
// @retail 0xd0080
void unit_get_wander_direction(long unit_index, vector3f *direction)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	bool from_actor = false;

	if (unit->actor_index != NONE && actor_get_movement_direction(unit->actor_index, direction))
	{
		from_actor = true;
	}
	else
	{
		*direction = *g_real_math_forward3d;
	}
	// Without an actor heading, the wander angle has no preferred direction.
	real positive_step_scale = 1.0f;
	real negative_step_scale = 1.0f;
	if (from_actor)
	{
		real margin_to_upper_angle = k_unit_eighth_turn - unit->wander_angle;
		real margin_to_lower_angle = unit->wander_angle + k_unit_eighth_turn;

		positive_step_scale = MIN(positive_step_scale, margin_to_upper_angle * k_wander_angle_scale);
		negative_step_scale = MIN(negative_step_scale, margin_to_lower_angle * k_wander_angle_scale);
	}
	real margin_to_upper_rate = k_unit_full_turn - unit->wander_turn_rate;
	real margin_to_lower_rate = unit->wander_turn_rate + k_unit_full_turn;

	positive_step_scale = MIN(positive_step_scale, margin_to_upper_rate * k_wander_turn_rate_scale);
	negative_step_scale = MIN(negative_step_scale, margin_to_lower_rate * k_wander_turn_rate_scale);
	// The tighter limit biases the next change in turn rate.
	real turn_rate_change;
	if (negative_step_scale > positive_step_scale)
	{
		if (-1.0f > positive_step_scale)
		{
			turn_rate_change = -k_wander_turn_rate_step;
		}
		else
		{
			turn_rate_change = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, -k_wander_turn_rate_step, MIN(1.0f, positive_step_scale) * k_wander_turn_rate_step);
		}
	}
	else if (-1.0f > negative_step_scale)
	{
		turn_rate_change = k_wander_turn_rate_step;
	}
	else
	{
		turn_rate_change = random_real_between(&g_random_seeds->deterministic_seed, __FILE__, __LINE__, MIN(1.0f, negative_step_scale) * -k_wander_turn_rate_step, k_wander_turn_rate_step);
	}
	// The wander angle wraps at half a turn in either direction.
	real turn_rate = unit->wander_turn_rate + turn_rate_change;
	unit->wander_turn_rate = turn_rate;
	unit->wander_angle += g_game_time_globals->seconds_per_tick * turn_rate;
	if (-k_unit_half_turn > unit->wander_angle)
	{
		unit->wander_angle += k_unit_full_turn;
	}
	else if (unit->wander_angle > k_unit_half_turn)
	{
		unit->wander_angle -= k_unit_full_turn;
	}
	real sine = (real)sin(unit->wander_angle);
	real cosine = (real)cos(unit->wander_angle);

	rotate_direction(direction, g_real_math_up3d, sine, cosine);
}

/* Finds the best seat for the unit on the vehicle and its attached parts. A seat must be in reach, have an entry
   animation and admit the unit. For a player, one that a friendly actor holds counts too, with the lowest rank.
   A seat replaces the caller's choice if its rank is higher or its distance shorter.
   The caller starts with *seat_index = NONE and *driver_seat = false. The distance is that of the nearer of the
   seat's marker and its animation's start. While a driver's seat leads, other seats count as 1.5 times as far.
   Seats after the first 64 are left out. */
// @retail 0xc8bb0
void unit_find_best_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index, short *priority,
	real *distance, bool *driver_seat)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_record *vehicle = UNIT_GET(vehicle_index);
	s_object_seat seats[k_unit_seat_search_limit];
	short count = 0;

	// Skip a dead unit's own seats but still visit its model variant children.
	unit_collect_seats(vehicle_index, seats, &count, k_unit_seat_search_limit);
	if (unit->controlling_player != NONE && TEST_FIELD_BIT((vehicle->state_flags >> _unit_block_player_entry_bit) & 1))
	{
		return;
	}
	short entry_count = count;
	for (short i = 0; i < entry_count; i++)
	{
		s_object_seat *entry = &seats[i];
		long candidate_index = entry->object_index;
		s_unit_record *candidate = UNIT_GET(candidate_index);

		if (unit->controlling_player != NONE && TEST_FIELD_BIT((candidate->state_flags >> _unit_block_player_entry_bit) & 1))
		{
			continue;
		}
		s_unit_seat_definition *definition = entry->definition;
		short seat = entry->seat_index;
		if (!(unit->controlling_player == NONE && !TEST_FIELD_BIT((definition->flag_bits >> _seat_exclude_nonplayers_bit) & 1) ||
			unit->controlling_player != NONE && !TEST_FIELD_BIT((definition->flag_bits >> _seat_exclude_players_bit) & 1)))
		{
			continue;
		}
		// Check reach before sampling where the entry animation would start.
		if (!vehicle_seat_is_in_reach(candidate_index, unit_index, seat))
		{
			continue;
		}
		point3f marker_position;
		point3f entry_position;
		if (unit_choose_seat_entry_animation(unit_index, seat, candidate_index, (long)&marker_position, (long)&entry_position) == NONE)
		{
			continue;
		}

		// Measure from the rider to both possible approach points.
		real dx = unit->bounds_center.x - entry_position.x;
		real dy = unit->bounds_center.y - entry_position.y;
		real dz = unit->bounds_center.z - entry_position.z;
		real entry_distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
		dx = unit->bounds_center.x - marker_position.x;
		dy = unit->bounds_center.y - marker_position.y;
		dz = unit->bounds_center.z - marker_position.z;
		real marker_distance = (real)sqrt(dz * dz + dy * dy + dx * dx);
		real nearest = entry_distance > marker_distance ? marker_distance : entry_distance;

		if (TEST_FIELD_BIT((definition->flag_bits >> _seat_requires_driver_bit) & 1) && candidate->driver_index == NONE)
		{
			continue;
		}
		long label = definition->label;
		if (label == NONE || !animation_can_request_mode(UNIT_ANIMATION_STATE(UNIT_GET(unit_index)), label))
		{
			continue;
		}
		long blocker_index = NONE;
		// A player can rank a friendly actor's seat even if entry fails.
		bool boarding_seat = false;
		short rank;
		if (vehicle_seat_can_take_unit(unit_index, candidate_index, seat, &blocker_index, &boarding_seat))
		{
			rank = boarding_seat ? _seat_rank_boarding : _seat_rank_available;
		}
		else
		{
			if (blocker_index == NONE)
			{
				continue;
			}
			s_unit_record *blocker = UNIT_GET(blocker_index);
			if (blocker->actor_index == NONE || !ai_unit_is_friendly_player(unit_index, blocker->actor_index, 0))
			{
				continue;
			}
			rank = _seat_rank_friendly_occupant;
		}
		if (rank <= _seat_rank_none)
		{
			continue;
		}

		// A closer seat can beat a higher rank. Give the current driver seat a distance advantage.
		bool driver = TEST_FIELD_BIT((definition->flag_bits >> _seat_steer_bit) & 1);
		real scale = 1.0f;
		if (*driver_seat && !driver)
		{
			scale = k_non_driver_distance_scale;
		}
		if (*seat_index == NONE || rank > *priority || *distance > scale * nearest)
		{
			*object_index = candidate_index;
			*seat_index = seat;
			*priority = rank;
			*distance = nearest;
			*driver_seat = driver;
		}
	}
}

// The unit's list of attackers, reached by its byte offset to match the original's code.
#define UNIT_DAMAGE_SOURCES(unit) ((s_unit_damage_source *)((byte *)(unit) + offsetof(s_unit_record, damage_sources)))

/* Records damage by attacker and updates the recent enemy kill count. A hit adds to every entry that
   matches the player or object. For a new attacker in a full list, keep the first entry with the largest
   total and replace the oldest of the others.
   A fatal hit counts only if the attacker's team is known and hostile to the victim. Try the player's
   current unit first, then the source object if it is a unit. For _damage_category_driver_credit, give its driver
   credit if present. For other categories, give its gunner credit if present. Otherwise keep the unit
   itself. The unit that gets credit must still be alive. Its count starts over after a gap of more than
   four seconds. */
// @retail 0xca700
void __stdcall unit_remember_attacker(long unit_index, real amount, short damage_category, bool was_fatal, long attacker_player_index, short attacker_team,
	long attacker_object_index, byte damage_code)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	long now = g_game_time_globals->game_time;
	bool found = false;

	// Add the hit to every slot matching the player or object.
	for (long i = 0; i < k_unit_damage_source_count; i++)
	{
		if ((attacker_player_index != NONE && UNIT_DAMAGE_SOURCES(unit)[i].player_index == attacker_player_index) ||
			(attacker_object_index != NONE && UNIT_DAMAGE_SOURCES(unit)[i].object_index == attacker_object_index))
		{
			s_unit_damage_source *source = &UNIT_DAMAGE_SOURCES(unit)[i];
			real total = amount;

			total += source->amount;
			source->amount = total;
			UNIT_DAMAGE_SOURCES(unit)[i].time = now;
			unit->damage_codes[i] = damage_code;
			found = true;
		}
	}
	if (!found)
	{
		short slot = NONE;

		for (long i = 0; i < k_unit_damage_source_count; i++)
		{
			if (UNIT_DAMAGE_SOURCES(unit)[i].time == NONE)
			{
				slot = (short)i;
				break;
			}
		}
		if (slot == NONE)
		{
			short largest = 0;

			// Protect the largest contributor when making room for a new attacker.
			for (long i = 1; i < k_unit_damage_source_count; i++)
			{
				if (UNIT_DAMAGE_SOURCES(unit)[i].amount > UNIT_DAMAGE_SOURCES(unit)[largest].amount)
				{
					largest = (short)i;
				}
			}
			slot = NONE;
			for (long i = 0; i < k_unit_damage_source_count; i++)
			{
				if (i != largest && (slot == NONE || (dword)UNIT_DAMAGE_SOURCES(unit)[i].time < (dword)UNIT_DAMAGE_SOURCES(unit)[slot].time))
				{
					slot = (short)i;
				}
			}
		}
		UNIT_DAMAGE_SOURCES(unit)[slot].object_index = attacker_object_index;
		UNIT_DAMAGE_SOURCES(unit)[slot].player_index = attacker_player_index;
		UNIT_DAMAGE_SOURCES(unit)[slot].amount = amount;
		UNIT_DAMAGE_SOURCES(unit)[slot].time = now;
		unit->damage_codes[slot] = damage_code;
	}
	// Only hostile kills advance the attacker's kill count.
	if (!was_fatal || attacker_team == NONE || !game_is_team_hostile(unit->team, attacker_team))
	{
		return;
	}
	long responsible_index = NONE;
	s_unit_record *responsible = 0;
	s_player_datum *player = (s_player_datum *)datum_get_inlined(g_player_records, attacker_player_index);
	if (player && player->unit_index != NONE)
	{
		responsible_index = player->unit_index;
		responsible = UNIT_GET(player->unit_index);
	}
	if (!responsible)
	{
		responsible_index = attacker_object_index;
		responsible = (s_unit_record *)object_try_get(attacker_object_index, k_object_unit_mask);
		if (!responsible)
		{
			return;
		}
	}
	if (damage_category == _damage_category_driver_credit)
	{
		if (responsible->driver_index != NONE)
		{
			responsible_index = responsible->driver_index;
			responsible = UNIT_GET(responsible->driver_index);
		}
	}
	else if (responsible->gunner_index != NONE)
	{
		responsible_index = responsible->gunner_index;
		responsible = UNIT_GET(responsible->gunner_index);
	}
	if (TEST_FIELD_BIT(responsible->body_depleted))
	{
		return;
	}
	long last = responsible->last_enemy_kill_time;
	now = g_game_time_globals->game_time;
	if (last == NONE || (now - last) * g_game_time_globals->seconds_per_tick > k_enemy_kill_gap_seconds)
	{
		responsible->recent_enemy_kill_count = 0;
	}
	responsible->recent_enemy_kill_count++;
	responsible->last_enemy_kill_time = now;
	/* With AI active, the count resets at five kills for players and three for other units. */
	if (g_ai_shared_state->active &&
		responsible->recent_enemy_kill_count >= (short)(UNIT_GET(responsible_index)->controlling_player != NONE ? k_player_enemy_kill_limit : k_nonplayer_enemy_kill_limit))
	{
		responsible->recent_enemy_kill_count = 0;
	}
}

// Measures local acceleration and sets flags that can block actions or make a rider exit.
// Riders use the parent's position and the seat marker's axes. Limits use the current sample.
// Animations use the smoothed value, with skipped samples counting as zero.
// @retail 0xce0c0
void unit_update_ride_acceleration(long unit_index)
{
	s_unit_record *unit = unit_at_masked_index(unit_index);
	transform4x3f matrix;
	s_unit_seat_acceleration acceleration_settings;

	bit_vector_set(&unit->state_flags, _unit_ride_unseats_rider_bit, false);
	bit_vector_set(&unit->state_flags, _unit_ride_blocks_actions_bit, false);
	bool skip_sample = TEST_FIELD_BIT(unit->body_depleted) &&
		(unit_at_masked_index(unit_index)->object_type != _object_kind_biped || !biped_is_airborne(unit_index));
	if (unit_get_acceleration_frame(unit_index, &matrix, &acceleration_settings) && !skip_sample)
	{
		real ticks_per_second = g_game_time_globals->ticks_per_second;
		vector3f velocity;
		vector3f acceleration;
		vector3f left;

		// Take two differences of world position, then project onto the frame axes.
		cross3f_staged(&matrix.up, &matrix.forward, &left);
		velocity.i = (matrix.position.x - unit->previous_ride_position.x) * ticks_per_second;
		velocity.j = (matrix.position.y - unit->previous_ride_position.y) * ticks_per_second;
		velocity.k = (matrix.position.z - unit->previous_ride_position.z) * ticks_per_second;
		acceleration.i = (velocity.i - unit->previous_ride_velocity.i) * ticks_per_second;
		acceleration.j = (velocity.j - unit->previous_ride_velocity.j) * ticks_per_second;
		acceleration.k = (velocity.k - unit->previous_ride_velocity.k) * ticks_per_second;
		unit->local_ride_acceleration.i = dot3f(&matrix.forward, &acceleration) * acceleration_settings.axis_scale.i;
		unit->local_ride_acceleration.j = dot3f(&left, &acceleration) * acceleration_settings.axis_scale.j;
		unit->local_ride_acceleration.k = dot3f(&matrix.up, &acceleration) * acceleration_settings.axis_scale.k;

		// Any axis can trigger either limit. In multiplayer, distributed clients skip the exit test.
		real forward = (real)fabs(unit->local_ride_acceleration.i);
		real sideways = (real)fabs(unit->local_ride_acceleration.j);
		real vertical = (real)fabs(unit->local_ride_acceleration.k);
		real limit = acceleration_settings.action_limit;

		if (limit > 0.0f && (forward > limit || sideways > limit || vertical > limit))
		{
			bit_vector_set(&unit->state_flags, _unit_ride_blocks_actions_bit, true);
		}
		limit = acceleration_settings.attach_limit;
		if (limit > 0.0f && unit->parent_index != NONE && unit->parent_seat_index != NONE &&
			(g_current_game->game_mode != _game_mode_multiplayer || !game_is_distributed_client()) &&
			(forward > limit || sideways > limit || vertical > limit))
		{
			bit_vector_set(&unit->state_flags, _unit_ride_unseats_rider_bit, true);
		}
		unit->previous_ride_position = matrix.position;
		unit->previous_ride_velocity = velocity;
	}
	else
	{
		unit->local_ride_acceleration.k = 0.0f;
		unit->local_ride_acceleration.j = 0.0f;
		unit->local_ride_acceleration.i = 0.0f;
	}

	// Reduce the weight of the current sample only when requested.
	real previous_weight = k_ride_previous_weight;
	real sample_weight = k_ride_sample_weight;
	if (TEST_FIELD_BIT((unit->state_flags >> _unit_smooth_acceleration_bit) & 1))
	{
		previous_weight = k_ride_smoothed_previous_weight;
		sample_weight = k_ride_smoothed_sample_weight;
		bit_vector_set(&unit->state_flags, _unit_smooth_acceleration_bit, false);
	}
	unit->smoothed_ride_acceleration.i = unit->smoothed_ride_acceleration.i * previous_weight + unit->local_ride_acceleration.i * sample_weight;
	unit->smoothed_ride_acceleration.j = sample_weight * unit->local_ride_acceleration.j + previous_weight * unit->smoothed_ride_acceleration.j;
	unit->smoothed_ride_acceleration.k = unit->smoothed_ride_acceleration.k * previous_weight + unit->local_ride_acceleration.k * sample_weight;
}

// Applies area damage for a landing, a flurry of blows or a melee strike. Distributed clients skip it.
// A blocked melee marker moves the blast to the unit's bounds center.
// @retail 0xcf040
void unit_cause_area_damage(long unit_index, short type)
{
	// The simulation mode is read through a volatile char to match the original's code.
	char mode = *(char volatile *)&g_current_game->simulation_mode;

	if (mode == _simulation_distributed_client)
	{
		return;
	}
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	long damage_definition_index;

	// A boarding seat can override the actor's choice of melee damage.
	switch (type)
	{
	case _area_damage_landing:
		damage_definition_index = definition->unit.boarding_melee.landing_melee_damage.tag_index;
		break;
	case _area_damage_flurry:
		damage_definition_index = definition->unit.boarding_melee.flurry_melee_damage.tag_index;
		break;
	default:
		damage_definition_index = definition->unit.melee_damage.tag_index;
		if (unit->actor_index != NONE)
		{
			// The actor's weapon settings can override the unit's melee damage.
			s_character_weapon_settings *actor_weapon_settings =
				(s_character_weapon_settings *)actor_get_current_weapon_settings(unit->actor_index);

			if (actor_weapon_settings && actor_weapon_settings->melee_damage_index != NONE)
			{
				damage_definition_index = actor_weapon_settings->melee_damage_index;
			}
		}
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_seat_definition *seat =
				&UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index];

			if (TEST_FIELD_BIT((seat->flag_bits >> _seat_boarding_bit) & 1))
			{
				damage_definition_index = definition->unit.boarding_melee.boarding_melee_damage.tag_index;
			}
		}
		else
		{
			long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->primary_weapon_slot);

			if (weapon_index != NONE)
			{
				s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index));

				if (TEST_FIELD_BIT((weapon_tag_record->flags >> _weapon_override_melee_damage_bit) & 1))
				{
					damage_definition_index = weapon_tag_record->melee_damage_index;
				}
			}
		}
		break;
	}
	if (damage_definition_index == NONE)
	{
		return;
	}
	// Even a blocked marker sets the cone direction. Damage distances start at the bounds center.
	vector3f forward = unit->forward;
	point3f point;
	switch (type)
	{
	case _area_damage_landing:
		object_get_world_position(unit_index, &point);
		point.x += g_real_math_up3d->i * k_landing_origin_lift;
		point.y += g_real_math_up3d->j * k_landing_origin_lift;
		point.z += g_real_math_up3d->k * k_landing_origin_lift;
		break;
	case _area_damage_melee:
	{
		s_object_marker marker;

		if (object_find_markers(unit_index, _animation_melee, &marker, 1, false) == 1)
		{
			s_collision_test_result collision;

			point = marker.matrix.position;
			forward = marker.matrix.forward;
			collision.material_type = NONE;
			if (collision_trace_between_points((k_collision_shot_mask | k_collision_any_hit_flag), &unit->bounds_center, &point, unit_index, NONE,
				&collision))
			{
				point = unit->bounds_center;
			}
			break;
		}
	}
	/* fall through */
	default:
		point = unit->bounds_center;
		break;
	}
	{
		s_damage_event damage;

		damage.material_index = NONE;
		damage_event_initialize(&damage, damage_definition_index);
		object_get_root_location(unit_index, &damage.location);
		object_get_damage_owner(unit_index, &damage.owner);
		damage.position = point;
		damage.origin = unit->bounds_center;
		/* stored through a byte, because the field can be a bool */
		*(byte *)&damage.damage_kind = _damage_melee_ordinary;
		damage.ignored_object_index = unit_index;
		damage.cone_direction = forward;
		// The blast search prefers a player unit for the sound's material, even if cover blocked the damage.
		long material_source_index = damage_apply_in_radius(&damage, unit_index);
		if (material_source_index != NONE)
		{
			short material_type;

			damage.material_index = *object_resolve_damage_material(material_source_index, &material_type);
		}
		// Read together with the next field to match the original's code. The casts below keep the material alone.
		long material_index = *(long *)&damage.material_index;
		if (global_material_get_by_index(c_surface_material_index((short)material_index)))
		{
			unit_play_melee_impact_sounds(unit_index, damage_definition_index, c_surface_material_index((short)material_index), &point, g_real_math_up3d);
		}
	}
}

/* Returns true if the unit can enter the seat. Checks seat access, occupancy and weapon restrictions. Outside
   multiplayer, an enemy aboard rules out ordinary seats. Players need a clear line to the vehicle's root.
   Even on refusal, the optional outputs report the occupant or NONE and whether this is a boarding seat. */
// @retail 0xc92c0
bool __stdcall vehicle_seat_can_take_unit(long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *is_boarding_seat)
{
	s_unit_record *vehicle = UNIT_GET(vehicle_index);
	s_unit_seat_definition *seat = &UNIT_SEATS(UNIT_DEFINITION_GET(vehicle))[seat_index];
	s_unit_record *unit = UNIT_GET(unit_index);
	bool occupied = false;
	long occupant_index = NONE;
	bool result = true;
	bool boarding_seat = TEST_FIELD_BIT((seat->flag_bits >> _seat_boarding_bit) & 1);
	long target_seat_index = boarding_seat ? seat->boarding_target_seat : NONE;
	bool target_occupant_hostile = false;
	bool target_seat_being_boarded = false;
	bool enemy_aboard = false;

	if (unit_index == vehicle_index)
	{
		result = false;
	}
	if (unit->controlling_player != NONE && TEST_FIELD_BIT((vehicle->state_flags >> _unit_block_player_entry_bit) & 1))
	{
		result = false;
	}
	if (unit->controlling_player == NONE && TEST_FIELD_BIT((seat->flag_bits >> _seat_exclude_nonplayers_bit) & 1))
	{
		result = false;
	}
	if (unit->controlling_player != NONE && TEST_FIELD_BIT((seat->flag_bits >> _seat_exclude_players_bit) & 1))
	{
		result = false;
	}
	// Find the occupant and enemies aboard. Only units without AI actors check for a competing boarder.
	s_object_child_iterator iterator;
	unit_rider_iterator_begin(&iterator, vehicle_index);
	while (unit_rider_iterator_next(&iterator))
	{
		s_unit_record *rider = UNIT_GET(iterator.child_index);

		if (iterator.parent_seat_index == seat_index && iterator.parent_index == vehicle_index)
		{
			occupied = true;
			occupant_index = iterator.child_index;
		}
		else if (boarding_seat && rider->parent_seat_index == target_seat_index && iterator.parent_index == vehicle_index)
		{
			if (!game_is_team_hostile(unit->team, rider->team))
			{
				target_occupant_hostile = false;
			}
			else
			{
				target_occupant_hostile = true;
				target_seat_being_boarded = unit->actor_index == NONE &&
					vehicle_seat_is_being_boarded(vehicle_index, (short)target_seat_index);
			}
		}
		else if (rider->parent_seat_index != NONE && unit->team != NONE &&
			game_is_team_hostile(unit->team, rider->team))
		{
			enemy_aboard = true;
		}
	}
	// Either hand can carry a weapon that rules out driving or gunning.
	s_record_pool *unit_pool = g_object_headers;

	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		short index = ((s_unit_header *)unit_pool->data)[unit_index & k_object_pool_index_mask].unit->current_slots[hand];

		if (index != NONE)
		{
			long weapon_index = ((s_unit_header *)unit_pool->data)[unit_index & k_object_pool_index_mask].unit->weapon_object_indices[index];

			if (weapon_index != NONE &&
				((TEST_FIELD_BIT((seat->flag_bits >> _seat_steer_bit) & 1) &&
					weapon_prevents_driver_seat(weapon_index)) ||
				(TEST_FIELD_BIT((seat->flag_bits >> _seat_controls_weapon_bit) & 1) &&
					weapon_prevents_gunner_seat(weapon_index))))
			{
				result = false;
			}
		}
	}
	// Boarding requires an enemy in the target seat or, for some untargeted seats, aboard.
	if (result)
	{
		if (!boarding_seat)
		{
			if (occupied || (enemy_aboard && g_current_game->game_mode != _game_mode_multiplayer))
			{
				result = false;
			}
		}
		else if (occupied)
		{
			result = false;
		}
		else if (target_seat_index == NONE)
		{
			if (TEST_FIELD_BIT((seat->flag_bits >> _seat_requires_enemy_bit) & 1) && !enemy_aboard)
			{
				result = false;
			}
		}
		else if (!target_occupant_hostile || target_seat_being_boarded)
		{
			result = false;
		}
	}
	if (blocker_index)
	{
		*blocker_index = occupant_index;
	}
	if (is_boarding_seat)
	{
		*is_boarding_seat = boarding_seat;
	}
	if (result && unit->controlling_player != NONE)
	{
		long index = vehicle_index;
		long root_index = NONE;
		if (vehicle_index != NONE)
		{
			do
			{
				root_index = index;
				index = UNIT_GET(index)->parent_index;
			} while (index != NONE);
		}
		// Level geometry or a machine can block the player's line to the vehicle's root.
		point3f origin;
		point3f target;
		vector3f direction;
		s_collision_test_result collision;

		collision.material_type = NONE;
		object_get_center_of_mass(unit_index, &origin);
		object_get_center_of_mass(root_index, &target);
		direction.i = target.x - origin.x;
		direction.j = target.y - origin.y;
		direction.k = target.z - origin.z;
		if (collision_trace_line((k_collision_geometry_and_objects_mask | k_collision_machine_flag), &origin, &direction, unit_index, vehicle_index,
			&collision))
		{
			result = false;
		}
	}
	return result;
}

// Sets up a new unit and returns true if it has an animation state and all three unit blocks.
// The base object must already have an animation state. Only failure to allocate the animation control,
// dialogue or action block sets out_of_memory. On success, also sets up grenades and eye nodes.
// @retail 0xc4410
bool __stdcall unit_on_creation(long unit_index, void const *creation, bool *out_of_memory)
{
	s_object_placement_data const *placement = (s_object_placement_data const *)creation;
	// Both lookups of the header go through its byte offset to match the original's code.
	long header_offset = (unit_index & k_object_pool_index_mask) * sizeof(s_unit_header);
	s_unit_record *unit = ((s_unit_header *)((byte *)g_object_headers->data + header_offset))->unit;
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);

	// Start with empty hands and no pending weapon, grenade or zoom selection.
	unit->equipment_index = NONE;
	memset(unit->weapon_object_indices, k_empty_weapon_slot_byte, sizeof(unit->weapon_object_indices)); // NONE in every slot
	unit->weapon_selection_version = 0;
	unit->weapon_set_version = 0;
	unit->secondary_weapon_slot = NONE;
	unit->primary_weapon_slot = NONE;
	unit->desired_secondary_slot = NONE;
	unit->desired_primary_slot = NONE;
	unit->current_grenade_index = NONE;
	unit->next_grenade_index = NONE;
	unit->current_zoom_level = NONE;
	unit->desired_zoom_level = NONE;

	// No local or replicated controller has claimed this unit yet.
	unit->controlling_player = NONE;
	unit->previous_player_index = NONE;
	unit->actor_index = NONE;
	unit->actor_slot_index = NONE;
	unit->parent_seat_index = NONE;
	unit->driver_index = NONE;
	unit->gunner_index = NONE;
	unit->replicated_parent_index = NONE;
	unit->replicated_seat_index = NONE;
	unit->replicated_player_index = NONE;
	unit->replicated_actor_slot_index = NONE;
	unit->forced_button_ticks = 0;

	// Clear remembered damage, vehicle interactions and the time of death.
	unit->pending_damage_category = 0;
	unit->damage_report_delay_ticks = 0;
	unit->peak_recent_damage = 0.0f;
	unit->pending_attacker_index = NONE;
	unit->death_time = NONE;
	unit->last_vehicle_index = NONE;
	unit->last_vehicle_interaction_time = NONE;
	unit->seat_impulse_ticks = 0;
	unit->last_squad_index = NONE;
	unit->death_delay_ticks = 0;
	unit->unused2d4 = NONE;
	unit->recent_enemy_kill_count = 0;
	unit->last_enemy_kill_time = NONE;
	unit->first_eye_node_index = NONE;
	unit->second_eye_node_index = NONE;
	unit->boost_cycle_time = 0.0f;
	unit->boost_cooldown_time = 0.0f;
	unit_aim_target_clear(&unit->aim_target);
	for (dword i = 0; i < k_unit_damage_source_count; i++)
	{
		UNIT_DAMAGE_SOURCES(unit)[i].time = NONE;
		UNIT_DAMAGE_SOURCES(unit)[i].amount = 0.0f;
		UNIT_DAMAGE_SOURCES(unit)[i].object_index = NONE;
		UNIT_DAMAGE_SOURCES(unit)[i].player_index = NONE;
		unit->damage_codes[i] = 0;
	}

	// The base object must already have an animation state.
	bool result;
	if (((s_unit_header *)((byte *)g_object_headers->data + header_offset))->unit->animation_state_offset != NONE)
		result = true;
	else
		result = false;
	if (result)
	{
		// Append the variable blocks before saving any pointers into them.
		result = object_memory_append(unit_index, offsetof(s_unit_record, animation_control_size), (long)sizeof(s_unit_animation_control), 0) &&
			object_memory_append(unit_index, offsetof(s_unit_record, dialogue_size), sizeof(s_unit_dialogue_state), 0) &&
			object_memory_append(unit_index, offsetof(s_unit_record, actions_size), sizeof(s_unit_actions), 0);
		if (result)
		{
			// Appending can move the unit in object memory.
			unit = UNIT_GET(unit_index);
			s_unit_actions *actions = UNIT_ACTIONS_GET(unit);
			actions->grenade_projectile_index = NONE;
			actions->grenade_type = NONE;
			actions->smash_target_index = NONE;
			actions->melee_name = NONE;
			// The control's field is written by its byte address to match the original's code.
			*(long *)((byte *)unit + unit->animation_control_offset + offsetof(s_unit_animation_control, next_mode)) = NONE;
			unit_animation_reset(unit_index);

			// Select dialogue using the placement's model variant override.
			s_unit_dialogue_state *dialogue = (s_unit_dialogue_state *)((byte *)unit + unit->dialogue_offset);
			dialogue->tag_index = NONE;
			dialogue->unused_output = NONE;
			unit_dialogue_choose_definition(unit_index, placement->model_variant_override);

			// Start the unit facing, looking and aiming along its spawn direction.
			unit->look_vector = unit->forward;
			unit->look_goal = unit->forward;
			unit->aim_direction = unit->forward;
			unit->aim_goal = unit->forward;
			unit->facing_goal = unit->forward;
			unit->stance_name = _animation_mode_default;

			// Use the starting grenades and any campaign team fallback from the unit tag.
			short grenade_type = definition->unit.grenade_type;
			if (grenade_type >= 0 && grenade_type < k_unit_grenade_type_count && definition->unit.grenade_count >= 0)
			{
				unit->grenade_counts[grenade_type] = (char)definition->unit.grenade_count;
			}
			unit->object_flags |= k_unit_creation_object_flag;
			unit->team = (short)placement->team;
			if (g_current_game->game_mode == _game_mode_campaign_level && (unit->team == k_campaign_use_default_team || unit->team == NONE))
			{
				unit->team = definition->unit.default_team;
			}

			// Request the default pose before looking up the unit's own eye nodes.
			unit_animation_base_change(unit_index, _string_id_default, _string_id_current, _string_id_current,
				_string_id_default, 0.0f, false, k_animation_set_tries_default_set_flag);

			// Each eye search reads the model tag separately to match the original's code.
			long first_eye_node_index = NONE;
			if (definition->object.model_tag_index != NONE)
			{
				s_model_tag_view const *model = (s_model_tag_view const *)g_tag_instances[definition->object.model_tag_index & k_tag_index_mask].bytes;

				for (long i = 0; i < model->node_count; i++)
				{
					if (model->nodes[i].name == _unit_first_eye_node)
					{
						first_eye_node_index = i;
						break;
					}
				}
			}
			unit->first_eye_node_index = (char)first_eye_node_index;
			long second_eye_node_index = NONE;
			if (definition->object.model_tag_index != NONE)
			{
				s_model_tag_view const *model = (s_model_tag_view const *)g_tag_instances[definition->object.model_tag_index & k_tag_index_mask].bytes;

				for (long i = 0; i < model->node_count; i++)
				{
					if (model->nodes[i].name == _unit_second_eye_node)
					{
						second_eye_node_index = i;
						break;
					}
				}
			}
			unit->second_eye_node_index = (char)second_eye_node_index;
		}
		else
		{
			*out_of_memory = true;
		}
	}
	return result;
}

// Gives the unit a weapon and returns true once the weapon occupies an inventory slot.
// The mode determines how to make room and whether to request a draw. The best-weapon modes can leave
// the new weapon stowed if a different weapon takes priority. Failure can still drop or delete existing weapons.
// @retail 0xcd0c0
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode)
{
	s_object_common_datum *weapon = UNIT_GET(weapon_index);
	s_unit_record *unit = UNIT_GET(unit_index);
	bool given = false;
	bool hand_available;
	short hand;

	// Stowing removes the item from the world. Visibility has its own flag, k_object_hidden_flag.
	bool removed_from_world = TEST_FIELD_BIT((weapon->object_flags >> _object_removed_from_world_bit) & 1);
	if (removed_from_world)
	{
		goto done;
	}
	bool already_carried = TEST_FIELD_BIT(((s_weapon_firing_view *)weapon)->item_flags & k_item_carried_flag);
	if (already_carried)
	{
		goto done;
	}
	if (!unit_can_ready_weapon(unit_index, NONE, weapon_index))
	{
		goto done;
	}
	hand_available = true;
	// Make room in the requested hand before choosing a slot.
	if (mode == _give_weapon_strip_inventory)
	{
		unit_strip_weapons(unit_index);
	}
	else
	{
		if (mode == _give_weapon_primary || mode == _give_weapon_replace_primary)
		{
			long offhand_weapon_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->secondary_weapon_slot);

			if (offhand_weapon_index != NONE && (!weapon_can_dual_wield(weapon_index) || !weapon_can_dual_wield(offhand_weapon_index)))
			{
				bool options[k_weapon_pickup_option_count];

				if (!unit_get_weapon_pickup_options(unit_index, offhand_weapon_index, options) || !options[_pickup_add_offhand] ||
					!unit_put_away_hand_weapon(unit_index, _unit_hand_offhand, true))
				{
					unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);
				}
			}
			// Ask the drop to leave the primary hand empty instead of drawing a stowed weapon.
			if (mode == _give_weapon_replace_primary)
			{
				if (unit_find_unused_weapon(unit_index) != NONE)
				{
					s_unit_request request;

					memset(&request, 0, sizeof(request));
					request.type = _unit_request_drop_weapon;
					request.drop_weapon.leave_hand_empty = true;
					hand_available = unit_request_dispatch(unit_index, &request);
				}
				else if (offhand_weapon_index != NONE)
				{
					hand_available = unit_put_away_hand_weapon(unit_index, _unit_hand_primary, true);
				}
				else
				{
					hand_available = unit_request_by_type(unit_index, _unit_request_drop_weapon);
				}
			}
		}
		else if (mode == _give_weapon_offhand || mode == _give_weapon_replace_offhand || mode == _give_weapon_offhand_immediate)
		{
			long primary_weapon_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->primary_weapon_slot);

			if (primary_weapon_index == NONE || !weapon_can_dual_wield(primary_weapon_index) || !weapon_can_dual_wield(weapon_index))
			{
				goto done;
			}
			hand_available = true;
			if (mode == _give_weapon_replace_offhand)
			{
				s_unit_request request;

				memset(&request, 0, sizeof(request));
				request.type = _unit_request_offhand_drop_weapon;
				request.drop_weapon.leave_hand_empty = true;
				hand_available = unit_request_dispatch(unit_index, &request);
			}
		}
		if (!hand_available)
		{
			goto done;
		}
	}
	// Recheck pickup options after the drops. Even a replacement now needs the add option.
	hand = mode == _give_weapon_offhand || mode == _give_weapon_replace_offhand || mode == _give_weapon_offhand_immediate;
	if (!hand_available)
	{
		goto done;
	}
	bool options[k_weapon_pickup_option_count];
	if (!unit_get_weapon_pickup_options(unit_index, weapon_index, options) || !options[hand])
	{
		goto done;
	}
	short slot_index = unit_find_empty_weapon_slot(unit_index);
	if (slot_index == NONE)
	{
		goto done;
	}
	if (weapon->parent_index != NONE)
	{
		object_detach_from_parent(weapon_index);
	}
	// Record the weapon in inventory before requesting the change of hands.
	unit_set_slot_weapon(slot_index, weapon_index, NONE, unit_index);
	switch (mode)
	{
	case _give_weapon_best:
	case _give_weapon_best_immediate:
		unit->desired_primary_slot = unit_find_next_weapon_slot(
			unit_index, NONE, unit->primary_weapon_slot, _select_most_recent_weapon);
		if (mode == _give_weapon_best_immediate && unit->desired_primary_slot == slot_index)
		{
			s_unit_request request;

			memset(&request, 0, sizeof(request));
			request.type = _unit_request_weapon_switch;
			request.weapon_switch.immediate = true;
			request.weapon_switch.silent = true;
			unit_request_dispatch(unit_index, &request);
		}
		break;
	case _give_weapon_strip_inventory:
	case _give_weapon_primary:
	case _give_weapon_replace_primary:
		unit->desired_primary_slot = slot_index;
		unit_request_by_type(unit_index, _unit_request_weapon_switch);
		break;
	case _give_weapon_offhand:
	case _give_weapon_replace_offhand:
		unit->desired_secondary_slot = slot_index;
		unit_request_by_type(unit_index, _unit_request_offhand_weapon_switch);
		break;
	case _give_weapon_offhand_immediate:
		s_unit_request request;

		unit->desired_secondary_slot = slot_index;
		memset(&request, 0, sizeof(request));
		request.type = _unit_request_offhand_weapon_switch;
		request.weapon_switch.immediate = true;
		request.weapon_switch.silent = true;
		unit_request_dispatch(unit_index, &request);
		break;
	default:
		__assume(0);
	}
	if (unit->controlling_player != NONE)
	{
		player_reset_weapon_selection(unit->controlling_player);
	}
	// Immediate transfers skip the pickup event.
	if (mode != _give_weapon_best_immediate && mode != _give_weapon_offhand_immediate)
	{
		simulation_event_send_pickup_weapon(unit_index, weapon->definition_index);
	}
	given = true;
done:
	return given;
}

// Tries to play a flinch or death animation for the direction of the hit and always returns false.
// An unattached biped can turn to fit only if its pose mode is NONE.
// Death sets the weapon drop delay even without an animation.
// A missing death animation can also trigger deletion.
// @retail 0xc98a0
bool __stdcall unit_play_damage_reaction(long unit_index, long reaction_type, short variant, point2f const *direction)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	real angle = 0.0f;
	bool turn = false;
	bool played_indexed_animation = false;
	point2f facing;
	point2f toward;

	// Measure the incoming blow relative to the unit's facing.
	if (direction)
	{
		toward = *direction;
		facing = unit->forward.xy;
		// The angle helpers treat both pairs of coordinates as directions in the horizontal plane.
		if (planar_normalize((vector2f *)&toward) > 0.0f && normalize2d(&facing) > 0.0f)
		{
			angle = vector2f_signed_angle_between((vector2f const *)&toward, (vector2f const *)&facing);
			bool facing_fixed = TEST_FIELD_BIT((definition->unit.flags >> _unit_fixed_hit_facing_bit) & 1);
			if (!facing_fixed)
			{
				if (unit->object_type == _object_kind_biped && unit->parent_index == NONE)
				{
					// The pose mode for a unit with no active pose is zero. This check uses NONE.
					if (unit_action_get_pose_mode(unit_index).value == NONE)
					{
						facing = toward;
						turn = true;
					}
				}
			}
		}
	}
	short side;
	// Choose the side before the animation lookup, which can substitute another side.
	real magnitude = (real)fabs(angle);
	if (k_unit_eighth_turn > magnitude)
	{
		side = _unit_hit_back;
	}
	else if (magnitude > k_unit_hit_side_limit)
	{
		side = _unit_hit_front;
	}
	else
	{
		side = angle > 0.0f ? _unit_hit_positive_angle : _unit_hit_negative_angle;
	}
	// In multiplayer, variant 2 of a death over the threshold always asks for the same side.
	if (g_current_game->game_mode == _game_mode_multiplayer && variant == k_multiplayer_side_override_variant)
	{
		if (reaction_type == _unit_death_over_threshold)
		{
			side = _unit_hit_positive_angle;
		}
	}
	else if (variant == NONE)
	{
		// The lookup takes zero for a hit without a variant of its own.
		variant = 0;
	}
	// The base animation set can succeed without starting an indexed clip.
	bool reaction_accepted = unit_animation_play_hit_reaction(unit_index, reaction_type, side, variant, &played_indexed_animation, &side, &variant);
	if (!reaction_accepted && reaction_type < _unit_death_grounded)
	{
		return false;
	}
	s_unit_animation_control *control = (s_unit_animation_control *)((byte *)unit + unit->animation_control_offset);
	if (played_indexed_animation)
	{
		object_blend_node_orientations(unit_index, k_damage_blend_seconds);
		control->playing_impulse = true;
	}
	if (reaction_type >= _unit_death_grounded)
	{
		// Delay the drop to the first primary event or a random time in the clip's middle half.
		long primary_weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->primary_weapon_slot);
		long offhand_weapon_index = unit_weapon_in_slot(unit_weapon_view_get(unit_index), unit_weapon_view_get(unit_index)->secondary_weapon_slot);

		if (played_indexed_animation && reaction_type != _unit_death_strong &&
			(primary_weapon_index == NONE || !weapon_cannot_be_put_away(primary_weapon_index)) &&
			(offhand_weapon_index == NONE || !weapon_cannot_be_put_away(offhand_weapon_index)))
		{
			real time = unit_animation_get_event_time(unit_index);

			if (!(time >= 0.0f))
			{
				real duration;
				unit_animation_get_elapsed_time(unit_index, &duration);
				time = random_real_between(&g_random_seeds->deterministic_seed, 0, 0, duration * k_earliest_drop_fraction, duration * k_latest_drop_fraction);
			}
			unit->weapon_drop_ticks = real_to_long(g_game_time_globals->ticks_per_second * time);
			unit->weapon_drop_ticks = unit->weapon_drop_ticks > k_minimum_weapon_drop_ticks ?
				unit->weapon_drop_ticks : k_minimum_weapon_drop_ticks;
		}
		else
		{
			unit->weapon_drop_ticks = 0;
		}
		// An unnamed bit in the control's first word records whether the selected reaction is a hit from behind.
		word_flags_set((word *)control, _unit_hit_from_behind_bit, side == _unit_hit_back);
		// Freeze the last pose if the death reaction fails.
		if (!reaction_accepted)
		{
			s_animation_state *animation = UNIT_ANIMATION_STATE(unit);
			animation->flags |= k_animation_state_is_frozen_flag;
			control->holds_death_pose = true;
			bool destroy_on_death = TEST_FIELD_BIT((definition->unit.flags >> _unit_destroy_on_death_bit) & 1);
			if (destroy_on_death)
			{
				if (!simulation_object_is_client_copy(unit_index))
				{
					damage_destroy_object(unit_index);
				}
			}
		}
	}
	// Turn to match the selected side, even on an unanimated death.
	if (turn)
	{
		point2f face;

		switch (side)
		{
		case _unit_hit_back:
			face = facing;
			break;
		case _unit_hit_front:
			face.x = 0.0f - facing.x;
			face.y = 0.0f - facing.y;
			break;
		case _unit_hit_positive_angle:
			face.x = 0.0f - facing.y;
			face.y = facing.x;
			break;
		case _unit_hit_negative_angle:
			face.x = facing.y;
			face.y = 0.0f - facing.x;
			break;
		default:
			__assume(0);
			break;
		}
		unit_action_set_horizontal_facing(unit_index, &face);
	}
	return false;
}

/* Handles unit death. Releases the player and actor, shuts off the player's light, fades
   camouflage, detaches the unit and handles carried items. Only weapons in hand can wait
   for weapon_drop_ticks. drop_immediately overrides the delay. */
// @retail 0xcaa60
void __stdcall unit_on_death(long unit_index, long hit_node_index, point3f const *hit_direction, bool placed_dead, bool drop_immediately)
{
	s_unit_record *unit = UNIT_GET(unit_index);

	// Turn off the player's light and reset camouflage controls before releasing control.
	if ((1 << unit->object_type) & k_object_biped_flag)
	{
		biped_on_death(unit_index, hit_node_index, hit_direction, placed_dead);
	}
	if (unit->controlling_player != NONE)
	{
		unit->state_flags &= ~(1 << _unit_flashlight_bit);
		unit->flashlight_brightness = 0.0f;
		unit->camouflage_state = _camouflage_ready;
		unit->camouflage_ticks = 0;
	}

	// Allow at least ten seconds before cleanup, then release the player and simulation slot.
	object_garbage_update(unit_index, true, g_game_time_globals->ticks_per_second * k_unit_death_cleanup_seconds);
	long player_index = unit->controlling_player;
	if (player_index != NONE)
	{
		s_player_datum *player = PLAYER_DATUM_AT(player_index);

		player->previous_unit_index = player->unit_index;
		player_set_unit(player_index, NONE);
		players_update_dead_flags();
	}
	if (unit->actor_slot_index != NONE)
	{
		simulation_unit_release_actor_slot(unit_index);
	}
	long actor_index = unit->actor_index;
	if (actor_index != NONE)
	{
		unit->last_squad_index = ((s_actor_view *)g_actors->data)[actor_index & k_record_pool_index_mask].squad_index;
		actor_remove_and_adjust_drops(actor_index);
		unit->actor_index = NONE;
	}

	// Clear normal input. Forced fire can continue until the weapons drop.
	unit->death_time = g_game_time_globals->game_time;
	bit_vector_set(&unit->state_flags, _unit_controlled_bit, false);
	unit_end_active_camouflage(unit_index, k_death_camouflage_fade_rate);
	unit->input_buttons = 0;
	s_unit_record *uncontrolled = UNIT_GET(unit_index);
	s_unit_dialogue_state const *dialogue = (s_unit_dialogue_state const *)((byte *)uncontrolled + uncontrolled->dialogue_offset);

	// End requests below death priority without cutting off speech already playing.
	if (dialogue->request.priority > 0 && dialogue->request.priority < k_dead_speaker_priority)
	{
		unit_dialogue_stop(unit_index);
	}

	// Clear both weapons' controls even if their drops are delayed.
	for (long hand = 0; hand < k_unit_hand_count; hand++)
	{
		if (unit->current_slots[hand] != NONE)
		{
			s_weapon_control_flags flags;

			flags.bits = 0;
			weapon_set_control_input(unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->current_slots[hand]), flags, 0.0f);
		}
	}
	bit_vector_set(&UNIT_GET(unit_index)->state_flags, _unit_wander_bit, false);

	// Seated riders use the exit action. Other attachments need a push clear of the parent.
	if (unit->parent_index != NONE)
	{
		if (unit->parent_seat_index != NONE)
		{
			s_unit_request request;

			memset(&request, 0, sizeof(request));
			request.type = _unit_request_vehicle_exit_immediate;
			unit_request_dispatch(unit_index, &request);
		}
		else
		{
			unit_push_off_parent(unit_index);
		}
	}

	// Distributed clients delete holstered weapons, keep equipment and remove grenades without pickups.
	unit_drop_holstered_weapons(unit_index);
	s_unit_record *holder = UNIT_GET(unit_index);
	if (holder->equipment_index != NONE && g_current_game->simulation_mode != _simulation_distributed_client)
	{
		unit_discard_object(unit_index, holder->equipment_index, _drop_default);
		holder->equipment_index = NONE;
	}
	unit_scatter_grenades(unit_index);
	if (!unit->weapon_drop_ticks || drop_immediately)
	{
		s_unit_request request;

		memset(&request, 0, sizeof(request));
		request.type = _unit_request_offhand_drop_weapon;
		unit_request_dispatch(unit_index, &request);
		memset(&request, 0, sizeof(request));
		request.type = _unit_request_drop_weapon;
		unit_request_dispatch(unit_index, &request);
	}

	// Interrupt melee and grenade throws before clearing the two action overlays.
	s_unit_actions *actions = UNIT_ACTIONS_GET(UNIT_GET(unit_index));
	if (g_unit_request_definition_table[_unit_request_melee]->interrupted)
	{
		g_unit_request_definition_table[_unit_request_melee]->interrupted(unit_index, _unit_request_melee);
	}
	actions->active[0] &= ~k_unit_request_melee_flag;
	actions = UNIT_ACTIONS_GET(UNIT_GET(unit_index));
	if (g_unit_request_definition_table[_unit_request_melee_attack]->interrupted)
	{
		g_unit_request_definition_table[_unit_request_melee_attack]->interrupted(unit_index, _unit_request_melee_attack);
	}
	actions->active[0] &= ~k_unit_request_melee_attack_flag;
	actions = UNIT_ACTIONS_GET(UNIT_GET(unit_index));
	if (g_unit_request_definition_table[_unit_request_throw_grenade]->interrupted)
	{
		g_unit_request_definition_table[_unit_request_throw_grenade]->interrupted(unit_index, _unit_request_throw_grenade);
	}
	actions->active[0] &= ~k_unit_request_throw_grenade_flag;
	unit_animation_stop_overlays(unit_index);
}

// Finds ways to take the weapon and returns true if at least one option survives the game rules.
// For each hand, options says whether the unit can add the weapon or replace the one it holds.
// A duplicate can be useful for dual wielding or as a replacement with more battery.
// Multiplayer rules can veto a player's pickup even with an option set. Use the options only on success.
// @retail 0xcd7b0
bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *options)
{
	bool result = false;

	if (unit_can_ready_weapon(unit_index, NONE, weapon_index))
	{
		s_unit_record *unit = UNIT_GET(unit_index);
		s_weapon_firing_view const *weapon = (s_weapon_firing_view const *)UNIT_GET(weapon_index);
		long definition_index = UNIT_GET(weapon_index)->definition_index;
		s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)g_tag_instances[definition_index & k_tag_index_mask].bytes;
		long magazine_count = weapon_tag_record->magazine_count;
		long first_matching_slot = NONE;
		bool weapon_empty = false;
		bool offhand_only;
		bool has_matching_rounds = false;
		bool dual_wieldable;
		long matching_rounds = 0;
		long hand;
		bool has_nonempty_magazine = false;
		bool has_empty_magazine = false;
		long i = 0;

		// Empty means at least one checked magazine and no loaded or reserve rounds in any checked magazine.
		while (i < magazine_count)
		{
			short pickup_check = weapon_tag_record->magazines[i].pickup_check;

			if (pickup_check > 0)
			{
				if (weapon->magazines[i].rounds_loaded == 0 && weapon->magazines[i].rounds_unloaded == 0)
				{
					has_empty_magazine = true;
				}
				else
				{
					has_nonempty_magazine = true;
				}
			}
			i++;
		}
		if (has_empty_magazine && !has_nonempty_magazine)
		{
			weapon_empty = true;
		}
		s_weapon_definition const *weapon_tag = (s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		dual_wieldable = bit_vector_test(&weapon_tag->flags, _weapon_can_dual_wield_bit) ||
			bit_vector_test(&weapon_tag->flags, _weapon_is_offhand_only_bit);
		// The offhand test reads the weapon tag again to match the original's code.
		s_weapon_definition const *pickup_tag = (s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		offhand_only = bit_vector_test(&pickup_tag->flags, _weapon_is_offhand_only_bit);
		// Count reserves for both the pickup's normal and depleted definitions.
		for (long i = 0; i < k_unit_weapon_slot_count; i++)
		{
			if (unit->weapon_object_indices[i] != NONE)
			{
				bool matches = weapon->definition_index == UNIT_GET(unit->weapon_object_indices[i])->definition_index ||
					weapon_tag_record->depleted_definition_index == UNIT_GET(unit->weapon_object_indices[i])->definition_index;

				if (matches)
				{
					if (first_matching_slot == NONE)
					{
						first_matching_slot = i;
					}
					for (long m = 0; m < weapon_tag_record->magazine_count; m++)
					{
						long rounds = weapon_get_reserve_rounds(m, unit->weapon_object_indices[i], true);

						if (rounds > 0)
						{
							has_matching_rounds = true;
							matching_rounds += rounds;
						}
					}
				}
			}
		}
		long held[k_unit_hand_count];
		memset(options, 0, k_weapon_pickup_option_count * sizeof(bool));
		for (hand = 0; hand < k_unit_hand_count; hand++)
		{
			// An unstowable weapon or a charging or fully charged primary trigger blocks adding to this hand.
			options[hand] = true;
			options[hand + k_unit_hand_count] = true;

			held[hand] = unit_action_pool_hand_weapon_get(g_object_headers, unit_index, hand);
			if (held[hand] != NONE)
			{
				s_weapon_firing_view *held_weapon = (s_weapon_firing_view *)UNIT_GET(held[hand]);

				s_weapon_definition const *held_definition = (s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(held[hand]));
				bool unstowable = bit_vector_test(&held_definition->flags, _weapon_cannot_be_stowed_bit);

				if (unstowable || held_weapon->primary_trigger_code == _trigger_charging ||
					held_weapon->primary_trigger_code == _trigger_charged)
				{
					options[hand] = false;
				}
			}
			else
			{
				options[hand + k_unit_hand_count] = false;
			}
		}
		// Adding a duplicate requires a partner in the other hand.
		bool can_pair[k_unit_hand_count];
		memset(can_pair, 0, sizeof(can_pair));
		if (dual_wieldable)
		{
			bool primary_dual_wieldable = false;

			if (held[_unit_hand_primary] != NONE)
			{
				s_object_common_datum *first_weapon = UNIT_GET(held[_unit_hand_primary]);
				s_weapon_definition const *held_definition = (s_weapon_definition const *)UNIT_DEFINITION_GET(first_weapon);

				primary_dual_wieldable = bit_vector_test(&held_definition->flags, _weapon_can_dual_wield_bit) ||
					bit_vector_test(&held_definition->flags, _weapon_is_offhand_only_bit);
			}
			if (!primary_dual_wieldable)
			{
				options[_pickup_add_offhand] = false;
				options[_pickup_replace_offhand] = false;
			}
			if (offhand_only)
			{
				options[_pickup_add_primary] = false;
				options[_pickup_replace_primary] = false;
			}
			bool offhand_occupied = held[_unit_hand_offhand] != NONE;

			can_pair[_unit_hand_primary] = offhand_occupied;
			can_pair[_unit_hand_offhand] = held[_unit_hand_primary] != NONE;
		}
		else
		{
			options[_pickup_add_offhand] = false;
			options[_pickup_replace_offhand] = false;
		}
		if (first_matching_slot != NONE)
		{
			// A better battery can justify replacing a matching weapon even without a partner.
			for (hand = 0; hand < k_unit_hand_count; hand++)
			{
				bool can_pair_in_hand = can_pair[hand];

				if (!can_pair_in_hand)
				{
					options[hand] = can_pair_in_hand;
				}
				if (options[hand + k_unit_hand_count])
				{
					if ((weapon->definition_index == UNIT_GET(held[hand])->definition_index ||
						weapon_tag_record->depleted_definition_index == UNIT_GET(held[hand])->definition_index) &&
						((s_weapon_firing_view *)UNIT_GET(held[hand]))->battery_used_fraction > weapon->battery_used_fraction)
					{
						continue;
					}
					if (weapon->definition_index == UNIT_GET(held[hand])->definition_index ||
						weapon_tag_record->depleted_definition_index == UNIT_GET(held[hand])->definition_index || !can_pair_in_hand)
					{
						options[hand + k_unit_hand_count] = false;
						options[hand] = false;
					}
				}
			}
		}
		// An empty pickup needs a partner and reserve rounds in a matching weapon.
		if (weapon_empty)
		{
			for (hand = 0; hand < k_unit_hand_count; hand++)
			{
				if (!has_matching_rounds)
				{
					can_pair[hand] = false;
				}
				else if (can_pair[hand] && held[hand] != NONE)
				{
					long held_index = held[hand];
					s_object_common_datum *held_weapon = UNIT_GET(held_index);
					s_weapon_definition const *held_definition = (s_weapon_definition const *)UNIT_DEFINITION_GET(held_weapon);

					if (held_weapon->definition_index == weapon->definition_index)
					{
						long held_rounds = 0;

						for (long m = 0; m < held_definition->magazine_count; m++)
						{
							long rounds = weapon_get_reserve_rounds(m, held[hand], true);

							held_rounds += rounds;
						}
						// Block both options if replacing this weapon would leave the pickup without ammunition.
						if (held_rounds == matching_rounds)
						{
							can_pair[hand] = false;
						}
					}
				}
				if (!can_pair[hand])
				{
					options[hand] = false;
					options[hand + k_unit_hand_count] = false;
				}
			}
		}
		// Actors never take an empty weapon, even if another slot has rounds.
		if (unit->actor_index != NONE &&
			((weapon_uses_battery(weapon_index) && weapon->battery_used_fraction == 1.0f) || weapon_empty))
		{
			options[_pickup_add_primary] = false;
			options[_pickup_add_offhand] = false;
			options[_pickup_replace_primary] = false;
			options[_pickup_replace_offhand] = false;
		}
		// Apply player and game rules after checking both hands.
		if (unit->controlling_player != NONE)
		{
			long player_index = unit->controlling_player;

			player_restrict_weapon_pickup_options(player_index, weapon_index, options);
		}
		for (hand = 0; hand < k_unit_hand_count; hand++)
		{
			if (options[hand] || options[hand + k_unit_hand_count])
			{
				result = true;
				long player_index = unit->controlling_player;

				if (player_index != NONE)
				{
					bool can_pick_up = true;

					if (game_engine_is_active())
					{
						can_pick_up = game_engine_get()->can_pick_up_objective(player_index, weapon_index);
					}
					result = can_pick_up;
				}
				if (result)
				{
					weapon_request_animations(weapon_index, unit_index);
				}
				break;
			}
		}
	}
	return result;
}

/* Updates weapon controls and returns true only when a drop or fire blend timer advances or the unit
   requests a weapon raise or lower. Also handles weapon and grenade selection, reloads, zoom sounds
   and trigger input. */
// @retail 0xc58f0
bool __stdcall unit_update_weapon_control(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool changed = false;

	if (!(TEST_FIELD_BIT((definition->unit.flags >> _unit_skip_control_update_bit) & 1)))
	{
		// Allow a death animation to delay the weapon drop.
		if ((char)unit->weapon_drop_ticks > 0)
		{
			if (--unit->weapon_drop_ticks == 0)
			{
				unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);
				unit_request_by_type(unit_index, _unit_request_drop_weapon);
			}
			changed = true;
		}
		if (unit->primary_fire_blend_ticks > 0)
		{
			unit->primary_fire_blend_ticks--;
			changed = true;
		}
		if (unit->secondary_fire_blend_ticks > 0)
		{
			unit->secondary_fire_blend_ticks--;
			changed = true;
		}
		// Only a controlled unit responds to the lower-weapon input.
		if (TEST_FIELD_BIT((unit->state_flags >> _unit_controlled_bit) & 1))
		{
			dword buttons = unit->input_buttons;

			if (!(buttons & k_unit_lower_weapon_button) && !((1 << unit->object_type) & k_object_biped_flag && buttons & k_biped_lower_weapon))
			{
				if (!(byte)unit_animation_is_weapon_raised(unit_index))
				{
					unit_animation_raise_weapon(unit_index, k_weapon_raise_lower_seconds);
					changed = true;
				}
			}
			else if (!(byte)unit_animation_is_weapon_lowered(unit_index))
			{
				unit_animation_lower_weapon(unit_index, k_weapon_raise_lower_seconds);
				changed = true;
			}
		}
	}
	if (!(TEST_FIELD_BIT((definition->unit.flags >> _unit_skip_aim_update_bit) & 1)) && !(TEST_FIELD_BIT(unit->body_depleted)))
	{
		// A forced drop takes precedence over both desired slots.
		if (unit->ai_combat_flags & k_unit_drop_both_weapons)
		{
			unit_request_by_type(unit_index, _unit_request_offhand_drop_weapon);
			unit_request_by_type(unit_index, _unit_request_drop_weapon);
		}
		else
		{
			for (long hand = 0; hand < k_unit_hand_count; hand++)
			{
				long current = unit->current_slots[hand];
				long wanted = unit->desired_slots[hand];

				if (current != NONE)
				{
					unit->last_weapon_ready_time[current] = g_game_time_globals->game_time;
				}
				if (wanted != current)
				{
					if (hand == _unit_hand_primary)
					{
						unit_request_by_type(unit_index, _unit_request_weapon_switch);
					}
					else if (hand == _unit_hand_offhand)
					{
						unit_request_by_type(unit_index, _unit_request_offhand_weapon_switch);
					}
				}
			}
		}
		// Request reloads for both hands and prefer the requested grenade type when switching.
		if (unit->input_buttons & k_unit_reload_button)
		{
			unit_request_by_type(unit_index, _unit_request_reload_0);
			unit_request_by_type(unit_index, _unit_request_offhand_reload_0);
		}
		if (unit->next_grenade_index != unit->current_grenade_index && !unit_animation_blocks_new_action(unit_index))
		{
			short grenade_type = unit_find_next_grenade_type(unit_index, unit->next_grenade_index, k_grenade_prefer_requested_type);

			if (grenade_type != NONE)
			{
				unit->current_grenade_index = (char)grenade_type;
			}
		}
		// A weapon with zoom levels supplies the sounds. Multiple levels scale the zoom-in sound.
		short zoom = unit_can_zoom(unit_index) ? unit->desired_zoom_level : NONE;
		if (unit->current_zoom_level != zoom)
		{
			unit->current_zoom_level = zoom;
			if (unit->current_zoom_level == NONE)
			{
				unit->zoom_transition = 0.0f;
			}
			s_unit_record *holder = UNIT_GET(unit_index);
			s_record_pool *pool = g_object_headers;
			short slot_index = holder->primary_weapon_slot;
			long weapon_index = NONE;

			if (slot_index != NONE)
			{
				weapon_index = holder->weapon_object_indices[slot_index];
			}
			real scale = 1.0f;
			long sound;

			if (weapon_index != NONE && ((s_weapon_definition const *)UNIT_DEFINITION_GET(
					((s_object_header_datum *)pool->data)[weapon_index & k_object_pool_index_mask].object))->zoom_level_count > 0)
			{
				s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)UNIT_DEFINITION_GET(
					((s_object_header_datum *)pool->data)[weapon_index & k_object_pool_index_mask].object);

				if (unit->current_zoom_level == NONE)
				{
					sound = weapon_tag_record->zoom_out_sound;
				}
				else
				{
					sound = weapon_tag_record->zoom_in_sound;
					short levels = weapon_tag_record->zoom_level_count;

					if (levels > 1)
					{
						scale = (real)unit->current_zoom_level / (real)(levels - 1);
					}
				}
			}
			else
			{
				// Without weapon zoom, the player's zoom settings supply the sound.
				s_unit_player_settings *settings = g_globals_tag->player_settings;

				if (unit->current_zoom_level == NONE)
				{
					sound = settings->zoom_out_sound;
				}
				else
				{
					sound = settings->zoom_in_sound;
					long levels = settings->zoom_level_count;

					if (levels > 1)
					{
						scale = (real)unit->current_zoom_level / (real)(levels - 1);
					}
				}
			}
			if (sound != NONE)
			{
				s_sound_label_play play;

				play.label = NONE;
				play.tag_index = sound;
				play.scale = scale;
				play.variant = 0;
				sound_play_at_marker_position(unit_index, &play, _marker_head);
			}
		}
	}
	// Send each weapon its controls and tell it whether to block trigger input.
	if (!(TEST_FIELD_BIT((definition->unit.flags >> _unit_skip_control_update_bit) & 1)))
	{
		for (long hand = 0; hand < k_unit_hand_count; hand++)
		{
			bool primary = hand == _unit_hand_primary;

			if (unit->current_slots[hand] == NONE)
			{
				continue;
			}
			long weapon_index = unit_inventory_weapon_index(unit_index, UNIT_GET(unit_index)->current_slots[hand]);
			bool block_fire = unit_animation_blocks_new_action(unit_index);

			// unit_update_control_input already counts this tick, so forced input bypasses the animation lock until the
			// last tick. Throws, strikes and switches still block fire.
			if (unit->forced_button_ticks > 0)
			{
				block_fire = false;
			}
			if (unit_action_active(unit_index, _unit_request_throw_grenade) || unit_action_active(unit_index, _unit_request_melee) ||
				unit_action_active(unit_index, _unit_request_melee_attack) ||
				unit_action_active(unit_index, primary ? _unit_request_weapon_switch : _unit_request_offhand_weapon_switch))
			{
				block_fire = true;
			}
			dword buttons = unit->input_buttons;
			s_weapon_control_flags flags;

			// Translate each hand's input bits into the command word its weapon expects.
			if (primary)
			{
				flags.bits = 0;
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_main_primary_bit) & 1) ?
					flags.bits | k_weapon_control_primary : (word)(flags.bits & (word)~k_weapon_control_primary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_main_secondary_bit) & 1) ?
					flags.bits | k_weapon_control_secondary : (word)(flags.bits & (word)~k_weapon_control_secondary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_main_replicated_primary_bit) & 1) ?
					flags.bits | k_weapon_control_replicated_primary : (word)(flags.bits & (word)~k_weapon_control_replicated_primary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_main_replicated_secondary_bit) & 1) ?
					flags.bits | k_weapon_control_replicated_secondary : (word)(flags.bits & (word)~k_weapon_control_replicated_secondary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_main_switch_bit) & 1) ?
					flags.bits | k_weapon_control_switch : (word)(flags.bits & (word)~k_weapon_control_switch);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_main_dry_fire_bit) & 1) ?
					flags.bits | k_weapon_control_dry_fire : (word)(flags.bits & (word)~k_weapon_control_dry_fire);
			}
			else
			{
				flags.bits = 0;
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_offhand_primary_bit) & 1) ?
					flags.bits | k_weapon_control_primary : (word)(flags.bits & (word)~k_weapon_control_primary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_offhand_secondary_bit) & 1) ?
					flags.bits | k_weapon_control_secondary : (word)(flags.bits & (word)~k_weapon_control_secondary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_offhand_replicated_primary_bit) & 1) ?
					flags.bits | k_weapon_control_replicated_primary : (word)(flags.bits & (word)~k_weapon_control_replicated_primary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_offhand_replicated_secondary_bit) & 1) ?
					flags.bits | k_weapon_control_replicated_secondary : (word)(flags.bits & (word)~k_weapon_control_replicated_secondary);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_offhand_switch_bit) & 1) ?
					flags.bits | k_weapon_control_switch : (word)(flags.bits & (word)~k_weapon_control_switch);
				flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_offhand_dry_fire_bit) & 1) ?
					flags.bits | k_weapon_control_dry_fire : (word)(flags.bits & (word)~k_weapon_control_dry_fire);
			}
			flags.bits = TEST_FIELD_BIT((buttons >> _unit_input_third_trigger_bit) & 1) ?
				flags.bits | k_weapon_control_third : (word)(flags.bits & (word)~k_weapon_control_third);
			flags.bits = block_fire ? flags.bits | k_weapon_control_block_fire : (word)(flags.bits & (word)~k_weapon_control_block_fire);
			flags.bits = unit->current_zoom_level != NONE ? flags.bits | k_weapon_control_zoom : (word)(flags.bits & (word)~k_weapon_control_zoom);
			// The input record stores each trigger pull as the bits of a real.
			real trigger_pull = primary ? *(real *)&unit->main_fire_pull : *(real *)&unit->offhand_fire_pull;
			weapon_set_control_input(weapon_index, flags, trigger_pull);
		}
		unit_drop_unpaired_second_weapon(unit_index);
	}
	return changed;
}

/* Turns aim and look toward their goals for one tick and returns true if any component of either direction
   changes by at least 0.0001. Such a change also requests a late update. Otherwise the function returns false.
   Casual aim scales aim and look speed and acceleration limits by casual_aiming_modifier. */
// @retail 0xc60c0
bool __stdcall unit_update_aim_and_look(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool moved = false;

	if (!(TEST_FIELD_BIT((definition->unit.flags >> _unit_skip_aim_update_bit) & 1)) && !(TEST_FIELD_BIT(unit->body_depleted)))
	{
		vector3f old_aim = unit->aim_direction;
		vector3f old_look = unit->look_vector;
		real scale = unit->aiming_mode == _unit_aim_casual ? definition->unit.casual_aiming_modifier : 1.0f;
		s_unit_animation_control *control = (s_unit_animation_control *)((byte *)unit + unit->animation_control_offset);
		/* Zero speed and acceleration limits allow an instant turn within any angle limits. */
		real aim_maximum_speed = definition->unit.aiming_velocity_maximum * scale;
		real aim_maximum_acceleration = definition->unit.aiming_acceleration_maximum * scale;

		if (aim_maximum_speed == 0.0f && aim_maximum_acceleration == 0.0f)
		{
			unit->aim_direction = unit->aim_goal;
			if (unit_aim_limits_apply(unit_index))
			{
				unit_clamp_aim_direction(unit_index, &unit->aim_direction, false);
			}
			unit->aim_angular_velocity = *g_real_math_zero_vector3d;
		}
		else if (TEST_FIELD_BIT(control->aim_limits_on))
		{
			transform4x3f frame;

			frame.scale = 1.0f;
			object_get_facing_in_world(unit_index, &frame.forward, &frame.up);
			frame.position = *g_real_math_origin3d;
			cross3f_staged(&frame.up, &frame.forward, &frame.left);
			unit_turn_direction_within_limits(&frame, &unit->aim_direction, &unit->aim_goal, g_game_time_globals->seconds_per_tick, &unit->aim_angular_velocity,
				control->aim_angle_limits, aim_maximum_speed, aim_maximum_acceleration);
		}
		else
		{
			vector3f_turn_with_acceleration(&unit->aim_direction, &unit->aim_goal, g_game_time_globals->seconds_per_tick,
				&unit->aim_angular_velocity, aim_maximum_speed, aim_maximum_acceleration);
		}
		/* Both fractions use the unscaled speed limit and are stored from 0 to 255. */
		real aim_speed_fraction;
		real horizontal_aim_speed_fraction;
		if (0.0f == definition->unit.aiming_velocity_maximum)
		{
			aim_speed_fraction = 0.0f;
			horizontal_aim_speed_fraction = 0.0f;
		}
		else
		{
			vector3f new_flat;
			vector3f old_flat;

			aim_speed_fraction = vector3f_angle_between(&unit->aim_direction,
				&old_aim) / (g_game_time_globals->seconds_per_tick * definition->unit.aiming_velocity_maximum);
			if (0.0f > aim_speed_fraction)
			{
				aim_speed_fraction = 0.0f;
			}
			else if (aim_speed_fraction > 1.0f)
			{
				aim_speed_fraction = 1.0f;
			}
			old_flat = old_aim;
			new_flat = unit->aim_direction;
			old_flat.k = 0.0f;
			new_flat.k = 0.0f;
			vector3f_normalize_or_default(&old_flat, g_real_math_up3d);
			vector3f_normalize_or_default(&new_flat, g_real_math_up3d);
			horizontal_aim_speed_fraction = vector3f_angle_between(&old_flat,
				&new_flat) / (g_game_time_globals->seconds_per_tick * definition->unit.aiming_velocity_maximum);
			if (0.0f > horizontal_aim_speed_fraction)
			{
				horizontal_aim_speed_fraction = 0.0f;
			}
			else if (horizontal_aim_speed_fraction > 1.0f)
			{
				horizontal_aim_speed_fraction = 1.0f;
			}
		}
		unit->aim_speed_fraction = (byte)(long)(aim_speed_fraction * k_unit_aim_speed_scale);
		unit->horizontal_aim_speed_fraction = (byte)(long)(horizontal_aim_speed_fraction * k_unit_aim_speed_scale);
		// Turn the head toward the look goal using its own speed and acceleration.
		real look_maximum_speed = definition->unit.looking_velocity_maximum * scale;
		real look_maximum_acceleration = definition->unit.looking_acceleration_maximum * scale;
		if (look_maximum_speed == 0.0f && look_maximum_acceleration == 0.0f)
		{
			unit->look_vector = unit->look_goal;
			unit_clamp_aim_direction(unit_index, &unit->look_vector, true);
			unit->look_angular_velocity = *g_real_math_zero_vector3d;
		}
		else if (TEST_FIELD_BIT(control->look_limits_on))
		{
			transform4x3f frame;

			frame.scale = 1.0f;
			object_get_facing_in_world(unit_index, &frame.forward, &frame.up);
			frame.forward = unit->aim_direction;
			cross3f_staged(&frame.up, &frame.forward, &frame.left);
			cross3f_staged(&frame.forward, &frame.left, &frame.up);
			frame.position = *g_real_math_origin3d;
			unit_turn_direction_within_limits(&frame, &unit->look_vector, &unit->look_goal,
				g_game_time_globals->seconds_per_tick, &unit->look_angular_velocity,
				control->look_angle_limits, look_maximum_speed, look_maximum_acceleration);
		}
		else
		{
			vector3f_turn_with_acceleration(&unit->look_vector, &unit->look_goal, g_game_time_globals->seconds_per_tick,
				&unit->look_angular_velocity, look_maximum_speed, look_maximum_acceleration);
		}
		// Test the change in each aim and look component separately.
		if (!(k_unit_aim_change_threshold > (real)fabs(old_aim.i - unit->aim_direction.i) && k_unit_aim_change_threshold > (real)fabs(old_aim.j - unit->aim_direction.j) &&
			k_unit_aim_change_threshold > (real)fabs(old_aim.k - unit->aim_direction.k) &&
			k_unit_aim_change_threshold > (real)fabs(old_look.i - unit->look_vector.i) &&
			k_unit_aim_change_threshold > (real)fabs(old_look.j - unit->look_vector.j) &&
			k_unit_aim_change_threshold > (real)fabs(old_look.k - unit->look_vector.k)))
		{
			moved = true;
			object_request_late_update(unit_index);
		}
	}
	return moved;
}

/* Writes a unit direction vector from yaw and pitch in radians. */
static void unit_direction_from_angles(vector3f *direction, unrounded_real yaw, unrounded_real pitch)
{
	unrounded_real cosine = (unrounded_real)cos(pitch);

	direction->i = (unrounded_real)cos(yaw) * cosine;
	direction->j = (unrounded_real)sin(yaw) * cosine;
	direction->k = (real)sin(pitch);
}

// Projects a world direction onto the frame's forward, left and up axes by dot product.
// Input and output can be the same vector.
static void unit_vector_to_frame(vector3f *out, transform4x3f const *frame, vector3f const *vector)
{
	vector3f world;

	world.i = vector->i;
	world.j = vector->j;
	world.k = vector->k;
	real x = frame->forward.i * world.i + frame->forward.k * world.k + frame->forward.j * world.j;
	real y = frame->left.j * world.j + frame->left.i * world.i + frame->left.k * world.k;
	real z = frame->up.i * world.i + frame->up.k * world.k + frame->up.j * world.j;
	out->i = x;
	out->j = y;
	out->k = z;
}

// Turns a direction given along the frame's forward, left and up axes into a world direction.
static void unit_vector_from_frame(vector3f *out, transform4x3f const *frame, vector3f const *vector)
{
	out->i = frame->up.i * vector->k + frame->left.i * vector->j + frame->forward.i * vector->i;
	out->j = frame->up.j * vector->k + frame->left.j * vector->j + frame->forward.j * vector->i;
	out->k = frame->up.k * vector->k + frame->left.k * vector->j + frame->forward.k * vector->i;
}

/* Turns a direction toward a desired one for one tick of tick_seconds. limits holds the lowest and highest yaw, then
   pitch, in the frame if there is one. The _aim_limit_ names of unit_animation_control.h index it. velocity is the
   axis times the speed and is kept from tick to tick. A yaw range of a full turn wraps around. */
// @retail 0xc7840
void unit_turn_direction_within_limits(transform4x3f const *frame, vector3f *current, vector3f const *desired,
	real tick_seconds, vector3f *velocity, real const *limits, real max_speed, real acceleration)
{
	vector2f speed;
	vector3f local_current_direction;
	vector3f local_desired_direction;

	if (frame)
	{
		unit_vector_to_frame(&local_current_direction, frame, current);
		unit_vector_to_frame(&local_desired_direction, frame, desired);
	}
	else
	{
		local_current_direction = *current;
		local_desired_direction = *desired;
	}
	bool wraps = limits[_aim_limit_left] - limits[_aim_limit_right] - k_unit_full_turn > -k_real_epsilon;
	vector2f current_angles;
	vector3f_get_yaw_and_pitch(&current_angles, &local_current_direction);
	vector2f target_angles;
	vector3f_get_yaw_and_pitch(&target_angles, &local_desired_direction);
	bool target_unclamped = true;

	// Wrap yaw for a full turn within tolerance. Otherwise clamp it. Always clamp pitch.
	if (wraps)
	{
		if (limits[_aim_limit_right] > target_angles.i)
		{
			target_angles.i += k_unit_full_turn;
		}
		else if (target_angles.i > limits[_aim_limit_left])
		{
			target_angles.i -= k_unit_full_turn;
		}
	}
	else if (limits[_aim_limit_right] > target_angles.i)
	{
		target_angles.i = limits[_aim_limit_right];
		target_unclamped = false;
	}
	else if (target_angles.i > limits[_aim_limit_left])
	{
		target_angles.i = limits[_aim_limit_left];
		target_unclamped = false;
	}
	if (limits[_aim_limit_down] > target_angles.j)
	{
		target_angles.j = limits[_aim_limit_down];
		target_unclamped = false;
	}
	else if (target_angles.j > limits[_aim_limit_up])
	{
		target_angles.j = limits[_aim_limit_up];
		target_unclamped = false;
	}
	vector3f target;
	if (target_unclamped)
	{
		target = *desired;
	}
	else
	{
		unit_direction_from_angles(&target, target_angles.i, target_angles.j);
		if (frame)
		{
			matrix_transform_vector(frame, &target, &target);
			vector3f_normalize_get_length(&target);
		}
	}
	// Predict the turn already in progress before solving for the next tick.
	vector3f axis = *velocity;
	real speed_magnitude = vector_normalize_in_place(&axis);
	if (speed_magnitude != 0.0f)
	{
		vector3f predicted;
		unrounded_real angle = PORT_UNROUNDED(speed_magnitude) * tick_seconds;

		predicted = local_current_direction;
		vector3f_rotate_about_axis(&predicted, &axis, (real)sin(angle), (real)cos(angle));
		vector2f predicted_angles;
		vector3f_get_yaw_and_pitch(&predicted_angles, &predicted);
		speed.i = (predicted_angles.i - current_angles.i) / tick_seconds;
		speed.j = (predicted_angles.j - current_angles.j) / tick_seconds;
	}
	else
	{
		speed.i = 0.0f;
		speed.j = 0.0f;
	}
	// Take the shorter way around the yaw seam when yaw wraps.
	vector2f offset;

	offset.i = current_angles.i - target_angles.i;
	offset.j = current_angles.j - target_angles.j;
	if (wraps)
	{
		if (offset.i > k_unit_half_turn)
		{
			offset.i -= k_unit_full_turn;
		}
		else if (-k_unit_half_turn > offset.i)
		{
			offset.i += k_unit_full_turn;
		}
	}
	// Plan yaw and pitch separately and try to finish both turns together.
	s_unit_turn_motion yaw_motion;
	s_unit_turn_motion pitch_motion;
	unit_turn_motion_plan(offset.i, speed.i, max_speed, acceleration, &yaw_motion);
	unit_turn_motion_plan(offset.j, speed.j, max_speed, acceleration, &pitch_motion);
	unit_turn_motion_synchronize(&yaw_motion, &pitch_motion, acceleration);
	vector2f new_speed;
	bool yaw_done = unit_turn_motion_step(&yaw_motion, tick_seconds, offset.i, speed.i, &new_speed.i, &offset.i);
	bool pitch_done = unit_turn_motion_step(&pitch_motion, tick_seconds, offset.j, speed.j, &new_speed.j, &offset.j);
	if (yaw_done && pitch_done)
	{
		*current = target;
		*velocity = *g_real_math_zero_vector3d;
		return;
	}
	// Keep the intermediate direction within the same limits as the goal.
	vector2f angles;
	angles.i = offset.i + target_angles.i;
	angles.j = offset.j + target_angles.j;
	if (wraps)
	{
		if (limits[_aim_limit_right] > angles.i)
		{
			angles.i += k_unit_full_turn;
		}
		else if (angles.i > limits[_aim_limit_left])
		{
			angles.i -= k_unit_full_turn;
		}
	}
	else if (limits[_aim_limit_right] > angles.i)
	{
		angles.i = limits[_aim_limit_right];
	}
	else if (angles.i > limits[_aim_limit_left])
	{
		angles.i = limits[_aim_limit_left];
	}
	if (limits[_aim_limit_down] > angles.j)
	{
		angles.j = limits[_aim_limit_down];
	}
	else if (angles.j > limits[_aim_limit_up])
	{
		angles.j = limits[_aim_limit_up];
	}
	// Predict one more tick to recover an angular velocity from the two directions.
	vector3f direction;
	vector3f next;
	unit_direction_from_angles(&direction, angles.i, angles.j);
	unrounded_real next_yaw = PORT_UNROUNDED(new_speed.i) * tick_seconds + angles.i;
	unrounded_real next_pitch = PORT_UNROUNDED(new_speed.j) * tick_seconds + angles.j;
	unit_direction_from_angles(&next, next_yaw, next_pitch);
	real dot = dot3f(&next, &direction);
	if (-1.0f > dot)
	{
		dot = -1.0f;
	}
	else if (dot > 1.0f)
	{
		dot = 1.0f;
	}
	cross3f(&direction, &next, velocity);
	vector3f_normalize_get_length(velocity);
	real angular_speed = arccosine_clamped(dot) / tick_seconds;
	if (angular_speed > max_speed)
	{
		angular_speed = max_speed;
	}
	velocity->i *= angular_speed;
	velocity->j *= angular_speed;
	velocity->k *= angular_speed;

	// Return the direction to world space. The velocity axis stays in the local frame.
	if (frame)
	{
		unit_vector_from_frame(current, frame, &direction);
		vector3f_normalize_get_length(current);
	}
	else
	{
		*current = direction;
	}
}

// Handles a hit on the unit. Shows the hit to the player, plays the reaction, records the attacker,
// notifies the AI, applies any stun and handles the unit's death if the hit kills it.
// @retail 0xca0b0
void __stdcall unit_on_damaged(long unit_index, s_damage_report const *report)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_damage_definition *definition = (s_damage_definition *)g_tag_instances[report->definition_index & k_tag_index_mask].bytes;
	bool fatal = report->flags & k_damage_report_body_depleted;
	real total = report->shield_damage;

	total += report->body_damage;

	// A campaign modifier can trigger a grenade blast on a lethal region hit.
	if (report->flags & k_damage_report_lethal_region)
	{
		unit->state_flags |= k_unit_hit_lethal_region;
		if (g_current_game->game_mode == _game_mode_campaign_level && g_campaign_modifiers_active[_campaign_modifier_grenade_on_lethal_hit])
		{
			s_tag_header_globals *globals = g_globals_tag;
			s_unit_action_grenade *grenade = globals->grenade_types_present ? globals->action_grenades + k_lethal_hit_grenade_type : 0;
			byte *grenade_definition = g_tag_instances[grenade->pickup_tag_index & k_tag_index_mask].bytes;
			long damage_definition_index = ((s_pickup_equipment_tag *)grenade_definition)->detonation_damage_index;
			s_damage_owner owner;

			// Give the blast and effect the struck unit's current damage credit.
			owner.object_index = UNIT_GET(unit_index)->owner_object_index;
			owner.player_index = UNIT_GET(unit_index)->credited_player_index;
			owner.team = UNIT_GET(unit_index)->owner_team;
			if (damage_definition_index != NONE)
			{
				point3f center;
				s_damage_event damage;

				damage.material_index = NONE;
				object_get_world_position(unit_index, &center);
				damage_event_initialize(&damage, damage_definition_index);
				/* stored through a byte, because the field can be a bool */
				*(byte *)&damage.damage_kind = _damage_item_detonation;
				damage.owner = owner;
				damage.scale = 1.0f;
				object_get_root_location(unit_index, &damage.location);
				damage.origin = center;
				damage.position = center;
				damage_apply_in_radius(&damage, NONE);
			}
			// Damage and effects share the player, object and team fields in that order.
			effect_start_at_object_position(unit_index, (s_effect_owner const *)&owner, 0.0f,
				((s_pickup_equipment_tag *)grenade_definition)->detonation_effect_index, 0.0f, NULL,
				NULL);
		}
	}
	// Only a local user sees camera feedback.
	if (unit_get_player_index(unit_index) != NONE)
	{
		long player_index = unit_get_player_index(unit_index);
		long user_index = PLAYER_DATUM_AT(player_index)->user_index;

		if (user_index != NONE)
		{
			// The two casts only take away the const.
			camera_effects_on_damage(user_index, report->definition_index, (void *)&report->owner, (void *)&report->direction, 0,
				report->scale, report->feedback_scale, (report->flags >> _damage_report_positive_base_damage_bit) & 1);
		}
	}
	// Keep the largest recent damage amount until the delayed report.
	real recent_damage = unit->lingering_body_damage + unit->lingering_shield_damage;
	if (recent_damage > 0.0f)
	{
		unit->pending_damage_category = definition->unsigned_category;
		unit->damage_report_delay_ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * k_damage_report_delay_seconds);
		if (recent_damage < unit->peak_recent_damage)
		{
			recent_damage = unit->peak_recent_damage;
		}
		unit->peak_recent_damage = recent_damage;
		if (report->owner.object_index != NONE)
		{
			unit->pending_attacker_index = report->owner.object_index;
		}
	}
	if (report->body_damage > 0.0f || report->shield_damage > 0.0f)
	{
		// A zero fade rate limit selects the default of 0.25 per second.
		unit_camouflage_weaken(unit_index, definition->camouflage_weakening, 0.0f);
	}
	if (report->reaction_type > _unit_reaction_none)
	{
		unit_play_damage_reaction(unit_index, report->reaction_type, (word)report->reaction_animation_index, &report->direction.xy);
	}
	// Record damage between players before deciding who gets credit.
	long victim_player_index = unit->controlling_player;
	if (report->owner.player_index != NONE && victim_player_index != NONE &&
		report->shield_damage + report->body_damage > k_real_epsilon)
	{
		game_engine_player_take_hit(report->owner.player_index, victim_player_index, (report->flags >> _damage_report_nonhostile_bit) & 1);
	}
	if (report->owner.player_index != NONE || report->owner.object_index != NONE)
	{
		unit_remember_attacker(unit_index, total, definition->category, fatal, report->owner.player_index,
			report->owner.team, report->owner.object_index, report->damage_kind);
	}
	dword flags = report->flags;
	if (!(flags & k_damage_report_no_reaction) && (flags & k_damage_report_body_depleted || report->body_damage > 0.0f || report->shield_damage > 0.0f))
	{
		unit_dialogue_react_to_damage(unit_index, (flags >> _damage_report_killed_outright_bit) & 1, unit->recent_body_damage, unit->recent_shield_damage, report->definition_index, fatal);
	}
	if (report->body_damage > 0.0f || report->shield_damage > 0.0f)
	{
		unit_zoom_cancel(unit_index, false);
	}
	// A vehicle's model can supply a collision damage kind with both modifier bits set. For the kinds below,
	// the AI report then uses _damage_category_driver_credit, so the driver gets credit instead of the gunner.
	// The switch counts from the first of these kinds.
	long attacker_index = report->owner.object_index;
	s_unit_record *attacker = (s_unit_record *)object_try_get(attacker_index, k_object_unit_mask);
	if (unit->actor_index != NONE || (attacker && attacker->actor_index != NONE))
	{
		short damage_category = definition->category;

		switch ((report->damage_kind & k_damage_reporting_mask) - k_first_driver_credit_kind)
		{
		case _damage_flying_vehicle - k_first_driver_credit_kind:
		case _damage_skating_vehicle_30 - k_first_driver_credit_kind:
		case _damage_vehicle_31 - k_first_driver_credit_kind:
		case _damage_vehicle_32 - k_first_driver_credit_kind:
		case _damage_skating_vehicle_33 - k_first_driver_credit_kind:
		case _damage_wheeled_vehicle - k_first_driver_credit_kind:
		case _damage_skating_vehicle_37 - k_first_driver_credit_kind:
		case _damage_differential_drive_vehicle - k_first_driver_credit_kind:
			if ((report->damage_kind & k_damage_collision_modifier_bits) == k_damage_collision_modifier_bits)
			{
				damage_category = _damage_category_driver_credit;
			}
			break;
		}
		if (fatal)
		{
			ai_on_unit_killed(unit_index, attacker_index, damage_category, total);
		}
		else if (!TEST_FIELD_BIT(unit->body_depleted))
		{
			// The AI takes the direction by its address in a long.
			ai_on_unit_damaged(unit_index, attacker_index, damage_category, total, (long)&report->direction, false);
		}
	}
	// Scale the impulse that reaches the actor by distance from the blast.
	if (g_current_game->simulation_mode != _simulation_distributed_client && unit->actor_index != NONE && report->flags & k_damage_report_blast)
	{
		if (definition->ai_impulse_radius > report->distance)
		{
			real shake = (definition->ai_impulse_radius - report->distance) / definition->ai_impulse_radius *
				(definition->ai_impulse_at_center - definition->ai_impulse_at_radius) + definition->ai_impulse_at_radius;

			ai_on_unit_damage_impulse(unit_index, shake, &report->direction);
		}
	}
	// Limit multiplayer stun by both the damage definition and the player settings.
	if (unit->controlling_player != NONE && definition->stun_increment > 0.0f && g_current_game->game_mode == _game_mode_multiplayer)
	{
		s_unit_player_settings *settings = g_globals_tag->player_settings;
		real add = definition->stun_increment * report->scale;
		real cap = definition->maximum_stun * report->scale;

		if (0.0f > add)
		{
			add = 0.0f;
		}
		if (0.0f > cap)
		{
			cap = 0.0f;
		}
		else if (cap >= 1.0f)
		{
			cap = 1.0f;
		}
		if (cap > unit->stun_strength)
		{
			unit->stun_strength += add;
			if (unit->stun_strength > cap)
			{
				unit->stun_strength = cap;
			}
		}
		short ticks = (short)real_to_long(g_game_time_globals->ticks_per_second * definition->stun_time);
		short minimum = (short)real_to_long(g_game_time_globals->ticks_per_second * settings->minimum_stun_seconds);
		short maximum = (short)real_to_long(g_game_time_globals->ticks_per_second * settings->maximum_stun_seconds);
		if (unit->stun_ticks < minimum)
		{
			unit->stun_ticks = minimum;
		}
		unit->stun_ticks += ticks;
		if (unit->stun_ticks > maximum)
		{
			unit->stun_ticks = maximum;
		}
	}
	if (fatal)
	{
		unit_on_death(unit_index, report->hit_node_index, &report->direction.xyz, false,
			(report->flags >> _damage_report_delete_object_bit) & 1);
	}
}

CHECK_OFFSET(s_unit_turn_motion, braking_duration, 0x1c);
CHECK_OFFSET(s_unit_turn_motion, position, 0x4);
CHECK_SIZE(s_damage_event, 0x88);
CHECK_OFFSET(s_damage_report, reaction_type, 0x50);

extern short g_surface_material_none;

// Updates controls and boost and returns true when this work keeps the unit awake.
// Active control counts even when the inputs stay the same. Boost recovery and cooldown also count.
// The driver can supply movement and the gunner can supply aim and weapon input as animations allow.
// @retail 0xc49b0
bool __stdcall unit_update_control_input(long unit_index)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(unit);
	bool keep_awake = false;

	// Wandering sets the initial movement. A driver can override it.
	unit_follow_network_controller(unit_index);
	if (TEST_FIELD_BIT((unit->state_flags >> _unit_wander_bit) & 1))
	{
		unit_get_wander_direction(unit_index, &unit->facing_goal);
		unit->aim_goal = unit->facing_goal;
		unit->look_goal = unit->facing_goal;
		unit->throttle = *g_real_math_forward3d;
		keep_awake = true;
		unit->input_buttons = 0;
	}
	else if (TEST_FIELD_BIT((unit->state_flags >> _unit_controlled_bit) & 1))
	{
		keep_awake = true;
	}
	else
	{
		// Without input, face along the current world direction and release the controls.
		s_unit_record *object = UNIT_GET(unit_index);
		vector3f direction;

		if (object->parent_index == NONE)
		{
			direction = object->forward;
		}
		else
		{
			s_unit_record *parent = UNIT_GET(object->parent_index);
			transform4x3f const *node = (transform4x3f const *)((byte *)parent + parent->node_matrices_offset +
				object->attached_node_index * (long)sizeof(transform4x3f));

			real i = object->forward.i;
			real j = object->forward.j;
			real k = object->forward.k;

			direction.i = node->up.i * k + node->left.i * j + node->forward.i * i;
			direction.j = node->up.j * k + node->left.j * j + node->forward.j * i;
			direction.k = node->up.k * k + node->left.k * j + node->forward.k * i;
		}
		unit->look_goal = direction;
		unit->aim_goal = direction;
		unit->facing_goal = direction;
		unit->throttle = *g_real_math_zero_vector3d;
		unit->input_buttons = 0;
	}
	if (!(TEST_FIELD_BIT((definition->unit.flags >> _unit_skip_control_update_bit) & 1)))
	{
		bool ignore_crew = TEST_FIELD_BIT((unit->state_flags >> _unit_ignore_crew_controls_bit) & 1);

		// Pulse forced primary fire but keep the trigger fully pulled between pulses.
		if (unit->forced_button_ticks > 0)
		{
			real fire;

			unit->input_buttons |= unit->forced_buttons;
			if (unit->forced_buttons & k_forced_primary_fire)
			{
				long period = real_to_long(g_game_time_globals->ticks_per_second * k_forced_fire_period_seconds);

				if (unit->forced_button_ticks % period == 0)
				{
					unit->input_buttons |= k_forced_primary_fire;
				}
				else
				{
					unit->input_buttons &= ~k_forced_primary_fire;
				}
				fire = 1.0f;
			}
			else
			{
				fire = 0.0f;
			}
			// The forced pull uses the same floating-point bits as player input.
			*(real *)&unit->main_fire_pull = fire;
			if (--unit->forced_button_ticks == 0)
			{
				unit->forced_buttons = 0;
			}
			keep_awake = true;
		}
		// Take movement from the driver and weapon controls from the gunner.
		if (!ignore_crew)
		{
			long driver_index = unit->driver_index;

			if (driver_index != NONE && !(TEST_FIELD_BIT(unit->body_depleted)))
			{
				s_unit_record *driver = UNIT_GET(driver_index);
				long animation_name = unit_animation_get_name(driver_index);
				bool copy_driver_input;

				// The seat animation decides when the driver takes or releases control.
				if (unit_animation_is_seat_entry(driver_index))
				{
					long phase = unit_animation_get_event_phase(driver_index, true);

					if (driver->controlling_player != NONE && !g_local_player_assignments->control_disabled)
					{
						copy_driver_input = phase != _before_animation_event;
					}
					else
					{
						copy_driver_input = phase == _animation_event_reached;
					}
				}
				else if (animation_name == _animation_exit || animation_name == _animation_eject)
				{
					copy_driver_input = unit_animation_get_event_phase(driver_index, true) == _before_animation_event;
				}
				else
				{
					copy_driver_input = true;
				}
				if (copy_driver_input)
				{
					unit->input_buttons |= driver->input_buttons & k_driver_buttons;
					unit->facing_goal = driver->facing_goal;
					unit->throttle = driver->throttle;
				}
				keep_awake = true;
			}
			// A player gunner with control enabled can aim during entry before firing.
			if (unit->gunner_index != NONE && !(TEST_FIELD_BIT(unit->body_depleted)) &&
				unit_animation_allows_gunner(unit_index))
			{
				long gunner_index = unit->gunner_index;
				s_unit_record *gunner = UNIT_GET(gunner_index);
				long animation_name = unit_animation_get_name(gunner_index);
				bool copy_aim;
				bool copy_controls;
				bool entering = false;
				bool leaving = false;

				if (unit_animation_is_seat_entry(gunner_index))
				{
					long phase = unit_animation_get_event_phase(gunner_index, true);

					entering = phase == _before_animation_event || phase == _animation_event_absent;
				}
				else if (animation_name == _animation_exit || animation_name == _animation_eject)
				{
					long phase = unit_animation_get_event_phase(gunner_index, true);

					leaving = phase == _animation_event_reached || phase == _animation_event_absent;
				}
				// Without player control, aim also waits for the entry event or the end of entry.
				if (gunner->controlling_player != NONE && !g_local_player_assignments->control_disabled)
				{
					copy_aim = !leaving;
					copy_controls = !leaving && !entering;
				}
				else
				{
					copy_aim = !leaving && !entering;
					copy_controls = !leaving && !entering;
				}
				if (copy_aim)
				{
					unit->aim_goal = gunner->aim_goal;
					unit->look_goal = gunner->aim_goal;
				}
				if (copy_controls)
				{
					unit->input_buttons |= gunner->input_buttons & k_weapon_buttons;
					unit->input_buttons |= gunner->input_buttons & k_gunner_melee_button;
					unit->main_fire_pull = gunner->main_fire_pull;
				}
				keep_awake = true;
			}
			// A rider's airborne dialogue requires more than four seconds without weapon input.
			if (unit->input_buttons & k_weapon_buttons)
			{
				unit->last_weapon_input_time = g_game_time_globals->game_time;
				keep_awake = true;
			}
		}
	}
	// boost_cycle_time counts up with zero cooldown and down through recovery and cooldown otherwise.
	bool boost_requested = (unit->object_type == _object_kind_vehicle && vehicle_is_performing_trick(unit_index)) || unit->input_buttons & k_unit_boost_button;
	if (TEST_FIELD_BIT((definition->unit.flags >> _unit_has_boost_bit) & 1) && (boost_requested || unit->boost_cycle_time > 0.0f))
	{
		if (unit->boost_cooldown_time == 0.0f)
		{
			real boost_duration = definition->unit.boost.boost_peak_time + definition->unit.boost.boost_rise_time;
			if (boost_requested)
			{
				unit->boost_cycle_time += g_game_time_globals->seconds_per_tick;
				if (boost_duration > unit->boost_cycle_time)
				{
					return true;
				}
			}

			// Early release shortens the calculated cooldown and, during the rise, recovery too.
			real recovery_time;
			real cooldown;
			if (boost_duration > unit->boost_cycle_time)
			{
				if (definition->unit.boost.boost_rise_time > unit->boost_cycle_time)
				{
					recovery_time = unit->boost_cycle_time / definition->unit.boost.boost_rise_time * definition->unit.boost.boost_fall_time;
				}
				else
				{
					recovery_time = definition->unit.boost.boost_fall_time;
				}
				cooldown = (unit->boost_cycle_time + recovery_time) * definition->unit.boost.dead_time / (definition->unit.boost.boost_fall_time + boost_duration);
			}
			else
			{
				recovery_time = definition->unit.boost.boost_fall_time;
				cooldown = definition->unit.boost.dead_time;
			}
			// The boost has a fixed brief cooldown if AI controls the driver or the driverless unit.
			if (unit_is_controlled_by_actor(unit_index))
			{
				cooldown = k_actor_boost_cooldown_seconds;
			}
			unit->boost_cycle_time = cooldown + recovery_time;
			unit->boost_cooldown_time = cooldown;
			return true;
		}
		unit->boost_cycle_time -= g_game_time_globals->seconds_per_tick;
		if (0.0f >= unit->boost_cycle_time)
		{
			unit->boost_cycle_time = 0.0f;
			unit->boost_cooldown_time = 0.0f;
		}
		return true;
	}
	return keep_awake;
}

// What one ray of a melee strike hits. This view of s_collision_test_result differs in material_type, whose class
// sets it to NONE before each ray is traced.
struct s_unit_melee_collision
{
	long type;
	real t;
	point3f point;
	s_location start_location;
	s_location end_location;
	c_surface_material_index material_type;
	byte unknown26[2];
	vector3f normal;
	real distance;
	long fog_plane_index;
	long level_instance_slot;
	long object_index;
	short region_index;
	short node_index;
	long packed_key;
	long bsp_leaf_index;
	long bsp_surface_index;
	long bsp_plane_index;
	byte surface_flags;
	byte breakable_index;
	short bsp_material_index;
};
CHECK_SIZE(s_unit_melee_collision, sizeof(s_collision_test_result));
CHECK_OFFSET(s_unit_melee_collision, bsp_surface_index, 0x50);
CHECK_OFFSET(s_unit_melee_collision, breakable_index, 0x59);

/* Finds the melee target and handles damage and the striker's response. Armed strikes favor bipeds.
   Unarmed boarders hit the parent. Riders in ordinary seats cannot damage the target.
   Suppressing damage still allows the response. Even a miss delays the player's next melee button attack by half a second. */
// @retail 0xcf3d0
void __stdcall unit_strike_melee(long unit_index, long animation_name, byte suppress_target_damage, real scale)
{
	s_unit_record *unit = UNIT_GET(unit_index);
	s_unit_definition *definition = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit_index));
	long weapon_index = unit_get_current_weapon(unit_index);
	c_surface_material_index material_index(g_surface_material_none);
	point3f point = unit->position;
	long hit_index = NONE;
	char damage_reporting_type = _damage_melee_ordinary;
	long self_damage_index = NONE;
	short shatter_bit_slot = NONE;
	long level_instance_slot = NONE;
	long bsp_surface_index = NONE;
	long damage_index = NONE;
	vector3f normal = *g_real_math_up3d;

	// Trace a five by five grid of rays through the weapon's melee box.
	if (weapon_index != NONE)
	{
		s_weapon_definition const *weapon_tag_record = (s_weapon_definition const *)UNIT_DEFINITION_GET(UNIT_GET(weapon_index));
		// The weapon's melee box is addressed by byte offset to match the original's code.
		// This is &weapon_tag_record->melee.
		s_unit_melee_box const *melee_box =
			(s_unit_melee_box const *)((byte const *)weapon_tag_record + offsetof(s_weapon_definition, melee));
		short hit_type = NONE;
		real hit_t; // fraction of the ray at which hit_index was struck
		point3f eye_position;

		damage_reporting_type = melee_box->damage_reporting_type & k_damage_reporting_mask;
		unit_get_eye_position(unit_index, &eye_position);
		{
			vector3f across;
			vector3f up;

			vector3f_normalize_get_length(vector3f_get_any_perpendicular(&unit->aim_direction, &across));
			cross3f(&unit->aim_direction, &across, &up);
			direction_scale(&across, melee_box->width * 0.5f, &across);
			direction_scale(&up, melee_box->height * 0.5f, &up);
			for (long i = -k_melee_grid_radius; i <= k_melee_grid_radius; i++)
			{
				for (long j = -k_melee_grid_radius; j <= k_melee_grid_radius; j++)
				{
					vector3f ray;
					s_unit_melee_collision collision;

					ray.i = unit->aim_direction.i * melee_box->depth + ((real)i * across.i + (real)j * up.i);
					ray.j = unit->aim_direction.j * melee_box->depth + ((real)i * across.j + (real)j * up.j);
					ray.k = unit->aim_direction.k * melee_box->depth + ((real)i * across.k + (real)j * up.k);
					if (!collision_trace_line(k_collision_shot_mask, &eye_position, &ray, unit_index, NONE, (s_collision_test_result *)&collision))
					{
						continue;
					}
					/* The last ray to hit sets the impact point and normal even if another ray wins the target. */
					point = collision.point;
					normal = collision.normal;
					switch (collision.type)
					{
					case _collision_hit_level:
					case _collision_hit_instance:
						if (hit_index == NONE)
						{
							material_index = collision.material_type;
							if (collision.surface_flags & k_surface_breakable_flag)
							{
								shatter_bit_slot = collision.breakable_index;
								level_instance_slot = collision.level_instance_slot;
								bsp_surface_index = collision.bsp_surface_index;
							}
						}
						break;
					case _collision_hit_object:
					{
						long object_index = collision.object_index;
						s_object_common_datum *object = UNIT_GET(object_index);

						if (object->object_type == _object_kind_weapon && object->parent_index != NONE)
						{
							object_index = object->parent_index;
							object = UNIT_GET(object_index);
						}
						if (hit_index == NONE || (object->object_type == _object_kind_biped && hit_type == _object_kind_biped && hit_t > collision.t) ||
							(object->object_type == _object_kind_biped && hit_type != _object_kind_biped))
						{
							hit_index = object_index;
							hit_type = (char)object->object_type;
							material_index = collision.material_type;
							hit_t = collision.t;
						}
						break;
					}
					}
				}
			}
		}
		// Choose the damage and response pair for this strike.
		s_unit_melee_entry const *melee = 0;
		switch (animation_name)
		{
		case _animation_melee:
		case _animation_melee_first:
		case _animation_melee_random_0:
		case _animation_melee_random_1:
		case _animation_melee_random_2:
		case _animation_melee_random_3:
			melee = &melee_box->entries[_melee_entry_first];
			break;
		case _animation_melee_second:
			melee = &melee_box->entries[_melee_entry_second];
			break;
		case _animation_melee_third:
			melee = &melee_box->entries[_melee_entry_third];
			break;
		case _animation_lunge_strike:
		case _animation_airborne_lunge_strike:
			melee = &melee_box->entries[_melee_entry_lunge];
			break;
		}
		if (melee)
		{
			damage_index = melee->damage.tag_index;
			self_damage_index = melee->response.tag_index;
		}
		if (damage_index == NONE)
		{
			damage_index = weapon_tag_record->melee_damage_index;
		}
		if (self_damage_index == NONE)
		{
			self_damage_index = weapon_tag_record->melee_self_damage_index;
		}
		if (damage_index == NONE)
		{
			damage_index = definition->unit.melee_damage.tag_index;
		}
	}
	else
	{
		// An unarmed boarder hits the parent. Without model damage data, the material stays NONE.
		if (unit->parent_index != NONE && unit->parent_seat_index != NONE)
		{
			s_unit_definition *parent_definition = (s_unit_definition *)UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index));
			if (TEST_FIELD_BIT(UNIT_SEATS((byte *)parent_definition)[unit->parent_seat_index].flags.is_boarding_seat))
			{
				hit_index = unit->parent_index;
				damage_index = definition->unit.boarding_melee.boarding_melee_damage.tag_index;
				self_damage_index = definition->unit.boarding_melee.boarding_melee_response.tag_index;
				long model_index = parent_definition->object.model_tag_index;
				if (model_index != NONE)
				{
					s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[model_index & k_tag_index_mask].bytes;

					if (model->damage_info_count)
					{
						material_index = c_surface_material_index(model->damage_info->default_material_index);
					}
				}
			}
		}
	}
	// A hit can affect a breakable surface even without a target object.
	if (damage_index != NONE && (hit_index != NONE || shatter_bit_slot != NONE))
	{
		s_unit_melee_hit hit;

		hit.object_index = hit_index;
		hit.shatter_bit_slot = shatter_bit_slot;
		hit.level_instance_slot = level_instance_slot;
		hit.bsp_surface_index = bsp_surface_index;
		hit.material_index = material_index.m_index;
		/* stored through a char, so that a bool field gets the whole number too */
		*(char *)&hit.damage_reporting_type = damage_reporting_type;
		hit.damage_scale = 0.0f > scale ? 0.0f : (scale > 1.0f ? 1.0f : scale);
		if ((unit->parent_index == NONE || unit->parent_seat_index == NONE ||
			TEST_FIELD_BIT(UNIT_SEATS(UNIT_DEFINITION_GET(UNIT_GET(unit->parent_index)))[unit->parent_seat_index].flags.is_boarding_seat)) && !suppress_target_damage)
		{
			/* A local client asks the host to damage a replicated object or map surface. Without a controlling
			   player, both the driver and gunner must be local. */
			if (simulation_unit_is_local_on_client(unit_index, _control_fallback_driver))
			{
				simulation_event_request_melee_damage(unit_index, &hit, damage_index);
			}
			else if (!game_is_distributed_client())
			{
				unit_apply_melee_damage(unit_index, damage_index, &hit);
			}
		}
	}
	// Skipping target damage still allows impact sounds and the striker's response.
	// On a distributed client, the response can include local camera effects, rumble and sound.
	if (global_material_get(material_index.m_index))
	{
		unit_play_melee_impact_sounds(unit_index, damage_index, material_index, &point, &normal);
		if (self_damage_index != NONE)
		{
			s_damage_event damage;

			damage.material_index = NONE;
			damage_event_initialize(&damage, self_damage_index);
			damage.flags |= k_damage_scale_for_actor;
			damage.origin = unit->bounds_center;
			damage.direction.i = 0.0f - unit->aim_direction.i;
			damage.direction.j = 0.0f - unit->aim_direction.j;
			damage.direction.k = 0.0f - unit->aim_direction.k;
			damage.position = unit->bounds_center;
			if (!game_is_distributed_client())
			{
				damage_apply_to_object(&damage, unit_index, NONE, NONE, NONE, NULL);
			}
			else
			{
				if (unit_get_player_index(unit_index) != NONE)
				{
					long player_index = unit_get_player_index(unit_index);
					long user_index = PLAYER_DATUM_AT(player_index)->user_index;

					if (user_index != NONE)
					{
						s_damage_owner owner;

						owner.player_index = NONE;
						owner.object_index = NONE;
						owner.team = NONE;
						owner.padding = 0;
						// The same full strength without marks for the direction as in unit_apply_weapon_recoil_damage.
						camera_effects_on_damage(user_index, self_damage_index, &owner, &damage.direction, 0, 1.0f, 1.0f, 0);
					}
				}
			}
		}
	}

	// Delay the player's next attack with the melee button.
	if (unit->controlling_player != NONE)
	{
		// The player's record is reached by its byte address to match the original's code.
		byte *player = (byte *)g_player_records->data + (unit->controlling_player & k_player_slot_mask) * sizeof(s_player_datum);

		player[offsetof(s_player_datum, secondary_melee_ticks_byte)] = (byte)real_to_long(g_game_time_globals->ticks_per_second * k_secondary_melee_delay_seconds);
	}
}

enum { _tag_code_unit = 'unit' };

// The unit type's entry among the object types. It has the layout of s_object_type_definition (object_dispatch.h) with
// the callbacks as an array. The hierarchy starts with the base object and the unit itself.
struct s_unit_type_definition_view
{
	char const *name;
	long group_tag;
	short datum_size;
	short scenario_datums_offset;
	long scenario_palette_offset_and_datum_size;
	void *functions[k_unit_callback_count];
	void *parent;
	void *self;
	void *remaining_hierarchy[k_object_type_hierarchy_size - 2];
	void *next;
};
CHECK_SIZE(s_unit_type_definition_view, sizeof(s_object_type_definition));
CHECK_OFFSET(s_unit_type_definition_view, parent, offsetof(s_object_type_definition, type_hierarchy));

// Does nothing. It fills a slot of the callback table for which units have no work.
void __stdcall callback_ignore_three_arguments(long first_input, long second_input, long third_input)
{
}

// Each callback stands beside the name of its slot in s_object_type_definition. NULL marks those that units do without.
s_unit_type_definition_view g_object_type_unit =
{
	"unit",
	_tag_code_unit,
	sizeof(s_unit_record),
	NONE,
	NONE,
	{
		NULL, // initialize
		NULL, // dispose
		NULL, // map_begin
		NULL, // map_end
		NULL, // on_structure_loaded
		NULL, // on_structure_unloading
		NULL, // adjust_placement
		(void *)unit_on_creation, // create
		NULL, // place
		NULL, // release_groups
		(void *)unit_on_creation_finished, // finish_creation
		(void *)unit_on_removal, // remove_object
		(void *)unit_on_update, // update
		NULL, // late_update
		NULL, // test_cluster_visibility
		(void *)unit_get_function_value, // query_function_value
		NULL, // attach_simulation_entity
		(void *)unit_clear_replicated_assignments, // detach_simulation_entity
		(void *)unit_on_object_removed, // on_object_removed
		(void *)unit_on_player_removed, // on_player_removed
		(void *)callback_ignore_three_arguments, // unknown_callback_60
		NULL, // on_parent_destroyed
		NULL, // adjust_move
		(void *)unit_adjust_node_orientations, // adjust_node_orientations
		(void *)unit_adjust_root_matrix, // adjust_root_matrix
		(void *)unit_adjust_node_matrices, // adjust_node_matrices
		NULL, // on_physics_detached
		(void *)unit_dialogue_adopt_sound, // on_sound_started
		(void *)callback_ignore_argument // callback_80
	},
	&g_object_type_base,
	&g_object_type_unit
};
