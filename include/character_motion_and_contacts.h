/* The physics of a character by its mode: 1 walking, 2 flying, 3 ragdoll, 4 and 5 moved by its animation
   (5 vertically), 6 lunging. */

#ifndef CHARACTER_MOTION_AND_CONTACTS_H
#define CHARACTER_MOTION_AND_CONTACTS_H

#include "base_definitions.h"

struct s_biped_physics_result;
struct s_biped_physics_input;
struct s_biped_movement_input;
struct s_contact_dispatch_output;
struct s_character_physics_component;
struct s_character_physics_motion_input;
struct c_animation_in_graph;
union point3f;
struct s_character_physics_contact_input;
struct s_character_physics_state_header;
struct s_player_request_history_entry;
union vector3f;

/* Changes the physics mode of a character. The state starts with the mode, has the object at +4 and the
   data of the mode from +0x10 on. Going into or out of the modes 3, 4 and 5 builds the physics body
   anew. */
void __fastcall character_physics_set_mode(void *state, long mode);

/* Finds what the character stands on, or notes the position of the body in the modes 4 and 5. */
void __fastcall character_physics_update_contacts(
	void *physics, s_biped_physics_result *result, s_biped_physics_input const *input);

// Outside scripted animation, walkers with speed controls blend standing and
// crouching speeds. Airborne walkers use the standing speeds.
void __fastcall character_physics_set_walking_input(
	s_biped_movement_input *movement_input, void *physics, bool scripted_animation, bool limited, bool has_external_force, real rate,
	real crouch);

/* Chooses the direction of the movement animation for the current mode. Once the turn toward the facing
   goal is finished (bit 5 of the input's flags), the direction is idle (1) and forced. */
void __fastcall character_physics_select_animation_direction(
	const byte *state, s_contact_dispatch_output *output, const byte *contact);

/* Uses the ragdoll support direction on static ground and world up otherwise. */
void __fastcall character_physics_set_ragdoll_input(
	s_character_physics_component *component, s_character_physics_motion_input *datum, byte can_expand_shape, byte keeps_small_shape);

/* Tracks the position and velocity requested by the animation. */
void __fastcall character_physics_set_tracking_input(
	s_character_physics_motion_input *movement_input, s_character_physics_component *unused,
	c_animation_in_graph animation_id, point3f *physics_origin, point3f *target_position, point3f *target_velocity);

/* Records the target motion and distance for a lunge. */
void __fastcall character_physics_set_lunge_target(
	s_character_physics_motion_input *datum, byte has_lunge_target, point3f *target_position, point3f *target_velocity, real lunge_distance);

/* Fills the common part of the contact test request. */
void __fastcall character_physics_initialize_contact_input(
	s_character_physics_contact_input *contact_input, s_character_physics_state_header *physics_state, long settings_address,
	long component_index, long platform_index, bool at_rest, bool is_airborne, bool preserve_ground,
	bool recently_jumped, bool jumped, point3f *body_position, point3f *facing_point, point3f *control_point);

/* Records the request type and result at the current tick in the oldest of four slots. Ties go to
   the first slot with that time. */
void __fastcall player_request_history_record(s_player_request_history_entry *entries, short request_type, byte result);

/* Scales flight velocity and acceleration by crouch, boost and speed scale. */
void __fastcall character_physics_set_flight_input(
	s_biped_movement_input *movement_input, real bank_angle, long object_index, real crouch);

/* Sets up movement for all modes. */
void __fastcall character_physics_initialize_movement_input(
	s_biped_movement_input *state, void *physics, void *animation_state, real speed_scale,
	long component_index, long object_index, void const *definition, long collision_layer, bool is_physics_active, bool turning,
	bool snap_to_facing_goal, bool death_animation_finished, bool at_rest, bool is_airborne, bool is_slipping,
	bool is_stunned, real gravity, real boost,
	vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *facing_goal, vector3f const *facing, vector3f const *ground_velocity, long requested_shape);

/* Turns the forward and up vectors of a character for its mode, and writes them in spite of the const. The
   modes 4 to 6 leave them alone. The order of the parameters matches the calls in the original. */
void __fastcall character_physics_update_orientation(
	void *physics, vector3f const *forward, vector3f const *up, s_biped_movement_input *movement_input);

#endif
