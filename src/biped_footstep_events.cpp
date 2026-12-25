// @flags /O2 /arch:SSE /Gr
/* Plays the footstep effects of a biped at the frames that its animation marks. The event callback
   object_play_animation_event passes the frame events on to this file. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_record.h"
#include "animation_state.h"
#include "biped_footstep_events.h"
#include "bipeds.h"

enum e_footstep_event
{
	_step_first_foot = 2,
	_step_second_foot = 3,
	_step_other_9 = 9,
	_step_other_10 = 10
};

enum e_footstep_effect
{
	_footstep_slow = 0,
	_footstep_normal = 1,
	_footstep_effect_for_event_9 = 3,
	_footstep_boost = 6,
	_footstep_effect_for_event_10 = 7
};

enum
{
	_first_foot_marker = 0,
	_second_foot_marker = 1,
	_shared_footstep_marker = 2,
	_movement_blend_channel = 1,
	_biped_sprint_bit = 4,
	k_maximum_footstep_scale = 0x7f
};

#define k_slow_step_speed_squared 2.25f
#define k_minimum_normal_step_strength 0.5f
#define k_footstep_scale_units 127.0f
#define k_blend_bias 0.0001f
#define k_blend_limit 0.9999f
#define k_blend_scale 1.0002f

#ifndef PIN
#define PIN(n, floor, ceiling) ((n) < (floor) ? (floor) : ((n) > (ceiling) ? (ceiling) : (n)))
#endif

// Apply the same endpoint adjustment as s_animation_state::blend_fraction_get.
PRIVATE __forceinline real footstep_blend_fraction(real blend)
{
	real fraction = PIN(blend + k_blend_bias, 0.0f, k_blend_limit) * k_blend_scale;

	return PIN(fraction, 0.0f, 1.0f);
}

// A second movement channel fades the step. The pivot effect reuses the
// resulting strength, saved in units of 1/127.
// @retail 0xe5040
void __stdcall biped_on_footstep_event(long biped_index, s_animation_frame_event const *event)
{
	s_biped_record *local_biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);
	// Keep the header address and the second lookup separate for the compiler.
	s_object_header_datum *local_header = &((s_object_header_datum *)g_object_headers->data)[biped_index & 0xffff];

	if (local_biped->animation_state_offset != NONE)
	{
		s_biped_record *biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);
		vector3f const *velocity = &biped->linear_velocity;
		s_animation_state *state = (s_animation_state *)((byte *)biped + biped->animation_state_offset);
		bool slow = velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k <=
			k_slow_step_speed_squared;
		real scale = 1.0f;
		long effect;
		long saved_strength;

		if (state->channels[_movement_blend_channel].graph_tag_index != NONE &&
			state->channels[_movement_blend_channel].animation_id.index != NONE)
		{
			scale = 1.0f - footstep_blend_fraction(state->movement_blend);
			scale = PIN(scale, 0.0f, 1.0f);
			if (scale < k_minimum_normal_step_strength)
			{
				slow = true;
			}
		}
		saved_strength = (long)(scale * k_footstep_scale_units);
		biped->footstep_scale = (byte)PIN(saved_strength, 0, k_maximum_footstep_scale);

		// A slow or faint step overrides the sprint effect.
		if (!slow)
		{
			effect = TEST_FIELD_BIT((biped->biped_flags >> _biped_sprint_bit) & 1)
				? _footstep_boost : _footstep_normal;
		}
		else
		{
			effect = _footstep_slow;
		}

		// The two additional events use fixed effects at the same contact point.
		switch (event->type)
		{
		case _step_first_foot:
			biped_play_footstep_effect(biped_index, effect, scale, _first_foot_marker);
			break;
		case _step_second_foot:
			biped_play_footstep_effect(biped_index, effect, scale, _second_foot_marker);
			break;
		case _step_other_9:
			biped_play_footstep_effect(biped_index, _footstep_effect_for_event_9, scale, _shared_footstep_marker);
			break;
		case _step_other_10:
			biped_play_footstep_effect(biped_index, _footstep_effect_for_event_10, scale, _shared_footstep_marker);
			break;
		}
	}
}
