/* The first person weapons of the four local users. */

#ifndef FIRST_PERSON_USERS_H
#define FIRST_PERSON_USERS_H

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
short __fastcall first_person_weapon_animation_ticks(long weapon_index, long animation_name, short type);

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

/* Plays the state in the user's view or on the weapon if there is no local user. State 1 adds recoil.
   States 20, 21, 24 and 25 rebuild both slots. Reload states 10 to 12 suppress the sound fade. */
void __fastcall first_person_weapon_play_state(
	long user_index, long weapon_index, long equipped_slot_index, long state);

/* Rebuilds the slot's animations and overlays for the equipped weapon. */
void __stdcall first_person_weapon_rebuild(long user_index, long equipped_slot_index);

/* Sets the user's world matrix from the camera and inverse adjustment. */
long __stdcall first_person_weapons_get_models(
	long user_index, long unit_index, long maximum_count, s_first_person_model *models);

extern point2f *g_real_math_zero_euler2d;

#endif
