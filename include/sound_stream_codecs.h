/* Each sound channel queues up to two cached chunks. The device plays ADPCM straight from the cache.
   The WMA decoder fills a pair of packet buffers instead. */

#ifndef SOUND_STREAM_CODECS_H
#define SOUND_STREAM_CODECS_H

#include "base_definitions.h"
#include <xtl.h>
#include "sound_cache.h"

class c_sound_stream_codec;

enum
{
	k_maximum_stream_chunks = 2,
	k_sound_cache_usage_words = 0x90,
	k_stream_level_bytes = 0xc
};

enum
{
	k_wma_packet_count = 2,
	k_wma_packet_size = 0x10000,
	k_wma_output_capacity = 0x4000,	/* maximum decoded bytes per packet outside the main menu */
	k_wma_main_menu_output_capacity = k_wma_packet_size
};

/* How many chunks a stream has to play. */
enum e_sound_stream_state
{
	_sound_stream_stopped,
	_sound_stream_no_chunks,
	_sound_stream_one_chunk,
	_sound_stream_two_chunks,
	k_sound_stream_state_count
};

/* For each started chunk, the ADPCM codec marks the cache entry and increments its count. */
struct s_sound_cache_usage
{
	dword flags[k_sound_cache_usage_words];
	byte counts[1]; /* start of the trailing array, indexed by cache entry */
};

/* A streamed sound. The codec has taken the first started_count of its chunks. */
struct s_sound_stream
{
	byte voice_index; /* 0xff for no output voice */
	char state : 3;	/* e_sound_stream_state */
	char channel_type : 3;	/* e_sound_channel_type after decoding, mono or stereo */
	char unknown01_6 : 2;
	char chunk_count : 3;
	char started_count : 3;
	char unknown02_6 : 2;
	byte is_initialized : 2;
	byte flushing : 1; /* suppress further submissions from the completion callback */
	byte is_last_chunk : 1; /* completion need not request more data */
	byte channel_flags : 4; /* includes prepared and source_mixed in the channel view */
	byte last_interpolation[sizeof(real)]; /* filter interpolation on the last update */
	long pitch; /* device steps, 4096 per octave */
	long gain;	/* a gain in decibels, held as real bits */
	byte level_bytes[k_stream_level_bytes]; /* level, voice gain and level offset in s_sound_channel */
	s_sound_chunk *chunks[k_maximum_stream_chunks];
	IDirectSoundStream *stream;
	long controller_index; /* NONE if the stream starts on its own */
	long offset; /* requested ADPCM byte skip, reduced to leave at least 72 bytes if available */
	c_sound_stream_codec *codec;
};

/* When the device is ready and can_submit allows it, get_packet tries to supply a packet.
   The stream reports the device's result through packet_submitted or packet_failed and repeats
   on success. submitted tells can_submit whether this update has already sent a packet.
   WMA allows one per update. ADPCM can submit all remaining chunks. */
class c_sound_stream_codec
{
public:
	virtual void attach(s_sound_stream *stream) {}
	virtual void start(s_sound_stream *stream) {}
	virtual void mark_cache_usage(s_sound_stream *stream, s_sound_cache_usage *usage) {}
	virtual bool get_packet(s_sound_stream *stream, XMEDIAPACKET *packet) { return false; }
	virtual void packet_submitted(s_sound_stream *stream, XMEDIAPACKET *packet) {}
	virtual void packet_failed(s_sound_stream *stream, XMEDIAPACKET *packet) {}
	virtual void chunk_finished(s_sound_stream *stream, s_sound_chunk *chunk, long completion_status) {}
	virtual void stop() {}
	virtual bool can_submit(s_sound_stream *stream, bool submitted) { return false; }
};

/* One stream at a time uses the WMA decoder. The memory manager uses this view of c_wma_codec
   to supply both packet buffers and set the output limit. */
struct s_sound_wma_codec_view
{
	void *vtable;
	long stream; /* address of the attached s_sound_stream */
	long decoder; /* address of the active decoder, zero when released */
	long position; /* bytes decoded */
	long output_capacity; /* bytes per packet */
	void *decoded_samples; /* both packets, NULL outside the shared memory stage */
};

class c_wma_codec;
class c_adpcm_codec;

extern c_wma_codec g_sound_stream_wma_codec;
extern c_adpcm_codec g_sound_stream_adpcm_codec;

#define SOUND_WMA_CODEC ((s_sound_wma_codec_view *)&g_sound_stream_wma_codec)

/* Unless stopped, resume a paused stream, start an asynchronous release and stop the codec. */
void sound_stream_flush(s_sound_stream *stream);

/* Clear is_last_chunk even if the queue is full. Lock and append the chunk if there is room.
   Start the codec if no chunk has started. */
void sound_stream_add_chunk(s_sound_stream *stream, s_sound_chunk *chunk);

/* Unlock the first started chunk and shift the queue. The caller must pass that first chunk. */
void sound_stream_release_chunk(s_sound_stream *stream, s_sound_chunk *chunk);

/* Attach the codec and set the creation flag in description. Return whether the device created
   the stream. Pass the channel type (mono, stereo or WMA). */
bool sound_stream_create(
	s_sound_stream *stream, c_sound_stream_codec *codec, DSSTREAMDESC *description, short channel_type);

/* Halt the device and unlock chunks only in the no-chunks state. Clear both counts in every state. */
void sound_stream_stop(s_sound_stream *stream);

/* Set a quarter-second release. Halt an empty stream immediately and flush a playing one. */
void sound_stream_reset(s_sound_stream *stream);

/* Set attack and release in seconds with full sustain. */
void sound_stream_set_envelope(s_sound_stream *stream, real attack, real release);

/* Feed packets while both codec and device are ready. Signal a discontinuity if any were submitted. */
void sound_stream_update(s_sound_stream *stream);

/* Unlock all remaining chunks from the tail and clear chunk_count. Neither started_count nor state changes. */
void sound_stream_release_chunks(s_sound_stream *stream);

#endif
