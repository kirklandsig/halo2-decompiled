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
struct s_character_physics_update_input_datum_a;
struct s_source_a;
struct s_player_request_history_entry;
union vector3f;

/* Changes the physics mode of a character. The state starts with the mode, has the object at +4 and the
   data of the mode from +0x10 on. Going into or out of the modes 3, 4 and 5 builds the physics body
   anew. */
void __fastcall character_physics_set_mode(void *state, long mode);

/* Finds what the character stands on, or notes the position of the body in the modes 4 and 5. */
void __fastcall character_physics_update_contacts(
	void *physics, s_biped_physics_result *result, s_biped_physics_input const *input);

/* With definition bit 2 set and airborne false, scales the controls by walking speeds blended from
   standing to crouching (crouch from 0 to 1). */
void __fastcall character_physics_set_walking_input(
	s_biped_movement_input *movement_input, void *physics, bool airborne, bool limited, bool mode, real rate,
	real crouch);

/* Chooses the direction of the movement animation for the current mode. Once the turn toward the facing
   goal is finished (bit 5 of the input's flags), the direction is idle (1) and forced. */
void __fastcall character_physics_select_animation_direction(
	const byte *state, s_contact_dispatch_output *output, const byte *contact);

/* Uses the ragdoll's support direction on static ground and world up otherwise. Parameter a allows the
   shape to expand and b keeps it small. */
void __fastcall character_physics_set_ragdoll_input(
	s_character_physics_component *component, s_character_physics_motion_input *datum, byte a, byte b);

/* Fills in the input for movement by animation: the position of the body (p1), and the position (p2) and
   the velocity (p3) that the animation has. */
void __fastcall character_physics_set_tracking_input(
	s_character_physics_motion_input *datum, s_character_physics_component *component,
	c_animation_in_graph animation_id, point3f *p1, point3f *p2, point3f *p3);

/* Fills in the input for a lunge: whether there is a target (a), its position (p1), its velocity (p2) and
   the distance (v). */
void __fastcall character_physics_set_lunge_target(
	s_character_physics_motion_input *datum, byte a, point3f *p1, point3f *p2, real v);

/* Fills in the input of the contact test: position (p1), facing (p2), control (p3), and b0 to b4 as the
   bits 0 to 4 of the flags. b1 is set while the character is airborne. */
void __fastcall character_physics_initialize_contact_input(
	s_character_physics_update_input_datum_a *datum, s_source_a *source, long settings_address,
	long component_index, long platform_index, bool b0, bool b1, bool b2, bool b3, bool b4, point3f *p1,
	point3f *p2, point3f *p3);

/* Records the request type and result at the current tick in the oldest of four slots. Ties go to
   the first slot with that time. */
void __fastcall player_request_history_record(s_player_request_history_entry *entries, short request_type, byte result);

/* Scales flight velocity and acceleration by crouch (blend), boost and speed scale. */
void __fastcall character_physics_set_flight_input(
	s_biped_movement_input *movement_input, real rate, long object_index, real blend);

/* Sets up movement for all modes. */
void __fastcall character_physics_initialize_movement_input(
	s_biped_movement_input *state, void *physics, void *animation_state, real speed_scale,
	long component_index, long object_index, void const *definition, long value, bool b, bool turning,
	bool c, bool landing, bool d, bool grounded, bool e, bool f, real gravity, real boost,
	vector3f const *control, point3f const *position, vector3f const *forward, vector3f const *up,
	vector3f const *facing_goal, vector3f const *facing, vector3f const *ground_velocity, long material);

/* Turns the forward and up vectors of a character for its mode, and writes them in spite of the const. The
   modes 4 to 6 leave them alone. The order of the parameters matches the calls in the original. */
void __fastcall character_physics_update_orientation(
	void *physics, vector3f const *forward, vector3f const *up, s_biped_movement_input *movement_input);

#endif
