/* When an animation moves a character, physics tracks its position and corrects the velocity each tick.
   That is so in the two animation modes of e_biped_physics_mode (unit_record.h). */

#ifndef CHARACTER_ANIMATION_TRACKING_H
#define CHARACTER_ANIMATION_TRACKING_H

struct s_animation_tracking_state;
union point3f;
struct s_biped_movement_input;
struct s_biped_physics_move;
struct s_character_physics_motion_input;

/* Starts tracking at the current world position with no previous animation, velocity or pending offset.
   With is_vertical the vertical control chooses the movement direction. */
void __fastcall character_physics_begin_animation_tracking(
	s_animation_tracking_state *tracking, point3f const *point, bool is_vertical);

/* Ends tracking. Moves an unparented object to its body. Reduces speed along the animation when both the
   animation and the body exceed one world unit per second in that direction. */
void __fastcall character_physics_end_animation_tracking(long object_index, s_animation_tracking_state *tracking);

/* Chooses the direction of the movement animation in the vertical mode: up, down or idle, by the sign of the
   vertical control. Leaves it alone in the other animation mode. */
void __fastcall character_physics_choose_vertical_direction(
	s_biped_physics_move *move, s_animation_tracking_state const *tracking, s_biped_movement_input const *input);

/* Computes the velocity toward the animation's predicted position at the next tick, and remembers the
   animation's own velocity for the end of tracking. While the same animation continues, a velocity error of
   at least 0.5 times the tick length in seconds gets a fixed correction of 0.5 world units per second, and a
   position error over 0.1 world units requests the end of the mode. A pending offset sets the move's
   placement once. */
void __fastcall character_physics_track_animation_motion(
	s_animation_tracking_state *tracking, s_biped_physics_move *output, s_character_physics_motion_input const *input);

#endif
