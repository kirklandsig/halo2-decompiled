/* Plays the sound queue's mix through Android's AAudio. The queue's writer owns the
   stream and writes directly, so no callback can outlive the game image.
   The queue tries to reopen the stream if a write fails or makes no progress. */
#include "../host_output.h"
#include <aaudio/AAudio.h>
#include <time.h>

static AAudioStream *stream;
static unsigned device_channels;
enum { ns_per_us = 1000, us_per_second = 1000000, ns_per_second = ns_per_us * us_per_second };
/* Treat a write that makes no progress in this time as a device loss.
   A wireless headset can take some hundreds of milliseconds until it plays. */
static const int64_t patience_ns = 2 * ns_per_second;
static const int64_t max_timestamp_age_ns = ns_per_second;
static const int64_t max_delay_frames = 2 * sound_output_rate;

/* Stops and closes the stream, if there is one. PLAYED asks an output to let
   the host play what it holds first (host_output.h). This one does not wait
   for that. */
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

static int open_stream(unsigned channels)
{
	AAudioStreamBuilder *builder;
	if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK)
		return 0;
	AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
	AAudioStreamBuilder_setUsage(builder, AAUDIO_USAGE_GAME);
	AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setSampleRate(builder, sound_output_rate);
	AAudioStreamBuilder_setChannelCount(builder, channels);
	AAudioStreamBuilder_setBufferCapacityInFrames(builder, sound_host_reserve);
	AAudioStream *opened;
	aaudio_result_t result = AAudioStreamBuilder_openStream(builder, &opened);
	AAudioStreamBuilder_delete(builder);
	if (result != AAUDIO_OK)
		return 0;
	if (AAudioStream_getFormat(opened) != AAUDIO_FORMAT_PCM_I16 ||
		AAudioStream_getSampleRate(opened) != sound_output_rate ||
		AAudioStream_getChannelCount(opened) != (int32_t)channels)
	{
		AAudioStream_close(opened);
		return 0;
	}
	device_channels = channels;
	stream = opened;
	AAudioStream_setBufferSizeInFrames(stream, sound_host_reserve);
	if (AAudioStream_requestStart(stream) != AAUDIO_OK)
	{
		finish(0);
		return 0;
	}
	return 1;
}

/* Opens an AAudio stream for the mixer's channel count and requests playback.
   Returns 1 if AAudio accepts the start request and 0 otherwise. If six channels fail,
   tries stereo and mixes down in play(). The mixer keeps all six channels. */
int sound_aaudio_open(void)
{
	unsigned channels = sound_output_channels();
	if (open_stream(channels))
		return 1;
	if (channels != 6 || !open_stream(2))
		return 0;
	sound_tell_folded("aaudio");
	return 1;
}

static int play(const int16_t *samples, unsigned frames)
{
	int16_t pair[2 * sound_host_period];
	if (!stream)
		return 0;
	if (device_channels != sound_output_channels())
	{
		sound_fold_down(pair, samples, frames);
		samples = pair;
	}
	while (frames)
	{
		int written = AAudioStream_write(stream, samples, frames, patience_ns);
		if (written <= 0)
			return 0;
		samples += written * device_channels;
		frames -= written;
	}
	return 1;
}

/* Estimates how many frames remain unheard, including wireless headset delay.
   Returns sound_host_unknown if either clock reading fails, the timestamp
   is in the future or at least a second old, or the delay reaches two seconds.
   A stream may have no timestamp at startup. A valid estimate below zero gives zero.

   Advance the last reported playback position using CLOCK_BOOTTIME, which
   runs through the game's pauses (port/compat/not_x86/app_clock.h). */
static unsigned holding(void)
{
	int64_t place, at_ns;
	struct timespec now;
	if (AAudioStream_getTimestamp(stream, CLOCK_BOOTTIME, &place, &at_ns) != AAUDIO_OK ||
		clock_gettime(CLOCK_BOOTTIME, &now))
		return sound_host_unknown;
	int64_t since_ns = (int64_t)now.tv_sec * ns_per_second + now.tv_nsec - at_ns;
	int64_t written = AAudioStream_getFramesWritten(stream);
	int64_t since_us = since_ns / ns_per_us;
	int64_t left = written - place - since_us * sound_output_rate / us_per_second;
	int valid_estimate = since_ns >= 0 && since_ns < max_timestamp_age_ns && left < max_delay_frames;
	return !valid_estimate ? sound_host_unknown : left > 0 ? (unsigned)left : 0;
}

const struct sound_host sound_aaudio_host = {"AAudio", play, finish, 1, sound_host_reserve, holding};
