// @flags /O2 /Ob1 /arch:SSE /Gr
// Lets scripts blend toward one of 13 named poses, called channels. Actors also use these poses
// for gestures that accompany speech.
// unit_animation_layers.cpp advances the blend each tick.

#include "string_handles.h"
#include "unit_animation_access.h"
#include "unit_animation_layers.h"

// The names of the channels as string IDs. The position of a name in this table is the number of its channel,
// which selects a pair of frames in the blend animation. actor_lifecycle.cpp selects the last channel when a
// unit takes damage.
long const g_unit_animation_blend_channel_names[k_unit_animation_blend_channel_count] =
{
	0x06000084, 0x070001a4, 0x050001a5, 0x0b0001a6, 0x080001a7,
	0x0c0001a8, 0x070001a9, 0x060001aa, 0x080001ab, 0x070001ac,
	0x050001ad, 0x070001ae, 0x040001af
};

// Blends the named channel toward the requested weight over the given time in seconds if the unit
// has a blend animation. Default and unknown names fade out every channel. With those names,
// a nonpositive time clears all weights at once and leaves channel 255 in the unit's record instead of NONE:
// unit_animation_channel_blend_set then writes weights[NONE], which is the high byte of the channel.
// @retail 0x10e9a0
void unit_animation_channel_blend_set_by_name(long unit_index, long name, real weight, real seconds)
{
	if (name == _string_id_default)
	{
		unit_animation_channel_blend_set(unit_index, NONE, weight, seconds);
		return;
	}
	for (long channel = 0; channel < k_unit_animation_blend_channel_count; channel++)
	{
		if (name == g_unit_animation_blend_channel_names[channel])
		{
			unit_animation_channel_blend_set(unit_index, (short)channel, weight, seconds);
			return;
		}
	}
	unit_animation_channel_blend_set(unit_index, NONE, weight, seconds);
}
