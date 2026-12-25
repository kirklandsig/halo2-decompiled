// @flags /O2 /Gr
/* The memory for decoded WMA sound, which the game has only in the first of its memory stages. */

#include "base_definitions.h"
#include "sound_wma_memory.h"

struct s_sound_wma_codec_view
{
	byte unknown0[0x14];
	void *decoded_samples;
};

class c_wma_codec;
extern c_wma_codec g_sound_stream_wma_codec;

void sound_wma_allocate_packets(s_sound_wma_codec_view *p);

// Allocates the two packets of the WMA codec when memory stage 1 starts.
// @retail 0x21ebc0
void __stdcall sound_wma_memory_initialize(long stage)
{
	if (stage == 1)
	{
		sound_wma_allocate_packets((s_sound_wma_codec_view *)&g_sound_stream_wma_codec);
	}
}

// Forgets the packets when a memory stage ends. Their memory is freed with the stage.
// @retail 0x21ebe0
void sound_wma_memory_dispose(void)
{
	if (((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)->decoded_samples)
	{
		((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)->decoded_samples = 0;
	}
}