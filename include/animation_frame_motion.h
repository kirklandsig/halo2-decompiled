/* Reads what an animation stores beside its node transforms: how the whole object moves and turns in each
   frame, its position keys, and the nodes that it moves. */

#ifndef ANIMATION_FRAME_MOTION_H
#define ANIMATION_FRAME_MOTION_H

#include "base_definitions.h"

union vector3f;
struct s_animation_data_sizes;

/* The movement readers use the layout of s_animation_data with an unsigned frame_info_type. */
struct s_animation_motion_data
{
	byte *data;
	s_animation_data_sizes *sizes;
	byte node_count;
	byte frame_info_type; /* e_animation_movement */
	short frame_count;

	void movement_get(vector3f *out, long frame, real *turn);
};

/* Averages the movement of all frames. The translation is divided by the frames less one,
   but the turn by all of them. The movement of a single frame stays as it is. */
void __fastcall animation_compute_average_movement(s_animation_motion_data *clip, vector3f *sum, real *turn);

/* Reads the position of a frame and its change to the next frame. The change is zero at the
   last frame, and both are zero for an animation without position keys. */
void __fastcall animation_sample_position_key(s_animation_motion_data *clip, vector3f *position_out, vector3f *delta_out, long index);

/* Merges the rotation, translation and scale masks into dest so each affected node has one bit. Static
   masks contribute only when the animation also contains static data. */
void __fastcall animation_merge_node_flags(s_animation_motion_data *clip, byte *dest);

/* Includes the history size in the game state's allocation size and checksum and saves the address of the
   reserved space. The history itself uses a separate allocation. */
void sound_permutation_history_initialize(void);

/* Frees the sound permutation buffer and clears its pointers and game state location. */
void sound_permutation_history_dispose(void);

/* Forgets the permutations that were played, the last choices and the sound timers, for a new map. */
void sound_permutation_history_reset(void);

extern byte *g_sound_permutation_history;

#endif
