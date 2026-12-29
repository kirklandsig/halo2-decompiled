/* How bipeds and creatures change physics modes, test their footing and turn controls into motion.
   physics is always the character's physics state: an s_character_motion_header (character_physics_records.h)
   followed by the state of the current mode. The mode is one of e_biped_physics_mode in unit_record.h.
   Here ragdoll means _biped_physics_fallen, whether or not the body's ragdoll is active. */

#ifndef CHARACTER_MOTION_AND_CONTACTS_H
#define CHARACTER_MOTION_AND_CONTACTS_H

#include "base_definitions.h"

struct s_biped_physics_result;
struct s_biped_physics_input;
struct s_biped_movement_input;
struct s_biped_physics_move;
struct s_character_physics_component;
struct s_character_physics_motion_input;
struct c_animation_in_graph;
union point3f;
struct s_character_physics_contact_input;
struct s_character_motion_header;
union vector3f;

/* Switches the character to a physics mode and resets that mode's state, even if the mode was already active.
   Rebuilds the body on a change into or out of ragdoll or either animation mode. */
void __fastcall character_physics_set_mode(void *state, long mode);

/* Finds support for walkers and ragdolls. The current carrier is an object that may support the character.
   The settled carrier is the last one that contact confirmed (s_character_motion_header).
   When no carrier is settled, a matching walking contact confirms the current carrier.
   A change to another carrier leaves the settled index in place. Losing the carrier clears it.
   Animation tracking saves the body position. All modes except walking and ragdoll report no ground
   or contact. */
void __fastcall character_physics_update_contacts(
	void *physics, s_biped_physics_result *result, s_biped_physics_input const *input);

/* Fills in the input for walking: the support's last transform, the ground normal, the fraction of stun
   recovery remaining and the speeds.
   If the movement definition asks for player speeds and no scripted animation is active, the speeds come from
   the globals tag. Only then do crouch and limited count. crouch blends the speeds from 0 standing to
   1 crouching, but the air uses standing speeds. limited allows only positive forward input, at a speed of its
   own. bipeds.cpp sets it while the biped is in _animation_mode_after_script. */
void __fastcall character_physics_set_walking_input(
	s_biped_movement_input *movement_input, void *physics, bool scripted_animation, bool limited,
	bool has_external_force, real stun_fraction, real crouch);

/* Chooses the direction of the movement animation by mode. Snapping to the facing goal forces idle in every
   mode. state is the character's physics state and movement_input an s_biped_movement_input. */
void __fastcall character_physics_select_animation_direction(
	const byte *state, s_biped_physics_move *output, const byte *movement_input);

/* Fills in the input for a fallen body: the last support normal while contact ticks remain and world up
   otherwise, and whether its shape can expand or must stay small. */
void __fastcall character_physics_set_ragdoll_input(
	s_character_physics_component *physics_state, s_character_physics_motion_input *movement_input,
	byte can_expand_shape, byte keeps_small_shape);

/* Fills in the input for animation tracking: the current animation and the position and velocity it asks for. */
void __fastcall character_physics_set_tracking_input(
	s_character_physics_motion_input *movement_input, s_character_physics_component *unused,
	c_animation_in_graph animation_id, point3f *physics_origin, point3f *target_position, point3f *target_velocity);

/* Fills in the input for a lunge. Copies both target vectors even when has_lunge_target is false. For a melee target,
   lunge_distance is the horizontal gap between the closest points of the two bodies, in world units. */
void __fastcall character_physics_set_lunge_target(
	s_character_physics_motion_input *movement_input, byte has_lunge_target, point3f *target_position,
	point3f *target_velocity, real lunge_distance);

/* Fills in the request for character_physics_update_contacts: support history, movement settings and controls.
   Clears valid for the caller to set.
   settings_address points to the movement settings. The facing and control vectors use point3f storage. */
void __fastcall character_physics_initialize_contact_input(
	s_character_physics_contact_input *contact_input, s_character_motion_header *physics_state,
	long settings_address, long component_index, long platform_index, bool at_rest, bool is_airborne,
	bool skip_ground_search, bool recently_jumped, bool jumped,
	point3f *character_world_position, point3f *facing_vector, point3f *control_vector);

/* Fills in the input for flight. Scales speed and acceleration by crouch fraction, boost and speed scale. Bank is
   in radians. The animation's own movement can replace motion along its direction. */
void __fastcall character_physics_set_flight_input(
	s_biped_movement_input *movement_input, real bank_angle, long object_index, real crouch);

/* Fills in the part of the movement input that all modes share: controls and physics state. Applies the motion of
   the base animation unless the unit holds a death pose. A turn can snap to the facing goal as it crosses the
   goal, or when it starts moving away while already nearly aligned.
   definition points to an s_biped_movement. requested_shape holds the address of the standing shape,
   or zero to skip the clearance test for standing up. */
void __fastcall character_physics_initialize_movement_input(
	s_biped_movement_input *input, void *physics, void *animation_state, real speed_scale,
	long component_index, long object_index, void const *definition, long collision_layer, bool is_physics_active,
	bool turning, bool snap_to_facing_goal, bool holds_death_pose, bool at_rest, bool is_airborne,
	bool is_slipping, bool is_stunned, real gravity, real boost,
	vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *facing_goal, vector3f const *facing, vector3f const *body_velocity, long requested_shape);

/* Turns the character's forward and up vectors according to its physics mode. Both vectors must be writable
   despite the const qualifiers. The two animation modes and the lunge leave them alone. Ragdoll alignment
   can also leave both unchanged. The order of the parameters matches the calls in the original. */
void __fastcall character_physics_update_orientation(
	void *physics, vector3f const *forward, vector3f const *up, s_biped_movement_input *movement_input);

#endif
