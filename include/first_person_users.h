/* The first person weapons of the four local users. */

#ifndef FIRST_PERSON_USERS_H
#define FIRST_PERSON_USERS_H

// Which frame ends the delay returned by first_person_weapon_animation_ticks.
enum e_weapon_animation_timing
{
	_weapon_timing_full_length = 0,
	_weapon_timing_event_four_or_end = 1,
	_weapon_timing_primary = 2,
	_weapon_timing_primary_or_end = 3
};

/* first_person_weapon_state_animation chooses the animation. unit_set_first_person_state
   selects the hand and weapon_reload_first_person_state distinguishes empty magazines. */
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

short __fastcall first_person_weapon_get_markers_internal(
	long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count);

/* Does the same as first_person_weapon_get_markers_internal, but only while the view of the user who holds
   the weapon is drawn. */
short __fastcall first_person_weapon_get_markers(
	long weapon_index, long marker_name, s_first_person_marker *markers, short marker_count);

/* Maps weapon states to animation names or NONE. */
long __fastcall first_person_weapon_state_animation(short state);

void __fastcall first_person_weapon_set_active(long user_index, long equipped_slot_index, bool active);

/* Finds an animation that a weapon plays in the first person view of the player who holds it, or null.
   first_sound_tag_index_out gets the tag index of its first sound, if it has one, and is left as it is otherwise. */
s_animation const *__fastcall first_person_weapon_animation_get(
	long weapon_index, long animation_name, long *first_sound_tag_index_out);

/* Converts frames at 30 per second to ticks. */
short __fastcall first_person_weapon_animation_ticks(long weapon_index, long animation_name, short timing);

/* Gives the place and axes, in the world, of a marker on the first weapon of the player to whom the object
   or its topmost parent belongs. False if no local user sees that weapon in first person. */
bool __fastcall first_person_weapon_get_marker(
	long object_index, long marker_name, point3f *position, vector3f *forward, vector3f *up);

/* Clears the first person state of every local user and marks each weapon as absent. */
void __fastcall first_person_users_reset_all(void);

/* Takes the unit away from the first person state of every local user. */
void __fastcall first_person_users_detach_all(void);

/* Rebuilds the first person weapon slots that show a weapon object that is being deleted. */
void __stdcall first_person_weapons_on_object_deleted(long weapon_index);

/* Follows each local user's unit and weapon slots, and updates the first person weapons for a tick. */
void __fastcall first_person_users_tick_all(void);

/* Primary fire adds recoil. The standard draw and immediate removal rebuild both slots.
   Later reload stages let the previous sound continue. */
void __fastcall first_person_weapon_play_state(
	long user_index, long weapon_index, long equipped_slot_index, long state);

/* Rebuilds the slot's animations and overlays for the equipped weapon. */
void __stdcall first_person_weapon_rebuild(long user_index, long equipped_slot_index);

/* Sets the user's world matrix from the camera and inverse adjustment. */
long __stdcall first_person_weapons_get_models(
	long user_index, long unit_index, long maximum_count, s_first_person_model *models);

extern point2f *g_real_math_zero_euler2d;

#endif
