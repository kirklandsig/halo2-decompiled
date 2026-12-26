/* Bipeds and vehicles share the unit object type. */

#ifndef UNIT_OBJECT_TYPE_H
#define UNIT_OBJECT_TYPE_H

#include "base_definitions.h"
#include "layout_checks.h"

#define k_unit_half_turn 3.1415927f
#define k_unit_full_turn 6.2831855f
#define k_unit_eighth_turn 0.7853982f

enum
{
	_unit_aim_default = 0,
	_unit_aim_casual = 1,
	k_unit_boost_button = 0x800,
	k_unit_reload_button = 0x10000000,
	k_unit_seat_search_limit = 0x40,
	k_unit_placement_closed = 2,
	_vehicle_flipping_bit = 6,
	k_vehicle_flipping = 1 << _vehicle_flipping_bit,
	_flip_forward_negative = 1,
	_flip_forward_positive = 2,
	_flip_side_negative = 3,
	_flip_side_positive = 4
};

struct s_unit_placement
{
	real initial_body_vitality;
	byte flags;
};

struct s_scenario_unit_placement
{
	byte common[0x4c];
	s_unit_placement unit;
};
CHECK_SIZE(s_scenario_unit_placement, 0x54);
CHECK_OFFSET(s_scenario_unit_placement, unit, 0x4c);
CHECK_OFFSET(s_scenario_unit_placement, unit.flags, 0x50);

// The pickup options describe the available hands. The request tells unit_give_weapon how to use them.
enum
{
	_pickup_add_primary,
	_pickup_add_offhand,
	_pickup_replace_primary,
	_pickup_replace_offhand,
	k_weapon_pickup_option_count
};

enum
{
	_weapon_cannot_be_stowed_bit = 3,
	_give_weapon_best = 0,
	_give_weapon_best_immediate = 1,
	_give_weapon_strip_inventory = 2,
	_give_weapon_primary = 3,
	_give_weapon_replace_primary = 4,
	_give_weapon_offhand = 5,
	_give_weapon_replace_offhand = 6,
	_give_weapon_offhand_immediate = 7,
	_drop_primary = 0,
	_drop_delete = 1,
	_drop_dual_primary = 2,
	_drop_offhand = 3,
	_area_damage_melee = 0,
	_area_damage_landing = 1,
	_area_damage_flurry = 2,
	k_update_grenade_counts = 0x400000,
	_unit_ride_acceleration_bit = 25,
	_vitality_request_death_bit = 5,
	_object_variant_child_bit = 26,
	k_seat_hide_rider = 1,
	_seat_steer_bit = 2,
	_seat_allows_weapons_bit = 5,
	_seat_boarding_bit = 11,
	_seat_take_target_bit = 13,
	_melee_attack_category = 3,
	_animation_event_absent = 0,
	_animation_event_reached = 1,
	_before_animation_event = 2,
	k_animation_try_default_set = 2,
	k_unit_animation_frozen = 1,
	// Indexed hits and requested impulses set the same animation control bit.
	k_playing_impulse = 1,
	_unit_physics_active_bit = 6,
	_unit_channel_base = 0,
	_unit_channel_movement = 1,
	_unit_channel_transition = 2,
	_unit_hand_primary = 0,
	_unit_hand_offhand = 1,
	k_unit_hand_count = 2,
	k_unit_weapon_slot_count = 4,
	k_unit_grenade_type_count = 2
};

struct s_object_seat;
union point3f;
union vector3f;
struct s_unit_child_iterator;
struct s_damage_object;
struct s_unit_seat_definition;
struct s_unit_control_input;
struct s_unit_weapon_hands;
struct s_unit_melee_hit;
struct transform4x3f;
struct s_unit_type_definition_view;

/* Gives a new unit its starting weapons, requests the selected primary weapon and finds its
   driver and gunner. */
void __stdcall unit_on_creation_finished(long unit_index);

/* Updates the unit for one tick. Only controls, weapons, aim and look, seat power and damage timers
   contribute to the return value. */
bool __stdcall unit_on_update(long unit_index);

/* Forced primary fire pulses every quarter second. */
void __stdcall unit_force_buttons_for_ticks(long unit_index, long ticks, long buttons);

bool __fastcall unit_animation_is_changing_seat(long unit_index);
long __fastcall unit_get_last_gunner(long unit_index);

/* Gets the zoom level the unit uses now, or -1 when it does not zoom. */
short __fastcall unit_current_magnification_step(long unit_index);

bool __fastcall unit_is_sprinting(long unit_index);

/* Lists the seats of the object and of the units that belong to it, and returns their number. */
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count);

/* Clears the death flag and restores normal biped physics. Outside client mode, the unit also clears its
   damage flags and restores regions marked for repair. */
void __fastcall unit_revive(long unit_index);

void __fastcall unit_locate_head(long unit_index, point3f *position);
void __fastcall unit_get_body_marker_position(long unit_index, point3f *position);
void __fastcall unit_get_aim_direction(long unit_index, vector3f *vector);
long __fastcall unit_find_unused_weapon(long unit_index);
bool __fastcall unit_is_controlled_by_actor(long object_index);
bool __fastcall unit_is_playing_hard_flinch(long unit_index);
bool __fastcall unit_is_playing_death_animation(long unit_index);
bool __fastcall unit_seat_steers(long unit_index, short seat_index);
bool __fastcall unit_seat_controls_weapon(long unit_index, short seat_index);
long __fastcall unit_carried_item_index(long unit_index);

/* Adds grenades of a type to the unit, selects that type and returns the new count. */
short __fastcall unit_give_grenades(long unit_index, short grenade_type, short delta);

short __fastcall unit_grenades_left_of_type(long unit_index, short grenade_type);
short __fastcall unit_get_selected_grenade_type(long unit_index);

// Forget a removed player that the host had assigned to the unit.
void __stdcall unit_on_player_removed(long unit_index, long player_index);

bool __fastcall unit_is_airborne(long unit_index);
void __fastcall attached_unit_iterator_begin(long object_index, s_unit_child_iterator *iterator);
s_damage_object *__fastcall attached_unit_iterator_next(s_unit_child_iterator *iterator);
void __stdcall unit_on_removal(long unit_index);

// The player compares the seat offer with nearby weapons, controls and other vehicles.
enum
{
	_seat_rank_none = 0,
	_seat_rank_friendly_occupant = 1,
	_seat_rank_available = 2,
	_seat_rank_boarding = 3
};

// Return the rank of the best seat and the object that owns it.
short __stdcall unit_get_enterable_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index);

/* The slot of the first weapon that cannot be put away (bit 3 of its definition's flags), or NONE. */
short __fastcall unit_find_unstowable_weapon_slot(long unit_index);

/* The next grenade type the unit has, counted up from the given one, or down for a negative direction; the
   given type comes last. With direction 0 it comes first. NONE if the unit has no grenades. */
short __fastcall unit_find_next_grenade_type(long unit_index, short grenade_type, short direction);

/* Restarts the measuring of the unit's ride acceleration (unit_update_ride_acceleration) at its present
   place and at rest. */
void __fastcall unit_reset_ride_acceleration(long unit_index);

s_unit_seat_definition *__fastcall unit_get_seat_definition(long unit_index);

/* Frees the unit's hands for a seat: stops weapon switches, reloads and a melee attack, drops the second
   weapon and stops the overlay animations. */
void __fastcall unit_free_hands_for_seat(long unit_index);

/* Fills a control state with neutral values: no buttons, no weapon choice and default directions. */
void __fastcall unit_control_state_set_defaults(s_unit_control_input *state);

/* How much of a player's camouflage is used up, 0 to 1. It rises while the camouflage is on (state 1) and
   falls in the ten seconds of recovery after it (state 2). */
real __fastcall unit_camouflage_get_spent_fraction(long unit_index);

/* On a network client (mode 4), gives the unit the player and the actor that the host assigned to it. */
void __fastcall unit_follow_network_controller(long unit_index);

/* Whether the first trigger of a weapon in either hand is charging or charged (states 1 and 2). */
bool __fastcall unit_is_charging_weapon(long unit_index);

/* Returns the next zoom level or NONE after the last. The first weapon's zoom takes precedence. Without
   weapon zoom, the unit uses the global levels unless weapon flag 16 blocks them. */
short __fastcall unit_cycle_magnification(long unit_index, short level);

/* Opens the vehicle for a rider of the seat, if the seat asks for it (bit 15). */
void __fastcall vehicle_seat_request_opening(long unit_index, long seat_index, bool finish_immediately, bool should_hold_animation);

/* Closes the vehicle after a rider of the seat, if the seat asks for it (bit 15). */
void __stdcall vehicle_seat_request_closing(long unit_index, long seat_index, bool finish_immediately, bool should_hold_animation);

/* How hard the unit flinches from its recent shield and body damage: 0 not at all, 1
   softly, 2 hard. */
void __fastcall unit_get_flinch_severity(long unit_index, long *result, real shield_damage, real body_damage);

/* Attaches the weapon to the right hand or, if secondary, the left. The unit definition specifies both
   hand markers and a preferred marker on the weapon. If absent, the weapon supplies its own at +0x284. */
void __stdcall unit_attach_weapon_to_hand(long weapon_index, long unit_index, long secondary);

void __stdcall unit_strip_weapons(long unit_index);

/* Takes an amount from the camouflage and lets it come back by at most limit per second (0 means 0.25). */
void __fastcall unit_camouflage_weaken(long unit_index, real amount, real limit);

/* Tells whether the unit holds one weapon or two, and whether its seat keeps it from using them. */
void __fastcall unit_describe_held_weapons(long unit_index, s_unit_weapon_hands *hands);

/* Throws out the rider of the seat that the unit's boarding seat leads to. Always returns
   false. */
bool __stdcall unit_eject_boarded_occupant(long unit_index, bool request_death, bool eject_immediately);

/* Puts away the weapon in one of the unit's hands (0 or 1); true if the unit began to. */
bool __stdcall unit_put_away_hand_weapon(long unit_index, short hand, bool finish_immediately);

/* Searches for a weapon in the first hand, checking this unit first and then searching attached units with
   definition flag 27 depth first. On success, holder_index can receive the unit that holds it. */
long __stdcall unit_find_usable_weapon(long object_index, long *holder_index);

/* Removes a weapon by mode. */
void __fastcall unit_remove_weapon_from_slot(long unit_index, long slot_index, long mode, bool select_next);

/* Starts wandering once (state bit 21). The initial heading varies by up to 25 degrees from the actor's
   movement or, if that direction is unavailable, up to 100 degrees from the unit's heading. */
void __fastcall unit_begin_wandering(long unit_index);

/* A seated unit aims through its parent if seat bit 0 or 3 is set. */
long __fastcall unit_get_aiming_object(long unit_index);

/* Gives the unit its control input. The choice of weapons counts only if it was made for the present
   weapon set, and a grenade type of NONE changes nothing. */
void __fastcall unit_apply_control_state(long object_index, void *control);

/* On a network client (mode 4), brings the unit to the seat the host says. It leaves any other seat at
   once, unless it is leaving already, and enters the right one. */
void __fastcall unit_follow_network_seat(long unit_index);

/* Vehicles skip the seat and animation checks. */
bool __stdcall unit_can_ready_weapon(long unit_index, long mode_name, long weapon_index);

/* Gives the unit a starting profile of the scenario: weapons, a loss of shield and body, and grenades.
   reset first takes away its weapons and grenades and heals it; campaign_cleanup marks the weapons for removal when dropped. */
void __fastcall unit_apply_starting_profile(
	long unit_index, short starting_profile_index, bool reset, bool campaign_cleanup);

bool __fastcall unit_can_zoom(long unit_index);

/* Applies the scenario's placement to the unit. A unit placed dead loses its weapons, equipment and
   grenades. If it plays the ground death animation, playback jumps to 0.1 seconds before the end. */
void __stdcall unit_apply_placement(long unit_index, void const *placement);

/* Picks up a grenade if the unit has room for one more of its type, and deletes the object. A network
   client (mode 4) only shows the player the hint. */
bool __stdcall unit_pick_up_grenade(long unit_index, long grenade_index);

/* Checkpoints and respawns can wait for a grenade throw, a melee attack or an unfinished death animation
   on the ground or in the air. Returns the first such unit through unit_index_out. */
bool __stdcall units_find_attacking_or_dying(long *unit_index_out);

enum
{
	_select_most_recent_weapon = 0
};

// Skip the offhand weapon. A weapon that cannot be stowed takes priority.
// Otherwise use the direction to cycle slots or pick the last weapon readied.
short __stdcall unit_find_next_weapon_slot(long unit_index, long state_name, short slot, short direction);

/* Clears references to the removed object in the crew, inventory, replicated seat and action data. If the
   first hand is empty, selects another weapon for it. */
void __stdcall unit_on_object_removed(long unit_index, long object_index);

void __stdcall unit_on_weapon_state_changed(long unit_index, long weapon_index, long weapon_state);
void __fastcall unit_drop_weapon(long unit_index, long weapon_index, bool select_next);

/* Whether the body of the object's root is inside solid world geometry. False unless physics moves it. */
bool __stdcall object_root_is_outside_world(long object_index);

/* Chooses the entry animation starting nearest the unit, or NONE. The optional outputs
   receive the seat marker position and the starting point of the animation. */
long __stdcall unit_choose_seat_entry_animation(
	long unit_index, short seat_index, long vehicle_index, long marker_address, long start_address);

/* Matches a slot to the host's weapon definition and objective index. */
void __stdcall unit_replace_slot_weapon(
	long unit_index, long slot_index, long definition_index, short objective_index, dword const *weapon_selection);

/* Damages the unit from its center and against its aim, as the recoil of its weapon. A network client
   (mode 4) only shows the effect on the player's screen. */
void __fastcall unit_apply_weapon_recoil_damage(long unit_index, long definition_index);

/* Applies melee damage to an object or tries to shatter a breakable surface, then switches off player
   camouflage. A machine (object type 7) with bit 5 at +0x1cc first moves to position 1. */
void __stdcall unit_apply_melee_damage(long unit_index, long definition_index, s_unit_melee_hit const *hit);

/* A seated unit requests immediate exit (0x1e). Otherwise the unit detaches and adds 0.6 to its velocity
   away from its parent's world position, or along its own forward axis if the positions coincide. */
void __fastcall unit_push_off_parent(long unit_index);

/* Predicts aim from origin. */
void __stdcall unit_predict_aim_origin(
	long unit_index, short mode, point3f const *origin, vector3f const *forward, real const *offsets,
	point3f *point);

/* Turns a player's look direction from the frame of the seat into the world, unless the seat has bit 4. */
bool __fastcall unit_seat_transform_look_vector(long unit_index, vector3f *vector);

bool __stdcall unit_get_function_value(long unit_index, long name, real *function_value, bool *active);

/* Assigns drivers and gunners recursively and alerts the AI to driver changes. */
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index);

/* Searches near position or the object's current location, doubling the radius for up to three tries. */
bool __stdcall object_move_to_clear_spot(
	long object_index, long ignore_index, point3f const *position, point3f *result, real minimum_radius,
	real radius, bool allow_downward);

/* Holds a direction within the yaw and pitch limits that the unit's animation sets for its aim or, with
   looking, for its look relative to the aim. True if it changed the direction. */
bool __stdcall unit_clamp_aim_direction(long unit_index, vector3f *direction, bool looking);

void __stdcall unit_get_aim_origin(
	long unit_index, point3f *point, vector3f *aim, vector3f *velocity, real const *offsets, bool project,
	bool use_aim, bool clip);

/* Does the blast damage of a unit's strike: type 1 a landing, 2 a flurry, else its melee damage, which its
   actor, a boarding seat or its weapon may replace. */
void __fastcall unit_cause_area_damage(long unit_index, short type);

bool __stdcall vehicle_seat_can_take_unit(
	long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *grouped);

/* Sets up a new unit: its fields, its three blocks of extra memory (out_of_memory if there is no room),
   its grenades, animation and eye nodes. */
bool __stdcall unit_on_creation(long unit_index, void const *creation, bool *out_of_memory);

// Store the weapon in a free slot and request the hand change selected by mode.
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);

// Fill the add and replace options for both hands if the unit can ready this weapon.
bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *options);

/* Turns a direction toward a desired one for one tick (rate, in seconds) within limits: the lowest and
   highest yaw, then pitch, in the frame if there is one. velocity is the axis times the speed and is
   kept from tick to tick. */
void __fastcall unit_turn_direction_within_limits(
	transform4x3f const *frame, vector3f *current, vector3f const *desired, real rate, vector3f *velocity,
	real const *limits, real max_speed, real acceleration);

/* Armed strikes cast a 5 by 5 grid of rays. */
void __stdcall unit_strike_melee(long unit_index, long animation_name, byte suppress_target_damage, real scale);

extern s_unit_type_definition_view g_object_type_unit;

#endif
