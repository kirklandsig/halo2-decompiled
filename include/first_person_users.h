/* First person weapon animations, sounds, attachment markers and models for each local player.
   A marker is a named attachment point on the weapon or arms model. */

#ifndef FIRST_PERSON_USERS_H
#define FIRST_PERSON_USERS_H

/* The heads-up display (HUD) style identifies each pair of player models.
   The multiplayer model has its own representation index but uses the same weapon animations. */
enum
{
	_first_person_character_standard_hud = 0,
	_first_person_character_alternate_hud = 1,
	_multiplayer_representation_standard_hud = 2,
	_multiplayer_representation_alternate_hud = 3
};

/* Selects the frame that ends the delay returned by first_person_weapon_animation_ticks.
   The primary event marks an action such as loading ammunition.
   Event type 4 marks when some unit actions can be interrupted. Drawing, putting away
   and recovery use its first occurrence if it falls before the end of the animation.
   Otherwise they use the end. */
enum e_weapon_animation_timing
{
	_weapon_timing_full_length = 0,
	_weapon_timing_interrupt_or_end = 1,
	_weapon_timing_primary = 2,
	_weapon_timing_primary_or_end = 3
};

/* first_person_weapon_state_animation chooses the animation. unit_set_first_person_state
   selects the hand and weapon_reload_first_person_state distinguishes empty magazines.
   The 0 and 1 on fire and failed-shot states identify the barrel. Either hand can use these states.
   Both alternate draw states select the same animation. unit_set_first_person_state sends both
   to the primary hand. When the opposite weapon awaits recovery, the draw code requests
   _first_person_draw_alternate_0 for either hand.
   States 5 and 6 request the animation string IDs 0x8000063 and 0x9000062 respectively.
   Both can interrupt only idle or random idle and return to idle when they finish. */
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

extern point2f *g_real_math_zero_euler2d;

/* Writes up to marker_count named markers in world space and returns the number written.
   Both marker lookup functions below use the s_object_marker record from object_markers.h.
   Callers cast their output buffer to s_first_person_marker *, which adds no fields.
   Uses the arms model for the arms marker. Each model has a node map that matches its
   moving parts by name to nodes in the weapon's animation graph.
   Requires a first person camera and the selected model's node map.
   The weapon slot can be inactive. */
short __fastcall first_person_weapon_get_markers_internal(
	long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count);

/* Writes up to marker_count named markers in world space and returns the number written.
   Only the view of the local user who holds the weapon gets its markers. Other views get zero. */
short __fastcall first_person_weapon_get_markers(
	long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count);

/* Maps weapon states to animation names. Immediate removal in either hand and unknown states give NONE. */
long __fastcall first_person_weapon_state_animation(short state);

/* Changes only the active bit. Hiding a weapon keeps its object and node maps. */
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

/* Returns true if the local player's active primary weapon supplies the requested first person marker.
   The owner of the root object determines the player. Writes the marker's world position and forward
   and up axes only on success. */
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

/* Plays the animation for a weapon state. For a local user, equipped_slot_index selects
   the weapon (0 primary, 1 offhand) and weapon_index is ignored.
   Firing barrel 0 adds recoil to the selected hand.
   The standard draw and immediate removal rebuild both slots. Later reload stages let
   the previous sound continue. With user_index NONE, the function calls
   weapon_play_holder_animation if weapon_index is supplied. */
void __fastcall first_person_weapon_play_state(
	long user_index, long weapon_index, long equipped_slot_index, long state);

/* Detaches the old weapon and rebuilds the animations for the equipped one. The slot stays empty
   unless both weapon and arms map to its animation graph. */
void __stdcall first_person_weapon_rebuild(long user_index, long equipped_slot_index);

/* Sets the view transform and returns the number of model slots used for arms, weapons and body.
   The shared arms slot counts even at maximum_count 0 or 1, but building it requires room for
   two models. Allow at least two slots for the grip adjustment, regardless of maximum_count.
   Returns zero with the no-HUD modifier or without a matching unit, valid representation
   and active, armed view. */
long __stdcall first_person_weapons_get_models(
	long user_index, long unit_index, long maximum_count, s_first_person_model *models);

#endif
