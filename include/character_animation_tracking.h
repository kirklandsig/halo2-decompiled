/* When an animation moves a character, physics tracks its position and corrects the velocity each tick.
   Actors also use the weapon or head position to aim. */

#ifndef CHARACTER_ANIMATION_TRACKING_H
#define CHARACTER_ANIMATION_TRACKING_H

struct s_tracked_point;
union point3f;
struct s_tracking_result;
struct s_tracking_source;
struct s_tracking_target;
struct s_tracking_output;
struct s_tracking_state;

/* Starts at the current world position with no previous clip, velocity or pending correction. */
void __fastcall character_physics_begin_animation_tracking(
	s_tracked_point *tracked, point3f const *point, bool is_vertical);

/* Moves an unparented object to its body. Reduces speed along the animation when both the clip
   and the body exceed one world unit per second in that direction. */
void __fastcall character_physics_end_animation_tracking(long object_index, s_tracked_point *tracked);

/* Selects up, down or idle by the sign of vertical control. Leaves other movement modes alone. */
void __fastcall character_physics_choose_vertical_direction(
	s_tracking_result *result, s_tracking_source const *source, s_tracking_target const *target);

/* Writes the velocity toward the next tick's predicted position. Limits the correction while the
   same clip continues and remembers its velocity for the end of tracking. */
void __fastcall character_physics_track_animation_motion(
	s_tracked_point *tracked, s_tracking_output *output, s_tracking_state const *state);

/* Uses the weapon holder's muzzle when weapon_holder_index is set, falling back to the unit's eyes.
   Otherwise uses the unit's own muzzle or its head position last recorded by the actor. */
void __fastcall actor_get_aim_origin(long actor_index, point3f *position);

#endif
