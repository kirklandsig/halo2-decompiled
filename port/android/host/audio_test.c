/* No device. The first stream goes away during a short write, and the
   first attempt to find the next device fails. That one is a wireless
   headset: it takes its first frames after 300 ms, and is heard 250 ms after
   the last frame it was given. */
#include <aaudio/AAudio.h>
#include <assert.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>

enum { start_us = 300000, headset_frames = 12000 };
static int token, opens, writes, started;
static int64_t given;
atomic_int closed, played;
#define BUILDER ((AAudioStreamBuilder *)&token)
#define STREAM ((AAudioStream *)&token)

aaudio_result_t AAudio_createStreamBuilder(AAudioStreamBuilder **builder)
{
	*builder = BUILDER;
	return AAUDIO_OK;
}

#define OPTION(name, type, wanted) \
void AAudioStreamBuilder_set##name(AAudioStreamBuilder *builder, type value) \
{ assert(builder == BUILDER && value == (wanted)); }

OPTION(Direction, aaudio_direction_t, AAUDIO_DIRECTION_OUTPUT)
OPTION(Usage, aaudio_usage_t, AAUDIO_USAGE_GAME)
OPTION(Format, aaudio_format_t, AAUDIO_FORMAT_PCM_I16)
OPTION(SampleRate, int32_t, 48000)
OPTION(ChannelCount, int32_t, 2)
OPTION(BufferCapacityInFrames, int32_t, 4800)

aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *builder, AAudioStream **stream)
{
	assert(builder == BUILDER);
	if (++opens == 2)
		return AAUDIO_ERROR_UNAVAILABLE;
	*stream = STREAM;
	return AAUDIO_OK;
}

aaudio_result_t AAudioStreamBuilder_delete(AAudioStreamBuilder *builder)
{
	assert(builder == BUILDER);
	return AAUDIO_OK;
}

aaudio_result_t AAudioStream_requestStart(AAudioStream *stream)
{
	assert(stream == STREAM);
	return AAUDIO_OK;
}

aaudio_result_t AAudioStream_write(AAudioStream *stream, const void *data, int32_t frames, int64_t timeout)
{
	assert(data && stream == STREAM && frames > 0 && timeout > 0);
	if (!writes++ && frames > 1)
		return frames / 2;
	if (opens == 1)
		return AAUDIO_ERROR_DISCONNECTED;
	if (!started)
	{
		started = timeout >= start_us * 1000ll;
		usleep(started ? start_us : timeout / 1000);
		if (!started)
			return 0;
	}
	given += frames;
	played += frames;
	return frames;
}

aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream *stream, int32_t frames)
{
	assert(stream == STREAM && frames == 4800);
	return frames;
}

int64_t AAudioStream_getFramesWritten(AAudioStream *stream)
{
	assert(stream == STREAM);
	return given;
}

aaudio_result_t AAudioStream_getTimestamp(AAudioStream *stream, clockid_t clock, int64_t *place, int64_t *time)
{
	struct timespec now;
	assert(stream == STREAM && clock == CLOCK_BOOTTIME);
	if (given < headset_frames)
		return AAUDIO_ERROR_INVALID_STATE;
	clock_gettime(clock, &now);
	*place = given - headset_frames;
	*time = now.tv_sec * 1000000000ll + now.tv_nsec;
	return AAUDIO_OK;
}

aaudio_result_t AAudioStream_requestStop(AAudioStream *stream)
{
	assert(stream == STREAM);
	return AAUDIO_OK;
}

aaudio_result_t AAudioStream_close(AAudioStream *stream)
{
	assert(stream == STREAM);
	closed++;
	return AAUDIO_OK;
}
