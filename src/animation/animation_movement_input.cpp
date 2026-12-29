// @flags /O2 /arch:SSE /Gr
// The blend between a biped's fast (primary) and slow (secondary) movement animation when it is chosen by how
// far the movement control is pushed. The blend by real speed is animation_blend_by_speed in
// src/animation/animation_state.cpp.

#include "square_root_estimate.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_components.h"
#include "animation_state.h"
#include "animation_movement_input.h"
#include "animation_channel_state.h"
#include "animation_playback_sampling.h"
#include "animation_frame_motion.h"
#include "object_datum.h"

struct s_animation_motion_data;

// Computes the clip's average movement and turn per frame. For multiple frames, it divides the
// total movement by the frame count minus one and the total turn by the full frame count.
PRIVATE __forceinline void animation_get_average_motion(s_animation_motion_data *data, vector3f *movement, real *turn)
{
	animation_compute_average_movement(data, movement, turn);
}

// Blends the fast and slow movement clips by how far the control is pushed. The approximate length of control,
// capped at one, times ticks per second scales the fast clip's average movement per frame to a velocity.
// animation_blend_by_speed blends by it.
// Returns true if animation_blend_by_speed sets the slow clip's weight and the fast clip's playback rate.
// The slow clip's weight can still be zero.
// awake_ticks is a short countdown after the object is created. While it is positive or a transition waits
// for its event, the blend stays and the result is false.
// Otherwise, zero input or a failed blend sets the slow animation's weight to zero and returns false.
// @retail 0x1cdb00
bool __stdcall animation_blend_by_input(s_animation_state *state, long object_index, vector3f const *control)
{
	// Written this way to match the original's code.
	(void)&object_index;
	(void)&control;
	bool is_blended = false;
	if ((object_index == NONE || !(OBJECT_DATUM_AT(object_index)->awake_ticks > 0)) &&
		!(state->transition_flags & k_transition_waits_for_event_flag))
	{
		c_animation_channel *primary = &state->channels[_animation_channel_base];
		c_animation_channel *secondary;
		s_animation *animation;
		// The fast clip has to store its movement and the slow one needs at least one frame.
		if (g_animation_movement_blend_enabled && primary->graph_tag_index != NONE && primary->animation_id.index != NONE &&
			(animation = primary->animation_channel_get_clip()) != NULL && animation->frame_info_type &&
			animation_channel_has_animation((secondary = &state->channels[_animation_channel_slow_movement])) &&
			secondary->animation_channel_get_clip() && secondary->animation_channel_get_clip()->frame_count > 0)
		{
			s_animation_data channel_data;
			vector3f average_movement;
			real average_turn;
			c_animation_channel_data_get(primary, &channel_data);
			// The motion view reads frame_info_type as an unsigned byte.
			animation_get_average_motion((s_animation_motion_data *)&channel_data, &average_movement, &average_turn);
			real control_length_squared = control->i * control->i + control->j * control->j + control->k * control->k;
			if (control_length_squared > 0.0f)
			{
				// Shifting the bits right and adjusting the exponent bias approximates the square root.
				real approximate_length = control_length_squared;
				*(long *)&approximate_length = (*(long *)&approximate_length >> 1) + k_square_root_exponent_bias;
				real strength = approximate_length;
				if (strength < 0.0f)
					strength = 0.0f;
				else if (strength > 1.0f)
					strength = 1.0f;
				// The average is per frame. Ticks per second stand in for the frame rate here, while
				// animation_blend_by_speed always counts k_animation_frames_per_second.
				real velocity_scale = (real)g_game_time_globals->ticks_per_second * strength;
				vector3f velocity;
				velocity.i = average_movement.i * velocity_scale;
				velocity.j = average_movement.j * velocity_scale;
				velocity.k = average_movement.k * velocity_scale;
				is_blended = animation_blend_by_speed(state, object_index, &velocity);
			}
		}
		if (!is_blended)
			state->movement_blend = 0.0f;
	}
	return is_blended;
}
