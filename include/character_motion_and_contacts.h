/* How bipeds and creatures change physics modes, test their footing and turn controls into motion.
   Players also keep a short history of action requests. */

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

/* Resets the selected mode even if it was already active. Rebuilds the body on a change into
   or out of ragdoll or either animation mode. See e_biped_physics_mode in unit_record.h. */
void __fastcall character_physics_set_mode(void *state, long mode);

/* Finds support for walkers and ragdolls. A contact matching the current support confirms it
   as the carrier. Losing the support clears the carrier. Animation tracking saves the body
   position. All modes except walking and ragdoll report no ground or contact. */
void __fastcall character_physics_update_contacts(
	void *physics, s_biped_physics_result *result, s_biped_physics_input const *input);

/* Copies the support's last transform, the ground normal and the fraction of stun recovery remaining.
   With player speeds outside scripted animation, crouch runs from 0 standing to 1 crouching.
   The air uses standing speeds. In this branch limited allows only positive forward input. */
void __fastcall character_physics_set_walking_input(
	s_biped_movement_input *movement_input, void *physics, bool scripted_animation, bool limited,
	bool has_external_force, real stun_fraction, real crouch);

/* Selects a movement animation by mode. Snapping to the facing goal forces idle in every mode. */
void __fastcall character_physics_select_animation_direction(
	const byte *state, s_contact_dispatch_output *output, const byte *movement_input);

/* Uses the last support normal while contact ticks remain and world up otherwise. Sets the shape limits. */
void __fastcall character_physics_set_ragdoll_input(
	s_character_physics_component *physics_state, s_character_physics_motion_input *movement_input,
	byte can_expand_shape, byte keeps_small_shape);

/* Tracks the position and velocity requested by the animation. */
void __fastcall character_physics_set_tracking_input(
	s_character_physics_motion_input *movement_input, s_character_physics_component *unused,
	c_animation_in_graph animation_id, point3f *physics_origin, point3f *target_position, point3f *target_velocity);

/* Copies both target vectors even when has_lunge_target is false. For a melee target,
   lunge_distance is the horizontal gap between the closest points of the two bodies, in world units. */
void __fastcall character_physics_set_lunge_target(
	s_character_physics_motion_input *movement_input, byte has_lunge_target, point3f *target_position,
	point3f *target_velocity, real lunge_distance);

/* Copies support history, movement settings and controls. Clears valid for the caller to set.
   settings_address points to the movement settings. facing_point and control_point carry vectors. */
void __fastcall character_physics_initialize_contact_input(
	s_character_physics_contact_input *contact_input, s_character_physics_state_header *physics_state,
	long settings_address, long component_index, long platform_index, bool at_rest, bool is_airborne,
	bool preserve_ground, bool recently_jumped, bool jumped,
	point3f *body_position, point3f *facing_point, point3f *control_point);

/* Records the request type and result at the current tick in the oldest of four slots. Ties go to
   the first slot with that time. */
void __fastcall player_request_history_record(s_player_request_history_entry *entries, short request_type, byte result);

/* Scales flight speed and acceleration by crouch fraction, boost and speed scale. Bank is in radians.
   Animation can replace motion along the clip's direction. */
void __fastcall character_physics_set_flight_input(
	s_biped_movement_input *movement_input, real bank_angle, long object_index, real crouch);

/* Copies controls and physics state. Applies motion from the base clip unless the death animation
   has finished. A turn can snap to the facing goal as it crosses or starts moving away from it. */
void __fastcall character_physics_initialize_movement_input(
	s_biped_movement_input *state, void *physics, void *animation_state, real speed_scale,
	long component_index, long object_index, void const *definition, long collision_layer, bool is_physics_active,
	bool turning, bool snap_to_facing_goal, bool death_animation_finished, bool at_rest, bool is_airborne,
	bool is_slipping, bool is_stunned, real gravity, real boost,
	vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *facing_goal, vector3f const *facing, vector3f const *body_velocity, long requested_shape);

/* Turns the forward and up vectors of a character for its mode, and writes them in spite of the const. The
   modes 4 to 6 leave them alone. The order of the parameters matches the calls in the original. */
void __fastcall character_physics_update_orientation(
	void *physics, vector3f const *forward, vector3f const *up, s_biped_movement_input *movement_input);

#endif
