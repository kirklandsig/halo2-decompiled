/* Simulate AAudio devices for the host tests. The first stream disconnects
   after a short write. One reopen fails before the headset accepts audio.
   It takes 300 ms to start and reports playback 250 ms behind writes.
   Other devices test six-channel output and stereo fallback. */
#include <aaudio/AAudio.h>
#include <assert.h>
#include <stdatomic.h>
#include <time.h>
#include <unistd.h>

enum { start_us = 300000, headset_frames = 12000, expected_buffer_frames = 4800 };
static int token, opens, writes, started, channels;
static enum { headset, refuse_six, wrong_channels, wrong_rate, wrong_format, surround } device;
static int64_t frames_written;
atomic_int closed, played;
#define BUILDER ((AAudioStreamBuilder *)&token)
#define STREAM ((AAudioStream *)&token)

/* Advance to the next device for the six-channel test.
   Return zero after the last device. The mixer keeps six channels throughout. */
int next_device(void)
{
	return ++device <= surround;
}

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
OPTION(BufferCapacityInFrames, int32_t, expected_buffer_frames)

void AAudioStreamBuilder_setChannelCount(AAudioStreamBuilder *builder, int32_t value)
{
	assert(builder == BUILDER && (value == 2 || value == 6));
	channels = value;
}

aaudio_format_t AAudioStream_getFormat(AAudioStream *stream)
{
	assert(stream == STREAM);
	return device == wrong_format && channels == 6 ? AAUDIO_FORMAT_PCM_FLOAT : AAUDIO_FORMAT_PCM_I16;
}

int32_t AAudioStream_getSampleRate(AAudioStream *stream)
{
	assert(stream == STREAM);
	return device == wrong_rate && channels == 6 ? 44100 : 48000;
}

int32_t AAudioStream_getChannelCount(AAudioStream *stream)
{
	assert(stream == STREAM);
	return device == wrong_channels ? 2 : channels;
}

aaudio_result_t AAudioStreamBuilder_openStream(AAudioStreamBuilder *builder, AAudioStream **stream)
{
	assert(builder == BUILDER);
	if (++opens == 2 || (device == refuse_six && channels == 6))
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
	if (device != headset)
	{
		/* Accept one frame per write. The front samples identify the frame.
		   In stereo the centre sample of 256 adds 181 to each side. */
		const int16_t *samples = data;
		if (device == surround)
			assert(channels == 6 && samples[0] == played && samples[1] == -played && samples[2] == 256);
		else
			assert(channels == 2 && samples[0] == 181 + played && samples[1] == 181 - played);
		played++;
		return 1;
	}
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
	frames_written += frames;
	played += frames;
	return frames;
}

aaudio_result_t AAudioStream_setBufferSizeInFrames(AAudioStream *stream, int32_t frames)
{
	assert(stream == STREAM && frames == expected_buffer_frames);
	return frames;
}

int64_t AAudioStream_getFramesWritten(AAudioStream *stream)
{
	assert(stream == STREAM);
	return frames_written;
}

aaudio_result_t AAudioStream_getTimestamp(AAudioStream *stream, clockid_t clock, int64_t *place, int64_t *time)
{
	struct timespec now;
	assert(stream == STREAM && clock == CLOCK_BOOTTIME);
	if (frames_written < headset_frames)
		return AAUDIO_ERROR_INVALID_STATE;
	clock_gettime(clock, &now);
	*place = frames_written - headset_frames;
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
