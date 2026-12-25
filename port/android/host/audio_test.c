/* No device. The first stream goes away during a short write, and
   the first attempt to find the next device fails. */
#include <aaudio/AAudio.h>
#include <assert.h>
#include <stdatomic.h>

static int token, opens, writes;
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
	played += frames;
	return frames;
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
