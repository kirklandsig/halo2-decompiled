/* The queue's writer owns the stream. A disconnected stream or a write
   that stops making progress goes through the queue's normal reopen path.
   No callback can outlive the game image. */
#include "../host_output.h"
#include <aaudio/AAudio.h>
#include <time.h>

static AAudioStream *stream;
/* A write that finds no room for so long has lost its device. A wireless
   headset can take some hundreds of milliseconds until it plays. */
static const int64_t patience_ns = 2000000000;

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
	/* (it has the rate, the format and the channels it was asked for, or does not open) */
	stream = opened;
	AAudioStream_setBufferSizeInFrames(stream, sound_host_reserve);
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
		int written = AAudioStream_write(stream, samples, frames, patience_ns);
		if (written <= 0)
			return 0;
		samples += written * sound_output_channels();
		frames -= written;
	}
	return 1;
}

/* The frames written and not heard yet, with the way to a wireless headset,
   by the place in the sound that was heard at a time not long ago. The system
   gives none while a stream starts. The clock is the one the app's image
   leaves as it is (port/compat/not_x86/app_clock.h). */
static unsigned holding(void)
{
	int64_t place, at_ns;
	struct timespec now;
	if (AAudioStream_getTimestamp(stream, CLOCK_BOOTTIME, &place, &at_ns) != AAUDIO_OK ||
		clock_gettime(CLOCK_BOOTTIME, &now))
		return sound_host_unknown;
	int64_t since_ns = (int64_t)now.tv_sec * 1000000000 + now.tv_nsec - at_ns;
	int64_t left = AAudioStream_getFramesWritten(stream) - place - since_ns / 1000 * sound_output_rate / 1000000;
	int told = since_ns >= 0 && since_ns < 1000000000 && left < 2 * sound_output_rate;
	return !told ? sound_host_unknown : left > 0 ? (unsigned)left : 0;
}

const struct sound_host sound_aaudio_host = {"AAudio", play, finish, sound_host_reserve, sound_host_reserve, holding};
