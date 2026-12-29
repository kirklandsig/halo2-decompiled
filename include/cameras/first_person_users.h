/* First person weapon animations, sounds, attachment markers and models for each local player.
   A marker is a named attachment point on the weapon or arms model.
   first_person_users_tick_all updates the weapons each tick, first_person_weapon_play_state starts an
   animation and first_person_weapons_get_models gives the models to draw. */

#ifndef FIRST_PERSON_USERS_H
#define FIRST_PERSON_USERS_H

/* Representation indices. A representation is a player model with its first person arms and body.
   The campaign and multiplayer each have two. They are named for the heads-up display (HUD) style that goes
   with the model. Each multiplayer model uses the weapon animations of its campaign counterpart. */
enum
{
	_campaign_representation_standard_hud = 0,
	_campaign_representation_alternate_hud = 1,
	_multiplayer_representation_standard_hud = 2,
	_multiplayer_representation_alternate_hud = 3
};

/* Selects the frame that ends the delay returned by first_person_weapon_animation_ticks.
   The primary event marks an action such as loading ammunition. Draw, put away and recovery
   use the first interrupt event (type 4) or the animation end, whichever comes first.
   This event also lets a player interrupt some unit actions. An immediate draw skips the delay. */
enum e_weapon_animation_timing
{
	_weapon_timing_full_length = 0,
	_weapon_timing_interrupt_or_end = 1,
	_weapon_timing_primary = 2,
	_weapon_timing_primary_or_end = 3
};

/* What a held weapon does in first person, such as firing, reloading or a melee attack.
   first_person_weapon_play_state takes one of these states. first_person_weapon_state_animation
   chooses the animation. unit_set_first_person_state selects the hand from the state.
   weapon_notify_player_view selects the hand that holds the weapon.
   Reloads distinguish empty and partial magazines except at the first stage
   of a staged reload. Fire and failed-shot numbers identify the barrel in either hand.
   Both alternate draws use the same animation and go to the primary hand. Either hand requests
   _first_person_draw_alternate_0 when the other weapon awaits recovery, unless the draw is silent.
   The alternate grenade throw is for an overheated primary weapon that has yet to start recovery.
   States 5 and 6 use the animation names 0x8000063 and 0x9000062, which are string handles.
   They start only from idle or random idle
   and return to idle. */
enum e_held_weapon_view_state
{
	_first_person_idle = 0,
	_first_person_fire_0 = 1,
	_first_person_fire_1 = 2,
	_first_person_failed_shot_0 = 3,
	_first_person_failed_shot_1 = 4,
	_first_person_from_idle_5 = 5,
	_first_person_from_idle_6 = 6,
	_first_person_reload_empty = 7,
	_first_person_reload_partial = 8,
	_first_person_reload_first_stage = 9,
	_first_person_reload_later_stage_empty = 10,
	_first_person_reload_later_stage_partial = 11,
	_first_person_reload_end = 12,
	_first_person_charge = 13,
	_first_person_overheat = 14,
	_first_person_recover = 15,
	_first_person_melee = 17,
	_first_person_put_away = 18,
	_first_person_offhand_put_away = 19,
	_first_person_draw = 20,
	_first_person_offhand_draw = 21,
	_first_person_draw_alternate_0 = 22,
	_first_person_draw_alternate_1 = 23,
	_first_person_remove = 24,
	_first_person_offhand_remove = 25,
	_first_person_throw_grenade = 26,
	_first_person_throw_grenade_alternate = 27,
	_first_person_melee_first = 28,
	_first_person_melee_after_first = 29,
	_first_person_melee_second = 30,
	_first_person_melee_after_second = 31,
	_first_person_melee_third = 32,
	_first_person_melee_random_0 = 33,
	_first_person_melee_random_1 = 34,
	_first_person_melee_random_2 = 35,
	_first_person_melee_random_3 = 36,
	_first_person_lunge = 37,
	_first_person_lunge_strike = 38,
	_first_person_airborne_lunge = 39,
	_first_person_airborne_lunge_strike = 40
};

struct s_first_person_marker;
struct s_animation;
union point3f;
union vector3f;
struct s_first_person_model;
struct point2f;

/* Points to a pair of zero angles. */
extern point2f *g_real_math_zero_euler2d;

/* Writes up to marker_count named markers in world space and returns the number written.
   For both lookups, cast the s_object_marker buffer to s_first_person_marker *.
   A node map matches model parts by name to nodes in the weapon's animation graph.
   Requires a first person camera and the weapon map or, for the arms marker, the arms map.
   The offhand arms map keeps only nodes marked for that hand. Inactive slots count too. */
short __fastcall first_person_weapon_get_markers_internal(
	long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count);

/* Writes up to marker_count named markers in world space and returns the number written.
   Only the view of the local user who holds the weapon gets its markers. Other views get zero. */
short __fastcall first_person_weapon_get_markers(
	long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count);

/* Maps weapon states to animation names. Immediate removal in either hand and unknown states give NONE. */
long __fastcall first_person_weapon_state_animation(short state);

/* Shows or hides the weapon in one slot of the user's view. Only the active bit changes, so a hidden
   weapon keeps its object and node maps. */
void __fastcall first_person_weapon_set_active(long user_index, long equipped_slot_index, bool active);

/* Returns the weapon's first person animation for the player who holds it, or null.
   Only the first sound event is checked. If it has a graph entry, its tag index goes
   to first_sound_tag_index_out when supplied. The tag index can be NONE.
   Without an entry, the output stays unchanged. */
s_animation const *__fastcall first_person_weapon_animation_get(
	long weapon_index, long animation_name, long *first_sound_tag_index_out);

/* Returns ticks to the event or end selected by e_weapon_animation_timing. A missing animation
   gives 0. Primary timing gives NONE for a missing event. Primary-or-end uses the end even for
   an event at frame zero. A positive frame at 30 frames per second takes at least one tick. */
short __fastcall first_person_weapon_animation_ticks(long weapon_index, long animation_name, short timing);

/* Returns true if the root unit's local player has the marker in the active primary slot.
   Writes its world position and forward and up axes only on success. */
bool __fastcall first_person_weapon_get_marker(
	long object_index, long marker_name, point3f *position, vector3f *forward, vector3f *up);

/* Clears the first person state of every local user and marks each weapon as absent. */
void __fastcall first_person_users_reset_all(void);

/* Takes the unit away from the first person state of every local user. */
void __fastcall first_person_users_detach_all(void);

/* Rebuilds every first person weapon slot that holds the object being deleted.
   Inactive slots count too. */
void __stdcall first_person_weapons_on_object_deleted(long object_index);

/* Follows each local user's unit and weapon slots, and updates the first person weapons for a tick. */
void __fastcall first_person_users_tick_all(void);

/* Applies a weapon state and requests its animation. The current clip can block the change.
   Local users select by equipped_slot_index (0 primary, 1 offhand) and ignore weapon_index.
   Firing barrel 0 adds recoil to the selected hand. Standard draws and immediate removals rebuild both slots.
   Later reload stages and reload end preserve the previous sound.
   With user_index NONE, supply weapon_index to animate the weapon itself. */
void __fastcall first_person_weapon_play_state(
	long user_index, long weapon_index, long equipped_slot_index, long state);

/* Detaches the old weapon and rebuilds the animations for the equipped one. The slot stays empty
   unless both weapon and arms map to its animation graph. */
void __stdcall first_person_weapon_rebuild(long user_index, long equipped_slot_index);

/* Builds the arms, weapons and body and returns the slot count. Sets the view transform on success.
   Pass a user index from 0 through 3 or NONE. Returns zero with the no-HUD modifier, with user_index NONE
   or without a matching unit, valid representation, active slot and equipped weapon.
   The active and armed slots can differ.
   The arms slot counts even at maximum_count 0 or 1, but building it requires two slots.
   Always provide at least two slots for the grip adjustment. */
long __stdcall first_person_weapons_get_models(
	long user_index, long unit_index, long maximum_count, s_first_person_model *models);

#endif
