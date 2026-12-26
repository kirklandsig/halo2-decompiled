// @flags /O2 /Gr
/* The memory for decoded WMA sound, which the game has only in the shared memory stage. */

#include "base_definitions.h"
#include "sound_wma_memory.h"
#include "game_memory_stage_callbacks.h"
#include "sound_stream_codecs.h"

void sound_wma_allocate_packets(s_sound_wma_codec_view *codec_view);

// Allocates the two packets of the WMA codec when the shared memory stage starts.
// @retail 0x21ebc0
void __stdcall sound_wma_memory_initialize(long stage)
{
	if (stage == _game_memory_stage_shared)
	{
		sound_wma_allocate_packets(SOUND_WMA_CODEC);
	}
}

// Forgets the packets when a memory stage ends. Their memory is freed with the stage.
// @retail 0x21ebe0
void sound_wma_memory_dispose(void)
{
	if (SOUND_WMA_CODEC->decoded_samples)
	{
		SOUND_WMA_CODEC->decoded_samples = 0;
	}
}