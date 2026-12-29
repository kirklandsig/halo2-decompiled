/* Bipeds and vehicles share the unit controls for movement, aim, weapons, grenades and seats.
   Start with g_object_type_unit for the object callbacks and unit_on_update for the work of one tick.
   Units also handle damage, camouflage and requests from players and the network.
   object_move_to_clear_spot and object_root_is_outside_world work on objects of any kind.
   Here, "client" means a distributed client (_simulation_distributed_client).
   It leaves the decisions described below to the host. The game also has a separate synchronous client mode. */

#ifndef UNIT_OBJECT_TYPE_H
#define UNIT_OBJECT_TYPE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "aim_origin_modes.h"

/* String handle for the camouflage strength returned by unit_get_function_value. */
enum { _unit_function_camouflage = 0x11000088 };

/* Angles in radians. */
#define k_unit_half_turn 3.1415927f
#define k_unit_full_turn 6.2831855f
#define k_unit_eighth_turn 0.7853982f

/* s_unit_placement::flags, the choices of a level's author for a placed unit */
enum
{
	k_unit_placement_dead = 1,
	k_unit_placement_closed = 2, /* a vehicle that starts closed */
	k_unit_placement_block_entry = 4 /* players cannot get in */
};

/* The size in bytes of the placement that a scenario has for an object of any kind. The unit's own part follows it. */
enum { k_unit_placement_common_bytes = 0x4c };

/* A bit of s_object_common_datum::object_flags. The object is a part that the model variant attached to its parent. */
enum { _object_variant_child_bit = 26 };

/* A bit of s_object_common_datum::rigid_body_flags. The object's physics component belongs in the physics world
   if it has one. */
enum { _unit_physics_active_bit = 6 };

/* Bits of s_object_common_datum::vitality_flags that ask for the object's death on its next update. */
enum
{
	_vitality_request_death_bit = 5,
	_vitality_request_silent_death_bit = 6, /* Suppress the normal damage reaction. */
	k_vitality_request_death = 1 << _vitality_request_death_bit,
	k_vitality_request_silent_death = 1 << _vitality_request_silent_death_bit
};

/* Bits of s_unit_control_input::buttons and s_unit_record::input_buttons: the triggers of each hand's weapon,
   then three more buttons as masks. unit_object_type.cpp has the other bits that a weapon reads. */
enum
{
	_unit_input_main_primary_bit = 16,
	_unit_input_main_secondary_bit = 17,
	_unit_input_offhand_primary_bit = 21,
	_unit_input_offhand_secondary_bit = 22,
	k_unit_boost_button = 0x800,
	k_unit_lower_weapon_button = 0x8000000,
	k_unit_reload_button = 0x10000000
};

/* s_unit_control_input::aiming_mode and s_unit_record::aiming_mode. Casual aim turns at a speed of its own. */
enum
{
	_unit_aim_default = 0,
	_unit_aim_casual = 1
};

/* Each hand selects one inventory slot or NONE. Grenades have a separate count per type. */
enum
{
	_unit_hand_primary = 0,
	_unit_hand_offhand = 1,
	k_unit_hand_count = 2,
	k_unit_weapon_slot_count = 4,
	k_unit_grenade_type_count = 2
};

/* A bit of s_weapon_definition::flags. The unit cannot put the weapon away. */
enum { _weapon_cannot_be_stowed_bit = 3 };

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

/* What happens to a weapon that leaves its slot. _drop_default is the ordinary toss from the unit's default marker,
   for stowed weapons, grenades and equipment too. When dual wielding, each hand tosses its weapon from a marker of
   its own. */
enum
{
	_drop_default = 0,
	_drop_delete = 1,
	_drop_dual_primary = 2,
	_drop_offhand = 3,
	_drop_keep_object = 4 /* Only the slot empties. For a weapon that is itself deleted (unit_on_object_removed). */
};

/* With this direction, unit_find_next_weapon_slot prefers the most recently held eligible weapon
   unless it finds one that cannot be stowed. */
enum { _select_most_recent_weapon = 0 };

/* The kinds of blast in unit_cause_area_damage. */
enum
{
	_area_damage_melee = 0,
	_area_damage_landing = 1,
	_area_damage_flurry = 2
};

/* What unit_animation_get_event_phase returns: whether the clip has the event and has come to it */
enum
{
	_animation_event_absent = 0,
	_animation_event_reached = 1,
	_before_animation_event = 2
};

/* The low bit of the first word of s_unit_animation_control. Indexed hits and requested one-shot animations set it
   on startup. */
enum { k_playing_impulse = 1 };

/* The most seats that the search for the best one looks at */
enum { k_unit_seat_search_limit = 0x40 };

/* s_unit_seat_definition::flag_bits: first a mask, then bit numbers. unit_object_type.cpp has more of them. */
enum
{
	k_seat_hide_rider = 1,
	_seat_steer_bit = 2,
	_seat_controls_weapon_bit = 3,
	_seat_allows_weapons_bit = 5,
	_seat_boarding_bit = 11,
	_seat_take_target_bit = 13
};

/* This bit of s_unit_struct_definition::flags lets a unit without an actor take its parent unit as its gunner.
   A gun attached to a vehicle can use the vehicle this way. */
enum { _unit_parent_is_gunner_bit = 26 };

/* What unit_get_enterable_seat says of the best seat, from the worst offer to the best. player_interaction.cpp
   compares it with nearby weapons, controls and other vehicles. */
enum
{
	_seat_rank_none = 0,
	_seat_rank_friendly_occupant = 1,
	_seat_rank_available = 2,
	_seat_rank_boarding = 3
};

/* A bit of s_vehicle_record::driving_flags. The vehicle is being turned over. */
enum
{
	_vehicle_flipping_bit = 6,
	k_vehicle_flipping = 1 << _vehicle_flipping_bit
};

/* s_vehicle_record::flip_mode, the axis and direction of the turn. The vehicle keeps them until the flip ends. */
enum
{
	_flip_forward_negative = 1,
	_flip_forward_positive = 2,
	_flip_side_negative = 3,
	_flip_side_positive = 4
};

/* The unit part of a scenario placement. Only a positive body fraction overrides the default. */
struct s_unit_placement
{
	real initial_body_vitality;
	byte flags; /* k_unit_placement_dead, k_unit_placement_closed and k_unit_placement_block_entry */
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

/* What a unit starts with, from the scenario. The two damages are fractions taken off its health and shield. */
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
/* Which hands hold a weapon. The HUD counts held weapons even when the seat forbids use. primary_only and both_hands
   exclude each other, and both require a primary weapon. */
struct s_unit_weapon_hands
{
	byte unknown00[8];
	bool primary_only;
	bool both_hands;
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

/* Update the unit for one tick and return true if it needs to stay awake.
   Only controls, weapons, aim and look, seat power and damage timers contribute to that decision. */
bool __stdcall unit_on_update(long unit_index);

/* Apply the button mask for the given number of control ticks. Main-hand primary fire pulses when
   the ticks remaining are a multiple of a quarter second rounded to ticks. Other masked buttons
   stay set. The gunner can still add primary fire after the test. */
void __stdcall unit_force_buttons_for_ticks(long unit_index, long ticks, long buttons);

/* Returns true for a seat entry, exit, boarding or ejection animation.
   Poses that use the same entry or exit animations also count. */
bool __fastcall unit_animation_is_changing_seat(long unit_index);

/* Follow successive gunners to the last unit in the chain. Return NONE without a gunner. */
long __fastcall unit_get_last_gunner(long unit_index);

/* Returns the zoom level in use, counted from 0, or NONE for normal vision. */
short __fastcall unit_current_magnification_step(long unit_index);

/* Tells whether the unit is a sprinting biped. */
bool __fastcall unit_is_sprinting(long unit_index);

/* List up to maximum_count seats on living units, including variant children (units attached by the
   model variant). Return the number written. */
short __stdcall unit_get_seat_list(long object_index, s_object_seat *seats, short maximum_count);

/* Clears the death flag and restores normal biped physics. Outside client mode, the unit also clears its
   damage flags and restores regions marked for repair. */
void __fastcall unit_revive(long unit_index);

/* Write the world position of the head or body marker, possibly from a parent.
   If the marker is missing, use the unit's first model node. */
void __fastcall unit_locate_head(long unit_index, point3f *position);
void __fastcall unit_get_body_marker_position(long unit_index, point3f *position);

/* Writes the direction in which the unit aims now. */
void __fastcall unit_get_aim_direction(long unit_index, vector3f *aim);

/* Return the first weapon object held in neither hand, or NONE if none is stowed. */
long __fastcall unit_find_unused_weapon(long unit_index);

/* Tells whether an actor controls the unit's driver or, without a driver, the unit itself. */
bool __fastcall unit_is_controlled_by_actor(long unit_index);

/* Tells whether the base animation is a hard flinch. */
bool __fastcall unit_is_playing_hard_flinch(long unit_index);

/* Tells whether the base animation is a death, in the air or on the ground. */
bool __fastcall unit_is_playing_death_animation(long unit_index);

/* Tell whether the seat grants steering or weapon control. Both return false for an out-of-range seat. */
bool __fastcall unit_seat_steers(long unit_index, short seat_index);
bool __fastcall unit_seat_controls_weapon(long unit_index, short seat_index);

/* Returns the object index of the equipment that the unit carries, or NONE. Weapons occupy separate slots. */
long __fastcall unit_carried_item_index(long unit_index);

/* Add delta to the count for type 0 or 1 without clamping, select that type and return the count. */
short __fastcall unit_give_grenades(long unit_index, short grenade_type, short delta);

/* Returns how many grenades of a type the unit carries, or zero for type NONE. */
short __fastcall unit_grenades_left_of_type(long unit_index, short grenade_type);

/* Return the currently selected grenade type, or NONE before a selection.
   A pending change can still replace this selection before the next throw. */
short __fastcall unit_get_selected_grenade_type(long unit_index);

/* Forget the player that the host assigned to the unit if that player leaves the game. */
void __stdcall unit_on_player_removed(long unit_index, long player_index);

/* Tells whether the unit is a biped in the air. Vehicles return false even in flight. */
bool __fastcall unit_is_airborne(long unit_index);

/* Start a walk over the units attached to an object, at its first direct child. Attachments outside seats
   count too. */
void __fastcall attached_unit_iterator_begin(long object_index, s_unit_child_iterator *iterator);

/* Return the next attached unit and record its index and seat in the iterator, or return null at the end. */
s_damage_object *__fastcall attached_unit_iterator_next(s_unit_child_iterator *iterator);

/* Delete the unit's weapons and carried equipment and clear both hand selections when the unit is removed. */
void __stdcall unit_on_removal(long unit_index);

/* Find the best seat to offer the unit and return its rank, or _seat_rank_none if none qualifies.
   A seat occupied by a friendly actor can qualify even when the unit cannot enter it yet.
   Write the seat's owner and index, both NONE if no seat qualifies. */
short __stdcall unit_get_enterable_seat(long unit_index, long vehicle_index, long *object_index, short *seat_index);

/* Return the first slot whose weapon cannot be stowed, or NONE. */
short __fastcall unit_find_unstowable_weapon_slot(long unit_index);

/* Return the next grenade type the unit has, or NONE if all counts are empty.
   Negative directions search backward, all others forward. The starting type is the fallback unless
   direction is zero, which gives it first choice. Start at type 0 for NONE. */
short __fastcall unit_find_next_grenade_type(long unit_index, short grenade_type, short direction);

/* Restart the measuring of the ride's acceleration at rest. Records the unit's position on foot or its
   parent's position when seated. A missing seat marker leaves the previous position unchanged. */
void __fastcall unit_reset_ride_acceleration(long unit_index);

/* Return the seat occupied by this rider, or null if it has no seat on a parent unit. */
s_unit_seat_definition *__fastcall unit_get_seat_definition(long unit_index);

/* Prepare the unit's hands for entering or leaving a seat.
   Interrupt weapon switches, first-magazine reloads and the player's melee attack.
   Request an offhand drop and stop both action overlays. The primary weapon can stay in hand. */
void __fastcall unit_free_hands_for_seat(long unit_index);

/* Fill a control state with neutral input: no buttons, no selections, and facing, aim and look forward. */
void __fastcall unit_control_state_set_defaults(s_unit_control_input *state);

/* Return the fraction of the player's camouflage already spent, from 0 to 1.
   It rises while camouflage is on (state 1) and falls during the ten seconds of recovery (state 2). */
real __fastcall unit_camouflage_get_spent_fraction(long unit_index);

/* On a network client, try to match the host's choice of player, actor slot or neither. */
void __fastcall unit_follow_network_controller(long unit_index);

/* Tells whether the primary trigger of a weapon in either hand is charging or fully charged. */
bool __fastcall unit_has_charging_or_charged_weapon(long unit_index);

/* Return the next zoom level, or NONE after the last. Pass NONE for the first.
   If the primary weapon has zoom levels, use them and keep the given level while any magazine is busy.
   Otherwise use the unit's levels unless the weapon blocks them. */
short __fastcall unit_cycle_magnification(long unit_index, short level);

/* Ask a vehicle to open for a rider, if the seat has the open and close flag. Immediate completion takes
   precedence over holding the animation. Both requests ignore a unit or seat of NONE. */
void __fastcall vehicle_seat_request_opening(
	long vehicle_index, long seat_index, bool finish_immediately, bool should_hold_animation);

/* Ask the vehicle to close under the same conditions during or at the end of seat entry. */
void __stdcall vehicle_seat_request_closing(
	long vehicle_index, long seat_index, bool finish_immediately, bool should_hold_animation);

/* Rate how hard damage makes the unit flinch: 0 for not at all, 1 for soft or 2 for hard. The thresholds of
   the actor's character take precedence. With the unit thresholds only body damage can cause a hard flinch. */
void __fastcall unit_get_flinch_severity(long unit_index, long *result, real shield_damage, real body_damage);

/* Attach a weapon to the unit's right hand, or the left if secondary. Use the unit's preferred marker on
   the weapon when present, otherwise the weapon's own hand marker. */
void __stdcall unit_attach_weapon_to_hand(long weapon_index, long unit_index, long secondary);

/* Request an immediate switch to empty hands and delete all inventory weapons even if it fails. */
void __stdcall unit_strip_weapons(long unit_index);

/* Weaken camouflage. Try to switch off player camouflage and leave recovery alone.
   In the ready state, subtract amount, keeping active strength at least 0.05.
   Cap the fade rate at fade_rate_limit per second, using 0.25 for zero. */
void __fastcall unit_camouflage_weaken(long unit_index, real amount, real fade_rate_limit);

/* Record whether the unit holds a primary weapon alone or a weapon in each hand.
   Without a primary weapon, both flags stay false. Report the seat's weapon restriction separately. */
void __fastcall unit_describe_held_weapons(long unit_index, s_unit_weapon_hands *hands);

/* Ask the occupant of the boarding target seat to eject and always return false, even on acceptance.
   Immediate ejection keeps the stored death request. Animated ejection saves the new request_death value. */
bool __stdcall unit_eject_boarded_occupant(long unit_index, bool request_death, bool eject_immediately);

/* Request that the unit put away its primary (0) or offhand (1) weapon and return true on acceptance.
   If the hand is empty or a change to empty is pending, leave the desired selection alone and return false.
   Otherwise clear the desired selection before sending the request. It stays clear even if the request fails
   and the function returns false. */
bool __stdcall unit_put_away_hand_weapon(long unit_index, short hand, bool finish_immediately);

/* Return the primary weapon or NONE. Search weapon-sharing children depth first if necessary.
   On success, optionally write the index of the unit holding it. */
long __stdcall unit_find_usable_weapon(long unit_index, long *holder_index);

/* Remove the weapon using the requested drop mode. Distributed clients, spent batteries and empty multiplayer weapons
   that cannot be dual wielded require deletion. Missing models and units that delete drops also prevent a toss.
   Clear matching desired slots or, with select_next, prefer an unstowable weapon, then the most recently readied eligible one. */
void __fastcall unit_remove_weapon_from_slot(long unit_index, long slot_index, long mode, bool select_next);

/* Make the unit wander, if it does not already. With actor movement, store an offset of up to 25 degrees from
   that direction. Otherwise store a heading within 100 degrees of the unit's heading. */
void __fastcall unit_begin_wandering(long unit_index);

/* Returns the object that aims for the unit. For a seated unit, the parent's first weapon-sharing variant
   child takes precedence. Otherwise the parent aims if the seat hides the rider or grants weapon control.
   In all other cases, including NONE, the result is the unit itself. */
long __fastcall unit_get_aiming_object(long unit_index);

/* Give the unit one tick of control input (s_unit_control_input). A weapon selection counts only if it was made
   for the current version of the inventory. A grenade type of NONE leaves the requested type alone. */
void __fastcall unit_apply_control_state(long unit_index, void *control);

/* On a network client, request the host's seat once the unit has no parent.
   Request immediate exit from a wrong seat unless already exiting or being ejected.
   Interrupt boarding if the host removes the assignment. */
void __fastcall unit_follow_network_seat(long unit_index);

/* Tells whether the unit could draw the weapon: checks seat permissions and weapon animations. NONE for
   mode_name uses the seat or current mode. Vehicles skip these tests. The weapon can still exclude players. */
bool __stdcall unit_can_ready_weapon(long unit_index, long mode_name, long weapon_index);

/* Apply the scenario's starting weapons, damage and grenades. A unit or profile of NONE has no effect.
   With reset, first heal the unit and clear its weapons and grenades.
   With campaign_cleanup, allow removal of dropped weapons even with ammunition left. */
void __fastcall unit_apply_starting_profile(
	long unit_index, short starting_profile_index, bool reset, bool campaign_cleanup);

/* Tells whether the unit may zoom now. Attachment, melee, throwing a grenade, switching weapons and reloading
   block it. Neither weapon may have a magazine waiting to chamber or chambering a round. */
bool __fastcall unit_can_zoom(long unit_index);

/* Apply the unit member of s_scenario_unit_placement to a new unit. A unit placed dead loses its weapons,
   equipment and grenades. If it plays the ground death animation, playback jumps to 0.1 seconds before the
   end. */
void __stdcall unit_apply_placement(long unit_index, void const *placement);

/* Add a grenade that lies in the world to the unit's own and return true. Request deletion of the pickup.
   Without room for another grenade of that type, return false and leave the pickup alone.
   Room for another grenade of that type triggers the player hint for a player.
   Distributed clients stop at the hint check and return false. */
bool __stdcall unit_pick_up_grenade(long unit_index, long grenade_object_index);

/* Return true if an active unit throws a grenade, attacks in melee or plays an airborne
   or grounded death animation. Frozen clips and held death poses do not count as dying.
   Write the first matching index on success. Leave the output alone on failure. */
bool __stdcall units_find_attacking_or_dying(long *unit_index_out);

/* Return the next weapon slot the unit may draw from or NONE. Skip the offhand and prefer the first weapon that
   cannot be stowed. Direction 1 or -1 cycles forward or backward from slot. Zero scans forward from slot and breaks
   ties by most recent use. Start at slot 0 for NONE. A mode_name of NONE uses the seat label or current animation mode.
   */
short __stdcall unit_find_next_weapon_slot(long unit_index, long mode_name, short slot, short direction);

/* Clear references to the removed object in the crew, inventory, replicated seat and action data.
   If the primary hand is empty, set its desired slot to the next eligible weapon or NONE.
   The weapon switch takes place separately. */
void __stdcall unit_on_object_removed(long unit_index, long object_index);

/* Request matching animations on the unit and its gunner when a held weapon fires,
   chambers a round or reaches full charge. Ignore stowed weapons. */
void __stdcall unit_on_weapon_state_changed(long unit_index, long weapon_index, long weapon_state);

/* Drop a weapon from one of the unit's slots. Request a drop for a held weapon and remove a stowed weapon directly.
   With select_next, a hand that wanted the dropped weapon's slot chooses another weapon if possible.
   A primary drop tries to draw the desired weapon.
   The offhand ignores select_next. */
void __fastcall unit_drop_weapon(long unit_index, long weapon_index, bool select_next);

/* Return true if the center of mass of the outermost parent's main body lies inside solid world geometry.
   The object at the top of the parent chain must be active, belong to a region of the map and have a main body moved by physics. */
bool __stdcall object_root_is_outside_world(long object_index);

/* Choose the animation by which the unit enters a seat, the one that starts nearest to it, or NONE. Optional
   point3f addresses receive the world seat marker if found and the animation start if chosen. */
long __stdcall unit_choose_seat_entry_animation(
	long unit_index, short seat_index, long vehicle_index, long marker_address, long start_address);

/* Try to match the host's weapon slot if the definition or objective differs.
   NONE clears the slot. Copy the host's version and desired hand selections even if replacement fails. */
void __stdcall unit_replace_slot_weapon(
	long unit_index, long slot_index, long definition_index, short objective_index, dword const *weapon_selection);

/* Apply recoil damage at the unit's center against its aim. Network clients only show the local camera effect. */
void __fastcall unit_apply_weapon_recoil_damage(long unit_index, long definition_index);

/* Apply the damage of a melee hit to an object, or try to shatter a surface, then cancel player camouflage.
   Machines that open on a melee hit move to the open position before taking damage. */
void __stdcall unit_apply_melee_damage(long unit_index, long definition_index, s_unit_melee_hit const *hit);

/* Get the unit off the object that carries it, if any. Riders request immediate exit. Other attachments detach
   and gain 0.6 world units per second away from the parent, or forward if both positions coincide. */
void __fastcall unit_push_off_parent(long unit_index);

/* Writes the point from which the unit would fire if it stood at origin. mode is an e_aim_origin_mode.
   For a living biped on foot, _aim_origin_current gives its present eyes, _aim_origin_standing and
   _aim_origin_crouching its eye height at origin, and _aim_origin_weapon_offset adds offsets to origin
   along forward, horizontal left and world up.
   Other units use their eyes for _aim_origin_current and their head for standing and crouching.
   For _aim_origin_weapon_offset they use their first barrel or fall back to their head.
   They shift that point by the displacement from the unit's position to origin. A biped riding a vehicle uses the
   vehicle's ground position as the reference when available. */
void __stdcall unit_predict_aim_origin(
	long unit_index, short mode, point3f const *origin, vector3f const *forward, real const *offsets,
	point3f *point);

/* Turn a seated player's look direction into world space in place and return true if that was done.
   The transform uses the parent's up axis. Without a player or seat, or with a third-person camera,
   leave the vector alone and return false. */
bool __fastcall unit_seat_transform_look_vector(long unit_index, vector3f *look);

/* Look up a value that drives animations and effects and return true if the value is available.
   Clamp unit values to 0 through 1 and mark positive values active. A zero value can succeed with active
   false. The primary weapon supplies its own outputs. Return false for an unavailable input. */
bool __stdcall unit_get_function_value(long unit_index, long name, real *function_value, bool *active);

/* Choose drivers and gunners for the unit and its attached units. Notify AI of driver changes.
   Ordinary riders come before boarders, who may inherit their target seat's controls.
   A parent or unseated child can also serve as gunner. */
void __stdcall vehicle_update_driver_and_gunner(long vehicle_index);

/* Move an object to a spot where its body fits and return true if the physics search succeeds.
   The search requires an unattached object with a main rigid body.
   Search around position or the current location at up to three radii, doubling radius on failure.
   A positive minimum_radius skips vertical and zero directions. Search below only if allowed.
   For a player, if ignore_index names a root object, require a clear path from its center of mass,
   ignoring that object's body along the path. On success, move the object and optionally write result.
   With physics off, move directly to a supplied position and copy it to result if present, but return false. */
bool __stdcall object_move_to_clear_spot(
	long object_index, long ignore_index, point3f const *position, point3f *result, real minimum_radius,
	real radius, bool allow_downward);

/* Clamp a direction to the animation's yaw and pitch limits and return true if the direction changes.
   Aim is relative to the unit's facing. With looking set, look is relative to the unit's aim. */
bool __stdcall unit_clamp_aim_direction(long unit_index, vector3f *direction, bool looking);

/* Adjust the shot's starting point in place and write the velocity of the unit's outermost parent
   to velocity. With use_aim, replace aim with the unit's aim. Optionally project onto the aim line
   through the eyes, apply forward, left and up offsets in world units and clip the result against
   walls seen from the eyes. */
void __stdcall unit_get_aim_origin(
	long unit_index, point3f *point, vector3f *aim, vector3f *velocity, real const *offsets, bool project,
	bool use_aim, bool clip);

/* Damage nearby objects except the attacker for a landing, a flurry of blows or a melee strike.
   The actor, boarding seat or weapon can supply melee damage. The damage definition can restrict the blast
   to players. Distributed clients skip the blast. */
void __fastcall unit_cause_area_damage(long unit_index, short type);

/* Tells whether the unit can take a seat of the vehicle. Check seat access, occupancy and both weapons. Players
   need a clear path to the vehicle root. Optional outputs report the occupant or NONE and whether this is a
   boarding seat, even on refusal. */
bool __stdcall vehicle_seat_can_take_unit(
	long unit_index, long vehicle_index, short seat_index, long *blocker_index, bool *is_boarding_seat);

/* Set up a new unit from its object placement data and return true if initialization succeeds.
   The base object must already have an animation state. The unit also needs space for its animation
   control, dialogue and action blocks. Only allocation failure sets out_of_memory. */
bool __stdcall unit_on_creation(long unit_index, void const *creation, bool *out_of_memory);

/* Give the unit a weapon and return true once it occupies an inventory slot. The give mode selects which hand
   to free and whether to request a draw. A successful pickup can leave the weapon stowed. A failed one can
   still have dropped or deleted weapons that the unit had. */
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);

/* Find ways to take a weapon and return true if at least one option survives the game rules.
   Write k_weapon_pickup_option_count choices for adding it or replacing another in either hand.
   If the unit cannot ready the weapon, return false without writing. Game rules can veto the pickup
   even with an option set. Success also requests the weapon animations. */
bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *options);

/* Turn current toward desired for one tick. Limits are minimum and maximum yaw, then pitch, in
   radians in the optional frame. A full yaw range wraps. The next call uses velocity to predict
   the turn already in progress. velocity is the local axis times radians per second.
   Acceleration is in radians per second squared. */
void __fastcall unit_turn_direction_within_limits(
	transform4x3f const *frame, vector3f *current, vector3f const *desired, real tick_seconds, vector3f *velocity,
	real const *limits, real max_speed, real acceleration);

/* Find the target of a melee strike and handle the damage and the attacker's reaction.
   Cast a five by five grid of rays through the weapon's melee box. Bipeds come before other targets.
   Among bipeds, the one hit at the smallest fraction of its ray wins. Unarmed boarders strike the parent.
   Target damage uses scale clamped to 0 through 1. An ordinary seat prevents target damage.
   A client asks the host to damage a replicated object or map surface for a local strike.
   Without a controlling player, both the driver and gunner must be local.
   Suppressing target damage still allows impact sounds and a reaction on the attacker. */
void __stdcall unit_strike_melee(long unit_index, long animation_name, byte suppress_target_damage, real scale);

#endif
