// @flags /O2 /arch:SSE /Gr
/* Plays the footstep effects of a biped at the frames that its animation marks. The event callback
   object_play_animation_event passes the frame events on to this file. */

#include "base_definitions.h"
#include "globals.h"
#include "unit_record.h"
#include "animation_state.h"
#include "biped_footstep_events.h"
#include "bipeds.h"
#include "animation_graph_lookups.h"
#include "value_limits.h"

// The effects that this file asks biped_play_footstep_effect for. They number the events of a material effects
// tag. e_material_effect_event in material_impact_response.cpp has the whole list.
enum e_footstep_effect
{
	_footstep_slow = 0,
	_footstep_normal = 1,
	_footstep_boost = 6,
	_footstep_effect_for_animation_event_10 = 7 // nothing in the source shows what event 10 marks
};

// The contact points of a biped are markers that its definition lists. The first two are the feet, and the third
// is k_movement_contact_point.
enum
{
	_first_foot_contact_point = 0,
	_second_foot_contact_point = 1,
	k_maximum_footstep_scale = 0x7f
};

#define k_slow_step_speed_squared 2.25f // of 1.5 world units per second
#define k_minimum_normal_step_strength 0.5f
#define k_footstep_scale_units 127.0f
#define k_blend_bias 0.0001f
#define k_blend_limit 0.9999f
#define k_blend_scale 1.0002f

// Returns the slow movement weight that the caller subtracts from full footstep strength.
// Uses the same adjustment near zero and one as s_animation_state::blend_fraction_get.
PRIVATE __forceinline real footstep_blend_fraction(real blend)
{
	real fraction = PIN(blend + k_blend_bias, 0.0f, k_blend_limit) * k_blend_scale;

	return PIN(fraction, 0.0f, 1.0f);
}

// Requests a footstep effect using the contact point selected by the animation frame event.
// The slow movement channel fades the step sound as its weight rises. Below half strength even a fast
// biped uses the slow footstep. Even unrelated frame events update the saved pivot strength.
// @retail 0xe5040
void __stdcall biped_on_footstep_event(long biped_index, s_animation_frame_event const *event)
{
	s_biped_record *local_biped = (s_biped_record *)OBJECT_DATUM_AT(biped_index);
	// Keep the header address and the second lookup separate for the compiler.
	s_object_header_datum *biped_header = &((s_object_header_datum *)g_object_headers->data)[biped_index & k_object_pool_index_mask];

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

		if (state->channels[_animation_channel_slow_movement].graph_tag_index != NONE &&
			state->channels[_animation_channel_slow_movement].animation_id.index != NONE)
		{
			scale = 1.0f - footstep_blend_fraction(state->movement_blend);
			scale = PIN(scale, 0.0f, 1.0f);
			if (scale < k_minimum_normal_step_strength)
			{
				slow = true;
			}
		}

		// Use the full precision scale now. The saved byte, in units of 1/127, is for a timed pivot:
		// biped_play_pivot_effect plays one 0.1 seconds after steps or airborne motion give way to idle or a turn.
		saved_strength = (long)(scale * k_footstep_scale_units);
		biped->footstep_scale = (byte)PIN(saved_strength, 0, k_maximum_footstep_scale);

		// The boost effect is meant for a sprinting biped, but it never plays: biped_apply_physics_movement
		// has always cleared the sprint bit earlier in the tick.
		if (!slow)
		{
			effect = TEST_FIELD_BIT((biped->biped_flags >> _biped_sprinting_bit) & 1)
				? _footstep_boost : _footstep_normal;
		}
		else
		{
			effect = _footstep_slow;
		}

		// A foot uses the effect chosen above at its own contact point. The other two events have fixed effects.
		switch (event->type)
		{
		case _animation_event_first_foot:
			biped_play_footstep_effect(biped_index, effect, scale, _first_foot_contact_point);
			break;
		case _animation_event_second_foot:
			biped_play_footstep_effect(biped_index, effect, scale, _second_foot_contact_point);
			break;
		case _animation_event_pivot:
			biped_play_footstep_effect(biped_index, _effect_pivot, scale, k_movement_contact_point);
			break;
		case _animation_event_other_step_10:
			biped_play_footstep_effect(biped_index, _footstep_effect_for_animation_event_10, scale, k_movement_contact_point);
			break;
		}
	}
}
