/* When an animation moves a character, physics tracks its position and corrects the velocity each tick.
   Actors also use the weapon or head position to aim. */

#ifndef CHARACTER_ANIMATION_TRACKING_H
#define CHARACTER_ANIMATION_TRACKING_H

struct s_tracked_point;
union point3f;
struct s_tracking_result;
struct s_tracking_source;
struct s_tracking_target;
struct s_biped_physics_move;
struct s_character_physics_motion_input;

/* Starts at the current world position with no previous clip, velocity or pending correction.
   Set is_vertical for mode 5 to choose the movement direction from the vertical control. */
void __fastcall character_physics_begin_animation_tracking(
	s_tracked_point *tracked, point3f const *point, bool is_vertical);

/* Moves an unparented object to its body. Reduces speed along the animation when both the clip
   and the body exceed one world unit per second in that direction. */
void __fastcall character_physics_end_animation_tracking(long object_index, s_tracked_point *tracked);

/* Selects up, down or idle by the sign of vertical control. Leaves other movement modes alone. */
void __fastcall character_physics_choose_vertical_direction(
	s_tracking_result *result, s_tracking_source const *source, s_tracking_target const *target);

/* Aims for the next tick's predicted position and remembers the clip's velocity for the end of tracking.
   While the same clip continues, a velocity error of at least 0.5 times the tick length in seconds
   gets a fixed correction of 0.5 world units per second. A position error over 0.1 world units
   requests the end of tracking. A pending offset sets the move's placement once. */
void __fastcall character_physics_track_animation_motion(
	s_tracked_point *tracked, s_biped_physics_move *output, s_character_physics_motion_input const *state);

/* Uses the weapon holder's muzzle when weapon_holder_index is set, falling back to the unit's eyes.
   Otherwise uses the unit's own muzzle or its head position last recorded by the actor. */
void __fastcall actor_get_aim_origin(long actor_index, point3f *position);

#endif
