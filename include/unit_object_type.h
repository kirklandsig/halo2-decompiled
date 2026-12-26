/* Bipeds and vehicles share the unit controls for movement, aim, weapons, grenades and seats.
   The unit also handles damage, camouflage and the changes its player or the network requests. */

#ifndef UNIT_OBJECT_TYPE_H
#define UNIT_OBJECT_TYPE_H

#include "base_definitions.h"
#include "layout_checks.h"

/* String handle for the camouflage strength returned by unit_get_function_value. */
enum { _unit_function_camouflage = 0x11000088 };

/* Angles in radians. */
#define k_unit_half_turn 3.1415927f
#define k_unit_full_turn 6.2831855f
#define k_unit_eighth_turn 0.7853982f

enum
{
	k_unit_placement_common_bytes = 0x4c,
	k_unit_placement_closed = 2,
	_object_variant_child_bit = 26,
	_unit_physics_active_bit = 6,
	_unit_ride_acceleration_bit = 25,
	_vitality_request_death_bit = 5,
	_vitality_request_silent_death_bit = 6, /* Suppress the normal damage reaction. */
	k_vitality_request_death = 1 << _vitality_request_death_bit,
	k_vitality_request_silent_death = 1 << _vitality_request_silent_death_bit
};

enum
{
	_unit_input_main_primary_bit = 16,
	_unit_input_main_secondary_bit = 17,
	_unit_input_offhand_primary_bit = 21,
	_unit_input_offhand_secondary_bit = 22
};

enum
{
	_unit_aim_default = 0,
	_unit_aim_casual = 1,
	k_unit_boost_button = 0x800,
	k_unit_reload_button = 0x10000000
};

/* Each hand selects one inventory slot. Grenades have a separate count per type. */
enum
{
	_unit_hand_primary = 0,
	_unit_hand_offhand = 1,
	k_unit_hand_count = 2,
	k_unit_weapon_slot_count = 4,
	k_unit_grenade_type_count = 2,
	_weapon_cannot_be_stowed_bit = 3
};

/* Indices in the array filled by unit_get_weapon_pickup_options. */
enum
{
	_pickup_add_primary,
	_pickup_add_offhand,
	_pickup_replace_primary,
	_pickup_replace_offhand,
	k_weapon_pickup_option_count
};

/* unit_give_weapon chooses a hand and decides what to do with its old weapon.
   The two immediate modes skip the pickup event. */
enum
{
	_give_weapon_best = 0,
	_give_weapon_best_immediate = 1,
	_give_weapon_strip_inventory = 2,
	_give_weapon_primary = 3,
	_give_weapon_replace_primary = 4,
	_give_weapon_offhand = 5,
	_give_weapon_replace_offhand = 6,
	_give_weapon_offhand_immediate = 7
};

enum
{
	_drop_primary = 0,
	_drop_delete = 1,
	_drop_dual_primary = 2,
	_drop_offhand = 3,
	_select_most_recent_weapon = 0
};

enum
{
	_area_damage_melee = 0,
	_area_damage_landing = 1,
	_area_damage_flurry = 2,
	_melee_attack_category = 3
};

enum
{
	_animation_event_absent = 0,
	_animation_event_reached = 1,
	_before_animation_event = 2,
	/* Indexed hits and requested impulses set the same animation control bit. */
	k_playing_impulse = 1
};

/* Seat flags in s_unit_seat_definition. */
enum
{
	k_unit_seat_search_limit = 0x40,
	k_seat_hide_rider = 1,
	_seat_steer_bit = 2,
	_seat_controls_weapon_bit = 3,
	_seat_allows_weapons_bit = 5,
	_seat_boarding_bit = 11,
	_seat_take_target_bit = 13
};

/* A bit of s_unit_struct_definition::flags. A unit with it, such as a gun that is part of a vehicle,
   takes the unit that it is attached to as its gunner. */
enum { _unit_parent_is_gunner_bit = 26 };

/* The player compares a seat offer with nearby weapons, controls and other vehicles. */
enum
{
	_seat_rank_none = 0,
	_seat_rank_friendly_occupant = 1,
	_seat_rank_available = 2,
	_seat_rank_boarding = 3
};

/* The vehicle keeps the chosen direction until it finishes flipping. */
enum
{
	_vehicle_flipping_bit = 6,
	k_vehicle_flipping = 1 << _vehicle_flipping_bit,
	_flip_forward_negative = 1,
	_flip_forward_positive = 2,
	_flip_side_negative = 3,
	_flip_side_positive = 4
};

/* The unit part of a scenario placement. Only a positive body fraction overrides the default. */
struct s_unit_placement
{
	real initial_body_vitality;
	byte flags; /* Bit 0 placed dead, 1 vehicle closed, 2 block player entry. */
};

/* Each scenario biped or vehicle starts with the common object placement. */
struct s_scenario_unit_placement
{
	byte common[k_unit_placement_common_bytes];
	s_unit_placement unit;
};
CHECK_SIZE(s_scenario_unit_placement, 0x54);
CHECK_OFFSET(s_scenario_unit_placement, unit, 0x4c);
CHECK_OFFSET(s_scenario_unit_placement, unit.flags, 0x50);

/* a weapon of a starting profile and the rounds of its first magazine */
struct s_unit_starting_weapon
{
	dword group_tag;
	long tag_index;
	short rounds_loaded;
	word rounds_total;
};

enum
{
	k_unit_starting_weapon_count = 2
};

struct s_unit_starting_profile
{
	byte unknown00[0x20];
	real body_damage;
	real shield_damage;
	s_unit_starting_weapon weapons[k_unit_starting_weapon_count];
	byte grenade_counts[k_unit_grenade_type_count];
	byte unknown42[2];
};
CHECK_SIZE(s_unit_starting_profile, 0x44);
CHECK_OFFSET(s_unit_starting_profile, weapons, 0x28);
CHECK_OFFSET(s_unit_starting_profile, grenade_counts, 0x40);

struct s_object_seat;
union point3f;
union vector3f;

/* Walks directly attached units. Holds the last unit returned and the next child to inspect.
   An unseated child has seat_index set to NONE. */
struct s_unit_child_iterator
{
	long object_index;
	long unit_index;
	short seat_index;
	long next_index;
};
CHECK_SIZE(s_unit_child_iterator, 0x10);

struct s_damage_object;
struct s_unit_seat_definition;
struct s_unit_control_input;
// The HUD tracks the number of held weapons even when the seat prevents their use.
struct s_unit_weapon_hands
{
	byte unknown00[8];
	bool one;
	bool two;
	bool seat_disallows_weapons;
	byte unknown0b;
};
CHECK_SIZE(s_unit_weapon_hands, 0xc);
struct s_unit_melee_hit;
struct transform4x3f;
struct s_unit_type_definition_view;

/* The object system calls the unit handlers through this table. */
extern s_unit_type_definition_view g_object_type_unit;

/* Gives a new unit its starting weapons, requests the selected primary weapon and finds its
   driver and gunner. */
void __stdcall unit_on_creation_finished(long unit_index);

/* Update the unit for one tick. Return true if controls, weapons, aim and look, seat power or
   damage timers need to keep the object awake. */
bool __stdcall unit_on_update(long unit_index);

/* Apply the button mask for the next ticks of control input. Forced primary fire pulses every quarter second. */
void __stdcall unit_force_buttons_for_ticks(long unit_index, long ticks, long buttons);

/* Test for an entry, exit, boarding or ejection animation. */
bool __fastcall unit_animation_is_changing_seat(long unit_index);

/* Follow successive gunners to the last unit in the chain. Return NONE without a gunner. */
long __fastcall unit_get_last_gunner(long unit_index);

/* Current zero-based zoom level, or NONE for normal vision. */
short __fastcall unit_current_magnification_step(long unit_index);

/* Only bipeds can report a sprint. */
bool __fastcall unit_is_sprinting(long unit_index);

/* List up to maximum_count seats on living units, including variant children. Return the number written. */
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count);

/* Clears the death flag and restores normal biped physics. Outside client mode, the unit also clears its
   damage flags and restores regions marked for repair. */
void __fastcall unit_revive(long unit_index);

/* The head and body queries write marker positions in world space. */
void __fastcall unit_locate_head(long unit_index, point3f *position);
void __fastcall unit_get_body_marker_position(long unit_index, point3f *position);
void __fastcall unit_get_aim_direction(long unit_index, vector3f *aim);

/* Return the first weapon object held in neither hand, or NONE if none is stowed. */
long __fastcall unit_find_unused_weapon(long unit_index);

/* Check the driver for an actor if present, otherwise check the unit itself. */
bool __fastcall unit_is_controlled_by_actor(long object_index);
bool __fastcall unit_is_playing_hard_flinch(long unit_index);

/* Both airborne and grounded death animations count. */
bool __fastcall unit_is_playing_death_animation(long unit_index);

/* Both seat control queries return false for an out-of-range seat. */
bool __fastcall unit_seat_steers(long unit_index, short seat_index);
bool __fastcall unit_seat_controls_weapon(long unit_index, short seat_index);

/* Equipment object index or NONE. Weapons occupy separate slots. */
long __fastcall unit_carried_item_index(long unit_index);

/* Add delta to the count for type 0 or 1 without clamping, select that type and return the count. */
short __fastcall unit_give_grenades(long unit_index, short grenade_type, short delta);

/* Return the inventory count, or zero for type NONE. */
short __fastcall unit_grenades_left_of_type(long unit_index, short grenade_type);

/* Selected grenade type, or NONE before selection. */
short __fastcall unit_get_selected_grenade_type(long unit_index);

/* Clear the host assignment only if it names the departing player. */
void __stdcall unit_on_player_removed(long unit_index, long player_index);

/* Only tests bipeds. Vehicles return false even in flight. */
bool __fastcall unit_is_airborne(long unit_index);

/* Begin with the first direct child, including attachments outside seats. */
void __fastcall attached_unit_iterator_begin(long object_index, s_unit_child_iterator *iterator);

/* Return the next attached unit and record its index and seat in the iterator, or return null at the end. */
s_damage_object *__fastcall attached_unit_iterator_next(s_unit_child_iterator *iterator);

/* Clear both hand selections and delete the weapons and carried equipment. */
void __stdcall unit_on_removal(long unit_index);

/* Return the rank of the best offer. Write the seat owner and index, both NONE if no seat qualifies. */
short __stdcall unit_get_enterable_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index);

/* Return the first slot whose weapon cannot be stowed, or NONE. */
short __fastcall unit_find_unstowable_weapon_slot(long unit_index);

/* Search forward or backward for a type with grenades left, trying the starting type last.
   Direction zero tries it first. Start at type 0 for NONE. Return NONE if all counts are empty. */
short __fastcall unit_find_next_grenade_type(long unit_index, short grenade_type, short direction);

/* Zero the previous velocity. Record the unit's position on foot or its parent's position when
   seated. A missing seat marker leaves the previous position unchanged. */
void __fastcall unit_reset_ride_acceleration(long unit_index);

/* Return the seat occupied by this rider, or null if it has no seat on a parent unit. */
s_unit_seat_definition *__fastcall unit_get_seat_definition(long unit_index);

/* Interrupt weapon switches, first-magazine reloads and melee, request an offhand drop and stop overlays. */
void __fastcall unit_free_hands_for_seat(long unit_index);

/* Clear buttons and selections and set the facing, aim and look directions to forward. */
void __fastcall unit_control_state_set_defaults(s_unit_control_input *state);

/* How much of a player's camouflage is used up, 0 to 1. It rises while the camouflage is on (state 1) and
   falls in the ten seconds of recovery after it (state 2). */
real __fastcall unit_camouflage_get_spent_fraction(long unit_index);

/* On a network client, adopt the player and actor slot assigned by the host. */
void __fastcall unit_follow_network_controller(long unit_index);

/* Test the primary trigger in each hand for a charge in progress or a full charge. */
bool __fastcall unit_has_charging_or_charged_weapon(long unit_index);

/* Advance from level (NONE before the first) or return NONE after the last. Prefer the primary weapon's
   levels. A weapon without a sight may still block the unit's own zoom. */
short __fastcall unit_cycle_magnification(long unit_index, short level);

/* Request opening only for a seat with the open and close flag. Immediate completion takes
   precedence over holding the animation. Both requests ignore a unit or seat of NONE. */
void __fastcall vehicle_seat_request_opening(
	long unit_index, long seat_index, bool finish_immediately, bool should_hold_animation);

/* Request closing under the same conditions after a rider leaves. */
void __stdcall vehicle_seat_request_closing(
	long unit_index, long seat_index, bool finish_immediately, bool should_hold_animation);

/* Write 0 for no flinch, 1 for soft or 2 for hard. Character thresholds take precedence.
   With the unit thresholds only body damage can cause a hard flinch. */
void __fastcall unit_get_flinch_severity(long unit_index, long *result, real shield_damage, real body_damage);

/* Attach to the right hand, or the left if secondary. Use the unit's preferred marker on
   the weapon when present, otherwise the weapon's own hand marker. */
void __stdcall unit_attach_weapon_to_hand(long weapon_index, long unit_index, long secondary);

/* Put away both hands immediately and delete every weapon in the inventory. */
void __stdcall unit_strip_weapons(long unit_index);

/* End player-activated camouflage or do nothing if it is already recovering. In the ready state,
   subtract amount, keeping active strength at least 0.05. Cap the fade rate at limit per second,
   using 0.25 for a zero limit. */
void __fastcall unit_camouflage_weaken(long unit_index, real amount, real limit);

/* Tells whether the unit holds one weapon or two, and whether its seat keeps it from using them. */
void __fastcall unit_describe_held_weapons(long unit_index, s_unit_weapon_hands *hands);

/* Ask the occupant of the boarding target seat to eject. An immediate exit skips the saved death
   request. Always returns false, including when the occupant accepts. */
bool __stdcall unit_eject_boarded_occupant(long unit_index, bool request_death, bool eject_immediately);

/* Request an empty primary (0) or offhand (1) slot. Return false if the hand is already empty,
   a change to empty is pending or the request fails. */
bool __stdcall unit_put_away_hand_weapon(long unit_index, short hand, bool finish_immediately);

/* Return the primary weapon or NONE. Search weapon-sharing children depth first if necessary.
   On success, optionally write the index of the unit holding it. */
long __stdcall unit_find_usable_weapon(long object_index, long *holder_index);

/* Remove the slot's weapon using the requested drop mode. Clients and spent batteries force deletion,
   as do empty weapons in multiplayer that cannot be dual wielded. With select_next, replace a lost
   selection with the most recently readied eligible weapon. */
void __fastcall unit_remove_weapon_from_slot(long unit_index, long slot_index, long mode, bool select_next);

/* Start wandering once. With actor movement, store an offset of up to 25 degrees from that
   direction. Otherwise store a heading within 100 degrees of the unit's heading. */
void __fastcall unit_begin_wandering(long unit_index);

/* A seated unit uses the first weapon-sharing variant child of its parent if available.
   Otherwise a hidden rider or gunner aims through the parent. Return the input index in all
   other cases, including NONE. */
long __fastcall unit_get_aiming_object(long unit_index);

/* Copy one tick of s_unit_control_input. Accept a weapon selection only for the current version.
   A grenade type of NONE leaves the requested type alone. */
void __fastcall unit_apply_control_state(long object_index, void *control);

/* On a network client, leave a mismatched seat and enter the host's seat once detached.
   Wait for any exit or ejection in progress. */
void __fastcall unit_follow_network_seat(long unit_index);

/* Check seat permissions and weapon animations. NONE for mode_name uses the seat or current mode.
   Vehicles skip these tests. The weapon can still exclude players. */
bool __stdcall unit_can_ready_weapon(long unit_index, long mode_name, long weapon_index);

/* Apply the profile's weapons, damage and grenades. With reset, first heal and clear the inventory
   of weapons and grenades. With campaign_cleanup, mark weapons for removal when dropped.
   A unit or profile of NONE has no effect. */
void __fastcall unit_apply_starting_profile(
	long unit_index, short starting_profile_index, bool reset, bool campaign_cleanup);

/* Attachment, melee, throwing a grenade, switching weapons and reloading block zoom.
   Neither weapon may have a magazine waiting to chamber or chambering a round. */
bool __fastcall unit_can_zoom(long unit_index);

/* Pass the unit member of s_scenario_unit_placement. A unit placed dead loses its weapons, equipment and
   grenades. If it plays the ground death animation, playback jumps to 0.1 seconds before the end. */
void __stdcall unit_apply_placement(long unit_index, void const *placement);

/* Add one grenade if there is room and delete the pickup on success. Network clients only
   trigger the player hint and return false. */
bool __stdcall unit_pick_up_grenade(long unit_index, long grenade_index);

/* Find an active unit throwing a grenade, attacking in melee or still playing a death animation.
   Write the first matching index on success. On failure leave the output alone. */
bool __stdcall units_find_attacking_or_dying(long *unit_index_out);

/* Skip the offhand slot and prefer a weapon that cannot be stowed. Direction 1 or -1 cycles from
   slot, zero picks the most recently readied weapon. Start at slot 0 for NONE. Return NONE if none fits. */
short __stdcall unit_find_next_weapon_slot(long unit_index, long state_name, short slot, short direction);

/* Clears references to the removed object in the crew, inventory, replicated seat and action data. If the
   first hand is empty, selects another weapon for it. */
void __stdcall unit_on_object_removed(long unit_index, long object_index);

/* Mirror firing, chambering and charge animations on the unit and its gunner. Ignore stowed weapons. */
void __stdcall unit_on_weapon_state_changed(long unit_index, long weapon_index, long weapon_state);

/* Request a drop for a held weapon and remove a stowed one directly. Set select_next to replace its selection. */
void __fastcall unit_drop_weapon(long unit_index, long weapon_index, bool select_next);

/* Whether the body of the object's root is inside solid world geometry. False unless physics moves it. */
bool __stdcall object_root_is_outside_world(long object_index);

/* Return the animation name with the nearest start, or NONE. Optional point3f addresses receive
   the world seat marker if found and the animation start if chosen. */
long __stdcall unit_choose_seat_entry_animation(
	long unit_index, short seat_index, long vehicle_index, long marker_address, long start_address);

/* If the definition or objective changed, replace the weapon and copy the host's version and
   hand choices. A definition of NONE clears the slot. */
void __stdcall unit_replace_slot_weapon(
	long unit_index, long slot_index, long definition_index, short objective_index, dword const *weapon_selection);

/* Apply recoil damage at the unit's center against its aim. Network clients only show the local camera effect. */
void __fastcall unit_apply_weapon_recoil_damage(long unit_index, long definition_index);

/* Damage an object or try to shatter a surface, then cancel player camouflage.
   Machines that open on a melee hit move to the open position before taking damage. */
void __stdcall unit_apply_melee_damage(long unit_index, long definition_index, s_unit_melee_hit const *hit);

/* Do nothing without a parent. Riders request immediate exit. Other attachments detach and gain
   0.6 world units per second away from the parent, or forward if both positions coincide. */
void __fastcall unit_push_off_parent(long unit_index);

/* Predict the firing point at origin. A living biped on foot uses forward and offsets.
   Others shift the eyes, head (modes 1 and 2) or barrel (3, falling back to the head) by the
   displacement from the unit or its vehicle's ground position. */
void __stdcall unit_predict_aim_origin(
	long unit_index, short mode, point3f const *origin, vector3f const *forward, real const *offsets,
	point3f *point);

/* Transform a seated player's look in place using the parent's up axis. Return false without a
   player or seat, or when the seat uses the vehicle center and skips this transform. */
bool __fastcall unit_seat_transform_look_vector(long unit_index, vector3f *look);

/* Look up an animation input by name. Clamp unit values to 0 through 1 and mark positive values
   active. The primary weapon supplies its own outputs. Return false for an unavailable input. */
bool __stdcall unit_get_function_value(long unit_index, long name, real *function_value, bool *active);

/* Assign ordinary riders before boarders. Boarders may inherit the target seat's controls.
   Refresh attached units and notify the AI when the driver changes. */
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index);

/* Search around position or the current location at up to three radii, doubling radius on failure.
   A positive minimum_radius skips vertical and zero directions. Search below only if allowed.
   For a player, if ignore_index names a root object, require a clear path from its center of mass,
   ignoring that object's body along the path.
   On success, move the object and optionally write result. With physics off, move directly to
   a supplied position and copy it to result if present, but return false. */
bool __stdcall object_move_to_clear_spot(
	long object_index, long ignore_index, point3f const *position, point3f *result, real minimum_radius,
	real radius, bool allow_downward);

/* Holds a direction within the yaw and pitch limits that the unit's animation sets for its aim or, with
   looking, for its look relative to the aim. True if it changed the direction. */
bool __stdcall unit_clamp_aim_direction(long unit_index, vector3f *direction, bool looking);

/* Adjust point in place and return the root velocity. With use_aim, replace aim with the unit's aim.
   Optionally project onto the aim line through the eyes, apply forward, left and up offsets in world
   units and clip the result against walls seen from the eyes. */
void __stdcall unit_get_aim_origin(
	long unit_index, point3f *point, vector3f *aim, vector3f *velocity, real const *offsets, bool project,
	bool use_aim, bool clip);

/* Apply a landing, flurry or melee blast. The actor, boarding seat or weapon can supply the
   melee damage. Network clients skip the blast. */
void __fastcall unit_cause_area_damage(long unit_index, short type);

/* Check seat access, occupancy and both weapons. Players need a clear path to the vehicle root.
   Optional outputs report the occupant or NONE and whether this is a boarding seat, even on refusal. */
bool __stdcall vehicle_seat_can_take_unit(
	long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *is_boarding_seat);

/* Initialize from object placement data. Return false without animation state or if any of the
   animation, dialogue and action blocks cannot be allocated. Only allocation failure sets out_of_memory. */
bool __stdcall unit_on_creation(long unit_index, void const *creation, bool *out_of_memory);

/* Return true once the weapon occupies an inventory slot. The give mode selects which hand to
   free and whether to request a draw. A successful pickup can leave the weapon stowed. */
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);

/* Write k_weapon_pickup_option_count choices for adding or replacing in either hand.
   If the unit cannot ready the weapon, return false without writing. Game rules can veto
   the pickup even with an option set. Success also requests the weapon animations. */
bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *options);

/* Turn current toward desired for one tick. Limits are minimum and maximum yaw, then pitch, in
   radians in the optional frame. A full yaw range wraps. The next call uses velocity to predict
   the turn already in progress. velocity is the local axis times radians per second.
   Acceleration is in radians per second squared. */
void __fastcall unit_turn_direction_within_limits(
	transform4x3f const *frame, vector3f *current, vector3f const *desired, real tick_seconds, vector3f *velocity,
	real const *limits, real max_speed, real acceleration);

/* Cast a five by five grid through the weapon's melee box, preferring the nearest biped hit.
   Unarmed boarders strike the parent. Target damage uses scale clamped to 0 through 1.
   Suppressing it still allows impact sounds and a reaction on the attacker. */
void __stdcall unit_strike_melee(long unit_index, long animation_name, byte suppress_target_damage, real scale);

#endif
