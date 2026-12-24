/* The queue's writer owns the stream. A disconnected stream or a write
   that stops making progress goes through the queue's normal reopen path.
   No callback can outlive the game image. */
#include "../host_output.h"
#include <aaudio/AAudio.h>

static AAudioStream *stream;

static void finish(int played)
{
	(void)played;
	if (stream)
	{
		AAudioStream_requestStop(stream);
		AAudioStream_close(stream);
		stream = NULL;
	}
}

int sound_aaudio_open(void)
{
	AAudioStreamBuilder *builder;
	if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
		return 0;
	AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
	AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
	AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setSampleRate(builder, sound_output_rate);
	AAudioStreamBuilder_setChannelCount(builder, sound_output_channels());
	AAudioStreamBuilder_setBufferCapacityInFrames(builder, sound_host_reserve);
	AAudioStream *opened;
	aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &opened);
	AAudioStreamBuilder_delete(builder);
	if (result != AAUDIO_OK)
		return 0;
	stream = opened;
	if (AAudioStream_requestStart(stream) != AAUDIO_OK)
	{
		finish(0);
		return 0;
	}
	return 1;
}

static int play(const int16_t *samples, unsigned frames)
{
	if (!stream)
		return 0;
	while (frames)
	{
		int written = AAudioStream_write(stream, samples, frames, 100000000);
		if (written <= 0)
			return 0;
		samples += written * sound_output_channels();
		frames -= written;
	}
	return 1;
}

const struct sound_host sound_aaudio_host = {"AAudio", play, finish, sound_host_reserve, sound_host_reserve, NULL};
