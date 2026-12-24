// @flags /O2 /Ob1 /arch:SSE /Gr
/* Starts the blend of the 13 channels of a unit's animation control (s_unit_animation_channel_blend in
   unit_animation_access.h) by the name of a channel, as scripts do. The blend itself runs in
   unit_animation_layers.cpp. */

#include "base_definitions.h"

void unit_animation_channel_blend_set(long object_index, short channel, real value, real time);

/* the string ids that name the 13 channels, in channel order */
long const g_unit_animation_blend_channel_names[13] = { 0x06000084, 0x070001a4, 0x050001a5, 0x0b0001a6, 0x080001a7, 0x0c0001a8, 0x070001a9, 0x060001aa, 0x080001ab, 0x070001ac, 0x050001ad, 0x070001ae, 0x040001af };

/* Blends toward the named channel, to a weight and over a time in seconds. The name 0x7000001 or an unknown
   one fades all channels out. */
// @retail 0x10e9a0
void unit_animation_channel_blend_set_by_name(long unit_index, long name, real weight, real seconds)
{
	if (name == 0x7000001)
	{
		unit_animation_channel_blend_set(unit_index, NONE, weight, seconds);
		return;
	}
	for (long channel = 0; channel < 13; channel++)
	{
		if (name == g_unit_animation_blend_channel_names[channel])
		{
			unit_animation_channel_blend_set(unit_index, (short)channel, weight, seconds);
			return;
		}
	}
	unit_animation_channel_blend_set(unit_index, NONE, weight, seconds);
}
