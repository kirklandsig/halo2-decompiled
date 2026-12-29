/* A stream feeds the samples of one sound channel to the device. It queues up to two chunks of the sound, which lie
   in the sound cache. The device plays ADPCM, its own packed format, straight from the cache.
   For compressed WMA, a decoder fills a pair of packet buffers instead.
   Start with sound_stream_add_chunk and sound_stream_update. */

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

/* Whether a stream runs and how many chunks it has queued. Without chunks the device can still be playing the last
   samples. sound_driver_begin_frame then waits for it before the stream counts as stopped. */
enum e_sound_stream_state
{
	_sound_stream_stopped,
	_sound_stream_no_chunks,	/* the queue is empty, but the stream was not stopped */
	_sound_stream_one_chunk,
	_sound_stream_two_chunks,
	k_sound_stream_state_count
};

/* Which entries of the sound cache the streams play from: one bit per entry, and how many started chunks lie in it.
   The ADPCM codec adds its started chunks in mark_cache_usage. */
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
	byte channel_flags : 4; /* includes prepared and source_mixed in s_sound_channel (sound_driver_channel_properties.cpp) */
	real last_interpolation; /* filter interpolation on the last update */
	long pitch; /* device steps, 4096 per octave */
	long gain;	/* a gain in decibels, held as real bits */
	byte level_bytes[k_stream_level_bytes]; /* nonspatial gain, voice gain and level offset in s_sound_channel */
	s_sound_chunk *chunks[k_maximum_stream_chunks];
	IDirectSoundStream *stream;
	long controller_index; /* NONE if the stream starts on its own */
	long offset; /* requested ADPCM byte skip. The codec leaves at least 72 bytes (one stereo or two mono blocks) if available. */
	c_sound_stream_codec *codec;
};

/* Turns the chunks of a stream into packets for the device, for one format. When the device is ready and can_submit
   allows it, get_packet tries to supply a packet.
   The stream reports the device's result through packet_submitted or packet_failed and repeats on success.
   submitted tells can_submit whether this update has already sent a packet.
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

/* The first fields of c_wma_codec, for code outside its own file. One stream at a time uses the WMA decoder.
   sound_wma_memory.cpp supplies and forgets both packet buffers through this view.
   sound_driver_initialize and sound_system_reset_for_map set the output limit through it. */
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

/* Lets a stream fade out by its release time without waiting for it, and stops the codec. Resumes a paused stream
   first. Does nothing to a stopped one. */
void sound_stream_flush(s_sound_stream *stream);

/* Adds a chunk to a stream's queue and locks it in the sound cache if there is room. Clears is_last_chunk even if the
   queue is full. Starts the codec if no chunk has started. */
void sound_stream_add_chunk(s_sound_stream *stream, s_sound_chunk *chunk);

/* Unlock the first started chunk and shift the queue. The caller must pass that first chunk. */
void sound_stream_release_chunk(s_sound_stream *stream, s_sound_chunk *chunk);

/* Sets up a channel's stream and returns true if the device creates it.
   Attaches the codec and sets the creation flag in description before asking the device to create the stream.
   channel_type is an e_sound_channel_type. */
bool sound_stream_create(
	s_sound_stream *stream, c_sound_stream_codec *codec, DSSTREAMDESC *description, short channel_type);

/* Empties a stream's queue by clearing both counts. Only in the no-chunks state does it also halt the device and
   unlock the chunks. */
void sound_stream_stop(s_sound_stream *stream);

/* Ends a stream with a quarter-second release. Halts an empty stream immediately and flushes a playing one. */
void sound_stream_reset(s_sound_stream *stream);

/* Sets how long a stream takes to rise when it starts and to fall when it is released, in seconds, with full sustain
   between. */
void sound_stream_set_envelope(s_sound_stream *stream, real attack, real release);

/* Feed packets while both codec and device are ready. Signal a discontinuity if any were submitted. */
void sound_stream_update(s_sound_stream *stream);

/* Unlock all remaining chunks from the tail and clear chunk_count. Neither started_count nor state changes. */
void sound_stream_release_chunks(s_sound_stream *stream);

#endif
