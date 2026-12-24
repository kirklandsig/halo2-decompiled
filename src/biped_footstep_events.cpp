// @flags /O2 /arch:SSE /Gr
/* Plays the footstep effects of a biped at the frames that its animation marks. The event callback
   object_play_animation_event passes the frame events on to this file. */

#include "base_definitions.h"
#include "globals.h"
#include "animation_state.h"

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

/* These fields have the same offsets as in s_biped in bipeds.cpp. */
struct s_footstep_biped
{
	byte unknown000[0x88];
	vector3f linear_velocity;
	byte unknown094[0x12a - 0x94];
	short animation_state_offset;
	byte unknown12c[0x348 - 0x12c];
	word state_flags;
	byte unknown34a[0x39f - 0x34a];
	byte footstep_scale;
};

struct s_footstep_biped_header
{
	byte unknown00[8];
	s_footstep_biped *biped;
};

#define FOOTSTEP_BIPED_GET(index) (((s_footstep_biped_header *)g_object_headers->data)[(index) & 0xffff].biped)

/* This repeats the calculation in s_animation_state::blend_fraction_get to match the original's code. */
PRIVATE __forceinline real footstep_blend_fraction(real blend)
{
	real fraction = PIN(blend + 0.0001f, 0.0f, 0.9999f) * 1.0002f;

	return PIN(fraction, 0.0f, 1.0f);
}

void __stdcall biped_play_footstep_effect(long biped_object_index, long type, real scale, long marker);

/* For the biped indexed by arg_159e6d_4, events 2 and 3 select foot markers 0 and 1.
   Events 9 and 10 play effects 3 and 7 at marker 2. The movement blend on a valid second channel
   reduces the strength saved in footstep_scale in 127ths for biped_play_pivot_effect. */
// @retail 0xe5040
void __stdcall biped_on_footstep_event(long arg_159e6d_4, s_animation_frame_event const *event)
{
	s_footstep_biped *local_biped = FOOTSTEP_BIPED_GET(arg_159e6d_4);
	/* The unused header matches the original's code. */
	s_footstep_biped_header *local_header = &((s_footstep_biped_header *)g_object_headers->data)[arg_159e6d_4 & 0xffff];

	if (local_biped->animation_state_offset != NONE)
	{
		s_footstep_biped *biped = FOOTSTEP_BIPED_GET(arg_159e6d_4);
		vector3f const *velocity = &biped->linear_velocity;
		s_animation_state *state = (s_animation_state *)((byte *)biped + biped->animation_state_offset);
		bool slow = velocity->i * velocity->i + velocity->j * velocity->j + velocity->k * velocity->k <= 2.25f;
		real scale = 1.0f;
		long kind;
		long value;

		if (state->channels[1].graph_tag_index != NONE && state->channels[1].animation_id.index != NONE)
		{
			scale = 1.0f - footstep_blend_fraction(state->movement_blend);
			scale = PIN(scale, 0.0f, 1.0f);
			if (scale < 0.5f)
			{
				slow = true;
			}
		}
		value = (long)(scale * 127.0f);
		biped->footstep_scale = (byte)PIN(value, 0, 0x7f);
		/* At 1.5 units per second or less, or below half strength, effect 0 overrides both the normal
		   footstep (1) and the player's speed boost effect (6, state bit 4). */
		if (!slow)
		{
			kind = TEST_FIELD_BIT((biped->state_flags >> 4) & 1) ? 6 : 1;
		}
		else
		{
			kind = 0;
		}
		switch (event->type)
		{
		case 2:
			biped_play_footstep_effect(arg_159e6d_4, kind, scale, 0);
			break;
		case 3:
			biped_play_footstep_effect(arg_159e6d_4, kind, scale, 1);
			break;
		case 9:
			biped_play_footstep_effect(arg_159e6d_4, 3, scale, 2);
			break;
		case 10:
			biped_play_footstep_effect(arg_159e6d_4, 7, scale, 2);
			break;
		}
	}
}
