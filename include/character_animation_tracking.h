/* Moves a character along with its animation instead of by its controls (the physics modes 4 and 5): the
   velocity that keeps the body where the animation has it, and the checks on how far it strays. */

#ifndef CHARACTER_ANIMATION_TRACKING_H
#define CHARACTER_ANIMATION_TRACKING_H

struct s_tracked_point;
union point3f;
struct s_tracking_result;
struct s_tracking_source;
struct s_tracking_target;
struct s_tracking_output;
struct s_tracking_state;

void __fastcall character_physics_begin_animation_tracking(
	s_tracked_point *tracked, point3f const *point, bool is_vertical);

/* An unparented object takes its body's position when tracking ends. */
void __fastcall character_physics_end_animation_tracking(long object_index, s_tracked_point *tracked);

/* Chooses the direction of the movement animation from the vertical control when the movement is vertical:
   1 idle, 0xa up, 0xb down. */
void __fastcall character_physics_choose_vertical_direction(
	s_tracking_result *result, s_tracking_source const *source, s_tracking_target const *target);

/* Aims the body at the animation's predicted position one tick ahead. */
void __fastcall character_physics_track_animation_motion(
	s_tracked_point *tracked, s_tracking_output *output, s_tracking_state const *state);

/* Uses the weapon holder's muzzle when weapon_holder_index is set, falling back to the unit's eyes.
   Otherwise uses the unit's own muzzle or its head position last recorded by the actor. */
void __fastcall actor_get_aim_origin(long actor_index, point3f *position);

#endif
