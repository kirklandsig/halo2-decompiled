// @flags /O2 /Gr
#include "base_definitions.h"

struct s_sound_wma_codec_view
{
	byte unknown0[0x14];
	void *decoded_samples;
};

class c_wma_codec;
extern c_wma_codec g_sound_stream_wma_codec;

void sound_wma_allocate_packets(s_sound_wma_codec_view *p);

// Allocates space for two WMA packets and clears their status when memory stage one starts.
// @retail 0x21ebc0
void __stdcall sound_wma_memory_initialize(long stage)
{
	if (stage == 1)
	{
		sound_wma_allocate_packets((s_sound_wma_codec_view *)&g_sound_stream_wma_codec);
	}
}

// Clears the WMA packet buffer pointer when the memory stage ends.
// @retail 0x21ebe0
void sound_wma_memory_dispose(void)
{
	if (((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)->decoded_samples)
	{
		((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)->decoded_samples = 0;
	}
}