// @flags /O2 /arch:SSE /Gr
/* Plays the footstep effects of a biped at the frames that its animation marks. The event callback
   object_play_animation_event passes the frame events on to this file. */

#include "base_definitions.h"
#include "globals.h"
#include "animation_state.h"

#ifndef PIN
#define PIN(n,floor,ceiling) ((n)<(floor) ? (floor) : ((n)>(ceiling)?(ceiling):(n)))
#endif

/* the biped fields used here (see s_biped in bipeds.cpp) */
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

/* the same calculation as s_animation_state::blend_fraction_get, written out here to match the original's
   code */
PRIVATE __forceinline real footstep_blend_fraction(real blend)
{
	real fraction = PIN(blend + 0.0001f, 0.0f, 0.9999f) * 1.0002f;

	return PIN(fraction, 0.0f, 1.0f);
}

void __stdcall biped_play_footstep_effect(long biped_object_index, long type, real scale, long marker);

/* Plays the footstep of a frame event. Event types 2 and 3 are the two feet (contact markers 0 and 1); types
   9 and 10 play the effects 3 and 7 at marker 2. A foot plays effect 1, effect 6 during a player's speed
   boost (bit 4 of the state flags), or effect 0 when the biped moves at no more than 1.5 units per second or
   when the movement blend has taken more than half of the strength away. footstep_scale keeps the strength in
   127ths for biped_play_pivot_effect. */
// @retail 0xe5040
void __stdcall biped_on_footstep_event(long arg_159e6d_4, s_animation_frame_event const *event)
{
	s_footstep_biped *local_biped = FOOTSTEP_BIPED_GET(arg_159e6d_4);
	/* not used; written this way to match the original's code */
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
