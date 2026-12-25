/* Two physics modes of a biped: the lunge towards a melee target (mode 6), and the fallen body (mode 3)
   with its support on the ground, its ride on moving platforms and the rules for its ragdoll. */

#ifndef BIPED_LUNGE_AND_RAGDOLL_H
#define BIPED_LUNGE_AND_RAGDOLL_H

#include "base_definitions.h"

struct s_ease_state;
union vector3f;
struct s_direction_rotation_input;
struct s_ease_input;
struct s_ease_output;
struct s_unknown_object;
struct s_unknown_output;
struct s_biped_ragdoll_state;

/* Called when a biped enters the lunge mode. */
void __fastcall biped_lunge_reset(s_ease_state *state);

void __fastcall rotate_direction(vector3f *vector, const vector3f *axis, real sine, real cosine);

/* Rotates both axes to align up with the support normal. Nearly aligned or exactly opposite vectors leave
   the outputs unchanged. When rotation is unlocked (bit 6), the input axes are copied directly. */
void __fastcall biped_ragdoll_align_to_ground(
	vector3f *forward, vector3f *up, s_direction_rotation_input *input);

/* Steps the lunge relative to the moving platform at object_index, if there is one, and adds the
   platform's velocity to the result. The target's own speed counts for at most 2.5 units per second. */
void __fastcall biped_lunge_update_velocity(s_ease_input *input, s_ease_state *state, s_ease_output *output);

/* Lets the animation step forward (4) while the lunge target is at least 0.1 units away. */
void __fastcall biped_lunge_set_step_direction(s_unknown_object *object, s_unknown_output *output);

/* Reserves the state in the game state memory. It is inactive until a map starts. */
void kill_volumes_initialize(void);

void kill_volumes_dispose(void);

/* Every kill volume of a new map starts switched on. */
void kill_volumes_begin_map(void);

void kill_volumes_end_map(void);

/* Switches on the kill volume that belongs to a trigger volume, for hs_evaluate_kill_volume_enable. */
void __fastcall kill_volume_clear_disable_flag(long index);

/* Called when a biped enters the mode of a fallen body. The ground normal starts as straight up. */
void __fastcall biped_ragdoll_reset(s_biped_ragdoll_state *state);

/* Rises from 0 to 1 in the 1.25 seconds after the ragdoll started; biped_ragdoll_scale_joints widens the
   joint limits by what is left. Returns 1 if no ragdoll has started. */
real __fastcall biped_ragdoll_get_settle_fraction(void *data);

real __fastcall biped_ragdoll_node_offset_weight(void *data);

/* Whether a fallen biped may become a ragdoll: it lies on static ground that has no velocity of its own,
   and it either rests on it and is slow or has been settled for more than 0.2 seconds. */
bool __fastcall biped_ragdoll_can_start(void *ragdoll);

/* Gives the direction and the node (value) of a hit within the last 0.1 seconds; returns false if there
   was none. */
bool __fastcall biped_ragdoll_has_recent_hit(void *ragdoll, vector3f *direction, long *value);

/* Tests an object against one kill volume per tick, so a result of false says nothing about the others.
   The tick and the object's index choose the volume. Volumes that are switched off are skipped. */
bool __fastcall kill_volume_is_object_inside(long object_index);

/* Releases a fallen biped from its platform. If its body left the physics world for the ride, it returns
   with the platform's velocity at the biped's position when that velocity is available. */
void __stdcall biped_ragdoll_detach_platform(void *physics, long object_index);

/* Tracks support for a fallen biped using s_character_physics_update_input_datum_a. */
void __fastcall biped_ragdoll_update_support(s_biped_ragdoll_state *state, dword *output, byte const *input);

/* Converts s_biped_movement_input into the fallen biped's velocity in s_biped_physics_move. */
void __fastcall biped_ragdoll_update_motion(byte const *input, s_biped_ragdoll_state *state, byte *output);

#endif
